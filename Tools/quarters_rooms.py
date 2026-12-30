"""quarters_rooms.py - the shells of the quarters: one mesh for each room of quarters_plan.py. Used by build_quarters_blender.py.
World metres (x east, y north) less the room's corner, so an actor goes at the corner. Walls stand 6 cm in from the plan's lines: two rooms back to back make 12 cm.
Every room lines its half of its doorways. UV 1 = 1 m, along and up. R grime G rust B blood."""
import math, random
import numpy as np
import bpy, bmesh
from mathutils import Vector, Matrix
import quarters_plan as P
import ceilings
T = .06
NAME = "quarters"
# floor, up to the rail, rail height, above it, ceiling, trim, skirting height
S = dict(
    hall=("q_carpet", "q_wood", .92, "q_paper_a", "q_ceiling", "q_trim", .14), bed=("q_carpet", "q_paper_b", 0, "q_paper_b", "q_ceiling", "q_trim", .12), bed2=("q_carpet", "q_paper_a", 0, "q_paper_a", "q_ceiling", "q_trim", .12),
    lobby=("q_carpet", "q_wood", 1.10, "q_paper_b", "q_ceiling", "q_trim", .16), street=("q_paving", "q_brick", 5.3, "q_brick", None, "q_trim", .22), crawl=("q_boards", "q_plaster", 0, "q_plaster", "q_boards", None, 0),
    wash=("q_poolfloor", "q_kitchentile", 1.95, "q_plaster", "q_ceiling", None, 0), canteen=("q_lino", "q_wood", 1.20, "q_paper_b", "q_ceiling", "q_trim", .16), kitchen=("q_poolfloor", "q_kitchentile", 2.10, "q_plaster", "q_ceiling", None, 0),
    cold=("q_poolfloor", "steel", 0, "steel", "steel", None, 0), service=("q_concrete", "q_green", 1.3, "q_plaster", "q_concrete", None, 0), dance=("q_wood", "q_wood", 1.20, "q_paper_a", "q_black", "q_trim", .18), pool=("q_poolfloor", "q_pooltile", 2.40, "q_plaster", "q_plaster", None, 0),
    cinema=("q_carpet", "q_wood", 1.0, "q_velvet", "q_black", "q_trim", .16), chapel=("q_wood", "q_wood", 1.10, "q_plaster", "q_wood", "q_trim", .16), office=("q_carpet", "q_wood", .92, "q_plaster", "q_ceiling", "q_trim", .12))
STYLE = dict(arrival="lobby", departure="lobby", promenade="street", link="hall", washrooms="wash", canteen="canteen", kitchen="kitchen", pantry="cold", back="service", goods="service", dance="dance", dressing="office", changing="wash", pool="pool", plant="service", laundry="kitchen",
             cinema="cinema", common="office", chapel="chapel", office="office", tannoy="office")
def style(r): return S["crawl" if r.startswith("crawl") else "hall" if r.startswith("dorm") else ("bed", "bed2")[int(r[-1]) % 2] if r.startswith("bed") else STYLE[r]]
from quarters_rooms_heights import door_height
LIFTS = dict(arrival=("w", 40.), departure=("e", 40.))                       # a 2 m gap, 3.2 high, for the lift's own front
WATER = (9., 10., 18., 12.)                                                   # the baths: x y w d
def deep(x):                                                                  # how far down the bottom is, along x: steps out at the east end, deep at the west
    return 1.05 + 1.45 * min(max((23. - x) / 9., 0.), 1.)

