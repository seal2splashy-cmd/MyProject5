"""build_arm_forms.py - what your left arm can grow back as (AHArmForm.h): a bone spike and a bone club.

    python build_arm_forms.py <output folder>        writes spike.npz / club.npz (then build_arm_forms_blender.py turns them into fbx)

Sculpted as distance fields and turned into triangles. Centimetres, in the frame of the stump: x runs down the forearm towards where
the hand was, y is the thumb's side (the radius), z the back of the arm. Everything the material wants is per vertex, the same way
AHMeat.cpp hands it over: colour R blood, G bone, B how deep; UV0 across the fibres (cm), UV1 along them and what it is (1 tendon), UV2 seed.
"""
import sys, os
import numpy as np
from skimage import measure

R = np.random.RandomState


# ---------------------------------------------------------------- noise and shapes
def noise(P, seed=0):
    """gradient noise, about -1..1, on (n, 3)"""
    P = np.asarray(P, np.float32) + seed * 17.3
    i = np.floor(P).astype(np.int64)
    f = P - i
    u = f * f * f * (f * (f * 6 - 15) + 10)
    out = 0
    for k in range(8):
        o = np.array([k & 1, (k >> 1) & 1, k >> 2])
        c = i + o
        h = (c[:, 0] * 374761393 + c[:, 1] * 668265263 + c[:, 2] * 2147483647) & 0xffffffff
        h = ((h ^ (h >> 13)) * 1274126177) & 0xffffffff
        h = h ^ (h >> 16)
        a = (h & 0xffff) / 65535. * 2 * np.pi
        z = ((h >> 16) & 0xffff) / 65535. * 2 - 1
        s = np.sqrt(1 - z * z)
        d = f - o
        g = d[:, 0] * s * np.cos(a) + d[:, 1] * s * np.sin(a) + d[:, 2] * z
        w = np.where(o, u, 1 - u).prod(1)
        out = out + g * w
    return (out * 1.6).astype(np.float32)


def fbm(P, seed=0, n=3):
    return sum(noise(P * 2 ** k, seed + k) * .5 ** k for k in range(n))


def smin(a, b, k):
    h = np.clip(.5 + .5 * (b - a) / k, 0, 1)
    return b * (1 - h) + a * h - k * h * (1 - h)


def limb(P, pts, rad, k=0.):
    """a rope through the points with a radius at each"""
    d = np.full(len(P), 1e3, np.float32)
    for a, b, ra, rb in zip(pts[:-1], pts[1:], rad[:-1], rad[1:]):
        a, b = np.asarray(a, np.float32), np.asarray(b, np.float32)
        ab = b - a
        t = np.clip(((P - a) @ ab) / (ab @ ab), 0, 1)
        e = np.linalg.norm(P - a - t[:, None] * ab, axis=1) - (ra + (rb - ra) * t)
        d = smin(d, e, k) if k else np.minimum(d, e)
    return d


def curve(ctrl, n=14):
    """smooth through the control points"""
    C = np.asarray(ctrl, float)
    C = np.vstack([2 * C[0] - C[1], C, 2 * C[-1] - C[-2]])
    out = []
    m = len(C) - 3
    for t in np.linspace(0, m - 1e-6, n):
        i = int(t)
        u = t - i
        a, b, c, d = C[i:i + 4]
        out.append(.5 * (2 * b + (c - a) * u + (2 * a - 5 * b + 4 * c - d) * u * u + (3 * b - a - 3 * c + d) * u ** 3))
    return np.array(out)


