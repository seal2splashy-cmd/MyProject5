"""farm_growths.py - the crop, and what's on the hooks: soft shapes worked out as distances and skinned over (needs scikit-image; the rest of the farm doesn't).
    python3 Tools/farm_growths.py <folder>   -> <name>.npz (V metres, F, M: 0 skin 1 flesh 2 muslin 3 bone), read by farm_props.py. Stand-ins until there are better ones."""
import math, os, sys
import numpy as np
from skimage.measure import marching_cubes
from scipy.ndimage import gaussian_filter
A = lambda *a: np.array(a, float)
class Blob:
    """capsules and lumps, run together. k: how much"""
    def __init__(s, k=.012): s.q, s.k = [], k
    def cap(s, a, b, r0, r1=None, m=0, k=None): s.q.append((A(*a), A(*b), r0, r0 if r1 is None else r1, m, k or s.k)); return s
    def path(s, P, R, m=0, k=None):
        for i in range(len(P) - 1): s.cap(P[i], P[i + 1], R[i], R[i + 1], m, k)
        return s
    def skin(s, h, rough=0., seed=1, extra=None):
        lo = np.min([np.minimum(a, b) - max(r, t) for a, b, r, t, *_ in s.q], 0) - 4 * h - .01; hi = np.max([np.maximum(a, b) + max(r, t) for a, b, r, t, *_ in s.q], 0) + 4 * h + .01; n = np.ceil((hi - lo) / h).astype(int) + 1; print("   grid", n, end=" ")
        ax = [lo[i] + np.arange(n[i]) * h for i in range(3)]; P = np.stack(np.meshgrid(*ax, indexing="ij"), -1).astype(np.float32); D = np.full(n, 9., np.float32); M = np.zeros(n, np.int8); N = np.full(n, 9., np.float32)
        for a, b, r0, r1, m, k in s.q:
            pad = max(r0, r1) + 5 * k + .02; i0 = np.maximum(((np.minimum(a, b) - pad - lo) / h).astype(int), 0); i1 = np.minimum(((np.maximum(a, b) + pad - lo) / h).astype(int) + 2, n); S = tuple(slice(*z) for z in zip(i0, i1)); p = P[S]; d = b - a; t = np.clip(((p - a) @ d.astype(np.float32)) / max(d @ d, 1e-9), 0, 1); e = np.linalg.norm(p - a - t[..., None] * d, axis=-1) - (r0 + (r1 - r0) * t)
            o = D[S]; g = np.clip(.5 + .5 * (o - e) / k, 0, 1); D[S] = o * (1 - g) + e * g - k * g * (1 - g); near = e < N[S]; M[S] = np.where(near, m, M[S]); N[S] = np.minimum(N[S], e)
        if rough: g = np.random.default_rng(seed); q = gaussian_filter(g.standard_normal(n), .012 / h); D += (q / q.std() * rough).astype(np.float32)
        if extra: D = extra(P, D)
        V, F, *_ = marching_cubes(D, 0., spacing=(h,) * 3); I = np.clip((V / h).round().astype(int), 0, n - 1); return V + lo, F[:, ::-1], M[tuple(I.T)]
def turn(v, ax, a):
    ax = A(*ax) / np.linalg.norm(ax); return v * math.cos(a) + np.cross(ax, v) * math.sin(a) + ax * (ax @ v) * (1 - math.cos(a))
def hand(B, at, up, palm, size=1., curl=.3, spread=.16, left=False, seed=0):
    """an open hand growing from at along up; palm: which way it faces"""
    r = np.random.default_rng(seed); up = A(*up) / np.linalg.norm(up); palm = A(*palm); palm = palm - up * (palm @ up); palm /= np.linalg.norm(palm); side = np.cross(up, palm) * (-1 if left else 1); at = A(*at); z = size
    for k in range(5): f = (k - 2) / 2; B.cap(at + side * f * .017 * z, at + up * .085 * z + side * f * .034 * z, .0175 * z, .0125 * z, k=.014 * z)
    B.cap(at + side * .026 * z + palm * .012 * z, at + up * .05 * z + side * .028 * z + palm * .012 * z, .016 * z, .012 * z, k=.014 * z); B.cap(at - side * .024 * z + palm * .008 * z + up * .015 * z, at + up * .055 * z - side * .03 * z + palm * .006 * z, .012 * z, k=.014 * z)
    for k, (o, L, w) in enumerate(((.034, .074, .0096), (.0115, .083, .0102), (-.0115, .078, .0096), (-.033, .060, .0084))):
        p = at + up * (.088 - .006 * abs(k - 1.2)) * z + side * o * z; d = turn(up, palm, (-1 if left else 1) * -(o / .034) * spread * r.uniform(.7, 1.3)); hinge = np.cross(d, palm); c = curl * r.uniform(.55, 1.45)
        for s, q in ((.5, 1.), (.29, 1.15), (.21, .7)): d2 = turn(d, hinge, c * q); e = p + d2 * L * s * z; B.cap(p, e, w * z, w * .9 * z, k=.0045 * z); B.cap(p, p, w * 1.10 * z, k=.004 * z); p, d = e, d2; w *= .9
    p = at + up * .022 * z + side * .036 * z + palm * .012 * z; d = up * .55 + side * .72 + palm * .32; d /= np.linalg.norm(d)
    for L, w in ((.044, .0145), (.034, .0115), (.027, .0098)): e = p + d * L * z; B.cap(p, e, w * z, w * .88 * z, k=.007 * z); p = e; d = d + up * .22 + palm * .10 * curl * 3; d /= np.linalg.norm(d)
