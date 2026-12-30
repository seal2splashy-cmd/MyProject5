#!/usr/bin/env python3
"""How everybody moves: real people's walks, waits and blows, cut into loops and put on our skeleton.

    git clone --depth 1 https://github.com/una-dinosauria/cmu-mocap        (Carnegie Mellon's library; free for all uses)
    python3 Tools/mocap/make_moves.py cmu-mocap rest.json Content/Moves/AH_Moves.bin [sheet.jpg] [names...]

rest.json: where the MetaHuman body's joints are when it isn't doing anything, metres, {bone: [left, back, up]} (not in the repo:
Saved it out of the body's own mesh). What's written is how far each bone has TURNED from there, so it fits anybody on that skeleton.

Facing is taken out of everything (the game does the steering), and so is where they'd got to: what's left is how fast the floor
goes by, moment to moment, which the game gives back to them (AHMotion.h). So a limp limps, and nobody's feet slide.
"""
import sys, os, json, math, struct
import numpy as np
from scipy.ndimage import gaussian_filter1d as gf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import measure_gait as G

BONES = "pelvis spine_01 spine_02 spine_03 spine_04 spine_05 neck_01 neck_02 head clavicle_l upperarm_l lowerarm_l hand_l clavicle_r upperarm_r lowerarm_r hand_r thigh_l calf_l foot_l ball_l thigh_r calf_r foot_r ball_r".split()
UP = dict(spine_01="pelvis", spine_02="spine_01", spine_03="spine_02", spine_04="spine_03", spine_05="spine_04", neck_01="spine_05", neck_02="neck_01", head="neck_02",
          **{"clavicle_" + s: "spine_05" for s in "lr"}, **{"upperarm_" + s: "clavicle_" + s for s in "lr"}, **{"lowerarm_" + s: "upperarm_" + s for s in "lr"}, **{"hand_" + s: "lowerarm_" + s for s in "lr"},
          **{"thigh_" + s: "pelvis" for s in "lr"}, **{"calf_" + s: "thigh_" + s for s in "lr"}, **{"foot_" + s: "calf_" + s for s in "lr"}, **{"ball_" + s: "foot_" + s for s in "lr"})
FPS = 30.
LOOP, FOURS = 1, 2

