"""build_peel_blender.py - paint coming off, as shapes and not as a picture.   python build_peel_blender.py <out dir>
How it goes: paint breaks into plates. In the middle of a bad patch they've dropped off; round the edge of it they're hanging on by one side and
curling away from the wall, tightest at the free end; further out they've only lifted enough to throw a shadow. Wallpaper goes in one piece: the top lets go and it folds over.
Slots: paint (whatever that wall's painted with: the engine puts the wall's own look on), bare (what's under it), back (the side nobody's seen since it was put on).
Local axes in the engine: x along the wall, y up it, z out of it. The litter: x along the wall, y away from it, z up."""
import math
import os
import sys

import numpy as np
from scipy.spatial import Delaunay, Voronoi

import bpy

OUT = sys.argv[-1]
THICK = .0006


class Noise:
    def __init__(s, seed): s.g = np.random.default_rng(seed).random((64, 64))

    def __call__(s, x, y, f=1.):
        x, y = np.asarray(x) * f + 100., np.asarray(y) * f + 100.; i, j = np.floor(x).astype(int), np.floor(y).astype(int); a, b = x - i, y - j; a, b = a * a * (3 - 2 * a), b * b * (3 - 2 * b); g = lambda p, q: s.g[p % 64, q % 64]
        return (g(i, j) * (1 - a) + g(i + 1, j) * a) * (1 - b) + (g(i, j + 1) * (1 - a) + g(i + 1, j + 1) * a) * b

    def fbm(s, x, y, f, n=3): return sum(s(np.asarray(x) + 7.3 * k, np.asarray(y) - 3.1 * k, f * 2 ** k) * .5 ** k for k in range(n)) / sum(.5 ** k for k in range(n))


class Mesh:
    def __init__(s): s.V, s.F, s.M, s.U, s.n = [], [], [], [], 0

    def add(s, V, U, F, m): s.V.append(V); s.U.append(U); s.F.append(np.asarray(F) + s.n); s.M.append(np.full(len(F), m)); s.n += len(V)

    def sheet(s, P, uv, T, front=0, back=2, thick=THICK):
        """a surface with a back to it. P: where its points are; T: its triangles, front side out"""
        a, b, c = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]; fn = np.cross(b - a, c - a); N = np.zeros_like(P)
        for k in range(3): np.add.at(N, T[:, k], fn)
        N /= np.linalg.norm(N, axis=1, keepdims=True) + 1e-12
        Q = P - N * thick; s.add(P, uv, T, front); s.add(Q, uv, T[:, ::-1], back)
        E = {}
        for t in T:
            for i in range(3): e = (t[i], t[(i + 1) % 3]); E[e] = 1
        rim = [e for e in E if (e[1], e[0]) not in E]
        if rim:
            r = np.array(rim); V = np.concatenate([P[r[:, 0]], P[r[:, 1]], Q[r[:, 1]], Q[r[:, 0]]]); k = len(r); i = np.arange(k); s.add(V, np.concatenate([uv[r[:, 0]], uv[r[:, 1]], uv[r[:, 1]], uv[r[:, 0]]]), np.concatenate([np.stack([i, i + 3 * k, i + 2 * k], 1), np.stack([i, i + 2 * k, i + k], 1)]), back)

    def save(s, name):
        V, U, F, M = np.concatenate(s.V), np.concatenate(s.U), np.concatenate(s.F), np.concatenate(s.M)
        V = V * [1, -1, 1]                                                  # the engine turns y over on the way in; that turns the triangles over too, so they're as they were
        F = F[:, ::-1]
        me = bpy.data.meshes.new("SM_AH_Peel_" + name); me.from_pydata(V.tolist(), [], F.tolist())
        used = sorted(set(M.tolist())); [me.materials.append(bpy.data.materials.get(k) or bpy.data.materials.new(k)) for k in [("paint", "bare", "back")[u] for u in used]]
        me.polygons.foreach_set("material_index", [used.index(m) for m in M]); L = me.uv_layers.new(name="UVMap"); li = np.empty(len(me.loops), int); me.loops.foreach_get("vertex_index", li); L.data.foreach_set("uv", U[li].astype(np.float32).ravel())
        C = me.color_attributes.new("Col", "FLOAT_COLOR", "CORNER"); C.data.foreach_set("color", np.tile([0., 0., 0., 1.], len(me.loops)).astype(np.float32))
        me.polygons.foreach_set("use_smooth", np.ones(len(F), bool)); me.update()
        o = bpy.data.objects.new(me.name, me); bpy.context.scene.collection.objects.link(o); bpy.ops.object.select_all(action="DESELECT"); o.select_set(True)
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, me.name + ".fbx"), use_selection=True, object_types={"MESH"}, bake_anim=False, mesh_smooth_type="FACE", colors_type="LINEAR", axis_forward="-Z", axis_up="Y", apply_scale_options="FBX_SCALE_NONE")
        print("%-10s %6d triangles  %.2f x %.2f x %.3f m" % (name, len(F), *np.ptp(V, axis=0)))