class Shell:
    def __init__(s, slots): s.V, s.F, s.M, s.U, s.C, s.slots, s.E = [], [], [], [], [], slots, []
    def grid(s, o, u, v, us, vs, mat, uv0=(0, 0), skip=None, flip=False, dirt=None):
        """quads over o + u*a + v*b for a in us, b in vs. mat: a slot or f(a, b). UV is (a, b). Faces look along u x v"""
        o, u, v = np.array(o, float), np.array(u, float), np.array(v, float); n0 = len(s.V)
        for b in vs:
            for a in us: s.V.append(o + u * a + v * b); s.U.append((a + uv0[0], b + uv0[1])); s.C.append(dirt(a, b) if dirt else (0., 0., 0.))
        W = len(us)
        for j in range(len(vs) - 1):
            for i in range(W - 1):
                a, b = (us[i] + us[i + 1]) / 2, (vs[j] + vs[j + 1]) / 2
                if skip and skip(a, b): continue
                q = [n0 + j * W + i, n0 + j * W + i + 1, n0 + (j + 1) * W + i + 1, n0 + (j + 1) * W + i]; s.F.append(q[::-1] if flip else q); s.M.append(mat if isinstance(mat, str) else mat(a, b))
    def bar(s, p0, p1, out, z, d, h, mat, g=.35):
        """a length of moulding: along p0-p1, sticking d out of the wall, h tall, bottom at z, top edge knocked off"""
        p0, p1, out = np.array(p0, float), np.array(p1, float), np.array(out, float); L = np.linalg.norm(p1 - p0); k = min(d, h) * .4; prof = [(0, z), (d, z), (d, z + h - k), (d - k, z + h), (0, z + h)]; n = max(1, int(L / 1.)); t = 0.; e = (p1 - p0) / L
        for (a, za), (b, zb) in zip(prof, prof[1:]):
            m = math.hypot(b - a, zb - za)
            if m < 1e-5: continue
            n0 = len(s.V)
            for i in range(n + 1):
                q = p0 + e * L * i / n
                for (dd, zz), vv in (((a, za), t), ((b, zb), t + m)): s.V.append(np.array((q[0] + out[0] * dd, q[1] + out[1] * dd, zz))); s.U.append((L * i / n, vv)); s.C.append((g + (.25 if zz < .05 else 0), 0, 0))
            for i in range(n): c = n0 + i * 2; s.F.append([c, c + 2, c + 3, c + 1]); s.M.append(mat)
            t += m
        for q in (p0, p1): n0 = len(s.V); [(s.V.append(np.array((q[0] + out[0] * a, q[1] + out[1] * a, zz))), s.U.append((a, zz)), s.C.append((g, 0, 0))) for a, zz in prof]; s.F.append(list(range(n0, n0 + 5))); s.M.append(mat)
    def box(s, c, d, mat, g=.3):
        c, d = np.array(c, float), np.array(d, float) / 2
        for ax in range(3):
            for sg in (-1, 1):
                a, b = (ax + 1) % 3, (ax + 2) % 3; n0 = len(s.V)
                for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1)): q = c.copy(); q[ax] += sg * d[ax]; q[a] += i * d[a]; q[b] += j * d[b]; s.V.append(q); s.U.append((q[a], q[b]) if ax != 0 else (q[1], q[2])); s.C.append((g, 0, 0))
                if ax == 1: s.U[-4:] = [(v[0], v[2]) for v in s.V[-4:]]
                s.F.append([n0, n0 + 1, n0 + 2, n0 + 3] if sg > 0 else [n0 + 3, n0 + 2, n0 + 1, n0]); s.M.append(mat)
    def mesh(s, name):
        me = bpy.data.meshes.new(name); me.from_pydata([tuple(v) for v in s.V], [], s.F); used = [m for m in s.slots if m in set(s.M)]
        for m in used: me.materials.append(bpy.data.materials.get(m) or bpy.data.materials.new(m))
        me.polygons.foreach_set("material_index", [used.index(m) for m in s.M]); L = me.uv_layers.new(name="UVMap"); li = np.empty(len(me.loops), int); me.loops.foreach_get("vertex_index", li); L.data.foreach_set("uv", np.array(s.U, np.float32)[li].ravel())
        C = np.ones((len(s.V), 4), np.float32); C[:, :3] = np.clip(np.array(s.C), 0, 1); c = me.color_attributes.new("Col", "BYTE_COLOR", "POINT"); c.data.foreach_set("color", C.ravel()); me.color_attributes.active_color = c; me.update()
        ob = bpy.data.objects.new(name, me); bpy.context.collection.objects.link(ob); return ob