# name: (clip, from, to, options). Loops: len = how long it may be. Blows: marks = (cocked, lets go, lands, back on its feet), seconds of the clip.
MOVES = {
    # ---- waiting
    "Wait_Weary": ("140_06", 8., 28., dict(loop=(5., 9.))),
    "Wait_Old": ("137_32", 14., 30., dict(loop=(4., 8.))),
    "Wait_Drunk": ("137_15", 17., 25., dict(loop=(3.5, 7.))),
    "Wait_Still": ("77_02", .2, 7.6, dict(loop=(3.5, 6.5))),
    "Wait_Beast": ("137_11", 6., 20., dict(loop=(4., 8.))),
    "Wait_Sentry": ("77_05", .1, 4.2, dict(loop=(2.6, 4.))),
    "Wait_Cat": ("137_03", 41., 50., dict(loop=(3.5, 7.))),
    # ---- walking about
    "Walk_DragLeg": ("105_25", 4., 22., dict(loop=(1.8, 5.5))),
    "Walk_Zombie": ("120_22", .8, 4.6, dict(loop=(1.2, 3.4))),
    "Walk_Limp": ("105_16", 2.5, 13., dict(loop=(1.6, 5.))),
    "Walk_Wounded": ("139_19", .8, 7.6, dict(loop=(1.4, 4.5))),
    "Walk_Arms": ("104_41", 1.5, 11., dict(loop=(1.8, 5.))),
    "Walk_Old": ("137_33", 2.6, 24., dict(loop=(2., 5.5))),
    "Walk_Creep": ("77_29", 10., 17., dict(loop=(1.6, 5.))),
    "Walk_Belly": ("105_26", 2.6, 15., dict(loop=(1.8, 5.))),
    "Walk_March": ("105_19", 2.4, 8., dict(loop=(1.6, 4.5))),
    "Walk_Swagger": ("132_42", 1.3, 5.6, dict(loop=(1., 3.6))),
    "Walk_Sneak": ("139_31", 1., 16., dict(loop=(1.6, 5.))),
    "Walk_Stumble": ("104_13", .1, 4.5, dict(loop=(2.0, 4.3), way="path")),
    "Walk_Beast": ("137_12", 2., 14.4, dict(loop=(1.8, 5.))),
    "Walk_Plain": ("137_29", 1.5, 12., dict(loop=(1.8, 5.))),
    "Walk_Slow": ("132_45", 1., 9., dict(loop=(1.8, 5.))),
    "Walk_Heavy": ("17_08", 3., 48., dict(loop=(2., 5.))),
    "Walk_Bear": ("54_02", 12., 19., dict(loop=(1.4, 4.))),
    "Walk_Back": ("76_09", .3, 99., dict(loop=(1.2, 4.), rev=True)),          # somebody walking backwards, and the film run the other way. Ringu did it
    "Fours_Lope": ("90_20", 6.1, 7.35, dict(loop=(.6, 1.1), fours=True)),
    "Fours_Knuckle": ("120_02", 7.6, 9.9, dict(loop=(.9, 2.1), fours=True)),
    # ---- in a hurry
    "Run_Guard": ("139_10", .5, 99., dict(loop=(.6, 2.4))),
    "Run_Fast": ("09_01", 0., 99., dict(loop=(.55, 1.4))),
    "Run_Jog": ("16_46", 0., 99., dict(loop=(.6, 1.6))),
    "Run_Mad": ("104_16", .3, 2.65, dict(loop=(.8, 2.2))),
    "Run_Sneak": ("77_14", .5, 7.8, dict(loop=(1.2, 3.5))),
    # ---- hitting out: how it starts, when it lets go, when it gets there, when it's got its balance back
    "Hit_High": ("02_05", 1.95, 3.65, dict(marks=(2.30, 2.50, 2.80, 3.45))),
    "Hit_Straight": ("02_05", 6.55, 8.2, dict(marks=(6.80, 6.95, 7.18, 7.90))),
    "Hit_Low": ("02_05", 9.25, 11., dict(marks=(9.55, 9.80, 10.10, 10.80))),
    "Hit_Chop": ("79_01", 1.95, 3.6, dict(marks=(2.70, 2.76, 2.94, 3.45))),
    "Hit_Slam": ("120_02", 5.15, 7., dict(marks=(5.86, 5.98, 6.36, 6.85))),
    "Hit_Lunge": ("22_20", .35, 1.6, dict(marks=(.50, .56, .82, 1.45))),
    "Hit_Swipe": ("76_01", 5.5, 7.7, dict(marks=(6.02, 6.16, 6.40, 7.30))),
    "Hit_Snatch": ("56_03", 23.5, 24.6, dict(marks=(23.74, 23.79, 23.92, 24.35))),
    "Hit_Kick": ("74_03", 1.2, 2.6, dict(marks=(1.66, 1.70, 1.92, 2.35))),
    "Hit_Hook": ("104_13", 2.15, 3.7, dict(marks=(2.45, 2.55, 2.86, 3.55))),
    "Hit_Leap": ("90_20", 7.3, 9.25, dict(marks=(7.95, 8.05, 8.50, 9.10), fours=True)),
    "Pull": ("18_05", 1.3, 3.5, dict(loop=(1., 2.1))),
}

def unit(v): return v / np.maximum(1e-9, np.linalg.norm(v, axis=-1, keepdims=True))
def frame(d, s):                                                          # along d, across towards s, and the other one. (n,3,3), columns
    d = unit(d); s = unit(s - d * (s * d).sum(-1, keepdims=True)); return np.stack([d, s, np.cross(d, s)], -1)
def quat(R):                                                              # (n,3,3) -> (n,4) xyzw
    m = R; q = np.empty((len(R), 4)); t = np.stack([1 + m[:, 0, 0] - m[:, 1, 1] - m[:, 2, 2], 1 - m[:, 0, 0] + m[:, 1, 1] - m[:, 2, 2], 1 - m[:, 0, 0] - m[:, 1, 1] + m[:, 2, 2], 1 + m[:, 0, 0] + m[:, 1, 1] + m[:, 2, 2]], 1)
    k = t.argmax(1); a = np.arange(len(R)); s = .5 / np.sqrt(np.maximum(1e-12, t[a, k]))
    c = {0: lambda i: (t[i, 0], m[i, 0, 1] + m[i, 1, 0], m[i, 0, 2] + m[i, 2, 0], m[i, 2, 1] - m[i, 1, 2]), 1: lambda i: (m[i, 0, 1] + m[i, 1, 0], t[i, 1], m[i, 1, 2] + m[i, 2, 1], m[i, 0, 2] - m[i, 2, 0]),
         2: lambda i: (m[i, 0, 2] + m[i, 2, 0], m[i, 1, 2] + m[i, 2, 1], t[i, 2], m[i, 1, 0] - m[i, 0, 1]), 3: lambda i: (m[i, 2, 1] - m[i, 1, 2], m[i, 0, 2] - m[i, 2, 0], m[i, 1, 0] - m[i, 0, 1], t[i, 3])}
    for j in range(4):
        i = np.where(k == j)[0]
        if len(i): q[i] = np.stack(c[j](i), 1) * s[i, None]
    q = unit(q)
    for i in range(1, len(q)):
        if (q[i] * q[i - 1]).sum() < 0: q[i] *= -1
    return q