def stalk(B, a, b, r, bend, n=7, seed=0, m=0):
    g = np.random.default_rng(seed); a, b = A(*a), A(*b); P = [a + (b - a) * t + A(*bend) * math.sin(math.pi * t) + g.normal(0, .004, 3) * (0 < t < 1) for t in np.linspace(0, 1, n)]; B.path(P, [r * (1.35 - .55 * t) for t in np.linspace(0, 1, n)], m); return P
def hands(seed, kind):
    g = np.random.default_rng(seed); B = Blob(.013); h = {"reach": .52, "limp": .42, "bud": .26}[kind]; B.cap((0, 0, -.04), (0, 0, .02), .055, .035, k=.03)
    for k in range(5): a = k * 1.26 + g.uniform(0, 1); B.cap((0, 0, 0), (.085 * math.cos(a), .085 * math.sin(a), -.03), .018, .007, k=.02)
    P = stalk(B, (0, 0, 0), (g.uniform(-.05, .05), g.uniform(-.05, .05), h), .021, (g.uniform(-.05, .05), g.uniform(-.05, .05), 0), seed=seed)
    d = P[-1] - P[-2]
    if kind == "limp": d = d / np.linalg.norm(d) * .3 + A(.8, 0, .25)
    hand(B, P[-1], d, (1, .2, 0) if kind != "limp" else (0, 0, -1), 1.05, dict(reach=.24, limp=.5, bud=1.25)[kind], .22 if kind == "reach" else .05, seed % 2 == 1, seed); q = P[3]; a = g.uniform(0, 6)
    B.cap(q, q + A(.03 * math.cos(a), .03 * math.sin(a), .03), .012, .017, k=.016); return B.skin(.0042, .0004, seed)
def heart(seed):
    g = np.random.default_rng(seed); B = Blob(.02); s = g.uniform(.9, 1.15); q = lambda x, y, z: (x * s, y * s, z * s)
    B.cap(q(.012, 0, .03), q(-.012, .012, -.055), .043 * s, .020 * s, 1); B.cap(q(-.022, .006, .035), q(-.016, .012, -.03), .034 * s, .018 * s, 1); B.cap(q(.03, -.01, .055), q(.03, -.01, .055), .026 * s, m=1); B.cap(q(-.034, -.008, .058), q(-.034, -.008, .058), .023 * s, m=1)
    B.path([q(0, 0, .06), q(.004, 0, .105), q(-.022, .004, .128), q(-.05, .006, .108)], [.015 * s] * 4, 1, .01); B.cap(q(-.012, .018, .055), q(.03, .022, .11), .0125 * s, .011 * s, 1, .01); B.cap(q(-.032, -.014, .06), q(-.034, -.012, .12), .011 * s, m=1, k=.01)
    for k in range(4): a = -1.2 + k * .8; B.path([q(.0 + .02 * k - .03, .032, .04), q(-.004 + .012 * k, .034 - .004 * k, 0), q(-.012, .026, -.045)], [.0035, .003, .002], 1, .004)
    return B.skin(.0036, .0006, seed)