def steps(a, b, d, more=()):
    q = {round(a + (b - a) * i / max(1, int(round((b - a) / d))), 4) for i in range(max(1, int(round((b - a) / d))) + 1)}
    for m in more:
        if a < m < b: q = {v for v in q if abs(v - m) > .06 or v in (a, b)} | {round(m, 4)}
    return sorted(q)

def shell(r, slots):
    x0, y0, w, d, h = P.ROOMS[r][:5]; fl, low, rail, up, ce, trim, sk = style(r); s = Shell(slots); rng = random.Random(r)
    age = .55 if r in ("promenade", "arrival", "departure") else 1.; damp = [(rng.uniform(0, w), rng.uniform(0, d), rng.uniform(.8, 2.6)) for _ in range(max(2, int(w * d / 40)))]
    def edge(a, b, W, H): return min(a, W - a, b, H - b)
    def fdirt(a, b):
        g = age * (.62 * math.exp(-edge(a, b, w, d) * 2.4) + .10); g += max((.6 * max(0, 1 - math.hypot(a - x, b - y) / q) for x, y, q in damp), default=0); return g, 0, 0
    # doors on each side: side -> [(from, to, height)]
    H = dict(s=[], n=[], w=[], e=[]); J = []
    for D in P.DOORS:
        if r not in D[:2]: continue
        ax, ay, bx, by = P.hole(D); hh = door_height(D); hh = min(hh, h - .02)
        side = ("s" if abs(ay - y0) < 1e-6 else "n") if ay == by else ("w" if abs(ax - x0) < 1e-6 else "e"); a, b = (ax - x0, bx - x0) if ay == by else (ay - y0, by - y0); H[side].append((a, b, hh)); J.append((side, a, b, hh, D[2]))
    if r in LIFTS: side, c = LIFTS[r]; c -= y0; H[side].append((c - 1, c + 1, 3.2)); J.append((side, c - 1, c + 1, 3.2, 0))
    X0, X1, Y0, Y1 = T, w - T, T, d - T
    SIDE = dict(s=((0, Y0, 0), (1, 0, 0), (0, 1), X0, X1), n=((0, Y1, 0), (1, 0, 0), (0, -1), X0, X1), w=((X0, 0, 0), (0, 1, 0), (1, 0), Y0, Y1), e=((X1, 0, 0), (0, 1, 0), (-1, 0), Y0, Y1))
    for k, (o, u, out, a0, a1) in SIDE.items():
        Q = H[k]; us = steps(a0, a1, .5, [v for a, b, _ in Q for v in (a, b)]); vs = steps(0, h, .3, [hh for *_, hh in Q] + ([rail] if 0 < rail < h else [])); A = a1
        def wd(a, b):
            c = min(a - a0, a1 - a); g = .55 * math.exp(-c * 3.) + .55 * math.exp(-b * 3.5) + .45 * math.exp(-(h - b) * 2.4)
            for p, q, hh in Q: g += .28 * math.exp(-max(p - a, a - q, 0) * 5) * (abs(b - 1.05) < .5)      # hands
            return g * age, 0, 0
        flip = k in "nw"
        s.grid(o, u, (0, 0, 1), us, vs, (lambda a, b: low if b < rail else up), skip=lambda a, b: any(p < a < q and b < hh for p, q, hh in Q), flip=not flip, dirt=wd)
        # skirting, rail and cornice run between the holes
        cuts = sorted((p, q) for p, q, _ in Q); runs, at = [], a0
        for p, q in cuts: runs.append((at, p - .07)); at = q + .07
        runs.append((at, a1)); pt = lambda a: (o[0] + u[0] * a, o[1] + u[1] * a)
        for p, q in runs:
            if q - p < .05: continue
            if sk and trim: s.bar(pt(p), pt(q), out, 0, .022, sk, trim, .6)
            if trim and .5 < rail < 2.: s.bar(pt(p), pt(q), out, rail - .02, .032, .07, trim)
        if trim and r != "promenade": s.bar(pt(a0), pt(a1), out, h - .09, .05, .09, trim, .4)
    # doorways: the lining to the plan's line, and an architrave
    for side, a, b, hh, wide in J:
        o, u, out, a0, a1 = SIDE[side]; pt = lambda q, i=0.: (o[0] + u[0] * q + out[0] * i, o[1] + u[1] * q + out[1] * i); m = trim or ("q_trim" if wide not in (.6,) else "steel")
        if wide == 0: m = "steel"
        for q, sg in ((a, 1), (b, -1)):
            c = pt(q, -T / 2 + .001); s.box((c[0] - u[0] * sg * -.006, c[1] - u[1] * sg * -.006, hh / 2), (abs(u[0]) * .012 + abs(out[0]) * (T + .004), abs(u[1]) * .012 + abs(out[1]) * (T + .004), hh), m, .45)
            if wide: c = pt(q - sg * .035, .012); s.box((c[0], c[1], (hh + .07) / 2), (abs(u[0]) * .085 + abs(out[0]) * .026, abs(u[1]) * .085 + abs(out[1]) * .026, hh + .07), m, .4)
        c = pt((a + b) / 2, -T / 2 + .001); s.box((c[0], c[1], hh - .006), (abs(u[0]) * (b - a) + abs(out[0]) * (T + .004), abs(u[1]) * (b - a) + abs(out[1]) * (T + .004), .012), m, .5)
        s.box((c[0], c[1], .0025), (abs(u[0]) * (b - a) + abs(out[0]) * (T + .004), abs(u[1]) * (b - a) + abs(out[1]) * (T + .004), .009), "steel" if wide < 1 else m, .7)          # the bar across the floor
        if wide: c = pt((a + b) / 2, .014); s.box((c[0], c[1], hh + .035), (abs(u[0]) * (b - a + .16) + abs(out[0]) * .032, abs(u[1]) * (b - a + .16) + abs(out[1]) * .032, .09), m, .4)
    # floor and ceiling
    if r == "pool": bath(s, w, d, fl, fdirt)
    else: s.grid((0, 0, 0), (1, 0, 0), (0, 1, 0), steps(X0, X1, .5), steps(Y0, Y1, .5), fl, dirt=fdirt)
    over = lambda a, b: (fdirt(a, b)[0] * .8, 0, 0)
    if ce == ceilings.HUNG: hung(s, r, x0, y0, w, d, h, X0, X1, Y0, Y1, ce, over)
    elif ce: s.grid((0, 0, h), (1, 0, 0), (0, 1, 0), steps(X0, X1, .6), steps(Y0, Y1, .6), ce, flip=True, dirt=over)
    extra(r, s, w, d, h, rng); return s