def mat(q):
    x, y, z, w = q.T; return np.stack([np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], -1), np.stack([2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], -1), np.stack([2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], -1)], -2)
def slerp(a, b, t):
    d = (a * b).sum(-1, keepdims=True); b = np.where(d < 0, -b, b); d = np.clip(np.abs(d), 0, 1); w = np.arccos(d); s = np.sin(w); t = np.broadcast_to(np.asarray(t, float).reshape(-1, 1) if np.ndim(t) else np.full((len(a), 1), t), (len(a), 1))
    k = np.where(s < 1e-5, 1 - t, np.sin((1 - t) * w) / np.maximum(s, 1e-9)); j = np.where(s < 1e-5, t, np.sin(t * w) / np.maximum(s, 1e-9)); return unit(a * k + b * j)

def even(R, s):                                                          # the tremble of the cameras out of it
    M = gf(R, s, axis=0, mode="nearest"); U, _, V = np.linalg.svd(M); return U @ V
def part(A, B, most, how=1.):                                             # what it takes to get from A to B, but no more than a joint has
    q = quat(B @ np.swapaxes(A, 1, 2)); q = np.where(q[:, 3:] < 0, -q, q); an = 2 * np.arccos(np.clip(q[:, 3], -1, 1)) * how; m = math.radians(most); an = m * np.tanh(an / m)
    h = unit(q[:, :3]) * np.sin(an / 2)[:, None]; return mat(np.concatenate([h, np.cos(an / 2)[:, None]], 1))

def people(path):
    """one clip as points: x their left at the start, -y where they faced, z up, metres"""
    P, R, dt = G.load(path); C = lambda v: np.stack([v[:, 0], -v[:, 2], v[:, 1]], 1) / 100.
    q = {k: C(v) for k, v in P.items()}; X = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0.]]); o = dict(hips=q["Hips"], chest=q["Neck"], head=q["Head"], face=np.einsum("ij,tjk,lk->til", X, R["Head"], X), dt=dt)
    # How every joint's turned from standing straight. Not to be worked out from where they are: LowerBack is AT Hips and Neck is AT Spine1 in these files, so that way nobody's got a spine
    for b in "Hips LowerBack Spine Spine1 LeftShoulder RightShoulder LeftForeArm RightForeArm LeftHand RightHand LeftFoot RightFoot LeftToeBase RightToeBase".split(): o["R_" + b] = even(np.einsum("ij,tjk,lk->til", X, R[b], X), .025 / dt)
    for s, L in (("l", "Left"), ("r", "Right")): o.update({"sh_" + s: q[L + "Arm"], "el_" + s: q[L + "ForeArm"], "wr_" + s: q[L + "Hand"], "hp_" + s: q[L + "UpLeg"], "kn_" + s: q[L + "Leg"], "an_" + s: q[L + "Foot"], "to_" + s: q[L + "ToeBase"]})
    return o