def ramp(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


# ---------------------------------------------------------------- the two of them: field(P) -> bone, flesh, tendon
def shafts(P, x1):
    """both bones of the forearm, coming out of the stump and growing into each other"""
    u = limb(P, curve([(-2.4, -1.55, -.15), (3, -1.45, 0), (x1 * .7, -.95, .15), (x1, -.35, .2)]), np.linspace(.98, 1.15, 14), .3)
    r = limb(P, curve([(-2.4, 1.45, .2), (3, 1.35, .15), (x1 * .7, .85, .2), (x1, .35, .2)]), np.linspace(.86, 1.1, 14), .3)
    return smin(u, r, .9)


def strands(P, ends, seed, r0, r1, base=3.3, start=-1.7, sway=.35):
    """muscle climbing out of the stump and letting go of the bone further up"""
    rng = R(seed)
    d = np.full(len(P), 1e3, np.float32)
    n = len(ends)
    for i, (e, away) in enumerate(ends):
        a = 2 * np.pi * (i + rng.uniform(-.25, .25)) / n
        q = np.array([start, np.cos(a) * base * rng.uniform(.78, 1), np.sin(a) * base * rng.uniform(.78, 1)])
        e = np.asarray(e, float)
        m1 = q + (e - q) * .33 + np.array([0, np.cos(a), np.sin(a)]) * away * rng.uniform(.7, 1.2)
        m2 = q + (e - q) * .70 + np.array([0, np.cos(a + sway), np.sin(a + sway)]) * away * .55
        c = curve([q, m1, m2, e], 12)
        t = np.linspace(0, 1, 12)
        d = smin(d, limb(P, c, r0 * rng.uniform(.8, 1.25) * (1 - t) ** .7 + r1, .15), .28)
    return d


def spike(P):
    x = P[:, 0]
    # the blade: a long flat bone with a ridge down each face, bent a little, drawn out to a point
    t = np.clip((x - 6.) / 31., 0, 1)
    cy = -.9 * np.sin(t * 2.2) + 1.5 * t ** 2.2
    cz = 2.7 * t ** 1.7
    w = (1.15 + 1.95 * np.sin(np.pi * np.clip(t * 1.05 + .08, 0, .999)) ** .8) * (1 - t ** 3.2) + .04
    h = (1.05 - .55 * t) * (1 - t ** 5) + .03
    y, z = P[:, 1] - cy, P[:, 2] - cz
    n = 1.28
    f = ((np.abs(y) / w) ** n + (np.abs(z) / h) ** n) ** (1 / n)
    blade = (f - 1) * np.minimum(w, h) * .82
    blade = np.maximum(blade, np.maximum(5. - x, x - 37.) * .8)
    # an edge that broke and grew over, again and again
    nick = noise(np.stack([x * .62, y * .2, z * .2], 1), 3)
    blade += .20 * np.clip(nick, 0, 1) * ramp(np.abs(y) / w, .45, 1.) + .05 * noise(np.stack([x * 2.1, y, z], 1), 5) * ramp(np.abs(y) / w, .5, 1.)
    bone = smin(shafts(P, 12.), blade, 1.3)
    # where the fingers would have been: their bones came anyway, all down the back of it, pointing the wrong way
    rng = R(4)
    for k, (bx, L) in enumerate(((11., 6.2), (15.4, 5.4), (19.6, 4.4), (23.4, 3.3))):
        tt = (bx - 6.) / 31.
        q = np.array([bx, -.9 * np.sin(tt * 2.2) + 1.5 * tt ** 2.2 + 1.95, 2.7 * tt ** 1.7])
        D = np.array([-.62, .78, .10 * (-1) ** k])
        D /= np.linalg.norm(D)
        S = np.array([-.55, -.35, .3 * (-1) ** k])
        c = [q - D * .6, q + D * L * .42, q + D * L * .47, q + D * L * .78 + S * .35, q + D * L * .83 + S * .42, q + D * L + S * .95]
        r = np.array([.74, .47, .64, .38, .52, .12]) * (1 - .10 * k)
        bone = smin(bone, limb(P, c, r, .10), .30)
    grain = noise(np.stack([x * .22, P[:, 1] * 2.3, P[:, 2] * 2.3], 1), 7)
    bone += .075 * grain + .05 * fbm(P * 1.3, 11, 2) - .055 * ramp(noise(P * 2.6, 19), .45, .8)
    ends = [((9 + 5 * rng.uniform(), .2 + rng.uniform(-1.2, 1.2), .6 * (-1) ** i + rng.uniform(-.5, .5)), .55) for i in range(13)]
    flesh = strands(P, ends, 21, 1.02, .10)
    flesh = smin(flesh, limb(P, [(-2.6, 0, 0), (.6, 0, 0)], [3.35, 2.5]), .8) + .07 * noise(np.stack([x * .35, P[:, 1] * 3.1, P[:, 2] * 3.1], 1), 23) + .06 * fbm(P * 1.1, 25, 2)
    ten = strands(P, [((17.5, -.9, 1.), .5), ((21, 1.1, 1.2), .6), ((14, 1.4, -.5), .7), ((19, -.4, .3), .45), ((12.5, -1.8, .4), .8)], 31, .16, .11, 2.9, -1.2, .8)
    return bone, flesh, ten


def club(P):
    x = P[:, 0]
    c = np.array([15.2, .3, .6])
    q = (P - c) / np.array([8.0, 5.9, 5.3])
    body = (np.linalg.norm(q, axis=1) - 1) * 5.3 * .9
    lump = fbm(P * .16, 41, 2) * 1.5
    bone = smin(shafts(P, 11.), body + lump, 2.4)
    rng = R(8)
    # callus on callus: every break healed with twice as much as it needed
    N = 58
    for k in range(N):
        u = 1 - 2 * (k + .5) / N
        a = k * 2.399963
        d = np.array([u, np.sqrt(1 - u * u) * np.cos(a), np.sqrt(1 - u * u) * np.sin(a)])
        if d[0] < -.62:
            continue
        r = rng.uniform(.75, 1.75) * (1.15 if d[0] > .2 else .85)
        p = c + d * np.array([8.0, 5.9, 5.3]) * rng.uniform(.90, 1.02)
        bone = smin(bone, np.linalg.norm(P - p, axis=1) - r, .75)
        if rng.uniform() < .34 and d[0] > -.25:                                      # and some of it came out as points
            tip = p + (d + rng.uniform(-.35, .35, 3)) * rng.uniform(1.7, 3.0)
            bone = smin(bone, limb(P, [p, tip], [r * .62, .07]), .35)
    # the knuckles are still in there, four in a row, and so are the nails
    for k in range(4):
        p = c + np.array([6.4 - .5 * abs(k - 1.4), -3.3 + 2.2 * k, 3.0 - .35 * (k - 1.5) ** 2])
        bone = smin(bone, limb(P, [p - np.array([2.6, 0, .6]), p], [.75, 1.12]), .5)
    bone += .10 * fbm(P * .8, 43, 3) - .16 * ramp(noise(P * 1.05, 47), .42, .85) - .06 * ramp(noise(P * 2.9, 49), .4, .8)
    ends = []
    for i in range(17):
        a = 2 * np.pi * i / 17
        reach = rng.uniform(9.5, 17.5)
        k = max(0., 1 - ((reach - c[0]) / 8.0) ** 2) ** .5
        ends.append(((reach, c[1] + np.cos(a) * 5.7 * k * .97, c[2] + np.sin(a) * 5.1 * k * .97), 1.15))
    flesh = strands(P, ends, 51, 1.15, .13, 3.4)
    flesh = smin(flesh, limb(P, [(-2.6, 0, 0), (1.5, 0, 0)], [3.4, 2.9]), 1.) + .08 * noise(np.stack([x * .35, P[:, 1] * 2.7, P[:, 2] * 2.7], 1), 53) + .07 * fbm(P * 1.0, 55, 2)
    t = []
    for i in range(7):
        a = 2 * np.pi * i / 7 + .3
        t.append(((19.5 + 1.5 * np.sin(i * 2.1), c[1] + np.cos(a) * 5.2, c[2] + np.sin(a) * 4.7), 2.2))
    ten = strands(P, t, 61, .20, .16, 3.0, -1.2, .5)
    return bone, flesh, ten


# ---------------------------------------------------------------- triangles
def build(f, lo, hi, step, seed):
    lo, hi = np.array(lo, float), np.array(hi, float)
    n = np.ceil((hi - lo) / step).astype(int) + 1
    ax = [lo[k] + step * np.arange(n[k]) for k in range(3)]
    F = np.empty(n, np.float32)
    for i in range(n[0]):                                    # a slice at a time
        Y, Z = np.meshgrid(ax[1], ax[2], indexing="ij")
        P = np.stack([np.full(Y.size, ax[0][i]), Y.ravel(), Z.ravel()], 1).astype(np.float32)
        b, m, t = f(P)
        F[i] = np.minimum(np.minimum(b, m), t).reshape(Y.shape)
    V, T, N, _ = measure.marching_cubes(F, 0., spacing=(step,) * 3)
    V = V + lo
    # only what hangs together
    import scipy.sparse as sp
    from scipy.sparse.csgraph import connected_components
    g = sp.coo_matrix((np.ones(len(T) * 3), (T.ravel(), np.roll(T, 1, 1).ravel())), shape=(len(V),) * 2)
    _, lab = connected_components(g, False)
    big = np.bincount(lab).argmax()
    keep = lab == big
    idx = np.cumsum(keep) - 1
    V, T = V[keep], idx[T[keep[T].all(1)]]
    P = V.astype(np.float32)
    b, m, t = f(P)
    e = .06
    G = np.stack([np.minimum.reduce(f(P + np.eye(3, dtype=np.float32)[k] * e)) - np.minimum.reduce(f(P - np.eye(3, dtype=np.float32)[k] * e)) for k in range(3)], 1)
    G /= np.linalg.norm(G, axis=1)[:, None] + 1e-9
    # hollows hold blood: how much of what's round here is inside something
    occ = np.zeros(len(P))
    for d in (.5, 1.1, 2.):
        occ += np.clip(1 - np.minimum.reduce(f(P + (G * d).astype(np.float32))) / d, 0, 1.4)
    occ /= 3
    who = np.stack([b, m, t], 1).argmin(1)
    near = np.clip(1 - np.abs(b - m) / .5, 0, 1)
    x = V[:, 0]
    patch = fbm(P * .42, seed + 70, 3)
    blood = np.where(who == 0, .10 + .62 * ramp(occ, .18, .75) + .40 * near * (x < 20) + .30 * ramp(patch, .15, .6) + .35 * ramp(-x, -7, 1),
                     np.where(who == 1, .30 + .38 * ramp(occ, .25, .8) + .22 * ramp(patch, 0, .5), .24 + .35 * ramp(occ, .3, .9)))
    C = np.stack([np.clip(blood, 0, .95), (who == 0) * 1., np.where(who == 1, .62, .5)], 1)
    A = np.stack([V[:, 1], V[:, 2]], 1)
    B = np.stack([x, np.where(who == 2, 1., 0.)], 1)
    return dict(V=V, T=T, N=G, C=C, A=A, B=B, S=float(seed))


if __name__ == "__main__":
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    step = float(sys.argv[2]) if len(sys.argv) > 2 else .16
    for name, f, lo, hi, s in (("spike", spike, (-3.2, -5.2, -5), (38, 7.5, 6.2), 5), ("club", club, (-3.2, -9.5, -9), (27.5, 10, 10), 9)):
        M = build(f, lo, hi, step * (1.35 if name == "club" else 1.), s)
        np.savez(os.path.join(out, name + ".npz"), **M)
        print(name, len(M["V"]), "vertices", len(M["T"]), "triangles", M["V"].min(0).round(1), M["V"].max(0).round(1), flush=True)