def hung(s, r, x0, y0, w, d, h, X0, X1, Y0, Y1, ce, over):
    """panels in a steel grid, some of them gone, and what's up there: the floor above, with the wires they hung it from"""
    out = {(i, j): k for i, j, k in ceilings.gone(NAME, r, w, d, h, x0, y0)}; Q = ceilings.SIZE; near = lambda a, b: any(abs(a / Q - i - .5) < 1.6 and abs(b / Q - j - .5) < 1.6 for i, j in out)
    s.grid((0, 0, h), (1, 0, 0), (0, 1, 0), [X0] + ceilings.lines(w) + [X1], [Y0] + ceilings.lines(d) + [Y1], ce, flip=True, skip=lambda a, b: (int(a / Q), int(b / Q)) in out, dirt=lambda a, b: (min(1., over(a, b)[0] + .45 * near(a, b)), .30 * near(a, b), 0))
    for x in ceilings.lines(w): s.box((x, d / 2, h - .0015), (.024, d - 2 * T, .007), "q_cream", .5)
    for y in ceilings.lines(d): s.box((w / 2, y, h - .0010), (w - 2 * T, .024, .006), "q_cream", .5)
    for x, y, a, b in ((T + .010, d / 2, .020, d - 2 * T), (w - T - .010, d / 2, .020, d - 2 * T), (w / 2, T + .010, w - 2 * T, .020), (w / 2, d - T - .010, w - 2 * T, .020)): s.box((x, y, h - .0015), (a, b, .009), "q_cream", .6)
    if not out: return
    z = h + ceilings.ABOVE; s.grid((0, 0, z), (1, 0, 0), (0, 1, 0), steps(X0, X1, 1.), steps(Y0, Y1, 1.), "q_concrete", flip=True, dirt=lambda a, b: (.8, 0, 0))
    for o, u, L, f in (((0, Y0, h), (1, 0, 0), w, False), ((0, Y1, h), (1, 0, 0), w, True), ((X0, 0, h), (0, 1, 0), d, True), ((X1, 0, h), (0, 1, 0), d, False)): s.grid(o, u, (0, 0, 1), steps(T, L - T, 1.), (0, z - h), "q_concrete", flip=not f if u[0] else not f, dirt=lambda a, b: (.9, 0, 0))
    for (i, j), k in out.items():
        a, b = i * Q, j * Q
        for x, y, p, q in ((a, b + Q / 2, .005, Q), (a + Q, b + Q / 2, .005, Q), (a + Q / 2, b, Q, .005), (a + Q / 2, b + Q, Q, .005)): s.box((x, y, h + .018), (p, q, .036), "q_cream", .7)       # the grid stands up behind, where you can see it
        for x, y in ((a, b), (a + Q, b + Q)): s.box((x, y, (h + z) / 2), (.004, .004, z - h), "steel", .8)
    for k in range(int(d / 1.5)): s.box((w / 2, .75 + 1.5 * k, z - .09), (w - 2 * T, .05, .16), "q_concrete", .9)

