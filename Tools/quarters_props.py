"""quarters_props.py - what the quarters are furnished with. Used by build_quarters_blender.py (same rules: metres, origin on the floor, one mesh, slots, R grime G rust B blood).
Against a wall means: wall at y = 0, facing +y."""
import math, random
import numpy as np
import bpy, bmesh
from mathutils import Vector, Matrix, noise
import quarters_plan as P, quarters_rooms as R
pi = math.pi

def make(B):
    Base, lin = B.Prop, B.lin
    V = lambda *a: Vector(a); RZ = lambda a: Matrix.Rotation(a, 4, "Z"); RX = lambda a: Matrix.Rotation(a, 4, "X"); RY = lambda a: Matrix.Rotation(a, 4, "Y"); TR = lambda *a: Matrix.Translation(a)
    WIN = lambda k: ((k % 4) / 4 + .002, .501 - .5 * (k // 4), (k % 4 + 1) / 4 - .002, .999 - .5 * (k // 4)); WINDOWS = make.WINDOWS = []; SIGN = lambda k: (0, 1 - (k + 1) / 16, 1, 1 - k / 16); NOTE = lambda k: ((k % 4) / 4, .25 - .25 * (k // 4), (k % 4 + 1) / 4, .5 - .25 * (k // 4))

    class Prop(Base):
        def __init__(s, name, seed=0): super().__init__("SM_AH_Q_" + name, seed); s.pics = []
        def picture(s, c, r, u, w, h, slot, rect=(0, 0, 1, 1)):
            """a flat picture centred on c, r to its right, u up"""
            c, r, u = Vector(c), Vector(r).normalized(), Vector(u).normalized(); b = bmesh.new(); n = max(1, int(w / .8)), max(1, int(h / .8)); G = [[b.verts.new(c + r * ((i / n[0] - .5) * w) + u * ((j / n[1] - .5) * h)) for j in range(n[1] + 1)] for i in range(n[0] + 1)]
            for i in range(n[0]):
                for j in range(n[1]): b.faces.new((G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1]))
            s._take(b, slot, smooth=False); s.pics.append((c, r, u, w, h, B.SLOTS.index(slot), rect))
        def done(s, grime=1., rust=.35, bloods=(), clean=()):
            pics = s.pics; ob = super().done(grime, rust, bloods, clean); me = ob.data
            if pics:
                L = me.uv_layers[0].data; S = {q[5] for q in pics}
                for f in me.polygons:
                    if f.material_index not in S: continue
                    for c, r, u, w, h, m, (a0, b0, a1, b1) in pics:
                        d = f.center - c
                        if m == f.material_index and abs(d.dot(r)) < w / 2 and abs(d.dot(u)) < h / 2 and abs(d.dot(r.cross(u))) < .01:
                            for li in f.loop_indices: e = me.vertices[me.loops[li].vertex_index].co - c; L[li].uv = (a0 + (a1 - a0) * (e.dot(r) / w + .5), b0 + (b1 - b0) * (e.dot(u) / h + .5))
                            break
            return ob
    def letters(p, s, c, h, mat="dark", up=(0, 0, 1), face=(0, 1, 0), depth=.0016):
        cu = bpy.data.curves.new("t", "FONT"); cu.body = s; cu.size = h * 1.38; cu.align_x = "CENTER"; cu.align_y = "CENTER"; cu.extrude = depth / 2; cu.resolution_u = 3; ob = bpy.data.objects.new("t", cu); bpy.context.collection.objects.link(ob)
        bpy.context.view_layer.update(); me = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get())); [me.uv_layers.remove(q) for q in list(me.uv_layers)]; b = bmesh.new(); b.from_mesh(me); bmesh.ops.remove_doubles(b, verts=b.verts[:], dist=1e-6); bpy.data.objects.remove(ob); bpy.data.curves.remove(cu); bpy.data.meshes.remove(me)
        f, u = Vector(face).normalized(), Vector(up); r = u.cross(f); p._take(b, mat, Matrix(((r.x, u.x, f.x, c[0]), (r.y, u.y, f.y, c[1]), (r.z, u.z, f.z, c[2]), (0, 0, 0, 1))), smooth=False)
    L = {}
    def prop(f): L[f.__name__] = f; return f

    # ------------------------------------------------------------------ the street
    X0, Y0, W, D = P.ROOMS["promenade"][:4]; DEPTH = .55
    NAMES = dict(canteen=("CANTEEN", 0), dance=("THE DANCE HALL", 1), changing=("BATHS", 2), laundry=("LAUNDRY", 3), cinema=("PICTURES & GAMES", 1), office=("COMFORT OFFICE", 3), link=("BEDROOMS", 0))
    def bays(side):
        holes = []
        for d in P.DOORS:
            if "promenade" in d[:2]:
                x0, y0, x1, y1 = P.hole(d); y = Y0 if side == "s" else Y0 + D
                if y0 == y1 == y: holes.append((x0 - X0, x1 - X0, [n for n in d[:2] if n != "promenade"][0]))
        holes.sort(); free, at = [], .1
        for a, b, n in holes: free.append((at, a - .35)); at = b + .35
        free.append((at, W - .1)); out = []
        for a, b in free:
            if b - a < 1.6: continue
            n = max(1, round((b - a) / 5.2)); out += [(a + (b - a) * k / n, a + (b - a) * (k + 1) / n) for k in range(n)]
        return holes, out
    def street(side, glass=False):
        p = Prop("Street_%s%s" % (side.upper(), "_Glass" if glass else ""), 5 if side == "s" else 6); r = random.Random(side); holes, fronts = bays(side); sg = 1 if side == "s" else -1; yb = .06 if side == "s" else D - .06; Y = lambda q: yb + sg * q; paint = ["q_cream", "q_orange", "q_green", "q_brown", "q_wood"]; upper = ["q_brick", "q_cream", "q_brick", "q_orange"]
        bx = lambda x0, x1, q0, q1, z0, z1, m, bev=.006: p.box(((x0 + x1) / 2, Y((q0 + q1) / 2), (z0 + z1) / 2), (x1 - x0, abs(q1 - q0), z1 - z0), m, bev)
        for k, (a, b) in enumerate(fronts):
            m = paint[(k * 2 + (side == "n")) % 5]; w = b - a; door = w > 3.2; dx = b - 1.12 if k % 2 else a + .22; wa, wb = (a + .2, dx - .06) if door and k % 2 else (dx + .96, b - .2) if door else (a + .2, b - .2)
            if glass:
                p.box(((wa + wb) / 2, Y(DEPTH - .06), 1.58), (wb - wa - .06, .008, 1.84), "glass", 0); continue
            for x in (a, b - .16): bx(x, x + .16, 0, DEPTH + .03, 0, 3.1, m, .012); bx(x - .015, x + .175, 0, DEPTH + .06, 0, .28, m, .01); bx(x - .015, x + .175, 0, DEPTH + .08, 2.86, 3.1, m, .012)
            bx(a + .02, b - .02, 0, .012, 0, 3.1, "q_black", 0); bx(a + .16, b - .16, 0, DEPTH, 2.52, 3.06, m); bx(a + .12, b - .12, DEPTH - .02, DEPTH + .10, 3.02, 3.10, m, .015)
            s_ = (k + (0 if side == "s" else 4)) % 8; sw = min(w - .5, 3.6); p.picture(((a + b) / 2, Y(DEPTH + .003), 2.78), (-sg, 0, 0), (0, 0, 1), sw, .225 * sw / 3.6 * 1.6, "q_signs", SIGN(s_))
            bx(wa, wb, .02, DEPTH - .02, 0, .60, m); [bx(q - .3, q + .3, DEPTH - .02, DEPTH + .004, .10, .50, m, .012) for q in lin(wa + .45, wb - .45, max(2, int((wb - wa) / .8)))]
            for x in lin(wa, wb - .05, 1 + max(1, int((wb - wa) / 1.4))): bx(x, x + .05, DEPTH - .10, DEPTH - .02, .60, 2.52, m, .004)
            bx(wa, wb, DEPTH - .10, DEPTH - .02, .60, .66, m); bx(wa, wb, DEPTH - .10, DEPTH - .02, 2.08, 2.13, m); bx(wa, wb, .02, .05, .60, 2.52, "q_brown" if k % 3 else "q_velvet", 0); bx(wa, wb, .04, .30, 1.34, 1.37, "q_wood", .003); bx(wa, wb, .02, DEPTH - .1, 2.50, 2.52, "q_brown", 0)
            x = wa + .12                                                                   # what's for sale. Nobody ever bought any of it
            for z, dep in ((.62, .28), (1.37, .15)):
                x = wa + .12
                while x < wb - .15:
                    t = r.random(); q = dep + r.uniform(-.06, .06); c = r.choice(["q_cream", "q_orange", "q_green", "red", "yellow", "paper", "tinplate", "q_brown"])
                    if t < .30: g = r.uniform(.06, .13); p.lathe([(.0, z), (g * .7, z), (g, z + g * .6), (g * .8, z + g * 1.4), (g * .35, z + g * 1.7), (.0, z + g * 1.75)], c, TR(x, Y(q), 0), 20)
                    elif t < .62: h = r.uniform(.10, .30); p.box((x, Y(q), z + h / 2), (r.uniform(.08, .20), r.uniform(.05, .12), h), c, .004, RZ(r.uniform(-.4, .4)))
                    elif t < .74: p.cyl((x, Y(q), z), (x, Y(q), z + .19), .045, c, 18, bev=.004)
                    x += r.uniform(.16, .42)
            if r.random() < .35: p.sheet(lambda u, v, a=wa, b=wb, r0=r.uniform(.4, .8): V(a + (b - a) * u, Y(DEPTH - .13 - .012 * math.sin(u * 60)), 2.06 - v * r0), 60, 4, "q_velvet", .002)
            if door:                                                                         # a door that's only a picture of a door
                bx(dx, dx + .90, .10, .15, 0, 2.52, m, 0); bx(dx, dx + .90, .15, .162, .10, .95, m, .01); bx(dx + .12, dx + .78, .15, .165, 1.05, 1.98, "dark", .004); bx(dx, dx + .9, .02, DEPTH, -.001, .05, "q_coping", .006); p.cyl((dx + .80, Y(.16), 1.02), (dx + .80, Y(.21), 1.02), .022, "brass", 16, bev=.004)
                if k % 3 == 0: p.picture((dx + .45, Y(.1658), 1.515), (-sg, 0, 0), (0, 0, 1), .66, .93, "q_window", WIN(0))
                if k % 2 == 0: p.picture((dx + .45, Y(.1665), 1.5), (-sg, 0, 0), (0, 0, 1), .30, .30, "q_signs", NOTE((k + 3) % 8))
            if k % 2 == (side == "n") and w > 3:                                             # an awning
                n = max(6, int(w / .32)); A = a + .1; ww = b - a - .2; sag = r.uniform(.02, .06)
                for i in range(n):
                    p.sheet(lambda u, v, i=i: V(A + (i + u) * ww / n, Y(DEPTH + .02 + .95 * v), 2.56 - .42 * v - sag * math.sin(pi * v) * (1 + .5 * math.sin((i + u) * 1.7))), 2, 8, "q_orange" if i % 2 else "q_cream", .003)
                    p.sheet(lambda u, v, i=i: V(A + (i + u) * ww / n, Y(DEPTH + .97), 2.14 - v * (.10 + .09 * math.sin(pi * u))), 6, 2, "q_orange" if i % 2 else "q_cream", .003)
                for x in (A + .03, A + ww - .03): p.tube([(x, Y(DEPTH), 2.12), (x, Y(DEPTH + .96), 2.13)], .010, "steel", 8, 0)
        if glass: return p.done(1., 0)
        # upstairs: nobody lives there. It's half a metre deep
        cuts = sorted({.06, W - .06} | {a for a, b in fronts if True}); 
        for k, (a, b) in enumerate(zip(cuts, cuts[1:])):
            m = upper[(k + (side == "n")) % 4]; bx(a, b, 0, DEPTH - .05, 3.10, 5.25, m, .004)
            n = max(1, int((b - a) / 1.9))
            for i in range(n):
                x = a + (b - a) * (i + .5) / n; bx(x - .50, x + .50, DEPTH - .08, DEPTH - .02, 3.50, 4.78, "q_cream", .006); lit = r.random(); bx(x - .42, x + .42, DEPTH - .03, DEPTH - .012, 3.58, 4.70, "dark", 0); lit < .6 and (p.picture((x, Y(DEPTH - .010), 4.14), (-sg, 0, 0), (0, 0, 1), .84, 1.12, "q_window", WIN((0, 1, 2, 3, 4, 6, 7)[int(lit / .6 * 1000) % 7])), WINDOWS.append((round(X0 + x, 3), round(Y0 + Y(DEPTH - .004), 3), 4.14, 0 if side == "s" else 180))); bx(x - .015, x + .015, DEPTH - .02, DEPTH + .004, 3.58, 4.70, "q_cream", .002); bx(x - .42, x + .42, DEPTH - .02, DEPTH + .004, 4.13, 4.16, "q_cream", .002); bx(x - .56, x + .56, DEPTH - .06, DEPTH + .06, 3.43, 3.50, "q_coping", .006)
                if i % 2 == k % 2:
                    bx(x - .46, x + .46, DEPTH - .02, DEPTH + .16, 3.50, 3.66, "q_brown", .006)          # window boxes, plastic
                    for _ in range(26): c = V(x + r.uniform(-.42, .42), Y(DEPTH + r.uniform(.0, .15)), 3.66 + r.uniform(0, .13)); a0 = r.uniform(0, 6.3); d = V(math.cos(a0), math.sin(a0), .3) * .05; p.sheet(lambda u, v, c=c, d=d: c + d * (u - .5) * 2 + V(-d.y, d.x, 0) * (v - .5) * math.sin(pi * (u * .9 + .05)) * .9, 3, 2, "q_leaf" if r.random() < .7 else "red", .001)
        bx(.06, W - .06, 0, DEPTH + .08, 5.20, 5.34, "q_coping", .02); bx(.06, W - .06, 0, DEPTH + .02, 5.08, 5.20, "q_cream", .01); bx(.06, W - .06, 0, DEPTH + .02, 3.10, 3.22, "q_coping", .012)
        for a, b, n in holes:                                                                  # over the real ones
            t, c = NAMES[n]; x = (a + b) / 2; w = max(1.9, .20 * len(t) + .5); bx(x - w / 2, x + w / 2, DEPTH - .02, DEPTH + .10, 3.18, 3.62, ["q_brown", "q_velvet", "q_green", "q_orange"][c], .02); letters(p, t, (x, Y(DEPTH + .102), 3.40), .20, "q_globe", face=(0, sg, 0), depth=.02)
            for q in (a - .28, b + .12): bx(q, q + .16, 0, DEPTH, 0, 3.12, "q_wood", .01)
            bx(a - .15, b + .15, 0, DEPTH - .02, 3.02, 3.12, "q_wood", .006)
        return p.done(.8, .3)
    @prop
    def somebody():
        """one of the windows over the shops, with somebody in it (AAHOnlooker). The origin's its middle, and it looks at +y"""
        p = Prop("Somebody"); p.picture((0, 0, 0), (-1, 0, 0), (0, 0, 1), .84, 1.12, "q_window", WIN(5)); return p.done(0, 0)
    @prop
    def lightout(): p = Prop("LightOut"); p.box((0, 0, 0), (.84, .001, 1.12), "dark", 0); return p.done(.2, 0)
    L["street_s"], L["street_n"] = lambda: street("s"), lambda: street("n"); L["street_glass_s"], L["street_glass_n"] = lambda: street("s", True), lambda: street("n", True)
    def sky(k):
        """8 m of it. Starts on the cornice, 1.7 m of rise"""
        p = Prop("Sky_%d" % k); b = bmesh.new(); n, m = 8, 24; G = []
        for i in range(n + 1): G.append([b.verts.new((8 * i / n, D / 2 - (D / 2 - .1) * math.cos(pi * j / m), 5.30 + 1.62 * math.sin(pi * j / m) ** .8)) for j in range(m + 1)])
        for i in range(n):
            for j in range(m): b.faces.new((G[i][j], G[i][j + 1], G[i + 1][j + 1], G[i + 1][j]))
        p._take(b, "q_sky"); ob = p.done(.2, 0); me = ob.data; me.flip_normals();          # you're underneath
        S = B.SLOTS.index("q_sky")
        for f in me.polygons:
            for li in f.loop_indices: c = me.vertices[me.loops[li].vertex_index].co; me.uv_layers[0].data[li].uv = ((k * 8 + c.x) / 24, math.acos(max(-1, min(1, (D / 2 - c.y) / (D / 2 - .1)))) / pi)
        return ob
    for k in range(3): L["sky_%d" % k] = lambda k=k: sky(k)
    def mural(k, w, h):
        p = Prop("Mural_" + "ABC"[k]); p.picture((0, .02, h / 2), (-1, 0, 0), (0, 0, 1), w, h, "q_mural_" + "abc"[k])
        for a, b in (((0, 0), (w + .16, .09)), ((0, h), (w + .16, .09)), ((-w / 2, h / 2), (.09, h)), ((w / 2, h / 2), (.09, h))): p.box((a[0], .02, a[1]), (b[0], .05, b[1]), "q_trim", .008)
        return p.done(.6, 0)
    L["mural_a"], L["mural_b"], L["mural_c"] = lambda: mural(0, 9.0, 3.0), lambda: mural(1, 9.0, 3.0), lambda: mural(2, 8.4, 2.8)
    @prop
    def lamppost():
        p = Prop("LampPost"); p.lathe([(.0, 0), (.20, 0), (.20, .10), (.15, .14), (.13, .50), (.16, .54), (.13, .60), (.07, .75), (.055, 1.5), (.075, 1.53), (.05, 1.58), (.042, 2.9), (.06, 2.95), (.03, 3.02), (0, 3.04)], "q_iron", n=24)
        for s in (-1, 1): p.tube([(0, 0, 2.80), (s * .22, 0, 2.98), (s * .42, 0, 2.90), (s * .42, 0, 2.80)], .016, "q_iron", 10, .12); p.lathe([(.166 * math.sin(pi * i / 16), 2.613 - .174 * math.cos(pi * i / 16)) for i in range(17)], "q_globe", TR(s * .42, 0, 0), 44); p.cyl((s * .42, 0, 2.77), (s * .42, 0, 2.83), .07, "q_iron", 18, r2=.03)
        return p.done(.9, .8)
    @prop
    def streetbench():
        p = Prop("StreetBench")
        for x in (-.75, .75): p.tube([(x, -.22, 0), (x, -.20, .42), (x, .22, .44), (x, .24, 0)], .022, "q_iron", 10, .06); p.tube([(x, .20, .42), (x, .30, .86)], .020, "q_iron", 10, 0)
        for k in range(5): p.box((0, -.20 + .095 * k, .462), (1.75, .075, .032), "q_wood", .006)
        for k in range(3): p.box((0, .235 + .025 * k, .56 + .115 * k), (1.75, .028, .085), "q_wood", .006, RX(-.2))
        return p.done(1., .7)
    @prop
    def palm():
        p = Prop("PlasticPalm", 3); r = p.rng; p.lathe([(0, 0), (.36, 0), (.42, .55), (.45, .56), (.45, .62), (.38, .62), (.37, .54), (0, .54)], "q_orange", n=28); p.tube([(0, 0, .5), (.03, .02, 1.3), (-.02, .04, 2.2), (.04, 0, 2.9)], .055, "q_brown", 12, .3); [p.lathe([(.055, 0), (.075, .03), (.058, .06)], "q_brown", TR(.02 * math.sin(z * 2), .02, z), 14) for z in lin(.7, 2.8, 16)]
        for k in range(13):
            a = k * 2.4 + r.uniform(-.2, .2); up = r.uniform(.1, .7); LL = r.uniform(1.0, 1.45); d = V(math.cos(a), math.sin(a), 0); e = V(-d.y, d.x, 0); c = lambda u: V(.04, 0, 2.9) + d * LL * u + V(0, 0, up * u - 1.15 * u * u)
            p.sheet(lambda u, v: c(u) + e * (v - .5) * .03, 14, 1, "q_brown", .003)
            for i in range(16):
                for s in (-1, 1): q = c(.12 + i * .055); l = .34 * math.sin(pi * (.2 + i * .048)); p.sheet(lambda u, v, q=q, l=l, s=s: q + (e * s * .8 + d * .55) * l * u + V(0, 0, -.25 * l * u * u) + d * (v - .5) * .062 * (1 - u * .9), 4, 1, "q_leaf", .0012)
        return p.done(.9, 0)
    @prop
    def bin():
        p = Prop("Bin"); p.lathe([(0, .02), (.20, .02), (.22, .75), (.24, .76), (.24, .80), (.21, .80), (.19, .10), (0, .10)], "q_green", n=28); p.lathe([(.24, .80), (.23, .90), (.10, .98), (0, .99)], "q_green", n=28); return p.done(1.1, .9)

    # ------------------------------------------------------------------ bedrooms
    def quilt(p, x0, x1, y0, y1, z, seed, mess=.02, drop=.30, mat="q_quilt"):
        def f(u, v):
            x, y = x0 - drop + (x1 - x0 + 2 * drop) * u, y0 + (y1 - y0) * v; o = max(x0 - x, x - x1, 0); xx = min(max(x, x0 - .012), x1 + .012); n = noise.fractal(V(x * 3 + seed, y * 3, 0), 1, 2, 4); return V(xx + (o * .12 + .015 * n) * (1 if x > x1 else -1 if x < x0 else 0), y + .02 * n, z - o * .97 + mess * (.6 + n) * (1 if o == 0 else .2) + .006 * math.sin(x * 34) * math.sin(y * 34))
        p.sheet(f, 60, 70, mat, .010)
    def divan(name, made):
        """head to the wall, .92 x 2.0"""
        p = Prop(name, 4 + made); p.box((0, 1.02, .19), (.90, 1.94, .22), "q_brown", .02); [p.cyl((x, y, 0), (x, y, .09), .022, "dark", 12) for x in (-.36, .36) for y in (.2, 1.85)]; p.cushion((0, 1.02, .40), (.90, 1.94, .20), "cloth", sag=.03, seed=made); p.box((0, .025, .62), (.96, .05, .62), "q_wood", .012); p.box((0, .055, .66), (.80, .03, .40), "q_orange", .015)
        p.cushion((0, .34, .54), (.62, .40, .13), "cloth", sag=.04, seed=8 + made, M=RZ(.03 if made else .3))
        if made: quilt(p, -.45, .45, .60, 1.97, .505, 1)
        else: quilt(p, -.45, .38, 1.15, 2.05, .53, 7, .07, .34); p.sheet(lambda u, v: V(.45 + .55 * u - .3 * v * (1 - u), .6 + .9 * v + .1 * math.sin(u * 8), .02 + .46 * (1 - u) ** 2.2 + .05 * noise.fractal(V(u * 4, v * 4, 2), 1, 2, 4)), 40, 40, "cloth", .003)
        return p.done(1., 0, [((.05, .35, .60), .16, .8), ((.2, 1.1, .5), .22, .6)] if not made else ())
    L["bed_made"], L["bed_slept"] = lambda: divan("Bed_Made", 1), lambda: divan("Bed_Slept", 0)
    def wardrobe(name, ajar):
        """1.0 x .58 x 1.95, back to the wall. Hollow: something has to fit"""
        p = Prop(name, 6); W, D_, H = 1.0, .58, 1.95; m = "q_wood"
        for x in (-W / 2 + .01, W / 2 - .01): p.box((x, D_ / 2, H / 2), (.02, D_, H), m, .003)
        for z in (.09, H - .01): p.box((0, D_ / 2, z), (W, D_, .02), m, .003)
        p.box((0, .006, H / 2), (W, .012, H), "q_brown", 0); p.box((0, D_ - .03, .04), (W - .04, .02, .08), m, .002); p.cyl((-.48, .30, 1.74), (.48, .30, 1.74), .012, "chrome", 12)
        for s, a in ((-1, ajar), (1, .02 if ajar else 0)):
            M = TR(s * (W / 2 - .005), D_ + .005, 0) @ RZ(a * -s * -1 if s < 0 else -a); q = lambda x, y, z: TR(*(M @ V(-s * x, y, z))) ; Mr = RZ(a if s < 0 else -a)
            p._box = p.box(tuple(M @ V(-s * .247, .01, 1.02)), (.485, .02, H - .13), m, .003, Mr); [p.box(tuple(M @ V(-s * .247, .024, z)), (.36, .010, h), m, .004, Mr) for z, h in ((.52, .70), (1.42, .86))]; p.cyl(tuple(M @ V(-s * .45, .02, 1.02)), tuple(M @ V(-s * .45, .045, 1.02)), .012, "brass", 14, bev=.003)
        if ajar: [p.sheet(lambda u, v, x=x: V(x + .02 * math.sin(v * 5) + (u - .5) * .05, .30 + .05 * math.sin(u * 6.3 + v), 1.66 - 1.1 * v), 8, 14, c, .003) for x, c in ((.30, "cloth"), (.36, "q_brown"), (.42, "q_quilt"))]
        return p.done(1., 0)
    L["wardrobe"], L["wardrobe_ajar"] = lambda: wardrobe("Wardrobe", 0), lambda: wardrobe("Wardrobe_Ajar", .55)
    @prop
    def bedside():
        p = Prop("Bedside", 2); p.box((0, .20, .28), (.42, .38, .50), "q_wood", .006); [p.box((0, .395, z), (.37, .015, .20), "q_wood", .006) for z in (.16, .40)]; [p.cyl((0, .40, z), (0, .425, z), .014, "brass", 12) for z in (.16, .40)]
        p.lathe([(0, .53), (.055, .53), (.06, .55), (.02, .58), (.045, .64), (.018, .72), (.015, .78), (0, .78)], "q_orange", TR(-.08, .2, 0), 20); p.lathe([(.12, .73), (.075, .93), (.073, .93), (.118, .73)], "q_shade", TR(-.08, .2, 0), 24); p.cyl((.11, .24, .53), (.11, .24, .62), .032, "glass", 16); return p.done(1., 0)
    def leaf(name, W_, two):
        """a door's leaf. Hinge edge at x = 0, 4.4 cm thick round y = 0"""
        p = Prop(name, 8); H = 2.03 if not two else 2.10; T = .044; p.box((W_ / 2, 0, H / 2 + .006), (W_, T, H), "q_wood", .003, cuts=7)
        for y in (-1, 1):
            for z, h in (((.50, .66), (1.36, .80)) if not two else ((.52, .72),)): [p.box((W_ / 2, y * (T / 2 + .004), z + s * h / 2), (W_ - .22, .010, .022), "q_trim", .003) for s in (-1, 1)]; [p.box((W_ / 2 + s * (W_ - .22) / 2, y * (T / 2 + .004), z), (.022, .010, h), "q_trim", .003) for s in (-1, 1)]
            if two: p.box((W_ / 2 + .06, y * (T / 2 + .002), 1.50), (.30, .008, .70), "q_trim", .004); p.box((W_ / 2 + .06, y * (T / 2 + .005), 1.50), (.25, .006, .65), "dark", 0); p.box((W_ - .07, y * (T / 2 + .003), 1.05), (.075, .004, .30), "brass", .002); p.box((W_ / 2, y * (T / 2 + .002), .12), (W_ - .03, .003, .20), "brass", .001)
            else: p.box((W_ - .07, y * (T / 2 + .003), 1.0), (.045, .006, .17), "brass", .002); p.cyl((W_ - .07, y * T / 2, 1.03), (W_ - .07, y * (T / 2 + .055), 1.03), .010, "brass", 14); p.tube([(W_ - .07, y * (T / 2 + .05), 1.03), (W_ - .18, y * (T / 2 + .05), 1.03)], .010, "brass", 12, 0)
        return p.done(1., .1)
    L["leaf"], L["leaf_two"] = lambda: leaf("DoorLeaf", .86, False), lambda: leaf("DoorLeaf_Two", .87, True)
    @prop
    def numbers():
        """all 28 bedroom numbers where they go, in the plan's metres: one mesh"""
        p = Prop("Numbers"); n = 0
        for row in range(1, 5):
            for k in range(1, 8):
                n += 1; d = next(q for q in P.DOORS if q[1] == "bed_%d%d" % (row, k) and q[0].startswith("dorm")); x0, y0, x1, y1 = P.hole(d); hall = P.ROOMS[d[0]]; s = 1 if y0 == hall[1] else -1; x = x1 + .26 if k % 2 else x0 - .26
                p.box((x, y0 + s * .068, 1.55), (.17, .012, .13), "brass", .004); letters(p, str(n), (x, y0 + s * .0745, 1.55), .075, "dark", face=(0, s, 0))
        return p.done(.8, 0)
    @prop
    def vent():
        """the crawl way's grille, lying where it was dropped"""
        p = Prop("VentGrille"); [p.box((x, 0, .012), (.03, .60, .016), "steel", .003) for x in (-.285, .285)]; [p.box((0, y, .012), (.60, .03, .016), "steel", .003) for y in (-.285, .285)]; [p.box((0, y, .012), (.56, .026, .003), "steel", 0, RX(.6)) for y in lin(-.25, .25, 13)]; return p.done(1.1, 1.2)
    @prop
    def sconce():
        p = Prop("Sconce"); p.box((0, .012, 0), (.10, .024, .18), "brass", .006); p.tube([(0, .02, -.04), (0, .11, -.05), (0, .12, .02)], .008, "brass", 10, .03); p.lathe([(.045, .0), (.085, .16), (.083, .16), (.043, .0)], "q_shade", TR(0, .12, .02), 24); p.lathe([(0, .02), (.024, .05), (.03, .08), (.02, .11), (0, .12)], "q_globe", TR(0, .12, .02), 14); return p.done(.8, .2)
    @prop
    def pendant():
        """hangs 1.1 m from the ceiling"""
        p = Prop("Pendant"); p.cyl((0, 0, -.02), (0, 0, 0), .05, "q_brown", 18); p.cyl((0, 0, -.86), (0, 0, 0), .005, "dark", 8); p.lathe([(.03, -.84), (.05, -.86), (.22, -1.0), (.27, -1.10), (.262, -1.10), (.21, -1.005), (.04, -.87), (.02, -.86)], "q_orange", n=32); p.lathe([(0, -1.05), (.06, -1.02), (.075, -.97), (.05, -.91), (0, -.89)], "q_globe", n=18); return p.done(.9, 0)

    # ------------------------------------------------------------------ canteen, kitchen
    def crockery(p, r, x, y, z):
        p.lathe([(0, z + .004), (.075, z + .004), (.12, z + .018), (.118, z + .022), (.07, z + .009), (0, z + .009)], "q_cream", TR(x, y, 0), 28)
        if r.random() < .7: p.lathe([(0, z + .018), (.05, z + .022), (.06, z + .012), (.06, z + .009)], r.choice(["meat", "q_brown", "meat"]), TR(x + .01, y, 0) @ Matrix.Scale(r.uniform(.6, 1.), 4, (1, 0, 0)), 16)
        p.box((x + .16, y, z + .005), (.014, .18, .003), "tinplate", .001, RZ(r.uniform(-.3, .3))); p.box((x - .16, y, z + .005), (.018, .17, .003), "tinplate", .001, RZ(r.uniform(-.3, .3)))
        if r.random() < .6: p.lathe([(0, z + .003), (.034, z + .003), (.040, z + .085), (.036, z + .085), (.031, z + .010), (0, z + .010)], "q_orange", TR(x + .14, y + (.15 if y < 0 else -.15), 0), 18)
    def table(name, laid):
        """3.2 x .8 and a bench down each side"""
        p = Prop(name, 12); r = p.rng; p.box((0, 0, .735), (3.2, .80, .028), "q_cream", .008); p.box((0, 0, .728), (3.21, .81, .016), "chrome", .003); p.box((0, 0, .70), (2.9, .5, .03), "steel", .004)
        for x in (-1.35, 0, 1.35): p.tube([(x, -.34, 0), (x, -.30, .70), (x, .30, .70), (x, .34, 0)], .016, "steel", 12, .06); p.tube([(x, -.72, 0), (x, -.72, .42), (x, .72, .42), (x, .72, 0)], .014, "steel", 12, .05)
        for s in (-1, 1): p.box((0, s * .70, .445), (3.1, .27, .026), "q_orange", .010)
        if laid:
            for k in range(6):
                for s in (-1, 1):
                    if r.random() < .8: crockery(p, r, -1.35 + .54 * k + r.uniform(-.05, .05), s * .22 + r.uniform(-.03, .03), .749)
            p.lathe([(0, .749), (.06, .749), (.075, .80), (.07, .93), (.05, .97), (.052, .985), (.045, .985), (.04, .96), (0, .96)], "tinplate", n=24)
        return p.done(1.1, .7, [((.4, .1, .75), .42, 1), ((-.9, -.3, .7), .26, 1)] if laid else [((1.2, 0, .74), .2, .7)])
    L["table"], L["table_laid"] = lambda: table("CanteenTable", 0), lambda: table("CanteenTable_Laid", 1)
    @prop
    def counter():
        """2 m of serving counter, the servers' side at y = 0"""
        p = Prop("Counter", 14); p.box((0, .40, .44), (2.0, .72, .86), "q_wood", .008); p.box((0, .40, .895), (2.02, .84, .05), "steel", .008); p.tube([(-1, .98, .84), (1, .98, .84)], .014, "chrome", 12, 0); p.tube([(-1, .89, .84), (1, .89, .84)], .014, "chrome", 12, 0); [p.box((x, .92, .82), (.03, .18, .03), "steel", .003) for x in (-.8, .8)]
        for x in (-.66, 0, .66): p.box((x, .36, .918), (.56, .40, .012), "chrome", .004); p.box((x, .36, .926), (.48, .32, .006), "dark" if x else "meat", 0)
        for x in (-.95, .95): p.tube([(x, .36, .90), (x, .36, 1.34)], .014, "chrome", 10, 0)
        p.box((0, .36, 1.36), (2.0, .34, .05), "steel", .006); p.box((0, .36, 1.332), (1.8, .10, .01), "q_orange", 0); return p.done(1.1, .5, [((0, .4, .93), .4, 1)])
    @prop
    def ovens():
        """2 m of ovens and rings against a wall. One door's down"""
        p = Prop("Range", 15)
        for s in (-1, 1):
            p.box((s * .5, .42, .46), (.98, .80, .80), "steel", .01); [p.box((s * .5 + a, b, .04), (.05, .05, .08), "dark", 0) for a in (-.42, .42) for b in (.08, .76)]
            if s < 0: p.box((s * .5, .84, .44), (.86, .04, .56), "enamel", .012); p.tube([(s * .5 - .34, .86, .66), (s * .5 - .34, .91, .66), (s * .5 + .34, .91, .66), (s * .5 + .34, .86, .66)], .012, "chrome", 10, .02)
            else: p.box((s * .5, .825, .44), (.80, .02, .54), "dark", 0); p.box((s * .5, 1.10, .16), (.86, .56, .04), "enamel", .012); [p.tube([(s * .5 - .38, .70, z), (s * .5 + .38, .70, z)], .006, "chrome", 8, 0) for z in (.34, .54)]
            for k in (0, 1, 2): p.cyl((s * .5 - .3 + .3 * k, .83, .80), (s * .5 - .3 + .3 * k, .865, .80), .026, "dark", 18, bev=.004)
            for a in (-.24, .24):
                for b in (.24, .60): p.lathe([(.05, .872), (.09, .885), (.09, .872)], "dark", TR(s * .5 + a, b, 0), 20); [p.box((s * .5 + a, b, .898), (.36, .014, .016), "q_iron", .002, RZ(t * pi / 4)) for t in (0, 1, 2, 3)]
        p.box((0, .03, 1.15), (2.0, .04, .60), "steel", .006); p.box((0, .20, 1.42), (2.0, .34, .03), "steel", .004)
        p.lathe([(0, .905), (.17, .905), (.18, .92), (.18, 1.17), (.19, 1.18), (.175, 1.18), (.168, .93), (0, .93)], "tinplate", TR(-.74, .60, 0), 32); p.cyl((-.74, .6, 1.08), (-.74, .6, 1.085), .168, "bagblood", 32); p.lathe([(0, .905), (.13, .905), (.14, 1.05), (.133, 1.05), (.125, .915), (0, .915)], "tinplate", TR(.26, .24, 0), 28)
        return p.done(1.3, .8, [((.5, 1.0, .25), .40, 1), ((-.74, .7, 1.1), .28, 1)])
    @prop
    def worktable():
        p = Prop("WorkTable", 16); p.box((0, 0, .88), (2.0, .75, .04), "steel", .006); p.box((0, 0, .28), (1.9, .65, .025), "steel", .004); [p.box((x, y, .44), (.045, .045, .86), "steel", .004) for x in (-.94, .94) for y in (-.32, .32)]
        p.box((-.3, 0, .925), (.60, .42, .05), "q_wood", .008); p.box((-.22, .02, .957), (.26, .055, .006), "chrome", .001, RZ(.4)); p.box((-.40, -.055, .957), (.12, .03, .02), "dark", .004, RZ(.4)); [p.lathe([(0, .30), (.14, .30), (.15, .50), (.143, .50), (.135, .31), (0, .31)], "tinplate", TR(x, .05, 0), 24) for x in (-.5, .1)]
        return p.done(1.2, .7, [((-.3, 0, .95), .40, 1), ((.3, .2, .9), .25, 1)])
    @prop
    def hooks():
        """4 m of rail in the ceiling. z = 0 is the ceiling. Things in sheets hang from it, and they're the wrong length for pigs"""
        p = Prop("HookRail", 17); r = p.rng; p.box((0, 0, -.42), (4.0, .05, .09), "steel", .006); [p.cyl((x, 0, -.38), (x, 0, 0), .014, "steel", 10) for x in (-1.8, -.6, .6, 1.8)]
        for k, x in enumerate(lin(-1.75, 1.75, 6)):
            p.cyl((x, 0, -.46), (x, 0, -.40), .028, "steel", 14); p.tube([(x, 0, -.46), (x, 0, -.60), (x + .04, 0, -.66), (x + .07, 0, -.60)], .007, "chrome", 8, .03)
            if k in (1, 3, 4):
                h = r.uniform(1.35, 1.7); sd = r.random() * 9; prof = [(.0, .02), (.35, .05), (.62, .10), (.9, .165), (1., .15), (.8, .12)]
                def f(u, v, x=x, h=h, sd=sd): a = u * 2 * pi; t = v; w = .035 + .16 * math.sin(pi * min(t * 1.05, 1)) ** .7 * (1 + .25 * math.sin(t * 9 + sd)); w *= 1 - .55 * max(0, t - .86) / .14; w += .012 * noise.fractal(V(math.cos(a) * 2, math.sin(a) * 2, t * 5 + sd), 1, 2, 4) + .004 * math.sin(a * 11 + t * 3); return V(x + .03 + w * 1.15 * math.cos(a), w * .85 * math.sin(a), -.62 - h * t)
                p.sheet(f, 40, 60, "cloth", .002)
                for t in (.12, .38, .64, .88): p.tube([V(*f(u, t)) + V(math.cos(u * 2 * pi), math.sin(u * 2 * pi), 0) * .004 for u in lin(0, 1, 21)[:-1]], .006, "q_brown", 6, 0, True)
        return p.done(1., .9, [((-1.05, 0, -2.0), .4, 1), ((.35, 0, -1.8), .35, 1), ((1.05, 0, -2.2), .4, 1)])
    @prop
    def shelves():
        """1.8 x .5 x 1.95 of racking and tins with the labels off"""
        p = Prop("PantryShelves", 18); r = p.rng; [p.box((x, y, .98), (.04, .04, 1.95), "steel", .003) for x in (-.88, .88) for y in (.04, .48)]
        for z in (.15, .62, 1.09, 1.56):
            p.box((0, .26, z), (1.8, .48, .025), "steel", .003); x = -.80
            while x < .8:
                t = r.random()
                if t < .55: q = r.uniform(.036, .055); h = r.uniform(.09, .14); [p.cyl((x, .26 + dy, z + .013 + h * k), (x, .26 + dy, z + .012 + h * (k + 1)), q, r.choice(["tinplate", "paper", "tinplate"]), 16, bev=.002) for dy in (-.09, .05) for k in ((0, 1) if r.random() < .5 else (0,))]; x += q * 2.2
                elif t < .75: w = r.uniform(.2, .34); p.box((x + w / 2, .26, z + .13), (w - .02, .34, .23), "q_brown", .006); x += w + .02
                else: x += .14
        return p.done(1.2, 1.)

    # ------------------------------------------------------------------ laundry, plant
    @prop
    def washer():
        p = Prop("Washer", 19); p.box((0, .48, .72), (1.05, .94, 1.36), "enamel", .02, cuts=6); p.box((0, .48, .03), (1.08, .98, .06), "dark", .004); T_ = TR(0, .955, .70) @ RX(-pi / 2); p.lathe([(.20, .02), (.24, .05), (.30, .045), (.32, .01), (.32, 0)], "chrome", T_, 40); p.lathe([(0, -.02), (.12, .0), (.20, .025)], "dark", T_, 32); p.box((.36, .985, .70), (.05, .05, .13), "chrome", .006)
        p.box((0, .955, 1.26), (.95, .02, .18), "steel", .004); [p.cyl((x, .96, 1.26), (x, .985, 1.26), .028, "dark", 18, bev=.004) for x in (-.36, -.24)]; p.cyl((.30, .96, 1.26), (.30, .975, 1.26), .055, "q_cream", 24); [p.box((x, .97, 1.26), (.05, .01, .03), c, .002) for x, c in ((-.08, "red"), (.02, "q_green"))]; return p.done(1.2, 1., [((.05, .97, .5), .28, 1)])
    @prop
    def press():
        """a steam press, 1.5 wide. The top comes down"""
        p = Prop("Press", 20); p.box((0, .45, .36), (.60, .60, .70), "q_green", .015); p.box((0, .45, .02), (.9, .8, .04), "q_iron", .006)
        def pad(z0, z1, m, M): p.lathe([(0, z0), (.36, z0), (.38, z0 + .02), (.38, z1 - .02), (.36, z1), (0, z1)], m, M @ Matrix.Scale(1.95, 4, (1, 0, 0)), 48)
        pad(.80, .86, "steel", TR(0, .62, 0)); pad(.86, .90, "cloth", TR(0, .62, 0)); M = TR(0, .20, .96) @ RX(.75) @ TR(0, .42, -.80); pad(.86, .96, "q_green", M); pad(.835, .86, "chrome", M)
        for x in (-.18, .18): p.tube([(x, .20, .60), (x, .14, 1.0), (x, .30, 1.30)], .035, "q_iron", 12, .1)
        p.tube([(-.5, .98, .70), (.5, .98, .70)], .016, "red", 12, 0); [p.box((x, .90, .70), (.03, .2, .03), "q_iron", .003) for x in (-.4, .4)]; p.tube([(.25, .1, 0), (.25, .1, 1.7), (.25, .0, 1.7)], .022, "brass", 12, .06); p.cyl((.25, .13, 1.45), (.25, .16, 1.45), .05, "q_cream", 24, bev=.004); return p.done(1.2, 1.1, [((.1, .7, .90), .36, 1)])
    @prop
    def sheets():
        """a laundry trolley, heaped"""
        p = Prop("LaundryTrolley", 21); W_, D_ = 1.0, .65; [p.castor((x, y, .14), 0, .05) for x in (-.4, .4) for y in (-.25, .25)]; p.box((0, 0, .15), (W_, D_, .03), "steel", .004); [p.tube([(x, -D_ / 2, .16), (x, -D_ / 2, .85), (x, D_ / 2, .85), (x, D_ / 2, .16)], .014, "chrome", 10, .04) for x in (-W_ / 2, W_ / 2)]; [p.tube([(-W_ / 2, y, .84), (W_ / 2, y, .84)], .012, "chrome", 10, 0) for y in (-D_ / 2, D_ / 2)]
        p.sheet(lambda u, v: (lambda a, t: V((W_ / 2 - .02 - .06 * t) * math.copysign(abs(math.cos(a)) ** .35, math.cos(a)), (D_ / 2 - .02 - .06 * t) * math.copysign(abs(math.sin(a)) ** .35, math.sin(a)), .83 - .64 * t))(u * 2 * pi, v), 64, 10, "q_green", .004)
        p.sheet(lambda u, v: V((u - .5) * .92, (v - .5) * .60, .62 + .42 * (math.sin(pi * u) * math.sin(pi * v)) ** .6 + .10 * noise.fractal(V(u * 5, v * 4, 3), 1, 2, 5)), 60, 44, "cloth", .003); p.sheet(lambda u, v: V(.30 + .22 * u + .05 * math.sin(v * 7), .20 + .14 * min(1, v * 3) + .02 * math.sin(u * 9), .90 - .62 * max(0, v - .25) + .04 * math.sin(u * 7)), 20, 30, "cloth", .003); return p.done(1., .5, [((.1, .1, .95), .3, 1), ((.4, .35, .6), .22, 1)])
    @prop
    def boiler():
        """2.0 round, 3.0 long, lying down"""
        p = Prop("Boiler", 22); M = TR(0, 0, 1.25) @ RY(pi / 2); p.lathe([(0, -1.5), (.6, -1.46), (.9, -1.32), (.95, -1.2), (.95, 1.2), (.9, 1.32), (.6, 1.46), (0, 1.5)], "q_green", M, 48); [p.lathe([(.95, z - .04), (.985, z - .03), (.985, z + .03), (.95, z + .04)], "q_iron", M, 48) for z in (-1.0, -.35, .35, 1.0)]; [p.box((x, 0, .22), (.24, 1.5, .44), "q_concrete", .01) for x in (-.9, .9)]
        p.lathe([(0, 1.46), (.26, 1.47), (.30, 1.52), (.30, 1.55), (0, 1.56)], "q_iron", M, 32); [p.cyl(tuple(M @ V(.24 * math.cos(a), .24 * math.sin(a), 1.55)), tuple(M @ V(.24 * math.cos(a), .24 * math.sin(a), 1.585)), .018, "steel", 6) for a in lin(0, 2 * pi, 11)[:-1]]; p.tube([(.3, 0, 2.18), (.3, 0, 2.9), (.3, 1.0, 2.9), (.3, 1.0, 4.0)], .09, "steel", 16, .15); p.tube([(-.6, 0, 2.18), (-.6, 0, 4.0)], .06, "brass", 14, 0); p.cyl((-.2, .0, 2.18), (-.2, 0, 2.40), .02, "brass", 10); p.lathe([(0, 0), (.09, 0), (.09, .04), (0, .04)], "q_cream", TR(-.2, .02, 2.48) @ RX(-pi / 2), 28); return p.done(1.2, 1.2)
    @prop
    def drain():
        """where the baths empty: a fat pipe out of the wall and a gate valve. The wheel is on its own: its middle goes at (0, .62, 1.10)"""
        p = Prop("DrainPipe", 23); p.tube([(-1.1, .30, 0), (-1.1, .30, .80), (1.1, .30, .80), (1.1, .30, 0)], .14, "q_green", 24, .25); [p.lathe([(.14, -.03), (.19, -.03), (.19, .03), (.14, .03)], "q_iron", TR(x, .30, .80) @ RY(pi / 2), 28) for x in (-.30, .30, -.62, .62)]; p.box((0, .30, .82), (.30, .26, .46), "q_iron", .04); p.cyl((0, .30, 1.10), (0, .60, 1.10), .022, "steel", 16); p.box((0, .36, 1.10), (.16, .16, .16), "q_iron", .02); letters(p, "BATHS", (0, .442, .82), .07, "q_cream"); p.box((0, .435, .82), (.34, .008, .12), "red", .002); return p.done(1.2, 1.3)
    @prop
    def wheel():
        """turns about y"""
        p = Prop("ValveWheel", 24); p.tube([(.19 * math.cos(a), 0, .19 * math.sin(a)) for a in lin(0, 2 * pi, 33)[:-1]], .015, "red", 12, 0, True); p.cyl((0, -.03, 0), (0, .03, 0), .04, "red", 20, bev=.004); [p.tube([(0, 0, 0), (.09 * math.cos(a), .012, .09 * math.sin(a)), (.19 * math.cos(a), 0, .19 * math.sin(a))], .010, "red", 8, .03) for a in (.3, .3 + 2 * pi / 3, .3 + 4 * pi / 3)]; return p.done(1., 1.1)

    # ------------------------------------------------------------------ dance hall, pictures, chapel, offices
    @prop
    def mirrorwall():
        """2 x 2.7 of mirror, framed. Lumen does the reflecting"""
        p = Prop("MirrorWall"); p.box((0, .012, 1.40), (1.94, .012, 2.54), "silver", 0); [p.box((x, .02, 1.40), (.06, .04, 2.70), "q_trim", .006) for x in (-.97, .97)]; [p.box((0, .02, z), (2.0, .045, .09), "q_trim", .006) for z in (.09, 2.71)]; return p.done(.35, 0)
    @prop
    def mirrorwheels():
        p = Prop("MirrorOnWheels", 25); [p.box((x, 0, .10), (.06, .70, .05), "q_wood", .008) for x in (-.62, .62)]; [p.castor((x, y, .10), 0, .035) for x in (-.62, .62) for y in (-.30, .30)]; [p.box((x, 0, .75), (.06, .06, 1.30), "q_wood", .008) for x in (-.62, .62)]; M = TR(0, 0, 1.15) @ RX(.10) @ TR(0, 0, -1.15); [p.box(tuple(M @ V(x, 0, 1.15)), (.06, .05, 1.90), "q_trim", .008, RX(.10)) for x in (-.54, .54)]; [p.box(tuple(M @ V(0, 0, z)), (1.14, .05, .06), "q_trim", .008, RX(.10)) for z in (.22, 2.08)]; p.box(tuple(M @ V(0, .004, 1.15)), (1.04, .008, 1.82), "silver", 0, RX(.10)); p.box(tuple(M @ V(0, -.012, 1.15)), (1.04, .012, 1.82), "q_brown", 0, RX(.10)); return p.done(.5, .3)
    @prop
    def mirrorball():
        """hangs 1 m down"""
        p = Prop("MirrorBall"); p.cyl((0, 0, -.72), (0, 0, 0), .006, "steel", 8); n, m = 22, 12; r = p.rng
        for j in range(m):
            t0, t1 = pi * j / m, pi * (j + 1) / m; q = max(4, int(n * math.sin((t0 + t1) / 2)))
            for i in range(q):
                if r.random() < .05: continue
                a = (i + .5) * 2 * pi / q; t = (t0 + t1) / 2; d = V(math.sin(t) * math.cos(a), math.sin(t) * math.sin(a), math.cos(t)); p.box(tuple(V(0, 0, -1.0) + d * .28), (.26 * 2 * pi * math.sin(t) / q * .94, .26 * pi / m * .94, .006), "silver", 0, d.to_track_quat("Z", "Y").to_matrix().to_4x4())
        p.lathe([(0, -1.275), (.19, -1.19), (.272, -1.0), (.19, -.81), (0, -.725)], "dark", n=20); return p.done(.3, 0)
    @prop
    def seats():
        """four cinema seats, 2.3 wide, facing +y. One won't stay up"""
        p = Prop("CinemaSeats", 26); w = .56
        for k in range(5): x = -1.12 + w * k; p.box((x, 0, .32), (.05, .42, .64), "q_iron", .012); p.box((x, .06, .65), (.07, .38, .035), "q_wood", .010); p.box((x, 0, .01), (.12, .40, .02), "q_iron", .004)
        for k in range(4):
            x = -.84 + w * k; p.cushion((x, -.20, .70), (.48, .10, .62), "q_velvet", sag=0., seed=k, seam=False) if False else p.box((x, -.21, .70), (.48, .09, .66), "q_velvet", .035, RX(.16), seg=4); p.box((x, -.262, .68), (.46, .015, .62), "q_wood", .004, RX(.16))
            if k == 2: p.box((x, .08, .44), (.47, .42, .09), "q_velvet", .03, RX(.04), seg=4)
            else: p.box((x, -.09, .60), (.47, .09, .42), "q_velvet", .03, RX(.12), seg=4)
        return p.done(1., .5)
    @prop
    def screen():
        """a picture screen 7 x 3 with its curtains, on a 40 cm step"""
        p = Prop("PictureScreen", 27); p.box((0, .7, .20), (10.6, 1.4, .40), "q_wood", .01); p.box((0, .06, 2.15), (7.0, .03, 3.0), "q_white", 0); p.box((0, .05, 2.15), (7.2, .03, 3.2), "q_black", 0)
        for s in (-1, 1): p.sheet(lambda u, v, s=s: V(s * (3.45 + 1.75 * u - .25 * math.sin(pi * v) * (1 - u)), .32 + .07 * math.sin(u * 44 + v * .6), 4.0 - 3.58 * v), 90, 10, "q_velvet", .003)
        p.sheet(lambda u, v: V(-5.2 + 10.4 * u, .46 + .05 * math.sin(u * 150), 4.12 - (.50 + .09 * abs(math.sin(u * 32))) * v), 220, 5, "q_velvet", .003); p.box((0, .4, 4.12), (10.4, .16, .06), "q_trim", .006); return p.done(1., 0)
    def arcade(name, on):
        p = Prop(name, 28); W_ = .66; O = [(0, 0), (.72, 0), (.74, .82), (.86, .92), (.84, 1.0), (.52, 1.12), (.42, 1.50), (.64, 1.60), (.62, 1.80), (0, 1.80)]
        for s in (-1, 1): b = bmesh.new(); b.faces.new([b.verts.new((s * W_ / 2, y, z)) for y, z in O]); q = bmesh.ops.extrude_face_region(b, geom=b.faces[:]); bmesh.ops.translate(b, verts=[v for v in q["geom"] if isinstance(v, bmesh.types.BMVert)], vec=(s * .02, 0, 0)); p._take(b, "q_orange", smooth=False)
        for (y0, z0), (y1, z1), m in zip(O[1:], O[2:], ("q_black", "q_black", "q_black", "q_brown", None, "q_black", "q_globe" if on else "q_cream", "q_black")):
            if m: c = V(0, (y0 + y1) / 2 - .02, (z0 + z1) / 2); a = math.atan2(y1 - y0, z1 - z0); p.box(tuple(c), (W_, .025, math.hypot(y1 - y0, z1 - z0)), m, .002, RX(-a))
        c = V(0, .455, 1.31); u = V(0, -.10, .38).normalized(); p.picture(tuple(c), (-1, 0, 0), tuple(u), .50, .36, "q_screen" if on else "dark"); p.box((0, .43, 1.31), (.64, .03, .40), "dark", .004, RX(.257))
        for x in (-.18, .10): p.cyl((x, .70, 1.06), (x, .73, 1.14), .006, "chrome", 8); p.lathe([(0, 0), (.018, .008), (.018, .022), (0, .032)], "red", TR(x, .73, 1.135), 14)
        for x in (.18, .24): p.cyl((x, .71, 1.055), (x, .72, 1.072), .014, "yellow", 14)
        p.box((0, .735, .52), (.24, .02, .30), "steel", .004); [p.box((x, .75, .58), (.012, .012, .04), "red", 0) for x in (-.05, .05)]; return p.done(1., .1)
    L["arcade_on"], L["arcade_off"] = lambda: arcade("Arcade_On", 1), lambda: arcade("Arcade_Off", 0)
    @prop
    def pew():
        p = Prop("Pew", 29); p.box((0, .02, .44), (3.4, .40, .035), "q_wood", .008); p.box((0, -.21, .68), (3.4, .03, .52), "q_wood", .006, RX(.10)); p.box((0, -.25, .96), (3.4, .07, .04), "q_wood", .010); p.box((0, -.32, .66), (3.3, .14, .02), "q_wood", .004); [p.box((x, -.02, .46), (.045, .50, .92), "q_wood", .012) for x in (-1.72, 0, 1.72)]; return p.done(1., 0)
    @prop
    def guest():
        """what the chapel is for. Somebody carved him from telegraph poles, from memory. 4.3 m"""
        p = Prop("CarvedGuest", 30); r = p.rng
        def limb(P_, R_, m="q_boards"):
            b = bmesh.new(); rings = []; n = 14
            for i, (q, w) in enumerate(zip(P_, R_)): q = V(*q); rings.append([b.verts.new(q + V(w[0] * math.cos(a) * (1 + .10 * noise.noise(V(math.cos(a) * 3, math.sin(a) * 3, q.z * 1.3))), w[1] * math.sin(a) * (1 + .10 * noise.noise(V(math.cos(a) * 3 + 5, math.sin(a) * 3, q.z * 1.3))), 0)) for a in lin(0, 2 * pi, n + 1)[:-1]])
            for A, C in zip(rings, rings[1:]): [b.faces.new((A[k], A[(k + 1) % n], C[(k + 1) % n], C[k])) for k in range(n)]
            b.faces.new(rings[0][::-1]); b.faces.new(rings[-1]); p._take(b, m)
        seg = lambda a, b, n: [tuple(V(*a).lerp(V(*b), t)) for t in lin(0, 1, n)]
        for s in (-1, 1): limb(seg((s * .09, 0, .30), (s * .10, 0, 2.05), 9), [(.075 + .02 * math.sin(k), .08) for k in range(9)]); limb(seg((s * .24, 0, 3.72), (s * .30, .05, 2.55), 7) + seg((s * .30, .05, 2.45), (s * .27, .12, 1.35), 7), [(.05, .055)] * 7 + [(.042, .045)] * 7); [limb(seg((s * (.27 + .018 * (k - 1.5)), .12 + .01 * k, 1.36), (s * (.27 + .05 * (k - 1.5)), .15 + .012 * k, .98 - .05 * (k % 2)), 5), [(.012, .012)] * 4 + [(.004, .004)]) for k in range(4)]
        limb(seg((0, 0, 2.0), (0, 0, 3.78), 12), [(.16 + .05 * t, .10 + .02 * t) for t in lin(0, 1, 11)] + [(.12, .09)]); limb(seg((0, 0, 3.75), (0, .02, 4.0), 3), [(.05, .05)] * 3); limb(seg((0, .02, 3.95), (0, .03, 4.32), 7), [(.05, .05), (.075, .08), (.088, .095), (.09, .10), (.085, .095), (.065, .07), (.03, .03)])
        p.box((0, 0, .15), (1.3, .9, .30), "q_wood", .012)
        for k in range(30): a, z = r.uniform(0, 6.28), r.uniform(2.1, 3.7); q = .175 + .02 * r.random(); p.cyl((q * math.cos(a) * 1.05, q * .62 * math.sin(a), z), (q * 1.3 * math.cos(a), q * .85 * math.sin(a), z + .01), .004, "steel", 6); p.box((q * 1.18 * math.cos(a), q * .80 * math.sin(a) , z - .05), (.09, .002, .12), "paper", 0, RZ(a + pi / 2))          # notes nailed to him: names
        return p.done(1.3, .5, [((0, .1, .3), .5, 1), ((.28, .14, 1.1), .3, 1), ((-.28, .14, 1.1), .3, 1)])
    @prop
    def candles():
        p = Prop("Candles", 31); r = p.rng
        for k in range(17): x, y, h, q = r.gauss(0, .22), r.gauss(0, .16), r.uniform(.04, .26), r.uniform(.018, .034); p.lathe([(0, 0), (q * 1.8, 0), (q * 1.3, .012), (q, .03), (q * .96, h - .01), (q * .8, h), (q * .4, h - .006), (0, h - .008)], "q_wax", TR(x, y, 0), 16); p.cyl((x, y, h - .008), (x, y, h + .010), .0014, "dark", 5); (r.random() < .75) and p.lathe([(0, h + .004), (.0055, h + .012), (.0065, h + .020), (.0035, h + .036), (0, h + .050)], "q_flame", TR(x, y, 0), 10)
        return p.done(.2, 0)
    @prop
    def cabinetfile():
        p = Prop("FilingCabinet", 32); p.box((0, .30, .66), (.47, .60, 1.32), "q_green", .010)
        for k in range(4): z = .19 + .315 * k; o = .28 if k == 2 else 0; p.box((0, .605 + o, z), (.43, .02, .29), "q_green", .006); p.box((0, .625 + o, z + .04), (.14, .025, .02), "chrome", .004); p.box((0, .618 + o, z + .09), (.10, .006, .04), "paper", 0); o and (p.box((0, .45 + o / 2, z - .12), (.41, .30, .01), "steel", 0), [p.box((0, .62 + q * .028, z - .02 + p.rng.uniform(-.02, .02)), (.37, .004, .22), "paper", 0, RX(p.rng.uniform(-.15, .15))) for q in range(9)])
        return p.done(1.1, 1.)
    @prop
    def desk():
        p = Prop("Desk", 33); p.box((0, 0, .74), (1.5, .75, .035), "q_wood", .008); [p.box((x, 0, .37), (.38, .68, .70), "q_wood", .006) for x in (-.53, .53)]; [p.box((x, -.345, z), (.33, .012, .19), "q_wood", .004) for x in (-.53, .53) for z in (.17, .38, .59)]; r = p.rng; [p.box((r.uniform(-.6, .4), r.uniform(-.25, .25), .760 + .0012 * k), (.21, .297, .0012), "paper", 0, RZ(r.uniform(-1, 1))) for k in range(14)]
        p.box((.42, .05, .80), (.34, .30, .08), "q_cream", .02); p.box((.42, -.03, .845), (.28, .12, .02), "dark", .004); p.tube([(.30, .10, .87), (.54, .10, .87)], .020, "dark", 10, 0); p.cyl((-.52, .2, .757), (-.52, .2, .775), .075, "q_brown", 20); p.tube([(-.52, .2, .77), (-.52, .22, 1.12), (-.40, .10, 1.20)], .010, "brass", 10, .06); p.lathe([(.03, .02), (.05, 0), (.085, -.07), (.08, -.07), (.04, 0)], "q_green", TR(-.40, .10, 1.21), 20); return p.done(1., 0, [((.0, -.1, .76), .2, .8)])
    @prop
    def console():
        """the tannoy: a desk of switches, a microphone, and a hundred wires going up through the ceiling"""
        p = Prop("TannoyConsole", 34); r = p.rng; p.box((0, .42, .38), (2.6, .80, .76), "q_green", .012); p.box((0, .28, .95), (2.6, .30, .46), "q_green", .012, RX(.25)); 
        for i in range(26):
            for j in range(3): p.cyl((-1.2 + .096 * i, .455 - .03 * j, .84 + .10 * j), (-1.2 + .096 * i, .485 - .03 * j, .85 + .10 * j), .012, r.choice(["red", "q_cream", "dark", "q_cream"]), 10)
        for x in (-.8, .8): p.cyl((x, .32, 1.13), (x, .35, 1.14), .07, "q_cream", 24)
        p.cyl((0, .62, .76), (0, .62, .785), .07, "dark", 22); p.tube([(0, .62, .78), (0, .60, 1.05), (0, .66, 1.12)], .009, "chrome", 10, .08); p.lathe([(0, 0), (.022, .005), (.03, .04), (.028, .09), (0, .11)], "chrome", TR(0, .655, 1.11) @ RX(-1.), 18)
        for k in range(70):
            x = r.gauss(0, .55); x = max(-1.2, min(1.2, x)); e = V(r.gauss(0, .10), .12 + abs(r.gauss(0, .05)), 3.0); m = V(x * .55 + r.uniform(-.1, .1), .16 + r.uniform(0, .25), 1.7 + r.uniform(-.2, .3)); p.tube([(x, .20, 1.16), tuple(m), tuple(e)], r.uniform(.004, .009), r.choice(["dark", "dark", "q_brown", "red"]), 5, .4)
        return p.done(1.1, .7, [((0, .6, .8), .2, .8)])
    @prop
    def armchair():
        p = Prop("Armchair", 35); p.box((0, 0, .22), (.80, .78, .20), "q_orange", .05, seg=4); p.cushion((0, .06, .40), (.54, .58, .17), "q_orange", sag=.05, seed=4); p.box((0, -.30, .62), (.78, .20, .66), "q_orange", .07, RX(.16), seg=5); [p.box((x, .02, .42), (.15, .74, .42), "q_orange", .055, seg=4) for x in (-.35, .35)]; [p.cyl((x, y, 0), (x, y, .13), .02, "q_wood", 10) for x in (-.33, .33) for y in (-.3, .3)]; return p.done(1.1, 0, [((0, -.15, .75), .2, .8)])
    @prop
    def dressing_table():
        p = Prop("DressingTable", 36); p.box((0, .25, .74), (1.3, .48, .03), "q_cream", .006); [p.box((x, .24, .37), (.32, .44, .72), "q_cream", .006) for x in (-.48, .48)]; p.box((0, .03, 1.32), (1.2, .04, .96), "q_cream", .008); p.box((0, .053, 1.32), (.98, .008, .74), "silver", 0)
        for k in range(7): [p.lathe([(0, 0), (.026, .008), (.034, .03), (.02, .055), (0, .06)], "q_globe" if (k + j) % 3 else "dark", TR(-.545 + .182 * k, .05, z) @ RX(-pi / 2), 14) for j, z in enumerate((.90, 1.75))]
        r = p.rng; [p.cyl((x, r.uniform(.2, .4), .755), (x, .3, .755 + r.uniform(.05, .14)), r.uniform(.014, .03), r.choice(["q_orange", "brass", "q_cream", "red"]), 14) for x in (-.5, -.38, -.2, .15, .3, .48)]; return p.done(1., 0)

    # ------------------------------------------------------------------ washrooms, baths
    def cubicle(name, ajar):
        """1.0 x 1.6, back wall at y = 0. Walls 2 m, on legs. ajar: how far the door's open"""
        p = Prop(name, 37); [p.box((x, .80, 1.10), (.025, 1.60, 1.80), "q_orange", .004, cuts=5) for x in (-.5, .5)]; [p.box((x, 1.60, 1.05), (.10, .03, 2.0), "q_cream", .004) for x in (-.45, .45)]; p.box((0, 1.60, 2.02), (1.0, .035, .06), "q_cream", .004); [p.cyl((x, 1.58, 0), (x, 1.58, .2), .02, "chrome", 12) for x in (-.47, .47)]
        M = TR(-.39, 1.60, 0) @ RZ(-ajar); p.box(tuple(M @ V(.39, 0, 1.05)), (.77, .025, 1.75), "q_orange", .004, RZ(-ajar), cuts=5); p.box(tuple(M @ V(.70, .018, 1.05)), (.05, .015, .08), "chrome", .003, RZ(-ajar)); T_ = TR(0, .42, 0) @ Matrix.Scale(1.25, 4, (0, 1, 0))
        p.lathe([(0, .02), (.11, .0), (.12, .10), (.10, .20), (.17, .36), (.185, .395), (.15, .40), (.12, .33), (.05, .22), (0, .21)], "enamel", T_, 32); p.lathe([(.12, .402), (.19, .402), (.195, .42), (.125, .42)], "q_wood", T_, 32); p.box((0, .10, 1.72), (.46, .18, .30), "enamel", .03); p.tube([(0, .10, 1.58), (0, .10, .42), (0, .20, .36)], .02, "tinplate", 12, .05); p.tube([(.19, .10, 1.70), (.19, .14, 1.68), (.19, .14, 1.05)], .003, "brass", 6, .01); p.cyl((.19, .14, 1.0), (.19, .14, 1.07), .014, "q_wood", 12)
        for y, c in ((.62, "red"), (.84, "purple")): p.lathe([(.02, -.05), (.055, -.05), (.055, .05), (.02, .05)], c, TR(-.42, y, .72) @ RY(0) @ RX(pi / 2), 22)                       # two rolls. Red or blue
        return p.done(1.2, .6, [((-.4, .62, .6), .22, 1)] if ajar else ())
    L["cubicle"], L["cubicle_open"] = lambda: cubicle("Cubicle", 0.), lambda: cubicle("Cubicle_Open", 1.0)
    @prop
    def lockers():
        """four, 1.2 x .5 x 1.8. One's been opened from inside"""
        p = Prop("Lockers", 38)
        for k in range(4):
            x = -.45 + .30 * k; [p.box((x + s * .147, .25, .95), (.006, .50, 1.70), "q_green", .001) for s in (-1, 1)]; p.box((x, .005, .95), (.30, .01, 1.70), "q_green", 0); [p.box((x, .25, z), (.30, .50, .01), "q_green", 0) for z in (.10, 1.50, 1.80)]; a = 1.2 if k == 2 else 0; M = TR(x - .145, .50, 0) @ RZ(a); p.box(tuple(M @ V(.145, .008, .95)), (.285, .016, 1.66), "q_green", .003, RZ(a), cuts=4); [p.box(tuple(M @ V(.145, .017, z)), (.16, .004, .012), "dark", 0, RZ(a)) for z in (1.55, 1.59, 1.63, .28, .32)]; p.box(tuple(M @ V(.25, .02, 1.0)), (.02, .02, .09), "chrome", .003, RZ(a))
        p.box((0, .25, .05), (1.18, .44, .10), "dark", 0); return p.done(1.1, 1.3)
    @prop
    def hookbench():
        """a changing bench 2 m, wall at y = 0, with pegs"""
        p = Prop("HookBench", 39); [p.box((0, .12 + .11 * k, .44), (2.0, .09, .03), "q_wood", .006) for k in range(4)]; [p.tube([(x, .06, .42), (x, .06, 0)], .016, "chrome", 10, 0) for x in (-.9, .9)]; [p.tube([(x, .46, .42), (x, .46, 0)], .016, "chrome", 10, 0) for x in (-.9, .9)]; p.box((0, .015, 1.65), (2.0, .03, .12), "q_wood", .006); [p.tube([(x, .03, 1.65), (x, .10, 1.63), (x, .11, 1.70)], .006, "chrome", 8, .02) for x in lin(-.88, .88, 8)]
        p.sheet(lambda u, v: V(-.13 + (u - .5) * .30 * (.35 + v), .09 + .03 * math.sin(u * 12 + v * 2), 1.68 - .75 * v), 24, 16, "q_quilt", .003); p.sheet(lambda u, v: V(.63 + (u - .5) * .34 * (.3 + v), .09 + .03 * math.sin(u * 10 + v), 1.68 - .6 * v), 24, 16, "cloth", .003); return p.done(1.1, .6)
    @prop
    def ladder():
        """into the baths: the edge at y = 0, water on +y"""
        p = Prop("PoolLadder", 40); [p.tube([(x, -.45, 0), (x, -.45, .75), (x, .06, .80), (x, .10, .0), (x, .10, -1.35)], .019, "chrome", 14, .16) for x in (-.24, .24)]; [p.box((0, .10, z), (.46, .08, .02), "chrome", .004) for z in (-.25, -.55, -.85, -1.15)]; return p.done(1., .8)
    @prop
    def chairlife():
        """the lifeguard's chair: 1.9 to the seat"""
        p = Prop("LifeguardChair", 41); [p.tube([(x, y * 1.6, 0), (x * .7, y, 1.9)], .02, "q_white", 12, 0) for x in (-.42, .42) for y in (-.32, .32)]; [p.tube([(-.42 + .12 * z / 1.9, .51 - .19 * z / 1.9, z), (.42 - .12 * z / 1.9, .51 - .19 * z / 1.9, z)], .016, "q_white", 10, 0) for z in (.35, .72, 1.1, 1.48)]; p.box((0, 0, 1.92), (.60, .58, .03), "q_wood", .008); [p.box((0, -.28, z), (.60, .025, .10), "q_wood", .006) for z in (2.12, 2.28)]; [p.tube([(x, -.28, 1.9), (x, -.30, 2.35)], .016, "q_white", 10, 0) for x in (-.27, .27)]; return p.done(1.1, 1.)

    # ------------------------------------------------------------------ the card, and what's written up
    @prop
    def clock():
        """the machine that does your card. Wall at y = 0; its slot is at (0, .19, -.10). z = 0 is its middle"""
        p = Prop("PunchClock", 42); p.box((0, .085, 0), (.30, .17, .46), "q_iron", .015); p.box((0, .172, -.09), (.26, .012, .24), "q_orange", .006); p.cyl((0, .16, .12), (0, .185, .12), .088, "brass", 36, bev=.003); p.cyl((0, .185, .12), (0, .188, .12), .078, "q_cream", 36); [p.box((.066 * math.sin(a), .189, .12 + .066 * math.cos(a)), (.004, .002, .014), "dark", 0, RY(a)) for a in lin(0, 2 * pi, 13)[:-1]]; p.box((-.012, .190, .145), (.005, .002, .056), "dark", 0, RY(-.45)); p.box((.018, .190, .128), (.006, .002, .040), "dark", 0, RY(1.2))
        p.box((0, .185, -.06), (.13, .02, .035), "chrome", .004); p.box((0, .196, -.06), (.10, .006, .008), "dark", 0); p.box((.17, .12, -.05), (.05, .03, .03), "chrome", .004); p.tube([(.18, .12, -.05), (.20, .16, -.16), (.20, .17, -.24)], .010, "chrome", 10, .05); p.lathe([(0, 0), (.02, .008), (.02, .03), (0, .04)], "red", TR(.20, .17, -.27), 14); letters(p, "CARD", (0, .179, -.15), .034, "q_cream"); return p.done(.9, .8)
    @prop
    def card():
        """what you carry: 9 x 15 cm, lying flat"""
        p = Prop("Card", 43); p.box((0, 0, .0006), (.09, .15, .0012), "q_cream", 0); p.box((0, .055, .0014), (.075, .022, .0004), "red", 0); [letters(p, t, (0, .018 - .032 * k, .0013), .011, "dark", up=(0, 1, 0), face=(0, 0, 1), depth=.0003) for k, t in enumerate(("BATH", "DINNER", "BED"))]; [p.box((0, .006 - .032 * k, .0013), (.07, .0008, .0003), "dark", 0) for k in range(3)]; letters(p, "19", (0, .055, .0017), .015, "q_cream", up=(0, 1, 0), face=(0, 0, 1), depth=.0003); return p.done(.3, 0)
    for k in range(8):
        def note(k=k): p = Prop("Notice_%d" % k); p.box((0, .008, 0), (.56, .016, .56), "q_trim", .004); p.picture((0, .0175, 0), (-1, 0, 0), (0, 0, 1), .50, .50, "q_signs", NOTE(k)); return p.done(.6, 0)
        L["note_%d" % k] = note
    @prop
    def register():
        """the visitors' book in the chapel, open on its stand. Read it from -y"""
        p = Prop("Register", 45); p.box((0, 0, .02), (.46, .40, .04), "q_wood", .008); p.box((0, 0, .47), (.10, .10, .88), "q_wood", .012); p.box((0, 0, .925), (.60, .44, .03), "q_wood", .010); p.box((0, 0, .945), (.47, .325, .010), "q_velvet", .004)
        for s in (-1, 1): p.sheet(lambda u, v, s=s: V(s * .225 * u, (v - .5) * .30, .952 + .020 * math.sin(pi * min(1, u * 1.15 + .02)) ** .6 * (1 - .55 * u)), 16, 4, "q_cream", .003)
        for k, t in enumerate(("Ada Pell", "Wilf Marsh", "Joan Tully", "Ted Rusk")): letters(p, t, (.118, .062 - .040 * k, .9715), .021, "dark", up=(0, 1, 0), face=(0, 0, 1), depth=.0006); p.box((.118, .050 - .040 * k, .9695), (.17, .0008, .0004), "q_brown", 0)
        letters(p, "Here tonight", (.118, .112, .9712), .014, "q_brown", up=(0, 1, 0), face=(0, 0, 1), depth=.0006); p.box((.02, -.02, .9735), (.012, .30, .0008), "red", 0); p.tube([(.28, .10, .945), (.20, -.09, .952)], .004, "q_black", 8, 0); return p.done(.8, 0)
    @prop
    def boxes():
        p = Prop("Boxes", 44); r = p.rng
        for x, y, z, w, d, h in ((0, 0, 0, .55, .42, .38), (.5, .05, 0, .40, .44, .30), (.06, .03, .38, .42, .36, .28), (-.48, .10, 0, .34, .40, .24)): p.box((x, y, z + h / 2), (w, d, h), "q_brown", .006, RZ(r.uniform(-.2, .2))); p.box((x, y, z + h + .001), (w * .9, .05, .001), "paper", 0, RZ(r.uniform(-.1, .1)))
        return p.done(1.2, 0)
    return L
