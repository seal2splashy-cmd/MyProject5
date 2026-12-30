#!/usr/bin/env python3
"""Measure how real people's arms, shoulders and heads move with every step.

Input : the CMU Graphics Lab motion capture library as BVH (Bruce Hahne's conversion; free for all uses),
        e.g. git clone --depth 1 https://github.com/una-dinosauria/cmu-mocap
Output: strides.npz (every clean stride, resampled over one stride) for fit_gait.py

Every straight, steady walking / jogging / running stride in the library is found, cut at the right heel strike and
resampled to 64 phases. Phase convention = the game's (AMyFPSPawn::GetStridePhase): right foot lands at 3/4 pi, left
foot at -1/4 pi. Frame: X = the way they're going, Y = their right, Z = up, centimetres (people scaled to 178 cm).
"""
import re, sys, os
import numpy as np
from multiprocessing import Pool

UNIT = 2.54 / 0.45          # CMU units -> cm
N = 64
WANT = re.compile(r'\b(walk|run|jog|stride)', re.I)
SKIP = re.compile(r'turn|veer|stair|ladder|uneven|hobble|drunk|zombie|exagger|style|backward|sideway|shake|2 subjects|subject [ab]|'
                  r'jump|leap|climb|crouch|dance|carry|obstacle|step over|stop|wander|navigate|around|circle|angry|anger|sad|'
                  r'macho|cat|chicken|dinosaur|gorilla|lady|old|robot|clumsy|cool|depress|elat|hurt|limp|march|mummy|sexy|'
                  r'skip|sneak|creep|tip|swagger|scared|spastic|tired|wild|pregnan|sun|graceful|arms out|on toes|duck|bouncy|'
                  r'hop|slip|trip|push|pull|kick|dribbl|ball|ghetto|heavyset|lavish|motorcycle|penguin|quail|rocket|rush|shy|'
                  r'strut|surf|superman|traffic|whistl|kneel|bent|crawl|frankenstein|heel|joy|muscular|pig|roadrunner|stiff|'
                  r'texting|joining|dog|vampire|weird|digital|childish|attitude|balerina|cowboy|cross|follow|hero|hang', re.I)

def rot(axis, deg):
    a = np.radians(deg); c, s = np.cos(a), np.sin(a); o, z = np.ones_like(a), np.zeros_like(a)
    if axis == 'X': m = [[o, z, z], [z, c, -s], [z, s, c]]
    elif axis == 'Y': m = [[c, z, s], [z, o, z], [-s, z, c]]
    else: m = [[c, -s, z], [s, c, z], [z, z, o]]
    return np.array(m).transpose(2, 0, 1)

def load(path):
    names, parent, off, chans, stack, end = [], [], [], [], [], False
    f = open(path)
    for line in f:
        w = line.split()
        if not w: continue
        if w[0] in ('ROOT', 'JOINT'):
            names.append(w[1]); parent.append(stack[-1] if stack else -1); cur = len(names) - 1
        elif w[0] == 'End': end = True
        elif w[0] == '{': stack.append(-9 if end else len(names) - 1)
        elif w[0] == '}':
            if stack.pop() == -9: end = False
        elif w[0] == 'OFFSET' and not end: off.append([float(x) for x in w[1:4]])
        elif w[0] == 'CHANNELS': chans.append(w[2:])
        elif w[0] == 'Frames:': n = int(w[1])
        elif w[0] == 'Frame': dt = float(w[2]); break
    M = np.array([[float(x) for x in l.split()] for l in f if l.strip()])[1:]     # row 0 is a T-pose
    P, R = {}, {}; k = 0; T = len(M)
    for i, nm in enumerate(names):
        r = np.tile(np.eye(3), (T, 1, 1)); t = np.tile(np.array(off[i]), (T, 1))
        for c in chans[i]:
            v = M[:, k]; k += 1
            if c.endswith('position'): t[:, 'XYZ'.index(c[0])] = v
            else: r = r @ rot(c[0], v)
        if parent[i] < 0: P[nm], R[nm] = t, r
        else:
            pn = names[parent[i]]
            P[nm] = P[pn] + np.einsum('tij,tj->ti', R[pn], t); R[nm] = R[pn] @ r
    return {a: b * UNIT for a, b in P.items()}, R, dt