def bath(s, w, d, fl, fdirt):
    x, y, ww, dd = WATER[0] - P.ROOMS["pool"][0], WATER[1] - P.ROOMS["pool"][1], WATER[2], WATER[3]; O = P.ROOMS["pool"][0]; D = lambda q: -deep(q + O)
    s.grid((0, 0, 0), (1, 0, 0), (0, 1, 0), steps(T, w - T, .5, (x, x + ww)), steps(T, d - T, .5, (y, y + dd)), fl, skip=lambda a, b: x < a < x + ww and y < b < y + dd, dirt=fdirt)
    us = steps(x, x + ww - 1.6, .5); n0 = len(s.V)                               # the bottom slopes
    for b in steps(y, y + dd, .5):
        for a in us: s.V.append(np.array((a, b, D(a)))); s.U.append((a, b)); s.C.append((.25 + .75 * max(0, 1 - min(b - y, y + dd - b)) + .35 * (a - x < 5), 0, 0))
    W = len(us); N = len(steps(y, y + dd, .5))
    for j in range(N - 1):
        for i in range(W - 1): s.F.append([n0 + j * W + i, n0 + j * W + i + 1, n0 + (j + 1) * W + i + 1, n0 + (j + 1) * W + i]); s.M.append("q_poolfloor")
    for o, u, flip in (((0, y, 0), (1, 0), False), ((0, y + dd, 0), (1, 0), True)):                    # sides follow it down
        U = steps(x, x + ww, .5); V = steps(0, 1, .125); n0 = len(s.V)
        for t in V:
            for a in U: z = D(min(a, x + ww - 1.6)) * (1 - t); s.V.append(np.array((a, o[1], z))); s.U.append((a, z)); s.C.append((.18 + .6 * t ** 6 + .5 * (1 - t) ** 3, 0, 0))
        for j in range(len(V) - 1):
            for i in range(len(U) - 1): q = [n0 + j * len(U) + i, n0 + j * len(U) + i + 1, n0 + (j + 1) * len(U) + i + 1, n0 + (j + 1) * len(U) + i]; s.F.append(q if flip else q[::-1]); s.M.append("q_pooltile")
    s.grid((x, 0, 0), (0, 1, 0), (0, 0, 1), steps(y, y + dd, .5), steps(D(x), 0, .3), "q_pooltile", dirt=lambda a, b: (.5, 0, 0))
    n = 6; z = D(x + ww - 1.6)                                                    # steps out, the whole width of the shallow end
    for k in range(n):
        a, z0, z1 = x + ww - 1.6 + 1.6 * k / n, z + (-z) * k / n, z + (-z) * (k + 1) / n
        s.grid((a, 0, 0), (0, 1, 0), (0, 0, 1), steps(y, y + dd, .5), [z0, z1], "q_pooltile", flip=True, dirt=lambda *q: (.5, 0, 0)); s.grid((0, 0, z1), (1, 0, 0), (0, 1, 0), [a, a + 1.6 / n], steps(y, y + dd, .5), "q_poolfloor", dirt=lambda *q: (.4, 0, 0))
    for c, e in (((x + ww / 2, y - .14, .03), (ww + .56, .28, .06)), ((x + ww / 2, y + dd + .14, .03), (ww + .56, .28, .06)), ((x - .14, y + dd / 2, .03), (.28, dd, .06))): s.box(c, e, "q_coping", .35)