def fill(poly, step, grow=None):
    """a convex piece, in small triangles: points round the outside and points inside"""
    P = []
    for a, b in zip(poly, np.roll(poly, -1, 0)): n = max(1, int(np.linalg.norm(b - a) / step)); P += [a + (b - a) * t / n for t in range(n)]
    P = np.array(P); lo, hi = P.min(0), P.max(0); X, Y = np.meshgrid(np.arange(lo[0] + step * .5, hi[0], step), np.arange(lo[1] + step * .5, hi[1], step)); X = X + (np.arange(len(X))[:, None] % 2) * step * .5; G = np.stack([X.ravel(), Y.ravel()], 1)
    e = np.roll(poly, -1, 0) - poly; n = np.stack([-e[:, 1], e[:, 0]], 1) / (np.linalg.norm(e, axis=1, keepdims=True) + 1e-9)
    if len(G): G = G[(((G[:, None] - poly[None]) * n[None]).sum(-1) > step * .45).all(1)]; P = np.concatenate([P, G])
    T = Delaunay(P).simplices; a, b, c = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]; A = (b - a)[:, 0] * (c - a)[:, 1] - (b - a)[:, 1] * (c - a)[:, 0]; T = np.where(A[:, None] > 0, T, T[:, ::-1]); return P, T[np.abs(A) > 1e-9]


def bend(P, at, way, turn, z=0., cup=0., side=0.):
    """what's past the line through 'at' (that way) goes round. turn(s): how far it's turned, s along from the line"""
    s = (P - at) @ way; t = np.array([-way[1], way[0]]); v = (P - at) @ t; S = np.linspace(0, max(s.max(), 1e-4), 160); a = turn(S); d = S[1] - S[0]; A = np.concatenate([[0], np.cumsum(np.cos(a[:-1]) * d)]); B = np.concatenate([[0], np.cumsum(np.sin(a[:-1]) * d)])
    p = np.clip(s, 0, None); u, w = np.interp(p, S, A) + np.minimum(s, 0), np.interp(p, S, B); v0 = v - v.mean(); w = w + cup * v0 ** 2 * np.clip(p / .01, 0, 1) + side * v0 * np.clip(p / .02, 0, 1)
    return np.concatenate([at + u[:, None] * way + v[:, None] * t, (w + z)[:, None]], 1)


def plates(rx, ry, cell, seed, r):
    """the middle of every plate and its outline"""
    X, Y = rx * 1.5 + .1, ry * 1.5 + .1; n = int(4 * X * Y / cell ** 2); S = []
    G = np.stack(np.meshgrid(np.arange(-X, X, cell), np.arange(-Y, Y, cell)), -1).reshape(-1, 2); S = G + r.uniform(-.48, .48, G.shape) * cell; S = S[r.random(len(S)) > .22]                            # some of them bigger than others
    V = Voronoi(S); o = []
    for i, reg in enumerate(V.point_region):
        q = V.regions[reg]
        if q and -1 not in q:
            p = V.vertices[q]
            if np.abs(p).max() < max(X, Y) * 1.3:
                a = p - p.mean(0); p = p[np.argsort(np.arctan2(a[:, 1], a[:, 0]))]; o.append((p.mean(0), p))
    return o