class Body:
    def __init__(s, rest):
        s.at = {k: np.array(v) for k, v in rest.items()}; a = s.at; s.leg = np.linalg.norm(a["thigh_l"] - a["calf_l"]) + np.linalg.norm(a["calf_l"] - a["foot_l"])
    def turns(s, o):
        """points -> how far every bone's turned (n,3,3), world"""
        a = s.at; n = len(o["hips"]); X = np.tile([1., 0, 0], (n, 1)); one = lambda v: np.tile(v, (n, 1)); D = {}; T = lambda M: np.swapaxes(M, 1, 2)
        Rp, Rl, Rs, Rc = (o["R_" + b] for b in ("Hips", "LowerBack", "Spine", "Spine1")); qp, ql, qs, qc, qh = quat(Rp), quat(Rl), quat(Rs), quat(Rc), quat(o["face"]); D["pelvis"] = Rp
        # most of a bend is low down, most of a twist is higher up; the captured back has three pieces and ours has five
        for b, x, y, t in (("spine_01", qp, ql, .55), ("spine_02", ql, qs, .15), ("spine_03", ql, qs, .7), ("spine_04", qs, qc, .4)): D[b] = mat(slerp(x, y, t))
        D["spine_05"] = Rc
        for b, t in (("neck_01", .3), ("neck_02", .6), ("head", 1.)): D[b] = mat(slerp(qc, qh, t))
        for t in "lr":
            L = {"l": "Left", "r": "Right"}[t]; D["clavicle_" + t] = part(Rc, o["R_" + L + "Shoulder"], 24., .8) @ Rc
            up, lo = o["el_" + t] - o["sh_" + t], o["wr_" + t] - o["el_" + t]; w = np.cross(up, lo); f = np.clip(np.linalg.norm(w, axis=1) / np.maximum(1e-9, np.linalg.norm(up, axis=1) * np.linalg.norm(lo, axis=1)) / .35, 0, 1)[:, None]
            g = np.cross(unit(up), np.einsum("nij,j->ni", Rc, np.array([0, -1., 0]))); g = np.where(np.linalg.norm(g, axis=1, keepdims=True) > .2, unit(g), np.einsum("nij,j->ni", Rc, np.array([1., 0, 0]))); w = unit(w) * f + g * (1 - f); r = np.cross(unit(a["lowerarm_" + t] - a["upperarm_" + t]), np.array([0, -1., 0]))
            D["upperarm_" + t] = frame(up, w) @ T(frame(one(a["lowerarm_" + t] - a["upperarm_" + t]), one(r))); D["lowerarm_" + t] = frame(lo, w) @ T(frame(one(a["hand_" + t] - a["lowerarm_" + t]), one(r))); D["hand_" + t] = part(o["R_" + L + "ForeArm"], o["R_" + L + "Hand"], 42., .9) @ D["lowerarm_" + t]
            side = np.einsum("nij,j->ni", Rp, np.array([1., 0, 0])); L1, L2 = o["kn_" + t] - o["hp_" + t], o["an_" + t] - o["kn_" + t]; k = np.cross(L2, L1); f = np.clip(np.linalg.norm(k, axis=1) / np.maximum(1e-9, np.linalg.norm(L1, axis=1) * np.linalg.norm(L2, axis=1)) / .30, 0, 1)[:, None]; k = np.where((k * side).sum(1, keepdims=True) < 0, -k, k); w = side * (1 - .75 * f) + unit(k) * .75 * f
            for b, d, c in (("thigh_" + t, L1, "calf_" + t), ("calf_" + t, L2, "foot_" + t), ("foot_" + t, o["to_" + t] - o["an_" + t], "ball_" + t)): D[b] = frame(d, w) @ T(frame(one(a[c] - a[b]), X))
            D["ball_" + t] = part(o["R_" + L + "Foot"], o["R_" + L + "ToeBase"], 38., .9) @ D["foot_" + t]
        return D
    def where(s, D):
        """the hips at nought"""
        n = len(D["pelvis"]); P = {"pelvis": np.zeros((n, 3))}
        for b in BONES[1:]: P[b] = P[UP[b]] + np.einsum("nij,j->ni", D[UP[b]], s.at[b] - s.at[UP[b]])
        return P