def hearts(seed):
    """a little tree of them: V, F, M"""
    g = np.random.default_rng(seed); B = Blob(.016); H = []; top = .5 + g.uniform(0, .1); B.cap((0, 0, -.04), (0, 0, .02), .05, .03, 1, .03); P = stalk(B, (0, 0, 0), (0, 0, top), .020, (g.uniform(-.05, .05), g.uniform(-.05, .05), 0), seed=seed, m=1)
    for k in range(4): a = k * 2.2 + g.uniform(0, .8); z = P[2 + k]; e = z + A(.13 * math.cos(a), .13 * math.sin(a), .07); B.path([z, (z + e) / 2 + A(0, 0, .035), e, e - A(0, 0, .02)], [.012, .009, .008, .009], 1); H.append((e - A(0, 0, .13), a, g.uniform(.75, 1.05) if k < 3 else .5))
    out = [B.skin(.0050, .0006, seed)]
    for k, (e, a, z) in enumerate(H): V, F, M = heart(seed * 10 + k); c, s = math.cos(a), math.sin(a); out.append(((V @ A((c, s, 0), (-s, c, 0), (0, 0, 1)).reshape(3, 3)) * z + e, F, M))
    return join(out)
def join(L):
    n = 0; V, F, M = [], [], []
    for v, f, m in L: V.append(v); F.append(f + n); M.append(m); n += len(v)
    return np.concatenate(V), np.concatenate(F), np.concatenate(M)
def ear(B, at, out, up, z):
    """out: away from the head"""
    out, up = A(*out) / np.linalg.norm(out), A(*up); up = up - out * (up @ out); up /= np.linalg.norm(up); f = np.cross(up, out); at = A(*at); q = lambda a, b, c: at + (f * a + up * b + out * c) * z
    B.path([q(-.004, -.004, .008), q(-.018, .010, .013), q(-.014, .030, .017), q(.004, .037, .019), q(.017, .026, .019), q(.017, .005, .017), q(.009, -.014, .012), q(.001, -.029, .009)], [.0035 * z, .0036 * z, .0036 * z, .0038 * z, .0042 * z, .0042 * z, .0048 * z, .0072 * z], 0, .004 * z)
    for r in ((-.018, .010, .012), (-.016, .022, .014), (-.010, .032, .016), (0, .036, .017), (.011, .031, .017), (.016, .020, .017), (.017, .008, .015), (.012, -.008, .012), (.005, -.020, .009), (.001, -.028, .008)): B.cap(q(.001, .004, .003), q(*r), .0040 * z, .0026 * z, 0, .004 * z)      # the hollow of it
    B.path([q(-.006, .022, .009), q(.006, .018, .012), q(.008, .002, .010), q(-.001, -.010, .008)], [.0032 * z, .0036 * z, .0036 * z, .0036 * z], 0, .004 * z); B.cap(q(-.004, .012, .001), q(.008, -.004, .002), .012 * z, .010 * z, 0, .006 * z); B.cap(q(-.010, -.004, .006), q(-.009, -.006, .010), .0042 * z, m=0, k=.005 * z)
def ears(seed):
    g = np.random.default_rng(seed); B = Blob(.012); B.cap((0, 0, -.04), (0, 0, .02), .05, .034, k=.03); top = .30 + g.uniform(0, .08); P = stalk(B, (0, 0, 0), (0, 0, top), .024, (g.uniform(-.03, .03), g.uniform(-.03, .03), 0), seed=seed)
    for k in range(8): t = .16 + .84 * k / 7; a = k * 2.4; i = min(int(t * 6), 5); p = P[i] + (P[i + 1] - P[i]) * (t * 6 - i); d = A(math.cos(a), math.sin(a), .35); ear(B, p + d * .020, d, (0, 0, 1), 2.5 - 1.1 * t + g.uniform(-.1, .3))
    return B.skin(.0034, .0003, seed)