def patch(name, rx, ry, cell, seed, hang=0., tight=1.):
    """hang: 0 on a wall. 1 on a ceiling, where it all wants to come down"""
    r, N, M = np.random.default_rng(seed), Noise(seed), Mesh()
    def bad(p): p = np.atleast_2d(p); return np.hypot(p[:, 0] / rx, p[:, 1] / ry) - 1. + 1.25 * (N.fbm(p[:, 0], p[:, 1], 3.2 / max(rx, ry) * .8) - .5) * 1.5
    rag = lambda p: p + np.stack([N(p[:, 0], p[:, 1], 170.) - .5, N(p[:, 1] + 9., p[:, 0], 170.) - .5], 1) * .0042 + np.stack([N(p[:, 0], p[:, 1], 41.) - .5, N(p[:, 1] + 9., p[:, 0], 41.) - .5], 1) * .010
    for c, poly in plates(rx, ry, cell, seed, r):
        b = float(bad(c)[0])
        if b > .30: continue
        P, T = fill(poly, .010); P = rag(P); M.add(np.concatenate([P, np.full((len(P), 1), .0007)], 1), P, T, 1)
        if b < -.16 and r.random() > .10: continue                         # gone
        P, T = fill(c + (poly - c) * r.uniform(.93, .985), .0065); P = rag(P)
        e = .02; g = np.array([bad(c + [e, 0])[0] - bad(c - [e, 0])[0], bad(c + [0, e])[0] - bad(c - [0, e])[0]]); g = g / (np.linalg.norm(g) + 1e-9)
        w = -g + r.normal(0, .45, 2) + ([0, 0] if hang else [0, -.10]); w = w / np.linalg.norm(w)      # the free side's the one by the hole
        s = P @ w; at = P[s.argmin()] + w * np.ptp(s) * r.uniform(.02, .30); L = np.ptp(s)
        if b < -.16: full = r.uniform(.02, .35)                                # one that's still on, by itself, in the middle of nowhere
        else: k = np.clip((.30 - b) / .46, 0, 1); full = (k ** 1.35 * r.uniform(1.3, 3.7) + .05) * tight * (1. + .25 * hang)      # more than you'd think: with the torch by your eye it's only what turns right over that shows
        full = min(full, 4.4); q = r.uniform(.9, 1.9)
        M.sheet(bend(P, at, w, lambda S: full * (S / L) ** q + (.10 + .35 * hang) * full * np.clip(S / .004, 0, 1) * .5, .0012 + THICK, r.uniform(-2.5, 3.5) * full, r.normal(0, .05) * min(full, 1)), P, T)
    M.save(name)


def paper(name, w, L, tilt, seed, over=2.75, R=.045, frayed=1.):
    """the top's let go. tilt: which way the fold runs; over: how far round it's gone (radians); the origin's the middle of the top edge"""
    r, N, M = np.random.default_rng(seed), Noise(seed), Mesh(); X, Y = np.arange(-w / 2, w / 2 + .004, .0085), np.arange(-L, .004, .0085)
    way = np.array([math.sin(tilt), math.cos(tilt)]); at = np.array([0., -L + abs(math.tan(tilt)) * w / 2 + .02])
    G = np.stack(np.meshgrid(X, Y), -1).reshape(-1, 2); torn = G.copy(); T = Delaunay(G).simplices; a, b, c = G[T[:, 0]], G[T[:, 1]], G[T[:, 2]]; A = (b - a)[:, 0] * (c - a)[:, 1] - (b - a)[:, 1] * (c - a)[:, 0]; T = np.where(A[:, None] > 0, T, T[:, ::-1])[np.abs(A) > 1e-9]
    s = (G - at) @ way; m = G[T].mean(1); sm = (m - at) @ way
    keep = sm > -.0; rough = (N.fbm(m[:, 0], m[:, 1], 11.) - .5) * .11 * frayed
    # what's bare: everything over the fold, with bits of the backing still stuck to it
    hole = sm > .006 + 0 * rough; P = np.concatenate([G, np.full((len(G), 1), .0008)], 1); M.add(P, G, T[hole], 1)
    stuck = hole & (N.fbm(m[:, 0], m[:, 1], 9., 4) > .60) & (sm > .03); M.add(np.concatenate([G, (.0010 + .0007 * N(G[:, 0], G[:, 1], 60.))[:, None]], 1), G, T[stuck], 2)
    # and the piece itself. Its far end's torn, not cut
    end = s.max() - .02 - .10 * frayed * N.fbm(G[:, 0], 0 * G[:, 0] + 3., 7.); tri = keep & (sm < np.interp(m[:, 0], X, [end[np.abs(G[:, 0] - x).argmin()] for x in X]))
    use = np.unique(T[tri]); ix = np.full(len(G), -1); ix[use] = np.arange(len(use)); full = max(s[use].max(), .01)
    def turn(S): return over * np.clip(S / (R * over), 0, 1) ** .85 - .55 * np.clip((S - full * .55) / (full * .5), 0, 1) ** 2 * (over > 2.) + .06 * np.sin(S * 31. + seed)
    Q = bend(G[use], at, way, turn, .0016, 1.1 * r.uniform(-.6, 1.), r.normal(0, .06)); Q[:, 2] = np.maximum(Q[:, 2], .0018); M.sheet(Q, G[use], ix[T[tri]], thick=.0004); M.save(name)