def cut(name, o, t0, t1, opt, body):
    dt = o["dt"]; n = len(o["hips"]); o = {k: (gf(v, .012 / dt, axis=0, mode="nearest") if k != "dt" and k != "face" and k[:2] != "R_" else v) for k, v in o.items()}
    lat = o["hp_l"] - o["hp_r"]; f = np.stack([lat[:, 1], -lat[:, 0]], 1); f = gf(unit(f), .40 / dt, axis=0, mode="nearest"); head = np.unwrap(np.arctan2(f[:, 0], -f[:, 1])); c, s_ = np.cos(-head), np.sin(-head)
    legs = np.linalg.norm(o["hp_l"][0] - o["kn_l"][0]) + np.linalg.norm(o["kn_l"][0] - o["an_l"][0]); K = body.leg / legs
    path = gf(o["hips"][:, :2], .16 / dt, axis=0, mode="nearest"); v = np.gradient(path, axis=0) / dt
    if opt.get("way") == "path":                                           # he's all over the place: go by where he's got to, not by which way his hips are
        far = gf(o["hips"][:, :2], .55 / dt, axis=0, mode="nearest"); far = np.gradient(far, axis=0); head = np.unwrap(np.arctan2(far[:, 0], -far[:, 1])); c, s_ = np.cos(-head), np.sin(-head)
    fast = (v[:, 0] * np.sin(head) - v[:, 1] * np.cos(head)) * K                   # how fast the floor goes by
    def turn(p): x, y = p[:, 0], p[:, 1]; return np.stack([x * c - y * s_, x * s_ + y * c, p[:, 2]], 1)
    mid = np.concatenate([path, np.zeros((n, 1))], 1); q = {k: turn(p - mid) for k, p in o.items() if k != "dt" and k != "face" and k[:2] != "R_"}
    Z = np.zeros((n, 3, 3)); Z[:, 0, 0] = c; Z[:, 0, 1] = -s_; Z[:, 1, 0] = s_; Z[:, 1, 1] = c; Z[:, 2, 2] = 1; q.update({k: Z @ v for k, v in o.items() if k == "face" or k[:2] == "R_"})
    toes = np.minimum(q["to_l"][:, 2], q["to_r"][:, 2]); floor = np.percentile(toes, 3); a, b = max(0, int(t0 / dt)), min(n - 1, int(t1 / dt)); step = int(round(1 / FPS / dt)); info = {}
    if opt.get("loop"):
        lo, hi = opt["loop"]; w = int(.20 / dt); J = np.stack([q[k] for k in ("hips", "chest", "head", "el_l", "el_r", "wr_l", "wr_r", "kn_l", "kn_r", "an_l", "an_r", "to_l", "to_r")], 1); V = np.gradient(J, axis=0) / dt; best = (1e9, a, b); wait = opt.get("still")
        S = range(a + w, b - int(lo / dt), max(1, int(.05 / dt)))
        for i in S:
            j = np.arange(i + int(lo / dt), min(b, i + int(hi / dt)), max(1, int(.025 / dt)))
            if not len(j): continue
            e = np.linalg.norm(J[j] - J[i], axis=2).mean(1) + .10 * np.linalg.norm(V[j] - V[i], axis=2).mean(1); g = np.array([np.abs(np.diff(head[i:x:12])).sum() / max(.2, (x - i) * dt) for x in j]); sj = np.array([fast[i:x:6].mean() * (-1 if opt.get("rev") else 1) for x in j]); e = e + .035 * g + .06 * np.abs(fast[j] - fast[i])          # straight on, and steady, for choice
            if name.startswith(("Walk", "Run", "Fours")): e = e + 9. * (sj < (.30 if name.startswith("Walk") else .55 if name.startswith("Fours_L") else .2 if name.startswith("Fours") else .5))
            if name in ("Run_Guard", "Run_Fast"): e = e + .4 * np.maximum(0, 3. - sj)
            m = int(e.argmin())
            if e[m] < best[0]: best = (e[m], i, int(j[m]))
        e, a, b = best; info["seam"] = float(e); ix = np.arange(a, b, step); m = len(ix); w = min(int(.20 * FPS), m // 3); D = body.turns({k: v[ix] for k, v in q.items() if k != "dt"} | {}); pre = np.arange(a - w * step, a, step)[-w:]; E = body.turns({k: v[pre] for k, v in q.items()}); t = (np.arange(1, w + 1) / (w + 1.)); t = t * t * (3 - 2 * t)
        Q = {k: quat(M) for k, M in D.items()}
        for k in Q: Q[k][-w:] = slerp(Q[k][-w:], quat(E[k]), t)
        mixv = lambda A: np.concatenate([A[ix][:-w], A[ix][-w:] * (1 - t if A.ndim == 1 else (1 - t)[:, None]) + A[pre] * (t if A.ndim == 1 else t[:, None])])
    else:
        ix = np.arange(a, b, step); m = len(ix); Q = {k: quat(M) for k, M in body.turns({k: v[ix] for k, v in q.items()}).items()}; mixv = lambda A: A[ix]
        info["marks"] = [(x - a * dt) for x in opt["marks"]]
    sway = mixv(q["hips"][:, :2]) * K; low = np.maximum(0, mixv(np.minimum(np.minimum(q["to_l"][:, 2], q["to_r"][:, 2]) - floor, np.minimum(q["an_l"][:, 2], q["an_r"][:, 2]) - floor - .06)) * K); sp = mixv(fast); hz = np.stack([mixv(q["wr_" + t][:, 2] - floor) for t in "lr"], 1) * K
    if opt.get("rev"): Q = {k: v[::-1].copy() for k, v in Q.items()}; sway, low, sp, hz = sway[::-1], low[::-1], -sp[::-1], hz[::-1]
    info.update(speed=float(sp.mean()), seconds=m / FPS, at=(a * dt, b * dt)); return Q, sway, low, sp, hz, info

def main():
    lib, rest, out = sys.argv[1:4]; sheet = sys.argv[4] if len(sys.argv) > 4 else None; only = sys.argv[5:]; body = Body(json.load(open(rest))); done = []; cache = {}
    for name, (clip, t0, t1, opt) in MOVES.items():
        if only and name not in only: continue
        if clip not in cache: cache = {clip: people(os.path.join(lib, "data", clip.split("_")[0].zfill(3), clip + ".bvh"))}
        Q, sway, low, sp, hz, info = cut(name, cache[clip], t0, t1, opt, body); done.append((name, opt, Q, sway, low, sp, hz, info))
        print("%-14s %s %5.2f-%5.2f s  %4.1f s  %4.0f cm/s (%4.0f to %4.0f)%s" % (name, clip, *info["at"], info["seconds"], 100 * info["speed"], 100 * sp.min(), 100 * sp.max(), "  seam %.3f" % info["seam"] if "seam" in info else "  marks " + " ".join("%.2f" % v for v in info["marks"])), flush=True)
    if not only:
        os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
        with open(out, "wb") as f:
            f.write(struct.pack("<4sII", b"AHM1", len(done), len(BONES)))
            for name, opt, Q, sway, low, sp, hz, info in done:
                n = len(low); flags = (LOOP if opt.get("loop") else 0) | (FOURS if opt.get("fours") else 0); f.write(struct.pack("<24sfIIff4f", name.encode(), FPS, n, flags, 100 * info["speed"], 100 * body.leg, *(info.get("marks") or [0, 0, 0, 0])))
                # Unreal's the other way round: y back to front, so a turn's axis goes over too (x and z change sign)
                q = np.stack([Q[b] for b in BONES], 1) * np.array([-1, 1, -1, 1.]); e = np.stack([sway[:, 0] * 1000, -sway[:, 1] * 1000, low * 1000, sp * 100, hz[:, 0] * 1000, hz[:, 1] * 1000], 1)      # mm, mm, mm, cm/s, mm, mm
                f.write(np.concatenate([np.round(q.reshape(n, -1) * 32767), np.clip(np.round(e), -32767, 32767)], 1).astype("<i2").tobytes())
        print(out, os.path.getsize(out) // 1024, "KB,", len(done), "moves")
    if sheet:
        from PIL import Image, ImageDraw
        cw, ch, NC = 100, 118, 15; S = Image.new("RGB", (cw * NC + 120, ch * len(done)), (18, 18, 20)); d = ImageDraw.Draw(S)
        for r, (name, opt, Q, sway, low, sp, hz, info) in enumerate(done):
            P = body.where({k: mat(v) for k, v in Q.items()}); n = len(low); d.text((4, r * ch + 4), "%s\n%.1f s\n%.0f cm/s%s" % (name, info["seconds"], 100 * info["speed"], "\nseam %.3f" % info["seam"] if "seam" in info else "\n" + "/".join("%.2f" % v for v in info["marks"])), fill=(255, 220, 90))
            for k in range(NC):
                i = min(n - 1, int(round(k * n / (NC if opt.get("loop") else NC - 1)))) % n if opt.get("loop") else min(n - 1, int(round(k * (n - 1) / (NC - 1)))); foot = min(P["ball_l"][i, 2] - body.at["ball_l"][2], P["ball_r"][i, 2] - body.at["ball_r"][2], P["foot_l"][i, 2] - body.at["foot_l"][2], P["foot_r"][i, 2] - body.at["foot_r"][2])
                pr = lambda v: (120 + cw * k + cw / 2 + (-v[1] * .86 + v[0] * .5) * 46, r * ch + ch - 16 - (v[2] - foot + low[i]) * 50)
                for b, u in UP.items(): d.line([pr(P[u][i]), pr(P[b][i])], fill=(90, 190, 255) if b[-2:] == "_l" else (255, 140, 80) if b[-2:] == "_r" else (230, 230, 230), width=2)
                x, y = pr(P["head"][i]); d.ellipse([x - 4, y - 9, x + 4, y], outline=(230, 230, 230)); d.text((120 + cw * k + cw / 2, r * ch + ch - 12), "%.2f" % (i / FPS), fill=(150, 150, 150), anchor="ma")
        S.save(sheet, quality=88)
if __name__ == "__main__": main()
