"""farm_props.py - what's in the farm. Same rules as quarters_props.py: metres, origin on the floor, one mesh, slots. Against a wall: wall at y = 0, facing +y. Hung things: origin where they hang from."""
import math, os, random
import numpy as np
import bpy, bmesh
from mathutils import Vector, Matrix, noise
pi = math.pi
GROWN = os.environ.get("AH_GROWN", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Saved", "dev", "grown"))        # farm_growths.py's

def make(B):
    Base, lin = B.Prop, B.lin
    V = lambda *a: Vector(a); RZ = lambda a: Matrix.Rotation(a, 4, "Z"); RX = lambda a: Matrix.Rotation(a, 4, "X"); RY = lambda a: Matrix.Rotation(a, 4, "Y"); TR = lambda *a: Matrix.Translation(a)
    class Prop(Base):
        def __init__(s, name, seed=0): super().__init__("SM_AH_F_" + name, seed); s.pics = []
        def picture(s, c, r, u, w, h, slot, rect=(0, 0, 1, 1), n=1):
            c, r, u = Vector(c), Vector(r).normalized(), Vector(u).normalized(); b = bmesh.new(); G = [[b.verts.new(c + r * ((i / n - .5) * w) + u * ((j / n - .5) * h)) for j in range(n + 1)] for i in range(n + 1)]
            for i in range(n):
                for j in range(n): b.faces.new((G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1]))
            s._take(b, slot, smooth=False); s.pics.append((c, r, u, w, h, B.SLOTS.index(slot), rect))
        def grown(s, name, M=None, slots=("f_skin", "f_flesh", "f_muslin", "f_bone"), keep=1.):
            z = np.load(os.path.join(GROWN, name + ".npz")); b = bmesh.new(); vs = [b.verts.new(v) for v in z["V"].tolist()]
            for f in z["F"].tolist(): b.faces.new([vs[i] for i in f])
            me = bpy.data.meshes.new("g"); b.to_mesh(me); b.free(); mat = z["M"][z["F"][:, 0]].astype(np.int32); me.polygons.foreach_set("material_index", mat); ob = bpy.data.objects.new("g", me); bpy.context.collection.objects.link(ob)
            for i in range(4): me.materials.append(bpy.data.materials.get("g%d" % i) or bpy.data.materials.new("g%d" % i))
            if keep < 1: d = ob.modifiers.new("d", "DECIMATE"); d.ratio = keep; bpy.context.view_layer.objects.active = ob; bpy.ops.object.modifier_apply(modifier="d")
            for k in range(4):
                b = bmesh.new(); b.from_mesh(ob.data); bmesh.ops.delete(b, geom=[f for f in b.faces if f.material_index != k], context="FACES")
                if len(b.faces): s._take(b, slots[k], M)
                else: b.free()
            bpy.data.objects.remove(ob)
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
    L = {}
    def prop(f): L[f.__name__] = f; return f
    PLATE = lambda k: ((k % 2) / 2, 1 - (k // 2 + 1) / 8, (k % 2 + 1) / 2, 1 - (k // 2) / 8)

    # ------------------------------------------------------------------ growing
    @prop
    def rack():
        """2 x .9, soil at .86"""
        p = Prop("Rack", 1); [p.box((x, y, .33), (.05, .05, .66), "steel", .004) for x in (-.94, .94) for y in (-.38, .38)]; [p.cyl((x, y, 0), (x, y, .02), .045, "rubber", 14) for x in (-.94, .94) for y in (-.38, .38)]; [p.box((0, y, .16), (1.86, .03, .04), "steel", .003) for y in (-.38, .38)]; p.box((0, 0, .18), (1.86, .72, .012), "f_grate", 0)
        for y in (-.44, .44): p.box((0, y, .78), (2.0, .022, .26), "f_plastic", .006)
        for x in (-.989, .989): p.box((x, 0, .78), (.022, .88, .26), "f_plastic", .006)
        p.box((0, 0, .66), (1.98, .88, .02), "f_plastic", .004)
        def soil(u, v): x, y = (u - .5) * 1.95, (v - .5) * .85; return V(x, y, .855 + .030 * noise.fractal(V(x * 4, y * 4, 1), 1, 2, 4))
        p.sheet(soil, 36, 16, "f_soil", .004); p.tube([(-1.0, -.30, .60), (-.8, -.30, .60), (.8, -.30, .60), (1.0, -.30, .60)], .022, "f_plastic", 12, .02); p.tube([(-1.0, .28, .58), (1.0, .28, .58)], .030, "rubber", 12, 0)
        for x in (-.7, -.23, .23, .7): p.tube([(x, .28, .60), (x, .40, .64), (x, .47, .80), (x, .44, .94), (x, .32, .90)], .006, "bagblood", 8, .05)
        return p.done(1.1, .6, [((.3, .45, .7), .4, .8), ((-.7, -.45, .75), .3, .7)])
    def lamp(name, on):
        """2 m, hangs 3.5 m down"""
        p = Prop(name, 2); [p.cyl((x, 0, -3.42), (x, 0, 0), .004, "steel", 6) for x in (-.8, .8)]; p.tube([(.1, 0, 0), (.1, 0, -3.2), (.02, 0, -3.42)], .008, "rubber", 8, .1); p.box((0, 0, -3.46), (2.0, .20, .05), "f_plastic", .008); [p.box((0, y, -3.50), (1.98, .012, .06), "steel", .003, RX(-.5 * (1 if y > 0 else -1))) for y in (-.115, .115)]
        for y in (-.045, .045): p.cyl((-.95, y, -3.505), (.95, y, -3.505), .017, "f_lamp" if on else "f_dead", 14); [p.cyl((x, y, -3.505), (x + .03 * (1 if x > 0 else -1), y, -3.505), .019, "tinplate", 12) for x in (-.95, .95)]
        return p.done(.8, .5)
    L["lampbar"], L["lampbar_dead"] = lambda: lamp("LampBar", True), lambda: lamp("LampBar_Dead", False)
    def frame(name, seed, torn=False):
        """a skin, 2 x 2.3, on a frame that stands up. Both sides"""
        p = Prop(name, seed); r = random.Random(seed); [p.cyl((x, 0, .02), (x, 0, 2.42), .021, "steel", 14) for x in (-1.06, 1.06)]; [p.cyl((-1.06, 0, z), (1.06, 0, z), .018, "steel", 14) for z in (.10, 2.40)]; [p.box((x, 0, .02), (.06, .62, .04), "steel", .005) for x in (-1.06, 1.06)]; W, H = 1.86, 2.06; c = V(0, 0, 1.25)
        def edge(t):                                                                      # pulled in between the laces
            n = 44; k = t * n; i = int(k) % n; f = k - int(k); per = [(-W / 2 + W * j / 12, -H / 2) for j in range(12)] + [(W / 2, -H / 2 + H * j / 10) for j in range(10)] + [(W / 2 - W * j / 12, H / 2) for j in range(12)] + [(-W / 2, H / 2 - H * j / 10) for j in range(10)]; a, b = per[i], per[(i + 1) % n]; q = V((a[0] + (b[0] - a[0]) * f), 0, a[1] + (b[1] - a[1]) * f); return q * (1 - .085 * math.sin(pi * f)), i, f, per
        per = edge(0)[3]
        for sg in (-1, 1):
            b = bmesh.new(); N = 176; rings = []
            for k in range(9):
                s_ = 1 - (k / 8) ** 1.3; ring = []
                for i in range(N): e = edge(i / N)[0] * s_; bow = .05 * (1 - (e.x / W * 2) ** 2) * (1 - (e.z / H * 2) ** 2) + .012 * noise.noise(V(e.x * 5, seed, e.z * 5)); ring.append(b.verts.new(c + V(e.x, bow + sg * .0016, e.z)))
                rings.append(ring)
            for A_, B_ in zip(rings, rings[1:]):
                for i in range(N):
                    q = (A_[i], A_[(i + 1) % N], B_[(i + 1) % N], B_[i])
                    if torn and (math.hypot((A_[i].co.x - .25) * 1.3, A_[i].co.z - .95) < .34 + .10 * noise.noise(V(A_[i].co.x * 9, 0, A_[i].co.z * 9))): continue
                    try: b.faces.new(q if sg < 0 else q[::-1])
                    except ValueError: pass
            bmesh.ops.remove_doubles(b, verts=b.verts, dist=1e-5); p._take(b, "f_sheet")
        p.pics.append((c, V(1, 0, 0), V(0, 0, 1), W * 1.02, H * 1.02, B.SLOTS.index("f_sheet"), (0, 0, 1, 1)))
        for i, (x, z) in enumerate(per):
            tx = max(-1.06, min(1.06, x * 1.16)) if abs(x) > W / 2 - .01 else x; tz = (z / H * 2) * 1.15 if abs(z) > H / 2 - .01 else z; p.cyl((x * .985, 0, 1.25 + z * .985), (tx, 0, 1.25 + tz), .0032, "f_gut", 6)
            p.cyl((x * .985, -.006, 1.25 + z * .985), (x * .985, .006, 1.25 + z * .985), .008, "steel", 10)
        return p.done_flat(.8)
    def done_flat(s, g):                                                                   # the sheet's bowed: its picture's looser than done() allows
        pics, s.pics = s.pics, []; ob = Base.done(s, g, .4, [((0, 0, .1), .5, .7)]); me = ob.data; L_ = me.uv_layers[0].data; c, r, u, w, h, m, _ = pics[0]
        for f in me.polygons:
            if f.material_index == m:
                for li in f.loop_indices: e = me.vertices[me.loops[li].vertex_index].co - c; L_[li].uv = (e.dot(r) / w + .5, e.dot(u) / h + .5)
        return ob
    Prop.done_flat = done_flat
    L["skinframe"], L["skinframe_b"], L["skinframe_torn"] = lambda: frame("SkinFrame", 3), lambda: frame("SkinFrame_B", 4), lambda: frame("SkinFrame_Torn", 5, True)
    for kind, n in (("hand_reach", 4), ("hand_limp", 2), ("hand_bud", 2), ("hearts", 3), ("ears", 3)):
        for k in range(n):
            def g(kind=kind, k=k): p = Prop("G_%s_%d" % (kind, k), 9); p.grown("%s_%d" % (kind, k), keep=.42 if kind.startswith("hand") else .3); return p.done(.35, 0)
            L["g_%s_%d" % (kind, k)] = g
    for k in range(2):
        def c_(k=k):
            p = Prop("Carcass_%d" % k, 10); p.grown("carcass_%d" % k, TR(0, 0, -.22), keep=.5); p.tube([(0, 0, -.02), (.035, 0, -.03), (.045, 0, -.08), (0, 0, -.13), (-.045, 0, -.18), (-.03, 0, -.24), (.02, 0, -.235)], .008, "steel", 10, .03); return p.done(.7, 0, [((0, 0, -1.5), .5, 1)])
        L["carcass_%d" % k] = c_
        def r_(k=k): p = Prop("Root_%d" % k, 11); p.grown("root_%d" % k, keep=.35); return p.done(.8, 0)
        L["root_%d" % k] = r_
    @prop
    def treebed():
        """the Orchard's: 11 m across, a kerb and a mound. Origin in the middle"""
        p = Prop("TreeBed", 12); p.lathe([(5.55, 0), (5.55, .52), (5.50, .56), (5.10, .56), (5.06, .52), (5.06, .10)], "q_concrete", None, 96); b = bmesh.new(); R = 26; N = 96; rings = []
        for k in range(R + 1):
            q = 5.08 * k / R; rings.append([b.verts.new((q * math.cos(a), q * math.sin(a), .40 + .55 * math.exp(-(q / 2.6) ** 2) + .09 * noise.fractal(V(q * math.cos(a) * .9, q * math.sin(a) * .9, 2), 1, 2, 5) * (1 if k < R else 0))) for a in (2 * pi * i / N for i in range(N))])
        for A_, B_ in zip(rings, rings[1:]):
            for i in range(N): b.faces.new((A_[i], B_[i], B_[(i + 1) % N], A_[(i + 1) % N]))
        bmesh.ops.remove_doubles(b, verts=b.verts, dist=1e-4); p._take(b, "f_soil"); [p.tube([(5.3 * math.cos(a), 5.3 * math.sin(a), .55), (5.3 * math.cos(a), 5.3 * math.sin(a), .75), (4.4 * math.cos(a), 4.4 * math.sin(a), .85), (3.6 * math.cos(a), 3.6 * math.sin(a), .55)], .035, "bagblood", 12, .15) for a in lin(.3, .3 + 2 * pi * 11 / 12, 12)]
        return p.done(1.1, .3, [((0, -5.3, .5), 1.2, .9), ((3.6, 3.8, .5), 1., .8)])
    @prop
    def lampring():
        """over the tree. 9 m across, hangs 1.6 m down"""
        p = Prop("LampRing", 13); r = 4.4
        for q, z, w, h, m in ((r, -1.55, .34, .10, "f_plastic"), ):
            for k in range(48): a, b = 2 * pi * k / 48, 2 * pi * (k + 1) / 48; c = V(q * math.cos((a + b) / 2), q * math.sin((a + b) / 2), z); p.box(tuple(c), (q * 2 * pi / 48 + .01, w, h), m, .004, RZ((a + b) / 2 + pi / 2))
        for o in (-.08, .08): p.tube([((r + o) * math.cos(a), (r + o) * math.sin(a), -1.62) for a in lin(0, 2 * pi, 97)[:-1]], .026, "f_lamp", 10, 0, True)
        for k in range(8): a = 2 * pi * k / 8; p.cyl((r * math.cos(a), r * math.sin(a), -1.5), (r * math.cos(a) * .8, r * math.sin(a) * .8, 0), .008, "steel", 8)
        for k in range(4): a = pi * k / 4 + .2; p.cyl((-r * math.cos(a), -r * math.sin(a), -1.52), (r * math.cos(a), r * math.sin(a), -1.52), .022, "steel", 10)
        return p.done(.7, .6)

    # ------------------------------------------------------------------ switches, pipes, fire and cold
    @prop
    def breaker():
        """.8 x 1.5, back to the wall, .5 up. The lever's its own"""
        p = Prop("Breaker", 14); p.box((0, .14, 1.20), (.80, .28, 1.40), "q_green", .008); p.box((0, .285, 1.20), (.72, .012, 1.30), "q_green", .004); [p.cyl((-.37, .28, z), (-.37, .31, z), .014, "steel", 10) for z in (.7, 1.7)]; p.box((0, .295, 1.12), (.26, .02, .56), "f_hazard", .004); p.box((0, .30, 1.12), (.05, .03, .44), "dark", .003); [p.cyl((x, .29, 1.72), (x, .312, 1.72), .024, m, 16, bev=.004) for x, m in ((-.2, "red"), (0, "yellow"), (.2, "purple"))]; p.box((.24, .292, 1.45), (.16, .01, .12), "paper", 0)
        for x in (-.28, -.1, .1, .28): p.tube([(x, .14, 1.88), (x, .14, 3.1)], .022, "steel", 12, 0)
        return p.done(1.1, .8)
    @prop
    def breakerlever():
        """turns about its origin (x). Up is on"""
        p = Prop("BreakerLever", 15); p.cyl((-.05, 0, 0), (.05, 0, 0), .035, "steel", 18, bev=.004); p.box((0, .03, .13), (.03, .022, .26), "steel", .004); p.cyl((-.09, .035, .27), (.09, .035, .27), .021, "red", 18, bev=.006); return p.done(.7, .5)
    @prop
    def tank():
        """2.2 across, 3.6 high. You can see how full it is"""
        p = Prop("Tank", 16); p.lathe([(0, .55), (.35, .42), (1.05, .72), (1.10, .80), (1.10, 3.10), (1.05, 3.18), (.5, 3.40), (0, 3.44)], "enamel", None, 56); [p.lathe([(1.10, z), (1.135, z + .01), (1.135, z + .07), (1.10, z + .08)], "steel", None, 56) for z in (.85, 1.95, 3.0)]; [p.cyl((.85 * math.cos(a), .85 * math.sin(a), 0), (.85 * math.cos(a), .85 * math.sin(a), .75), .05, "steel", 14) for a in lin(pi / 4, pi / 4 + 1.5 * pi, 4)]
        p.box((0, 1.115, 1.95), (.16, .06, 1.7), "steel", .01); p.box((0, 1.147, 1.95), (.09, .012, 1.56), "bagblood", .003); p.box((0, 1.156, 1.95), (.10, .006, 1.58), "glass", .002); [p.box((.07, 1.15, z), (.03, .01, .006), "dark", 0) for z in lin(1.25, 2.65, 15)]; p.tube([(0, 0, .5), (0, 0, .22), (0, .9, .22), (0, 1.5, .22)], .06, "steel", 16, .14); p.lathe([(.06, -.012), (.10, -.012), (.10, .012), (.06, .012)], "steel", TR(0, 1.3, .22) @ RX(pi / 2), 20); p.lathe([(.085, -.01), (.10, 0), (.085, .01)], "red", TR(0, 1.2, .46), 24); p.cyl((0, 1.2, .22), (0, 1.2, .46), .014, "steel", 10)
        p.tube([(.5, 0, 3.36), (.5, 0, 4.2)], .05, "steel", 14, 0); return p.done(1., .9, [((0, 1.3, .3), .6, 1), ((.6, .9, 1.), .5, .8)])
    @prop
    def cryotank():
        """white, upright, 1.5 across, 3.4 high"""
        p = Prop("CryoTank", 17); p.lathe([(0, .42), (.62, .46), (.74, .60), (.75, .70), (.75, 3.0), (.70, 3.14), (.4, 3.28), (0, 3.32)], "f_plastic", None, 52); [p.cyl((.6 * math.cos(a), .6 * math.sin(a), 0), (.6 * math.cos(a), .6 * math.sin(a), .6), .045, "steel", 14) for a in (.5, 2.6, 4.7)]; p.box((0, .80, 1.0), (.5, .16, .6), "steel", .01); [p.cyl((x, .88, 1.15), (x, .90, 1.15), .05, "f_plastic", 24, bev=.005) for x in (-.12, .12)]; [p.cyl((x, .895, 1.15), (x + .02, .905, 1.18), .004, "red", 6) for x in (-.12, .12)]
        p.lathe([(.756, 1.9), (.757, 1.9), (.757, 2.2), (.756, 2.2)], "f_hazard", None, 52); p.tube([(0, .85, .75), (0, 1.0, .5), (0, 1.0, .16), (.0, 1.6, .16)], .04, "f_frost", 14, .1); return p.done(.7, .5)
    @prop
    def nitrohead():
        """the nozzle and its wheel, on a post: origin on the floor, blows along +y at 1.1"""
        p = Prop("NitroHead", 18); p.box((0, -.05, .03), (.34, .34, .06), "steel", .006); p.cyl((0, -.05, .05), (0, -.05, 1.1), .045, "f_frost", 16); p.tube([(0, -.05, 1.05), (0, -.05, 1.14), (0, .10, 1.14), (0, .26, 1.12)], .042, "f_frost", 16, .06); p.cyl((0, .24, 1.122), (0, .42, 1.10), .05, "steel", 20, .11); p.cyl((0, -.05, 1.14), (0, -.05, 1.32), .012, "steel", 10); p.lathe([(.085, -.012), (.102, 0), (.085, .012)], "red", TR(0, -.05, 1.32), 28); [p.cyl((-.09 * math.cos(a), -.05 - .09 * math.sin(a), 1.32), (.09 * math.cos(a), -.05 + .09 * math.sin(a), 1.32), .007, "red", 8) for a in (0, pi / 2)]
        p.box((0, -.10, .80), (.30, .01, .16), "f_hazard", 0); return p.done(.7, .7)
    @prop
    def burner():
        """a gas rail along the floor, 3 m, jets up. The tap's at -x"""
        p = Prop("Burner", 19); p.box((0, 0, .025), (3.0, .34, .05), "q_iron", .006); [p.cyl((-1.45, y, .085), (1.45, y, .085), .024, "q_iron", 14) for y in (-.09, .09)]; [p.cyl((x, y, .105), (x, y, .118), .008, "brass", 8) for x in lin(-1.35, 1.35, 19) for y in (-.09, .09)]; p.tube([(-1.45, -.09, .085), (-1.6, -.09, .085), (-1.6, -.09, .95)], .02, "yellow", 12, .05); p.box((-1.6, -.09, .98), (.05, .05, .08), "brass", .008); p.box((-1.6, -.03, .985), (.022, .13, .016), "red", .005); return p.done(1.2, 1.)
    @prop
    def furnace():
        """2.6 wide, 2.8 high, its mouth shut"""
        p = Prop("Furnace", 20); p.box((0, .7, 1.35), (2.6, 1.4, 2.7), "q_brick", .02); [p.box((x, 1.42, 1.35), (.12, .06, 2.7), "q_iron", .006) for x in (-1.2, 1.2)]; [p.box((0, 1.42, z), (2.5, .05, .10), "q_iron", .006) for z in (.35, 2.35)]; p.box((0, 1.44, 1.25), (1.3, .08, 1.2), "q_iron", .014); [p.box((0, 1.49, z), (1.34, .03, .07), "q_iron", .006) for z in (.9, 1.6)]; [p.cyl((-.66, 1.50, z - .06), (-.66, 1.50, z + .06), .03, "q_iron", 14) for z in (.9, 1.6)]; p.box((.52, 1.53, 1.25), (.05, .05, .4), "steel", .01)
        for x in lin(-.36, .36, 5): p.box((x, 1.487, 1.25), (.05, .012, .22), "f_ember", 0)
        p.cyl((0, .6, 2.7), (0, .6, 4.0), .32, "q_iron", 28); p.box((0, 1.75, .02), (1.8, .7, .04), "q_iron", .006); return p.done(1.3, .9)

    # ------------------------------------------------------------------ moving it about
    @prop
    def conveyor():
        """2 m of belt, .7 wide, .85 up"""
        p = Prop("Conveyor", 21); [p.box((0, y, .80), (2.0, .04, .14), "q_green", .005) for y in (-.37, .37)]; [p.box((x, y, .37), (.05, .05, .74), "q_green", .004) for x in (-.8, .8) for y in (-.37, .37)]; [p.box((x, 0, .25), (.04, .7, .04), "q_green", .003) for x in (-.8, .8)]; p.box((0, 0, .85), (2.0, .66, .012), "rubber", 0); p.box((0, 0, .72), (2.0, .66, .012), "rubber", 0); [p.cyl((x, -.35, .785), (x, .35, .785), .05, "steel", 16) for x in lin(-.75, .75, 4)]; return p.done(1.1, .7, [((.2, 0, .86), .6, .9)])
    @prop
    def conveyorend():
        p = Prop("ConveyorEnd", 22); [p.box((-.1, y, .80), (.5, .04, .16), "q_green", .005) for y in (-.37, .37)]; p.cyl((0, -.34, .785), (0, .34, .785), .072, "rubber", 26); p.box((-.17, 0, .853), (.34, .66, .012), "rubber", 0); p.box((-.17, 0, .72), (.34, .66, .012), "rubber", 0); p.box((-.05, -.50, .74), (.3, .22, .26), "q_green", .012); p.cyl((-.05, -.62, .74), (-.05, -.40, .74), .08, "steel", 20); return p.done(1.1, .7)
    @prop
    def rail():
        """2 m of the meat line, hangs .55 down, runs along x"""
        p = Prop("Rail", 23); [p.box((0, 0, z), (2.0, .09, .012), "steel", .002) for z in (-.50, -.62)]; p.box((0, 0, -.56), (2.0, .012, .12), "steel", 0); [p.box((x, 0, -.25), (.05, .012, .50), "steel", .002) for x in (-.6, .6)]; [p.box((x, 0, -.01), (.20, .14, .02), "steel", .003) for x in (-.6, .6)]; return p.done(1., 1.)
    @prop
    def railcorner():
        """a quarter turn, .8 out: from (-.8, 0) heading +x to (0, .8) heading +y"""
        p = Prop("RailCorner", 24); q = lambda a: (-.8 + .8 * math.sin(a), .8 - .8 * math.cos(a))
        for k in range(10): a, b = pi / 2 * k / 10, pi / 2 * (k + 1) / 10; (x0, y0), (x1, y1) = q(a), q(b); L_ = math.hypot(x1 - x0, y1 - y0) + .004; M = RZ(math.atan2(y1 - y0, x1 - x0)); c = ((x0 + x1) / 2, (y0 + y1) / 2); [p.box((*c, z), (L_, .09, .012), "steel", 0, M) for z in (-.50, -.62)]; p.box((*c, -.56), (L_, .012, .12), "steel", 0, M)
        x, y = q(pi / 4); p.box((x, y, -.25), (.05, .05, .50), "steel", .002); return p.done(1., 1.)
    @prop
    def trolley():
        """rides the rail: origin on the rail's line, .56 under where it hangs; the hook's eye is .16 below that"""
        p = Prop("LineTrolley", 25); [p.cyl((x, y - .012, .045), (x, y + .012, .045), .032, "steel", 20, bev=.003) for x in (-.05, .05) for y in (-.03, .03)]; [p.box((0, y, -.01), (.16, .008, .15), "steel", .002) for y in (-.052, .052)]; p.box((0, 0, -.09), (.05, .11, .02), "steel", .003); p.cyl((0, 0, -.16), (0, 0, -.09), .010, "steel", 10); return p.done(.9, .9)
    def crate(name, seed, full):
        p = Prop(name, seed); r = random.Random(seed)
        for z in lin(.12, .56, 4): [p.box((0, y, z), (.98, .018, .11), "q_boards", .003, RY(r.uniform(-.01, .01))) for y in (-.33, .33)]; [p.box((x, 0, z), (.018, .66, .11), "q_boards", .003) for x in (-.48, .48)]
        [p.box((x, y, .32), (.05, .05, .62), "q_boards", .003) for x in (-.455, .455) for y in (-.305, .305)]; p.box((0, 0, .05), (.96, .66, .02), "q_boards", .003); [p.box((0, y, .02), (1., .08, .04), "q_boards", .003) for y in (-.27, .27)]
        if full: [p.grown("hand_%s_%d" % (r.choice(("limp", "bud")), k % 2), TR(r.uniform(-.3, .3), r.uniform(-.2, .2), r.uniform(.30, .50)) @ RZ(r.uniform(0, 6)) @ RX(r.uniform(1.2, 1.9)) @ TR(0, 0, -.3), keep=.25) for k in range(9)]
        return p.done(1.2, 0, [((0, 0, .1), .5, 1)] if full else ())
    L["crate"], L["crate_hands"] = lambda: crate("Crate", 26, False), lambda: crate("Crate_Hands", 27, True)
    @prop
    def pallet():
        p = Prop("Pallet", 28); r = random.Random(4); [p.box((0, y, .125), (1.2, .10, .02), "q_boards", .003) for y in lin(-.45, .45, 7)]; [p.box((x, 0, .07), (.10, 1.0, .09), "q_boards", .003) for x in (-.52, 0, .52)]; [p.box((0, y, .012), (1.2, .10, .02), "q_boards", .003) for y in (-.45, 0, .45)]
        for k in range(7): x, y, z = (k % 3 - 1) * .38 + r.uniform(-.03, .03), (k // 3 - .7) * .55, .14 + .11 * (k > 5) + .10; p.cushion((x, y, z), (.50, .62, .24), "f_burlap", .02, False, k, RZ(r.uniform(-.2, .2)))
        return p.done(1.2, 0)
    @prop
    def strips():
        """a strip curtain, 1.8 x 2.3, hung in a doorway: origin on the floor under it"""
        p = Prop("Strips", 29); r = random.Random(2); p.box((0, 0, 2.27), (1.8, .06, .05), "steel", .004)
        for k in range(10): x = -.81 + .18 * k; a = r.uniform(-.05, .05); p.sheet(lambda u, v, x=x, a=a: V(x + (u - .5) * .20 + a * v * .4, (k % 2 - .5) * .012 + .03 * v * v * math.sin(k * 2.1) + .006 * math.sin(u * pi), 2.26 - 2.24 * v), 3, 14, "f_strip", .002)
        return p.done(1., .2)
    @prop
    def washarch():
        """you walk through it and it hoses you"""
        p = Prop("WashArch", 30); p.tube([(-.95, 0, 0), (-.95, 0, 2.4), (.95, 0, 2.4), (.95, 0, 0)], .035, "steel", 14, .12); [p.cyl((x, 0, z), (x * .88, 0, z), .018, "brass", 10, .026) for x in (-.95, .95) for z in lin(.4, 2.0, 5)]; [p.cyl((x, 0, 2.4), (x, 0, 2.3), .018, "brass", 10, .026) for x in (-.5, 0, .5)]; p.box((0, 0, .015), (1.9, .9, .03), "f_grate", 0); return p.done(1., .9)

    # ------------------------------------------------------------------ the meat side
    @prop
    def block():
        """a butcher's block, 1.6 x .8"""
        p = Prop("Block", 31); p.box((0, 0, .78), (1.6, .8, .20), "q_boards", .014, cuts=0); [p.box((x, y, .34), (.10, .10, .68), "q_boards", .008) for x in (-.68, .68) for y in (-.30, .30)]; p.box((0, 0, .18), (1.4, .64, .03), "q_boards", .004); p.box((.30, .05, .885), (.30, .11, .004), "steel", .001, RZ(.4)); p.box((.50, .13, .887), (.14, .03, .022), "q_wood", .006, RZ(.4)); p.cyl((-.55, -.1, .88), (-.55, -.1, 1.06), .10, "enamel", 24, .13); p.grown("hand_limp_0", TR(-.05, .05, .90) @ RZ(1.) @ RX(1.5) @ TR(0, 0, -.42), keep=.3); return p.done(1.1, 0, [((0, 0, .88), .75, 1), ((.3, -.4, .5), .5, .9)])
    @prop
    def bandsaw():
        p = Prop("BandSaw", 32); p.box((-.25, 0, .45), (.5, .5, .9), "enamel", .02); p.box((.05, 0, .92), (1.2, .7, .03), "steel", .005); p.box((-.35, 0, 1.45), (.18, .3, 1.05), "enamel", .02); p.box((.0, 0, 1.95), (.86, .3, .46), "enamel", .06); p.box((.22, 0, 1.33), (.018, .0015, .82), "chrome", 0); p.box((.22, .0, 1.62), (.05, .06, .22), "steel", .006); p.cyl((-.52, .1, .6), (-.50, .1, .6), .03, "red", 16); return p.done(1.1, .6, [((.2, 0, .95), .5, 1), ((.1, -.3, .5), .4, .9)])
    @prop
    def smokerack():
        p = Prop("SmokeRack", 33); r = random.Random(3); [p.box((x, y, 1.05), (.04, .04, 2.1), "q_iron", .003) for x in (-.8, .8) for y in (-.35, .35)]; [p.cyl((x, -.35, z), (x, .35, z), .012, "q_iron", 10) for x in lin(-.7, .7, 6) for z in (1.15, 2.05)]
        for x in lin(-.7, .7, 6):
            for z in (1.15, 2.05):
                if r.random() < .8: p.grown("hand_limp_%d" % r.randint(0, 1), TR(x, r.uniform(-.2, .2), z - .02) @ RZ(r.uniform(0, 6)) @ RX(pi) @ TR(0, 0, .02), ("f_smoked",) * 4, .22)
        return p.done(1.3, .5)
    @prop
    def fence():
        """2 m of pen, 1.2 high"""
        p = Prop("Fence", 34); [p.cyl((x, 0, 0), (x, 0, 1.22), .028, "steel", 14) for x in (-.98, .98)]; [p.cyl((-.98, 0, z), (.98, 0, z), .017, "steel", 12) for z in (.20, .45, .72, 1.18)]; [p.cyl((x, 0, .2), (x, 0, 1.18), .009, "steel", 8) for x in lin(-.75, .75, 7)]; return p.done(1., 1.)
    @prop
    def trough():
        p = Prop("Trough", 35); b = [(-.16, 0), (-.22, .30), (-.20, .30), (-.145, .02), (.145, .02), (.20, .30), (.22, .30), (.16, 0)]; m = bmesh.new(); A_ = [m.verts.new((-1, y, z + .12)) for y, z in b]; C_ = [m.verts.new((1, y, z + .12)) for y, z in b]; n = len(b)
        for i in range(n): m.faces.new((A_[i], A_[(i + 1) % n], C_[(i + 1) % n], C_[i]))
        m.faces.new(A_[::-1]); m.faces.new(C_); p._take(m, "steel", smooth=False); p.box((0, 0, .33), (1.98, .36, .006), "bagblood", 0); [p.box((x, 0, .29), (.02, .38, .26), "steel", .002) for x in (-.99, .99)]; [p.box((x, 0, .06), (.05, .40, .12), "steel", .004) for x in (-.7, .7)]; return p.done(1., .9, [((.4, .2, .3), .4, 1)])
    @prop
    def bedding():
        """what they sleep on. It's hair"""
        p = Prop("Bedding", 36); r = random.Random(1)
        def h(u, v): x, y = (u - .5) * 2.6, (v - .5) * 2.; k = max(0, 1 - (x / 1.3) ** 2 - (y / 1.) ** 2); return V(x, y, .20 * k ** .5 + .06 * noise.fractal(V(x * 3, y * 3, 0), 1, 2, 4) * k - .004)
        p.sheet(h, 40, 30, "f_hair", .002)
        for _ in range(260): a = r.uniform(0, 6.3); q = r.uniform(0, 1) ** .6; x, y = 1.25 * q * math.cos(a), .95 * q * math.sin(a); z = .20 * max(0, 1 - q * q) ** .5; t = r.uniform(0, 6.3); l = r.uniform(.15, .4); p.tube([(x, y, z), (x + math.cos(t) * l * .5, y + math.sin(t) * l * .5, z + r.uniform(.03, .10)), (x + math.cos(t + .7) * l, y + math.sin(t + .7) * l, max(.004, z - .03))], .004, "f_hair", 4, .1)
        return p.done(.9, 0)
    @prop
    def heap():
        """compost: 5 x 4, 1.7 high. Not everything takes"""
        p = Prop("Heap", 37); r = random.Random(9)
        def h(u, v): x, y = (u - .5) * 5.2, (v - .5) * 4.2; k = max(0, 1 - (x / 2.6) ** 2 - (y / 2.1) ** 2); return V(x, y, 1.65 * k ** .8 + .30 * noise.fractal(V(x, y, 3), 1, 2, 5) * k ** .4 - .01)
        p.sheet(h, 70, 56, "f_soil", .004)
        for k in range(26):
            u, v = r.uniform(.12, .88), r.uniform(.12, .88); q = h(u, v)
            if q.z > .12: p.grown(r.choice(["hand_reach_0", "hand_limp_0", "hand_limp_1", "hand_bud_0", "hand_reach_2", "ears_0", "hearts_0"]), TR(*q) @ RZ(r.uniform(0, 6)) @ RX(r.uniform(-1.3, 1.3)) @ TR(0, 0, -.12), ("f_rot",) * 4, .2)
        return p.done(1.3, 0)

    # ------------------------------------------------------------------ people used to work here
    @prop
    def console():
        """the control desk, 2.4 wide, back to the wall. Four halls, four screens"""
        p = Prop("Console", 38); p.box((0, .40, .42), (2.4, .7, .84), "enamel", .012); p.box((0, .50, .90), (2.4, .62, .05), "enamel", .01, RX(-.12)); p.box((0, .12, 1.35), (2.4, .22, .95), "enamel", .015); [p.box((x, .235, 1.42), (.52, .02, .36), "dark", .006) for x in (-.87, -.29, .29, .87)]; [p.picture((x, .2465, 1.42), (-1, 0, 0), (0, 0, 1), .48, .32, "f_chart", (0, 0, 1, 1)) for x in (-.87, -.29, .29, .87)]; r = random.Random(3)
        for i in range(24): x, y = -1.05 + .09 * i, .55 + .08 * (i % 3); p.cyl((x, y, .925 - .12 * (y - .5)), (x, y, .945 - .12 * (y - .5)), .012, r.choice(["red", "yellow", "purple", "f_plastic"]), 10)
        return p.done(1., .4)
    for k in range(16):
        def s_(k=k): p = Prop("Sign_%d" % k, 40); p.box((0, .012, 0), (1.44, .02, .38), "steel", .004); p.picture((0, .0235, 0), (-1, 0, 0), (0, 0, 1), 1.40, .35, "f_signs", PLATE(k)); return p.done(.7, .4)
        L["sign_%d" % k] = s_
    @prop
    def fan():
        """in the wall, 1.6 across, origin its middle"""
        p = Prop("Fan", 41); p.lathe([(.74, 0), (.84, 0), (.84, .22), (.80, .24), (.74, .22)], "steel", RX(-pi / 2), 48); [p.sheet(lambda u, v, a=a: V(*(RY(a) @ V((.10 + .60 * u), .10 + .10 * (v - .5), (v - .5) * (.18 + .16 * u)))), 6, 4, "steel", .004) for a in lin(0, 2 * pi * 4 / 5, 5)]; p.cyl((0, .02, 0), (0, .2, 0), .11, "steel", 24, bev=.01); [p.cyl((-.8 * math.cos(a), .22, -.8 * math.sin(a)), (.8 * math.cos(a), .22, .8 * math.sin(a)), .006, "steel", 6) for a in lin(0, pi * 5 / 6, 6)]; return p.done(1.2, 1.)
    @prop
    def jars():
        """cuttings, in rows: shelves 1.8 x .35 x 1.9"""
        p = Prop("Jars", 42); r = random.Random(6); [p.box((x, .175, .95), (.03, .35, 1.9), "steel", .002) for x in (-.9, .9)]
        for z in (.12, .55, .98, 1.41, 1.86): p.box((0, .175, z), (1.8, .34, .02), "steel", .002)
        for z in (.13, .56, .99, 1.42):
            for i in range(7):
                if r.random() < .12: continue
                x = -.76 + .253 * i + r.uniform(-.02, .02); h_ = r.uniform(.22, .30); p.cyl((x, .18, z), (x, .18, z + h_), .085, "glass", 24); p.cyl((x, .18, z + h_), (x, .18, z + h_ + .025), .088, "tinplate", 24, bev=.004); k = r.choice(["hand_bud_0", "hand_bud_1", "ears_0", "hearts_1"]); p.grown(k, TR(x, .18, z + .02) @ RZ(r.uniform(0, 6)) @ Matrix.Scale({"h": .55, "e": .62}[k[0]] if not k.startswith("hearts") else .36, 4), keep=.10)
        return p.done(.8, .4)
    @prop
    def cleaver():
        """the Redcap's: what you hold is at the origin, the blade's along +x, the edge is +y. Forty years of bone's been at it"""
        p = Prop("Cleaver", 71); r = random.Random(3); b = bmesh.new(); T = .0042; G = .062; x0, x1 = .052, .262
        edge = lambda x: .092 + .006 * math.sin((x - x0) / (x1 - x0) * pi) - sum(d * math.exp(-((x - c) / w) ** 2) for c, w, d in ((.098, .0022, .0036), (.131, .0030, .0024), (.176, .0018, .0042), (.183, .0026, .0020), (.226, .0022, .0030)))
        xs = sorted(lin(x0, x1, 64) + [c + e for c in (.098, .131, .176, .226) for e in (-.0025, .0025)]); H = (.236, -.004, .0075)
        def slab(z, up):
            o = [b.verts.new((x0, -.020 + .006 * math.sin(k / 5 * pi / 2), z)) for k in (0,)] + [b.verts.new((x, -.022, z)) for x in lin(x0 + .02, x1 - .012, 12)] + [b.verts.new((x1 - .012 + .012 * math.sin(a), -.010 - .012 * math.cos(a), z)) for a in lin(.2, pi / 2, 6)] + [b.verts.new((x, G, z)) for x in reversed(xs)]
            h = [b.verts.new((H[0] + H[2] * math.cos(a), H[1] + H[2] * math.sin(a), z)) for a in lin(0, 2 * pi * 23 / 24, 24)]; es = [b.edges.new((q[i], q[(i + 1) % len(q)])) for q in (o, h) for i in range(len(q))]
            bmesh.ops.triangle_fill(b, use_beauty=True, use_dissolve=False, edges=es); return o, h
        (o, h), (o2, h2) = slab(T / 2, 1), slab(-T / 2, -1); n = len(xs)
        for q, q2 in ((o, o2), (h, h2)):
            for i in range(len(q)):
                j = (i + 1) % len(q)
                if q is o and i >= len(o) - n and j != 0: continue                          # that side's the grind
                b.faces.new((q[i], q[j], q2[j], q2[i]))
        g = list(reversed(o[-n:])); g2 = list(reversed(o2[-n:])); e = [b.verts.new((x, edge(x) + r.uniform(-.0004, .0004), 0)) for x in xs]
        for i in range(n - 1): b.faces.new((g[i], g[i + 1], e[i + 1], e[i])); b.faces.new((g2[i + 1], g2[i], e[i], e[i + 1]))
        b.faces.new((g[0], e[0], g2[0])); b.faces.new((g[-1], g2[-1], e[-1]))
        for _ in range(4): bmesh.ops.subdivide_edges(b, edges=[q for q in b.edges if q.calc_length() > .014], cuts=1, use_grid_fill=True); bmesh.ops.triangulate(b, faces=[f for f in b.faces if len(f.verts) > 3])
        p._take(b, "steel", None, smooth=False)
        p.box((-.0045, 0, 0), (.1155, .0286, T - .0004), "steel", .0008)                          # it goes all the way through
        for s in (-1, 1):
            def scale(u, v, s=s): a = pi * v; w = .0142 + .0022 * math.sin(u * pi) + .0030 * max(0, .22 - u) / .22; q = .0090 + .0010 * math.sin(u * pi * 2 + .6); return (-.063 + .114 * u, w * math.cos(a) * (.90 if u < .03 or u > .97 else 1), s * (T / 2 - .0002 + q * abs(math.sin(a)) ** .8 * (.0 if u < .001 or u > .999 else .80 if u < .05 or u > .95 else 1)))
            p.sheet(scale, 26, 16, "q_wood", .0012)
        for x in (-.044, -.004, .036): p.cyl((x, .0005, -.0122), (x, .0005, .0122), .0036, "brass", 14, bev=.0006)
        return p.done(1.3, .75, [((.20, .085, 0), .07, 1.), ((.11, .080, .0), .055, .9), ((.055, .02, 0), .035, .8), ((.03, 0, 0), .03, .55)])
    return L
