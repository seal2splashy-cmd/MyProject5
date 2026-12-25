"""Grip solver v3 - convex-hull contact model (this is the one ported to C++).

Section frame: c (grip centre), a (grip axis, up), ex (depth, to the muzzle), ey = a x ex (right).
  * firing hull  = the real G21 grip section, a superellipse |x/B|^n + |y/A|^n = 1 (fits the mesh slices)
  * support hull = convex hull of the firing hull + the firing hand's finger joints (as circles)
Hands: palm flat on the hull's tangent line with outward normal angle phi; middle MCP slid along that line to
section x = mcp_x at height h.  Fingers: contact marching against the hull (soft pads: compress).
Trigger finger: 2-bone IK so the distal pad sits on the trigger face.  Thumbs: metacarpal swung to put the
thumb MCP on a target, phalanges along an aim direction.
"""
import json
import math
import sys

import numpy as np

_ARGS = sys.argv[1:]
sys.argv = sys.argv[:1]
import grip_sim as G  # noqa: E402

unit = G.unit


class Frame:
    def __init__(self, c, a):
        self.c = np.asarray(c, float); self.a = unit(np.asarray(a, float))
        x = np.array([1.0, 0, 0]); self.ex = unit(x - self.a * (x @ self.a)); self.ey = unit(np.cross(self.a, self.ex))

    def to2(self, p):
        d = np.asarray(p, float) - self.c
        return np.array([d @ self.ex, d @ self.ey]), d @ self.a

    def to3(self, q, h=0.0):
        return self.c + self.ex * q[0] + self.ey * q[1] + self.a * h