def carcass(seed):
    """1.9 m, hung by the ankle from (0, 0, 0). Not a pig"""
    g = np.random.default_rng(seed); B = Blob(.03); s = 1 if seed % 2 else -1; q = lambda x, y, z: (x * s, y, z)
    B.path([q(0, 0, -.02), q(0, 0, -.16), q(.02, .01, -.46), q(.05, 0, -.86)], [.030, .036, .058, .095], 1); B.path([q(.05, 0, -.86), q(-.10, .06, -.70), q(-.19, .12, -.60)], [.09, .07, .05], 1)      # the other leg stops
    B.cap(q(-.19, .12, -.60), q(-.215, .135, -.575), .021, .024, 3, .006); B.path([q(.0, -.01, -.92), q(-.01, -.02, -1.10), q(-.02, 0, -1.34), q(-.01, 0, -1.58)], [.135, .115, .145, .150], 1, .05); B.cap(q(-.12, 0, -1.40), q(-.14, 0, -1.62), .06, .05, 1); B.cap(q(.10, 0, -1.40), q(.12, 0, -1.62), .06, .05, 1)
    for k in range(9): z = -1.22 - .045 * k; w = .150 + .012 * math.sin(k / 8 * math.pi); B.path([q(.02, -.105, z + .03), q(-w * .8, -.07, z + .015), q(-w, .02, z), q(-w * .75, .095, z - .02)], [.0085, .009, .009, .008], 3, .010)
    for k in range(14): B.cap(q(0, -.13, -.95 - .05 * k), q(0, -.142, -.95 - .05 * k), .013, .010, 3, .012)
    B.path([q(-.01, 0, -1.62), q(-.01, .01, -1.74)], [.07, .045], 1); B.cap(q(-.01, .01, -1.74), q(-.01, .012, -1.77), .022, .024, 3, .005); B.path([q(.15, 0, -1.60), q(.20, .04, -1.76), q(.18, .10, -1.90)], [.045, .038, .032], 1); B.cap(q(.18, .10, -1.90), q(.178, .107, -1.92), .015, .017, 3, .005)
    def slit(P, D): x, y, z = P[..., 0] * s, P[..., 1], P[..., 2]; e = np.maximum(np.abs(x + .01) - .045 * np.clip(1 - ((z + 1.14) / .34) ** 2, 0, 1) - 1e-4, .015 - y); return np.where(np.abs(z + 1.14) < .34, np.maximum(D, -(np.maximum(e, -(y - .2)))), D)
    V, F, M = B.skin(.0085, .0011, seed, slit); wrap = (V[:, 2] < -.50) & (V[:, 2] > -1.60 - .02 * np.sin(V[:, 0] * 30 + seed)) & (np.hypot(V[:, 0], V[:, 1]) < .19) & ~((np.abs(V[:, 0] + .01 * s) < .07) & (V[:, 1] > .0) & (V[:, 2] < -.80) & (V[:, 2] > -1.48)); M = np.where(wrap, 2, M); return V, F, M
def root(seed, L=3.):
    g = np.random.default_rng(seed); B = Blob(.03); P = [A(0, 0, .06)]; a = 0.
    for k in range(9): a += g.normal(0, .28); P.append(P[-1] + A(math.cos(a), math.sin(a), 0) * L / 10 + A(0, 0, g.normal(0, .02))); P[-1][2] = max(.02, P[-1][2])
    R = [.15 * (1 - .085 * k) for k in range(10)]; B.path(P, R); B.path([p + A(.03, .05, .03) for p in P[:8]], [r * .55 for r in R[:8]]); B.path([p + A(-.02, -.06, .02) for p in P[1:]], [r * .5 for r in R[1:]])
    for k in range(2, 9):
        t = g.uniform(-1, 1); d = A(math.cos(a + t), math.sin(a + t) + np.sign(t) * .6, -.08); d /= np.linalg.norm(d); e = P[k]; r = R[k] * .4
        for _ in range(4): f = e + d * .12; B.cap(e, f, r, r * .8); e, r = f, r * .8; d = d + g.normal(0, .25, 3) * A(1, 1, .3); d /= np.linalg.norm(d)
        if k % 2: q = P[k] + A(0, 0, R[k] * .8); [B.cap(q + A(.05 * j - .08, 0, 0), q + A(.05 * j - .08, .0, .05), .021, .017, k=.012) for j in range(4)]                 # knuckles
    hand(B, P[-1], P[-1] - P[-2] + A(0, 0, .05), (0, 0, -1), 1.35, .35, .3, False, seed); return B.skin(.0088, .0012, seed)
JOBS = {**{"hand_reach_%d" % k: (lambda k=k: hands(20 + k, "reach")) for k in range(4)}, **{"hand_limp_%d" % k: (lambda k=k: hands(30 + k, "limp")) for k in range(2)}, **{"hand_bud_%d" % k: (lambda k=k: hands(40 + k, "bud")) for k in range(2)}, **{"hearts_%d" % k: (lambda k=k: hearts(3 + k)) for k in range(3)},
        **{"ears_%d" % k: (lambda k=k: ears(5 + k)) for k in range(3)}, **{"carcass_%d" % k: (lambda k=k: carcass(1 + k)) for k in range(3)}, **{"root_%d" % k: (lambda k=k: root(1 + k)) for k in range(3)}}
if __name__ == "__main__":
    out = sys.argv[1]; os.makedirs(out, exist_ok=True)
    for k in sys.argv[2:] or JOBS: print(k, end=""); V, F, M = JOBS[k](); np.savez_compressed(os.path.join(out, k + ".npz"), V=V.astype(np.float32), F=F.astype(np.int32), M=M.astype(np.int8)); print(len(V), "points", flush=True)