def litter(name, w, d, many, seed, cell=.034, strips=0):
    r, N, M = np.random.default_rng(seed), Noise(seed), Mesh()
    for k in range(many):
        big = cell * r.uniform(.35, 1.) * (1.6 if r.random() < .08 else 1.); n = r.integers(4, 7); a = np.sort(r.uniform(0, 6.283, n) * .35 + np.arange(n) / n * 6.283); poly = np.stack([np.cos(a), np.sin(a)], 1) * big * r.uniform(.6, 1., (n, 1)) * [1., r.uniform(.5, 1.)]
        e = np.roll(poly, -1, 0) - poly; f = np.roll(e, -1, 0)
        if (e[:, 0] * f[:, 1] - e[:, 1] * f[:, 0] < 0).any(): continue
        P, T = fill(poly, .008); P = P + np.stack([N(P[:, 0] + k, P[:, 1], 150.) - .5, N(P[:, 1] + k, P[:, 0], 150.) - .5], 1) * .004; t = r.uniform(0, 6.283); full = r.uniform(.1, 2.4) * r.random(); L = np.ptp(P @ [1, 0]) + 1e-4
        Q = bend(P, P[P[:, 0].argmin()], np.array([1., 0.]), lambda S: full * (S / L - .5) * (S > 0), 0., r.uniform(-3, 3)); Q -= Q.mean(0)
        if r.random() < .5: Q[:, 1:] *= -1.                                    # on its back
        c, s_ = math.cos(t), math.sin(t); z = r.normal(0, .07, 2); Q[:, 2] += Q[:, 0] * z[0] + Q[:, 1] * z[1]; Q = np.stack([Q[:, 0] * c - Q[:, 1] * s_, Q[:, 0] * s_ + Q[:, 1] * c, Q[:, 2] - Q[:, 2].min() + .0012 + .004 * r.random() ** 4], 1)
        Q[:, 0] += np.clip(r.normal(0, .30), -.95, .95) * w; Q[:, 1] += min(r.exponential(.30), 1.) * d + .012; M.sheet(Q, P + [.13 * k, .07 * k], T)
    M.save(name)


bpy.ops.wm.read_factory_settings(use_empty=True)
os.makedirs(OUT, exist_ok=True)
patch("Wall_A", .20, .27, .042, 3); patch("Wall_B", .34, .22, .048, 8); patch("Wall_C", .13, .42, .036, 21, tight=1.15); patch("Wall_D", .11, .12, .030, 34); patch("Wall_E", .42, .36, .056, 55); patch("Wall_F", .55, .12, .044, 89, tight=1.2)
patch("Over_A", .42, .34, .058, 13, 1.); patch("Over_B", .24, .30, .050, 14, 1.); patch("Over_C", .62, .40, .066, 15, 1.)
paper("Paper_A", .53, .62, 0.05, 3); paper("Paper_B", .53, .55, .55, 5, 2.5); paper("Paper_C", .30, .34, -.62, 7, 2.2, .035); paper("Paper_D", .53, .26, -.06, 9, 1.25, .11); paper("Paper_E", .53, 1.05, .10, 11, 2.95, .055)
litter("Litter_A", .55, .42, 150, 4); litter("Litter_B", .40, .30, 80, 6, .028); litter("Litter_C", .50, .50, 60, 8, .058)