class Hull:
    def __init__(self, pts):
        P = sorted(map(tuple, np.asarray(pts, float)))
        cross = lambda o, a, b: (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
        lo, up = [], []
        for p in P:
            while len(lo) >= 2 and cross(lo[-2], lo[-1], p) <= 0: lo.pop()
            lo.append(p)
        for p in reversed(P):
            while len(up) >= 2 and cross(up[-2], up[-1], p) <= 0: up.pop()
            up.append(p)
        self.p = np.array(lo[:-1] + up[:-1])                    # CCW
        e = np.roll(self.p, -1, 0) - self.p
        self.n = np.stack([e[:, 1], -e[:, 0]], 1); self.n /= np.linalg.norm(self.n, axis=1)[:, None]

    def sd(self, q):
        return float(np.max(np.einsum('ij,ij->i', self.n, np.asarray(q) - self.p)))

    def support(self, nrm):
        return float(np.max(self.p @ nrm))


def superellipse(A, B, n, k=32):
    out = []
    for t in np.linspace(0, 2 * math.pi, k, endpoint=False):
        c, s = math.cos(t), math.sin(t); e = 2.0 / n
        out.append((B * math.copysign(abs(c) ** e, c), A * math.copysign(abs(s) ** e, s)))
    return np.array(out)


def rot2(d, ang):
    c, s = math.cos(ang), math.sin(ang)
    return np.array([c * d[0] - s * d[1], s * d[0] + c * d[1]])


def seg_clear(hull, p, d, L, r, steps=10):
    for i in range(1, steps + 1):
        if hull.sd(p + d * (L * i / steps)) < r:
            return False
    return True


def march(hull, p0, d0, lens, r, sign, max_bend, compress=0.25, lo=-0.35):
    """Bisection version (what the C++ does): largest bend in [lo, max] whose bone stays clear."""
    p = np.array(p0, float); d = unit(np.array(d0, float)); out = []
    for j, L in enumerate(lens):
        rj = max(min(r, hull.sd(p) - 0.02) - compress, 0.0)
        a, b = lo, max_bend[j]
        if seg_clear(hull, p, rot2(d, sign * b), L, rj, 8):
            th = b
        elif not seg_clear(hull, p, rot2(d, sign * a), L, rj, 8):
            th = a
        else:
            for _ in range(12):
                m = 0.5 * (a + b)
                if seg_clear(hull, p, rot2(d, sign * m), L, rj, 8): a = m
                else: b = m
            th = a
        d = rot2(d, sign * th); p = p + d * L
        out.append(th)
    return out


def index_ik(hull, q0, d0, lens, sign, trig, pad_frac=0.0, pad_off=0.6, clear=0.7, cross_dir=None):
    best = None
    for b0 in np.linspace(-0.4, 0.9, 53):
        for b1 in np.linspace(0.0, 1.6, 65):
            b2 = 0.7 * b1
            p = np.array(q0, float); d = unit(np.array(d0, float)); js = []
            for th, L in zip((b0, b1, b2), lens):
                d = rot2(d, sign * th); js.append((p.copy(), d.copy())); p = p + d * L
            pp, dd = js[2]
            pad = pp + dd * lens[2] * pad_frac + np.array([-dd[1], dd[0]]) * sign * pad_off
            e = np.linalg.norm(pad - trig) + (2.0 if hull.sd(js[1][0]) < clear else 0.0)
            if cross_dir is not None:
                e += CROSS_W * (1.0 - float(dd @ cross_dir))      # distal phalanx lies across the trigger blade
            if best is None or e < best[0]:
                best = (e, [b0, b1, b2])
    return best[1]


CROSS_W = 1.5
ANAT = [math.radians(a) for a in (86, 104, 78)]


def solve_hand(rig, fr, hull, tgt, shoulder):
    side = 1 if rig.s == 'r' else -1
    phi = math.radians(tgt['phi'])
    n = np.array([math.cos(phi), math.sin(phi)])
    tang = np.array([n[1], -n[0]]) * side
    n3 = fr.ex * n[0] + fr.ey * n[1]
    fwd = fr.ex * tang[0] + fr.ey * tang[1]
    if tgt.get('roll'):
        fwd = unit(G.rot(np.cross(fwd, fr.a), math.radians(tgt['roll'])) @ fwd)
    Qh = G.make_from_xy(fwd, -fr.a) @ rig.basis_rest.T
    assert (Qh @ rig.palmar) @ (-n3) > 0.5, 'hand faces away from the grip'
    off = hull.support(n) + tgt['pad']
    q_line = n * off
    s = (tgt['mcp_x'] - q_line[0]) / tang[0]
    mcp = fr.to3(q_line + tang * s, tgt['h'])
    W = mcp - Qh @ (rig.Mid1 - rig.H0)
    bones = {('hand', 0): (rig.H0, Qh, W)}
    elbow = shoulder + np.array([8.0, 6.0 * side, -18.0])
    bones[('fore', 0)] = (rig.H0, G.find_between(unit(rig.H0 - rig.lowerarm), unit(W - elbow)), W)
    for d in G.DIG:
        h = rig.head[d]
        p0w = W + Qh @ (h[0] - rig.H0)
        if d != 'thumb':
            q0, _ = fr.to2(p0w)
            # 2-DOF MCP: deviate the finger so its flexion axis lines up with the grip axis (curl plane = section)
            ax_w = Qh @ rig.axis[d]
            tgt_ax = fr.a if ax_w @ fr.a > 0 else -fr.a
            Qd = G.clamp_rot(G.find_between(ax_w, tgt_ax), math.radians(tgt.get('max_dev', 28)))
            Qf = Qd @ Qh
            if d == 'index' and tgt.get('trigger') is not None:
                # abduct the trigger finger so it runs at the trigger's height (above the guard bar)
                _, hm = fr.to2(p0w)
                dh = tgt['trigger_h'] - hm
                dev = math.asin(max(-0.5, min(0.5, dh / 5.0)))
                spin = unit(np.cross(Qf @ unit(h[1] - h[0]), fr.a))
                Qf = G.rot(spin, dev) @ Qf
            dw = Qf @ unit(h[1] - h[0]); dq = np.array([dw @ fr.ex, dw @ fr.ey])
            sign = 1.0 if ((Qf @ rig.axis[d]) @ fr.a) > 0 else -1.0
            if d == 'index' and tgt.get('trigger') is not None:
                bends = index_ik(hull, q0, dq, rig.len[d], sign, tgt['trigger'], cross_dir=tgt.get('trigger_cross'))
            else:
                bends = march(hull, q0, dq, rig.len[d], tgt['finger_r'], sign, ANAT, tgt.get('compress', 0.25))
            cum = 0; Qs = []
            for j in range(3):
                cum += bends[j] - (0 if j == 0 else rig.rest[d][j])
                Qs.append(Qf @ G.rot(rig.axis[d], cum))
        elif tgt.get('thumb_deg') is not None:
            # hammer grip: the thumb closes over the index/middle like a fist thumb, opened by the handle
            cum = 0; Qs = []
            for j in range(3):
                cum += math.radians(tgt['thumb_deg'][j])
                Qs.append(Qh @ G.rot(rig.opp_axis, math.radians(tgt.get('thumb_opp', 20))) @ G.rot(rig.axis['thumb'], cum))
        else:
            th = rig.head['thumb']
            Q0 = G.find_between(Qh @ unit(th[1] - th[0]), unit(np.asarray(tgt['thumb_base']) - p0w)) @ Qh
            Q1 = G.find_between(Q0 @ unit(th[2] - th[1]), unit(np.asarray(tgt['thumb_aim'], float))) @ Q0
            Q2 = Q1 @ G.rot(rig.axis['thumb'], math.radians(tgt.get('thumb_ip', 12)))
            Qs = [Q0, Q1, Q2]
        p1 = p0w + Qs[0] @ (h[1] - h[0]); p2 = p1 + Qs[1] @ (h[2] - h[1])
        for j, (rp, pp) in enumerate(((h[0], p0w), (h[1], p1), (h[2], p2))):
            bones[(d, j)] = (rp, Qs[j], pp)
    return bones


def finger_points(rig, bones, fr, r, which=('index', 'middle', 'ring', 'pinky', 'thumb'), hmin=-99, hmax=99):
    pts = []
    for d in which:
        js = [bones[(d, j)][2] for j in range(3)]
        rp, Q, pp = bones[(d, 2)]; h = rig.head[d]; js.append(pp + Q @ (0.8 * (h[2] - h[1])))
        for a_, b_ in zip(js[:-1], js[1:]):
            for f in (0.0, 0.5, 1.0):
                q, hh = fr.to2(a_ + (b_ - a_) * f)
                if hmin <= hh <= hmax:
                    for k in range(8):
                        pts.append(q + r * np.array([math.cos(k * math.pi / 4), math.sin(k * math.pi / 4)]))
    return pts


DEF = dict(A=1.39, B=2.75, n=4.5, trigger_inset=0.15, trigger_dh=0.5,
           fire_phi=102.0, fire_pad=2.3, fire_mcp_x=0.4, fire_h=1.2, fire_roll=22.0,
           finger_r=1.15, compress=0.15,
           thumb_base=(-2.6, -3.0, 2.8), thumb_aim=(0.97, -0.15, -0.1), thumb_ip=12,
           sup_phi=-100.0, sup_pad=2.0, sup_mcp_x=1.0, sup_h=0.0, sup_roll=4.0, sup_finger_r=1.1,
           sup_thumb_base=(0.0, -2.7, 2.0), sup_thumb_aim=(0.97, 0, -0.25), hull_r=1.0)


def solve_handle(R=1.8, P=None):
    """Melee: both hands on a round handle (axis along gun-frame Z for the preview), right hand above."""
    P = dict(dict(mcp_x=0.0, pad=2.3, finger_r=1.15, compress=0.15, thumb_deg=(10, 30, 45), thumb_opp=20,
                  gap=9.0, roll=0.0), **(P or {}))
    fr = Frame([0, 0, 0], [0, 0, 1])
    hull = Hull(superellipse(R, R, 2.0, 40))
    rigs = {s: G.Rig(s) for s in 'rl'}
    sh = {s: G.SHOULDER_CAM[s] - G.PIVOT_CAM for s in 'rl'}
    bones = {}
    for s in 'rl':
        t = dict(phi=90.0 if s == 'r' else -90.0, pad=P['pad'], mcp_x=P['mcp_x'], h=(P['gap'] if s == 'r' else 0.0),
                 roll=P['roll'], finger_r=P['finger_r'], compress=P['compress'], thumb_deg=P['thumb_deg'], thumb_opp=P['thumb_opp'])
        bones[s] = solve_hand(rigs[s], fr, hull, t, sh[s])
    return dict(P=P, fr=fr, hf=hull, hs=hull, rigs=rigs, bones=bones, R=R)


def solve(P=None):
    P = dict(DEF, **(P or {}))
    g = G.GUN
    fr = Frame(g['grip'], g['axis'])
    hf = Hull(superellipse(P['A'], P['B'], P['n']))
    rigs = {s: G.Rig(s) for s in 'rl'}
    sh = {s: G.SHOULDER_CAM[s] - G.PIVOT_CAM for s in 'rl'}
    trig, trig_h = fr.to2(np.array([0.971, 0.002, -4.375]))
    trig = trig + np.array([P['trigger_inset'], 0.0])
    fire = dict(phi=P['fire_phi'], pad=P['fire_pad'], mcp_x=P['fire_mcp_x'], h=P['fire_h'], roll=P['fire_roll'],
                finger_r=P['finger_r'], compress=P['compress'], trigger=trig, trigger_h=trig_h + P['trigger_dh'],
                trigger_cross=np.array([0.0, -1.0]),
                thumb_base=fr.to3(np.array(P['thumb_base'][:2]), P['thumb_base'][2]), thumb_aim=P['thumb_aim'],
                thumb_ip=P['thumb_ip'])
    br = solve_hand(rigs['r'], fr, hf, fire, sh['r'])
    hs = Hull(np.concatenate([hf.p, np.array(finger_points(rigs['r'], br, fr, P['hull_r'],
                                                         which=('middle', 'ring', 'pinky'), hmax=2.5))]))
    sup = dict(phi=P['sup_phi'], pad=P['sup_pad'], mcp_x=P['sup_mcp_x'], h=P['sup_h'], roll=P['sup_roll'],
               finger_r=P['sup_finger_r'], compress=P['compress'],
               thumb_base=fr.to3(np.array(P['sup_thumb_base'][:2]), P['sup_thumb_base'][2]),
               thumb_aim=P['sup_thumb_aim'], thumb_ip=P['thumb_ip'])
    bl = solve_hand(rigs['l'], fr, hs, sup, sh['l'])
    return dict(P=P, fr=fr, hf=hf, hs=hs, rigs=rigs, bones={'r': br, 'l': bl})


CAMS = {'eye': dict(cam=None, look=[0, 0, -7], lens=55),
        'right': dict(cam=[-3, 35, -6], look=[-3, 0, -7], lens=50),
        'left': dict(cam=[-3, -35, -6], look=[-3, 0, -7], lens=50),
        'below': dict(cam=[-10, 4, -40], look=[-3, 0, -7], lens=50),
        'front': dict(cam=[30, 4, -12], look=[-3, 0, -7], lens=50),
        'rear': dict(cam=[-35, 3, 2], look=[-3, 0, -6], lens=50)}


def render(S, tag, views=('eye', 'right', 'left', 'front'), hands='rl', res=(800, 560)):
    posed = {'hand_' + s: (G.skin_pose(S['rigs'][s], S['bones'][s]), S['rigs'][s].tris) for s in hands}
    for v in views:
        G.render(posed, '%s_%s.png' % (tag, v), res=res, **CAMS[v])
    return posed


def report(S):
    fr = S['fr']
    for s in 'rl':
        b = S['bones'][s]; r = S['rigs'][s]; hull = S['hf'] if s == 'r' else S['hs']
        print('---', s)
        for d in G.DIG:
            js = [b[(d, j)][2] for j in range(3)]; rp, Q, pp = b[(d, 2)]; h = r.head[d]; js.append(pp + Q @ (0.8 * (h[2] - h[1])))
            print('%-6s' % d, '  '.join('(%5.1f,%5.1f h%4.1f g%4.1f)' % (*fr.to2(p)[0], fr.to2(p)[1], hull.sd(fr.to2(p)[0])) for p in js))


if __name__ == '__main__':
    P = json.loads(_ARGS[0]) if _ARGS else {}
    S = solve(P)
    report(S)
    if len(_ARGS) > 1:
        render(S, _ARGS[1], views=_ARGS[2].split(',') if len(_ARGS) > 2 else ('eye', 'right', 'left', 'front'),
               hands=_ARGS[3] if len(_ARGS) > 3 else 'rl')