def smooth(x, n):
    n = max(3, int(n) | 1); w = np.hanning(n + 2)[1:-1]; w /= w.sum()
    p = np.pad(x, [(n // 2, n // 2)] + [(0, 0)] * (x.ndim - 1), mode='edge')
    return np.apply_along_axis(lambda v: np.convolve(v, w, 'valid'), 0, p)

SIG = ['wristL', 'wristR', 'elbowL', 'elbowR', 'shL', 'shR', 'head', 'headrot', 'chestrot']

def work(job):
    path, desc = job
    try: P, R, dt = load(path)
    except Exception as e: return []
    if len(P['Hips']) < 0.7 / dt: return []
    subj = os.path.basename(path).split('_')[0]
    # BVH: Y up. -> x,y = ground (Z, X), z = up; right-handed facing +Z means their right is -X
    G = {k: np.stack([v[:, 2], -v[:, 0], v[:, 1]], 1) for k, v in P.items()}
    leg = np.linalg.norm(P['LeftUpLeg'] - P['LeftLeg'], axis=1).mean() + np.linalg.norm(P['LeftLeg'] - P['LeftFoot'], axis=1).mean()
    k = 87.0 / leg                                     # hip-to-ankle of a 178 cm man ~ 87 cm
    if not 0.75 < k < 1.35: return []
    hips = G['Hips'][:, :2] * k
    win = int(min(0.9, 0.5 * len(hips) * dt) / dt)
    vel = np.gradient(smooth(hips, win), dt, axis=0)
    head = np.unwrap(np.arctan2(vel[:, 1], vel[:, 0]))
    h = head[:, None]
    def loc(v):                                        # world -> travel frame
        x, y = v[..., 0], v[..., 1]; c, s = np.cos(head), np.sin(head)
        return np.stack([x * c + y * s, -x * s + y * c, v[..., 2]], -1)
    d = loc(G['RightFoot'] - G['LeftFoot'])[:, 0] * k
    d = smooth(d[:, None], 0.08 / dt)[:, 0]
    lo = int(0.3 / dt); edge = int(0.04 / dt)
    hs = [i for i in range(edge, len(d) - edge) if d[i] == d[max(0, i - lo):i + lo].max() and d[i] > 12]
    B = np.array([[0, 0, 1], [-1, 0, 0], [0, 1, 0]], float)          # BVH axes -> (fwd, right, up) basis
    def ypr(Rm):                                       # orientation of a body part about travel: yaw(right+), pitch(up+), roll(right side down+)
        f = np.einsum('ij,tj->ti', B, Rm[:, :, 2]); r = np.einsum('ij,tj->ti', B, -Rm[:, :, 0])
        f, r = loc(f), loc(r)
        return np.degrees(np.stack([np.arctan2(f[:, 1], f[:, 0]), np.arcsin(np.clip(f[:, 2], -1, 1)), -np.arcsin(np.clip(r[:, 2], -1, 1))], 1))
    hr, cr = ypr(R['Head']), ypr(R['Spine1'])
    out = []
    for a, b in zip(hs[:-1], hs[1:]):
        T = (b - a) * dt; mid = (a + b) // 2
        go, h1, h2 = hips[b] - hips[a], hips[mid] - hips[a], hips[b] - hips[mid]
        v = np.linalg.norm(go) / T
        if not 0.45 < T < 2.0 or v < 35: continue
        # steady (both steps cover about the same ground) and straight (the hips sway, so allow a little)
        n1, n2 = np.linalg.norm(h1), np.linalg.norm(h2)
        if abs(n1 - n2) > 0.2 * (n1 + n2) / 2 + 3: continue
        if abs((np.arctan2(h2[1], h2[0]) - np.arctan2(h1[1], h1[0]) + np.pi) % (2 * np.pi) - np.pi) > np.radians(14): continue
        if d[a:b].min() > -12: continue
        def rs(x):
            ph = (np.arange(N) / N * 2 * np.pi - 0.75 * np.pi) % (2 * np.pi)      # sample at game phase 0..2pi
            t = a + ph / (2 * np.pi) * (b - a)
            i = t.astype(int); u = (t - i)[:, None]
            j = np.minimum(i + 1, len(x) - 1)
            return x[i] * (1 - u) + x[j] * u
        neckL = {}
        sh = {s: loc(G[s + 'Arm']) * k for s in ('Left', 'Right')}
        el = {s: loc(G[s + 'ForeArm']) * k for s in ('Left', 'Right')}
        wr = {s: loc(G[s + 'Hand']) * k for s in ('Left', 'Right')}
        L = {s: (np.linalg.norm(el[s] - sh[s], axis=1).mean() + np.linalg.norm(wr[s] - el[s], axis=1).mean()) for s in sh}
        H = loc(G['Head']) * k
        # the head's own path: take the straight-line progress of this stride out
        # (project world positions on the stride's mean heading so the frame doesn't wobble)
        hm = np.arctan2(go[1], go[0]); c, s = np.cos(hm), np.sin(hm)
        W = G['Head'] * k; Hw = np.stack([W[:, 0] * c + W[:, 1] * s, -W[:, 0] * s + W[:, 1] * c, W[:, 2]], 1)
        lin = Hw[a] + (Hw[min(b, len(Hw) - 1)] - Hw[a]) * ((np.arange(len(Hw)) - a) / (b - a))[:, None]
        Hd = Hw - lin
        row = [rs((wr['Left'] - sh['Left']) / L['Left']), rs((wr['Right'] - sh['Right']) / L['Right']),
               rs((el['Left'] - sh['Left']) / L['Left']), rs((el['Right'] - sh['Right']) / L['Right']),
               rs(sh['Left'] - H), rs(sh['Right'] - H), rs(Hd), rs(hr), rs(cr)]
        row = np.stack(row)
        if not np.isfinite(row).all() or np.abs(row[7]).max() > 75 or np.abs(row[8]).max() > 60: continue
        out.append((subj, os.path.basename(path), v / 100, T, row))
    return out

if __name__ == '__main__':
    root, dst = sys.argv[1], sys.argv[2]
    jobs = []
    for line in open(os.path.join(root, 'cmu-mocap-index-text.txt'), errors='replace'):
        m = re.match(r'^(\d+)_(\d+)\s+(.*)$', line.strip())
        if not m or not WANT.search(m[3]) or SKIP.search(m[3]): continue
        p = os.path.join(root, 'data', '%03d' % int(m[1]), '%s_%s.bvh' % (m[1], m[2]))
        if os.path.exists(p): jobs.append((p, m[3]))
    print(len(jobs), 'clips')
    with Pool(2) as pool: res = [r for rr in pool.imap_unordered(work, jobs, 4) for r in rr]
    print(len(res), 'strides from', len({r[0] for r in res}), 'people,', len({r[1] for r in res}), 'clips')
    np.savez_compressed(dst, subj=[r[0] for r in res], clip=[r[1] for r in res], speed=[r[2] for r in res], T=[r[3] for r in res], x=np.stack([r[4] for r in res]))