def extra(r, s, w, d, h, rng):
    """what's part of the building"""
    if r in ("canteen", "dance", "chapel", "laundry", "cinema"):                      # beams across, on piers
        n = {"canteen": 3, "dance": 3, "chapel": 3, "laundry": 2, "cinema": 2}[r]; m = "q_trim" if r in ("canteen", "chapel") else "q_black" if r in ("dance", "cinema") else "q_plaster"
        for k in range(1, n + 1):
            x = w * k / (n + 1)
            if r == "canteen" and k == 2: x += .0
            s.box((x, d / 2, h - .17), (.26, d - .12, .34), m, .35)
            for y in (T + .10, d - T - .10):
                if any(math.hypot(P.ROOMS[r][0] + x - (a + c) / 2, P.ROOMS[r][1] + y - (b + e) / 2) < 2.4 and math.hypot(0, y - (b + e) / 2 + P.ROOMS[r][1]) < 1 for a, b, c, e in (P.hole(D) for D in P.DOORS if r in D[:2])): continue
                s.box((x, y, (h - .34) / 2), (.30, .20, h - .34), m, .4)
    if r == "chapel":
        for k in range(1, 4):                                                           # and rafters
            x = w * k / 4
            for sg in (-1, 1): s.box((x, d / 2 + sg * 3.2, h - .9), (.14, .14, 1.2), "q_trim", .4)
    if r.startswith("crawl"):                                                           # studs, joists, pipes
        for k in range(int(w / .6)):
            x = .3 + k * .6
            s.box((x, d / 2, h - .04), (.05, d - .12, .08), "q_boards", .7)
            if k % 2: [s.box((x, y, h / 2), (.05, .03, h), "q_boards", .7) for y in (T + .015, d - T - .015)]
        for y, z, q in ((d - .22, .98, .09), (d - .36, .94, .05), (.17, .16, .07)): s.box((w / 2, y, z), (w - .12, q, q), "steel", .6)
    if r in ("plant", "goods", "back"):
        for y, z, q in ((d - .25, h - .35, .22), (d - .55, h - .28, .12), (d - .75, h - .26, .08)): s.box((w / 2, y, z), (w - .12, q, q), "q_green" if q > .2 else "steel", .6)
    if r == "pool":                                                                     # concrete ribs over the water
        for k in range(1, 7): x = w * k / 7; s.box((x, d / 2, h - .25), (.32, d - .12, .5), "q_plaster", .5); [s.box((x, y, h / 2 - .1), (.32, .18, h - .2), "q_plaster", .4) for y in (T + .09, d - T - .09) if not (y > d / 2 and any(abs(x + 4 - (a + c) / 2) < 1.4 for a, b, c, e in (P.hole(D) for D in P.DOORS if D[:2] == ("changing", "pool"))))]
