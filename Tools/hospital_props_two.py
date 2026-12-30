"""hospital_props_two.py - what the second half of the first floor is furnished with. Used by build_hospital_props_blender.py (same rules:
metres, origin on the floor, one mesh, material slots, R grime G rust B blood). Against a wall means: wall at y = 0, facing +y."""
import math, random
import bpy, bmesh
from mathutils import Vector, Matrix, noise
pi = math.pi

def make(B):
    Prop, lin = B.Prop, B.lin
    V = lambda *a: Vector(a)

    def letters(p, s, c, h, mat="dark", up=(0, 0, 1), face=(0, 1, 0), depth=.0016):
        """raised letters, h tall, centred on c and facing `face`"""
        cu = bpy.data.curves.new("t", "FONT"); cu.body = s; cu.size = h * 1.38; cu.align_x = "CENTER"; cu.align_y = "CENTER"; cu.extrude = depth / 2; cu.resolution_u = 3; ob = bpy.data.objects.new("t", cu); bpy.context.collection.objects.link(ob)
        bpy.context.view_layer.update(); me = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get())); [me.uv_layers.remove(q) for q in list(me.uv_layers)]; b = bmesh.new(); b.from_mesh(me); bmesh.ops.remove_doubles(b, verts=b.verts[:], dist=1e-6); bpy.data.objects.remove(ob); bpy.data.curves.remove(cu); bpy.data.meshes.remove(me)
        f, u = Vector(face).normalized(), Vector(up); r = u.cross(f); M = Matrix(((r.x, u.x, f.x, c[0]), (r.y, u.y, f.y, c[1]), (r.z, u.z, f.z, c[2]), (0, 0, 0, 1))); p._take(b, mat, M, smooth=False)

    # ------------------------------------------------------------------ doorways
    def casing(name="SM_AH_DoorCasing", D=.06):
        """the other side of a doorway: covers the edge of the wall and lines the gap (D deep) behind it. Placed like tile_wall, on the 2 m stretch"""
        p = Prop(name)
        for x in (.06, 1.94): p.box((x + (-.02 if x < 1 else .02), .013, 1.058), (.24, .026, 2.116), "enamel", .005, cuts=6); p.box((x + (.07 if x < 1 else -.07), -D / 2, 1.06), (.018, D, 2.12), "enamel", .002)
        p.box((1, .013, 2.20), (2.16, .026, .16), "enamel", .005, cuts=6); p.box((1, -D / 2, 2.13), (1.76, D, .018), "enamel", .002); p.box((1, -D / 2, .002), (1.76, D + .02, .005), "steel", .001)
        for x in (.115, 1.885): p.box((x, .028, .55), (.09, .003, 1.05), "steel", .001, cuts=3)                                        # kick plates: trolleys
        p.box((1, .006, 2.75), (2.0, .012, .94), "plaster", 0, cuts=8); return p.done(1.1, .8)
    def sign(name, s):
        """over a door, sticking out? no: flat on the wall, lit once"""
        p = Prop(name); W = max(.34, .068 * len(s) + .10); p.box((0, .018, 0), (W, .036, .15), "enamel", .006); p.box((0, .0375, 0), (W - .024, .003, .126), "plastic" if s != "EXIT" else "red", .001); letters(p, s, (0, .0395, 0), .070, "dark" if s != "EXIT" else "enamel")
        for x in (-1, 1): p.bolt((x * (W / 2 - .02), .037, .055), (0, 1, 0), .005)
        return p.done(1.2, .7)

    # ------------------------------------------------------------------ washroom
    def bath():
        """an enamelled iron bath, head to the wall, half full of something. 0.76 x 1.70"""
        p = Prop("SM_AH_Bath", 3); L, W, H = 1.70, .76, .60; n, m = 72, 22
        def ring(t, k, z=0.):                                                 # a rounded rectangle, a = how far in from the rim
            c, s = math.cos(t), math.sin(t); e = 3.2; r = (abs(c) ** e + abs(s) ** e) ** (-1 / e); return (r * c * (W / 2 - k), L / 2 + r * s * (L / 2 - k * 1.25))
        inner = [(0, .588), (.018, .600), (.045, .596), (.060, .57), (.075, .50), (.092, .40), (.112, .30), (.150, .215), (.21, .180), (.30, .170)]; outer = [(0, .588), (-.012, .575), (0, .560), (.022, .548), (.040, .50), (.062, .38), (.092, .27), (.14, .185), (.21, .150), (.30, .140)]
        for prof, flip in ((inner, False), (outer, True)):
            b = bmesh.new(); R = [[b.verts.new((*ring(2 * pi * i / n, k), z + .003 * noise.noise(V(i * .2, z * 5, 1)))) for i in range(n)] for k, z in prof]
            for A, C in zip(R, R[1:]):
                for i in range(n): q = (A[i], A[(i + 1) % n], C[(i + 1) % n], C[i]); b.faces.new(q[::-1] if flip else q)
            b.faces.new(R[-1] if not flip else R[-1][::-1]); p._take(b, "enamel" if not flip else "tinplate")
        b = bmesh.new(); b.faces.new([b.verts.new((*ring(2 * pi * i / n, .083), .445)) for i in range(n)]); bmesh.ops.triangulate(b, faces=b.faces[:]); p._take(b, "bagblood")                 # the water
        for x in (-1, 1):
            for y in (.24, L - .26): p.tube([(x * .22, y, .20), (x * .30, y, .10), (x * .29, y + .012, .035), (x * .32, y + .02, .012)], .027, "tinplate", 10, .05); p.cyl((x * .32, y + .02, 0), (x * .32, y + .02, .018), .034, "tinplate", 14, r2=.026)
        for x in (-.09, .09): p.cyl((x, .015, .78), (x, .10, .78), .016, "chrome", 16); p.cyl((x, .095, .78), (x, .095, .84), .013, "chrome", 14); [p.cyl((x, .095, .845), (x + .034 * math.cos(a), .095 + .034 * math.sin(a), .848), .007, "chrome", 8) for a in (.4, .4 + pi / 2, .4 + pi, .4 + 1.5 * pi)]
        p.tube([(-.09, .10, .78), (0, .10, .78), (.09, .10, .78)], .014, "chrome", 12, 0); p.tube([(0, .10, .78), (0, .17, .775), (0, .17, .70)], .014, "chrome", 12, .03)
        p.cyl((0, .045, .50), (0, .062, .50), .030, "chrome", 20); p.tube([(0, .062, .50), (.02, .075, .47), (.03, .085, .44)], .0025, "brass", 6, .01)
        # a grab rail and a rubber mat hung over the side
        p.tube([(.38, .55, .60), (.42, .55, .72), (.42, .95, .72), (.38, .95, .60)], .013, "chrome", 12, .05)
        p.sheet(lambda u, v: (lambda t: V(-.30 - .10 * min(t, 1) - .018 * max(0, t - 1), 0, .612 - .012 * abs(t - 1) - (.30 * (t - 1) if t > 1 else .10 * max(0, 1 - t))) + V(-.004 * math.sin(v * 19), .85 + (v - .5) * .36, .004 * math.sin(v * 23)))(u * 2), 26, 14, "rubber", .004)
        return p.done(1.2, .85, [((.28, .60, .60), .22, 1), ((-.1, .3, .55), .20, 1), ((.36, 1.1, .5), .20, .8)])
    def basin():
        """a washbasin on brackets, 56 x 44, with a trap and two taps"""
        p = Prop("SM_AH_Washbasin", 5); W, D = .56, .44
        def f(u, v):
            x, y = (u - .5) * W, .02 + v * D; cx, cy = x / (W * .5 - .055), (y - .02 - D * .56) / (D * .40); r = (abs(cx) ** 2.6 + abs(cy) ** 2.6) ** (1 / 2.6); bowl = .135 * (1 - min(r, 1) ** 4.5) if r < 1 else 0; edge = min(u, 1 - u) * W, (1 - v) * D; e = min(edge); return V(x * (1 - .10 * max(0, v - .7)), y, .84 - bowl - .02 * max(0, 1 - e / .018) ** 2 + (.012 if v < .10 else 0))
        p.sheet(f, 72, 60, "enamel", .014); [p.box(c, d, "enamel", .006) for c, d in (((0, D + .010, .822), (W * .93, .016, .040)), ((-W / 2 + .010, .20, .822), (.016, .36, .040)), ((W / 2 - .010, .20, .822), (.016, .36, .040)))]
        p.box((0, .012, .885), (W, .024, .10), "enamel", .006); p.cyl((0, .27, .692), (0, .27, .700), .024, "chrome", 20); p.cyl((0, .27, .701), (0, .27, .702), .014, "dark", 12)
        for x, m in ((-.17, "red"), (.17, "purple")): p.cyl((x, .075, .845), (x, .075, .92), .013, "chrome", 16); p.tube([(x, .075, .905), (x, .14, .915), (x, .165, .885)], .010, "chrome", 12, .03); p.cyl((x, .075, .92), (x, .075, .945), .020, "chrome", 6, bev=.002); p.cyl((x, .075, .945), (x, .075, .948), .010, m, 12)
        p.tube([(0, .27, .69), (0, .27, .53), (0, .27, .47), (0, .19, .47), (0, .19, .56), (0, .10, .56), (0, .0, .56)], .019, "chrome", 14, .035)
        for x in (-.17, .17): p.tube([(x, .075, .82), (x, .075, .50), (x, .03, .42), (x, .03, .0)], .008, "brass", 10, .06); p.box((x * 1.25, .12, .77), (.022, .22, .03), "tinplate", .003); p.tube([(x * 1.25, .21, .76), (x * 1.25, .015, .60)], .009, "tinplate", 8, 0)
        return p.done(1., .45, [((.05, .30, .72), .13, 1), ((-.2, .44, .83), .10, .9)])

    def silver(name="SM_AH_WashMirror", broken=False):
        """a mirror over a basin, 60 x 80, screwed to the wall. The glass is the slot "silver". Broken: it was hit once, with a head"""
        p = Prop(name, 9); W, H = .60, .80; r = p.rng; p.box((0, .004, 0), (W, .008, H), "dark", 0)
        if not broken: p.box((0, .0105, 0), (W, .005, H), "silver", .001)
        else:
            c = V(-.05, 0, .10); n = 13; A = sorted(k * 2 * pi / n + r.uniform(-.13, .13) for k in range(n)); R = [.0, .045, .12, .24, .95]; clip = lambda q: V(max(-W / 2, min(W / 2, q.x)), 0, max(-H / 2, min(H / 2, q.z)))
            for k in range(n):
                a0, a1 = A[k], A[(k + 1) % n] + (2 * pi if k == n - 1 else 0)
                for j in range(4):
                    if j < 2 and r.random() < .45 or j == 2 and r.random() < .16: continue
                    w = lambda a, q: r.uniform(.96, 1.04) * q; P = [clip(c + V(math.cos(a), 0, math.sin(a)) * q) for a, q in ((a0, R[j]), (a0, R[j + 1]), ((a0 + a1) / 2, R[j + 1] * (1 if j < 3 else 1.1)), (a1, R[j + 1]), (a1, R[j]))]
                    if j == 0: P = P[1:4] + [P[0]]
                    m = sum(P, V(0, 0, 0)) / len(P); tilt = V(r.gauss(0, .035), 1, r.gauss(0, .035)).normalized(); b = bmesh.new(); f = [b.verts.new((m + (q - m) * .988) + V(0, .012 - ((q - m).x * tilt.x + (q - m).z * tilt.z), 0)) for q in P]
                    try: b.faces.new(f)
                    except ValueError: b.free(); continue
                    bmesh.ops.solidify(b, geom=b.faces[:], thickness=.003); p._take(b, "silver", None, smooth=False)
        for x in (-1, 1):
            for z in (-1, 1): p.cyl((x * (W / 2 - .03), .008, z * (H / 2 - .03)), (x * (W / 2 - .03), .018, z * (H / 2 - .03)), .010, "chrome", 16, bev=.002)
        p.box((0, .055, -H / 2 - .05), (W * .9, .11, .007), "glass", .002); [p.box((x, .05, -H / 2 - .062), (.018, .10, .014), "chrome", .003) for x in (-.2, .2)]
        return p.done(1., .6, [((-.05, .02, .08), .16, 1)] if broken else [])
    # ------------------------------------------------------------------ tissue bank
    def dewar(name="SM_AH_Dewar", open_=False):
        """a liquid nitrogen store, 72 cm across, waist high. Racks of what was grown, under the lid"""
        p = Prop(name, 7); R, H = .36, .98
        p.lathe([(0, .10), (R - .05, .10), (R - .012, .12), (R, .17), (R, .34), (R + .006, .345), (R + .006, .365), (R, .37), (R, .66), (R + .006, .665), (R + .006, .685), (R, .69), (R, .82), (R - .03, .90), (R - .10, .945), (.20, .96), (.20, H), (.185, H + .004), (.175, H)] + ([(.170, .70), (0, .70)] if open_ else []), "enamel", None, 72)
        for k in range(5): a = k * 2 * pi / 5; x, y = (R - .05) * math.cos(a), (R - .05) * math.sin(a); p.castor((x, y, .105), a + 1., .034)
        lid = lambda M: (p.lathe([(0, .085), (.10, .085), (.19, .07), (.215, .05), (.218, .01), (.205, 0), (.17, 0), (.165, -.10), (0, -.10)], "plastic", M, 48), p.tube([M @ V(-.09, 0, .085), M @ V(-.09, 0, .135), M @ V(.09, 0, .135), M @ V(.09, 0, .085)], .011, "steel", 10, .03))
        if open_:
            lid(Matrix.Translation((.33, -.42, .235)) @ Matrix.Rotation(1.15, 4, "Y") @ Matrix.Rotation(.5, 4, "Z"))
            for k in range(6):
                a = k * pi / 3 + .3; x, y = .115 * math.cos(a), .115 * math.sin(a); up = .16 if k == 1 else .0; p.box((x, y, .86 + up), (.052, .052, .30), "tinplate", .002); p.tube([(x, y, 1.01 + up), (x, y, 1.05 + up), (x * 1.5, y * 1.5, 1.05 + up)], .0035, "steel", 6, .012); [p.box((x, y, .74 + up + j * .062), (.056, .046, .044), "paper", .002) for j in range(5)]
        else: lid(Matrix.Translation((0, 0, H + .004)))
        for a in (.6, .6 + pi): p.tube([(R * math.cos(a - .28), R * math.sin(a - .28), .80), ((R + .07) * math.cos(a - .24), (R + .07) * math.sin(a - .24), .80), ((R + .07) * math.cos(a + .24), (R + .07) * math.sin(a + .24), .80), (R * math.cos(a + .28), R * math.sin(a + .28), .80)], .012, "steel", 10, .03)
        # the gauge, the filler and its frosted hose, on the front (+x)
        G = Matrix.Translation((R + .03, -.10, .60)) @ Matrix.Rotation(pi / 2, 4, "Y"); p.box((R + .012, -.10, .60), (.03, .16, .20), "enamel", .006); p.lathe([(0, .004), (.045, .004), (.050, .010), (.055, .010), (.055, -.008), (0, -.008)], "enamel", G, 32); p.cyl(G @ V(0, 0, .006), G @ V(.030, .018, .006), .0018, "red", 6)
        p.cyl((R - .06, .16, .90), (R - .06, .16, 1.03), .016, "brass", 16); p.cyl((R - .06, .16, 1.03), (R - .06, .16, 1.05), .030, "red", 8, bev=.004); p.tube([(R - .06, .16, .975), (R + .02, .18, .975), (R + .10, .24, .80), (R + .12, .30, .30), (R + .06, .42, .03), (R - .10, .62, .022), (R - .42, .70, .022)], .015, "gauze", 12, .14)
        letters(p, "LIQUID NITROGEN", (0, -R - .001, .52), .040, "dark", face=(0, -1, 0)); letters(p, "-196 °C", (0, -R - .001, .455), .040, "red", face=(0, -1, 0))
        return p.done(1., .45, [((.2, -.3, .55), .20, .9), ((0, .1, .95), .20, .8)])
    def jar(p, x, y, z, r, h, kind, seed):
        """a specimen jar and what's in it"""
        q = random.Random(seed); T = Matrix.Translation((x, y, z)); t = .0025
        p.lathe([(0, .004), (r - .006, .004), (r, .012), (r, h - .03), (r - .008, h - .016), (r - .008, h)], "glass", T, 28); p.lathe([(0, h + .010), (r - .010, h + .010), (r - .002, h + .004), (r - .002, h - .012), (0, h - .012)], "dark" if q.random() < .5 else "tinplate", T, 24)
        p.box((x, y + r + .0005, z + h * .42), (r * 1.1, .001, h * .22), "paper", 0)
        c = V(x, y, z + h * .45)
        def lump(c, s, seed, k=.35, mat="meat"):
            b = bmesh.new(); bmesh.ops.create_icosphere(b, subdivisions=3, radius=1)
            for v in b.verts: d = v.co.normalized(); v.co = V(d.x * s[0], d.y * s[1], d.z * s[2]) * (1 + k * noise.fractal(d * 2.3 + V(seed, 0, 0), 1, 2, 4))
            p._take(b, mat, Matrix.Translation(c))
        if kind == 0:                                                    # fingers, budding from one another
            lump(c - V(0, 0, h * .14), (r * .55, r * .5, h * .16), seed)
            for k in range(5): a = k * 1.25 + seed; d = V(.35 * math.cos(a), .35 * math.sin(a), 1).normalized(); e = c - V(0, 0, h * .06); L = h * q.uniform(.22, .36); m = e + d * L * .55; p.tube([e, m, m + (d + V(0, 0, .3) - V(math.cos(a), math.sin(a), 0) * .5).normalized() * L * .5], r * .13, "meat", 10, r * .2)
        elif kind == 1:                                                  # eyes
            for k in range(6): a = k * 2.4 + seed; g = c + V(r * .42 * math.cos(a), r * .42 * math.sin(a), -h * .22 + h * .075 * k); s = r * .30; lump(g, (s, s, s), seed + k, .02, "cloth"); d = V(math.cos(a), math.sin(a), .1).normalized(); p.cyl(g + d * s * .93, g + d * s * 1.01, s * .42, "dark", 14); p.tube([g - d * s * .9, g - d * s * 1.6 - V(0, 0, s * .8)], s * .16, "meat", 6, 0)
        elif kind == 2: lump(c, (r * .62, r * .5, h * .27), seed, .22); [p.tube([c + V(0, 0, h * .18), c + V(r * .2 * k, 0, h * .30), c + V(r * .45 * k, r * .1, h * .36)], r * .11, "meat", 10, r * .2) for k in (-1, 1)]                       # a heart
        else:                                                            # teeth, in a jaw that isn't
            P = [c + V(r * .62 * math.cos(a), r * .55 * math.sin(a), h * .02 * math.sin(a * 3)) for a in lin(-.5, 3.6, 14)]; p.tube(P, r * .17, "meat", 10, 0)
            for k, g in enumerate(P): p.cyl(g + V(0, 0, r * .10), g + V(0, 0, r * .36), r * .085, "cloth", 7, r2=r * .055, bev=0)
    def specimens():
        """a steel rack of jars, 1.2 wide, against a wall"""
        p = Prop("SM_AH_SpecimenRack", 11); W, D, H = 1.20, .38, 1.86; r = p.rng
        for x in (-1, 1):
            for y in (.03, D - .01): p.box((x * (W / 2 - .015), y, H / 2), (.03, .03, H), "steel", .003)
        for k, z in enumerate((.18, .60, 1.02, 1.44, 1.84)):
            p.box((0, .02 + D / 2, z), (W - .03, D - .02, .018), "steel", .003, cuts=0); p.box((0, D, z + .022), (W - .06, .006, .034), "steel", .002)
            if k == 4: continue
            x = -W / 2 + .12
            while x < W / 2 - .10:
                R = r.choice((.052, .062, .075, .088)); h = R * r.uniform(2.6, 3.5); x += R
                if x > W / 2 - .06 - R: break
                if r.random() < .84: jar(p, x, D * .5 + r.uniform(-.03, .06), z + .009, R, min(h, .36), r.choice((0, 0, 1, 2, 3)), r.randint(1, 99))
                x += R + r.uniform(.010, .05)
        for a, b in (((-W / 2 + .02, .02, .2), (W / 2 - .02, .02, 1.0)), ((W / 2 - .02, .02, .2), (-W / 2 + .02, .02, 1.0))): p.cyl(a, b, .006, "steel", 6)
        return p.done(1., .7, [((.3, .3, 1.0), .24, .9)])
    def bench():
        """a lab bench with a microscope, dishes and a lamp that isn't on. 1.8 x 0.7"""
        p = Prop("SM_AH_LabBench", 13); W, D, H = 1.80, .70, .90; r = p.rng
        p.box((0, D / 2, H - .02), (W, D, .04), "dark", .006); p.box((0, .012, H + .05), (W, .024, .10), "dark", .003)
        for x in (-.60, .60):
            p.box((x, D / 2 + .01, .46), (.58, D - .08, .80), "enamel", .006)
            for z in (.72, .48, .22): p.box((x, D - .022, z), (.54, .012, .19 if z < .7 else .15), "enamel", .004); p.tube([(x - .06, D - .016, z + .02), (x - .06, D + .012, z + .02), (x + .06, D + .012, z + .02), (x + .06, D - .016, z + .02)], .005, "chrome", 8, .01)
        x, y = -.45, .34; p.box((x, y, H + .016), (.19, .25, .032), "enamel", .012); p.tube([(x, y - .09, H + .03), (x, y - .10, H + .20), (x, y - .04, H + .34), (x, y + .02, H + .33)], .026, "enamel", 14, .10); p.box((x, y + .03, H + .15), (.14, .13, .014), "dark", .004); p.cyl((x, y + .03, H + .04), (x, y + .03, H + .13), .024, "chrome", 20)       # microscope
        p.cyl((x, y + .025, H + .24), (x, y + .025, H + .35), .030, "enamel", 20, bev=.004); [p.cyl((x + .02 * math.cos(a), y + .025 + .02 * math.sin(a), H + .245), (x + .030 * math.cos(a), y + .025 + .030 * math.sin(a), H + .185), .009, "chrome", 12) for a in (1.5, 3.6, 5.7)]
        for k in (-1, 1): p.cyl((x + k * .02, y + .03, H + .34), (x + k * .031, y + .13, H + .40), .015, "dark", 14); p.cyl((x, y - .085 , H + .10), (x + k * .055, y - .085, H + .10), .020, "dark", 16, bev=.003)
        for k in range(9):                                                                                                                             # dishes: some have grown
            a, b, z = .02 + r.uniform(-.1, .30), .22 + r.uniform(0, .34), H + .001 + (.013 if k % 4 == 3 else 0); T = Matrix.Translation((a, b, z)); p.lathe([(0, .001), (.044, .001), (.045, .011), (.043, .011), (.0425, .003), (0, .003)], "glass", T, 26)
            if k % 2: b2 = bmesh.new(); bmesh.ops.create_icosphere(b2, subdivisions=3, radius=.030); [setattr(v, "co", V(v.co.x, v.co.y, max(0, v.co.z) * .5) * (1 + .6 * noise.fractal(v.co * 60 + V(k, 0, 0), 1, 2, 3))) for v in b2.verts]; p._take(b2, "meat", Matrix.Translation((a, b, z + .003)))
        p.box((.62, .30, H + .02), (.30, .22, .035), "tinplate", .006); [p.cyl((.52 + .035 * i, .24 + .035 * j, H + .02), (.52 + .035 * i, .24 + .035 * j, H + .11), .008, "glass", 10) for i in range(6) for j in range(4) if r.random() < .8]        # tubes
        p.cyl((.78, .10, H), (.78, .10, H + .015), .07, "dark", 24, bev=.004); p.tube([(.78, .10, H + .01), (.78, .10, H + .34), (.70, .26, H + .52)], .009, "chrome", 10, .04); p.lathe([(.02, .06), (.028, .05), (.07, -.03), (.066, -.03), (.024, .045)], "enamel", Matrix.Translation((.69, .28, H + .50)) @ Matrix.Rotation(-.5, 4, "X"), 28); p.lathe([(0, .02), (.02, .015), (.024, -.005), (0, -.02)], "glass", Matrix.Translation((.69, .285, H + .485)), 14)
        for k in range(5): a = r.uniform(-.2, .2); p.sheet(lambda u, v: V(.30, .52, H + .0015 + .0012 * k) + Matrix.Rotation(a, 3, "Z") @ V((u - .5) * .21, (v - .5) * .297, .006 * u * u * (k == 4))  , 6, 6, "paper", .0004)
        return p.done(1., .5, [((.05, .5, H), .26, 1), ((-.4, .68, .6), .18, .8)])

    # ------------------------------------------------------------------ X-ray
    def xray_table():
        """the table, with the bucky tray half out and the tube over it on its column. 2.1 x 0.75, column at the back (-y)"""
        p = Prop("SM_AH_XRayTable", 17); W, D, H = 2.10, .72, .78
        p.box((0, 0, H - .015), (W, D, .030), "plastic", .008); p.box((0, 0, H - .05), (W - .10, D - .06, .04), "steel", .004); [p.box((0, s * (D / 2 + .012), H - .02), (W, .022, .035), "chrome", .004) for s in (-1, 1)]
        p.box((-.25, 0, .37), (.75, .46, .62), "enamel", .02, cuts=0); p.box((-.25, 0, .04), (1.10, .60, .08), "enamel", .015); p.box((.30, .22, H - .115), (.46, .52, .055), "steel", .004); p.box((.30, .30, H - .083), (.36, .44, .015), "dark", .004); p.tube([(.18, .47, H - .115), (.18, .53, H - .115), (.42, .53, H - .115), (.42, .47, H - .115)], .010, "chrome", 10, .02)
        for x in (-.42, -.25, -.08): p.cyl((x, .30, .095), (x, .36, .075), .028, "rubber", 16, bev=.004)
        X, Y = .30, -.62; p.box((X, Y, .05), (.42, .34, .10), "enamel", .012); p.box((X, Y, 1.22), (.17, .15, 2.30), "enamel", .012); [p.box((X + s * .05, Y + .078, 1.22), (.018, .010, 2.2), "chrome", .002) for s in (-1, 1)]
        z = 1.62; p.box((X, Y + .06, z), (.26, .24, .30), "enamel", .015); p.cyl((X, Y + .10, z), (X, -.10, z), .050, "chrome", 24); p.cyl((X, -.26, z), (X, -.12, z), .085, "enamel", 28, bev=.006)
        p.cyl((X - .24, 0, z), (X + .24, 0, z), .095, "enamel", 32, bev=.012); [p.cyl((X + s * .24, 0, z), (X + s * .31, 0, z), .062, "dark", 24, bev=.008) for s in (-1, 1)]; p.box((X, 0, z - .14), (.20, .20, .12), "dark", .010); p.box((X, 0, z - .205), (.15, .15, .012), "glass", .002); [p.cyl((X + s * .105, .03, z - .15), (X + s * .125, .03, z - .15), .018, "chrome", 14, bev=.002) for s in (-1, 1)]
        p.tube([(X - .20, .10, z - .02), (X - .20, .16, z - .02), (X + .20, .16, z - .02), (X + .20, .10, z - .02)], .010, "chrome", 10, .03); p.box((X, .105, z + .03), (.16, .02, .10), "plastic", .004); p.cyl((X - .03, .115, z + .04), (X - .03, .119, z + .04), .026, "dark", 20)
        for s in (-1, 1): p.tube([(X + s * .31, 0, z), (X + s * .42, -.02, z + .02), (X + s * .40, -.35, z - .34), (X + s * .16, -.66, z - .10), (X + s * .11, -.70, z + .55), (X + s * .06, -.72, 2.36)], .019, "rubber", 12, .16)                         # high-tension cables
        # paper roll, torn, and the pad somebody lay on
        p.cyl((-W / 2 + .06, -.27, H + .05), (-W / 2 + .06, .27, H + .05), .045, "paper", 24); p.sheet(lambda u, v: V(-W / 2 + .06 + 1.45 * u - .05 * (v - .5) * u * noise.noise(V(v * 9, 1, 0)) * 6 * u, (v - .5) * .50, H + .004 + .005 * noise.noise(V(u * 14, v * 5, 2)) + .004 + (.045 * (1 - u / .04) if u < .04 else 0)), 60, 16, "paper", .0006); p.cushion((-.72, 0, H + .055), (.30, .36, .08), "vinyl", .02)
        return p.done(1., .55, [((.1, 0, H), .34, 1), ((-.3, .2, H), .26, .9), ((.2, .36, .6), .2, .8)])
    def booth():
        """the lead screen: 2 m long, 2.1 high, a window of yellow lead glass at eye height, a control desk behind (-y)"""
        p = Prop("SM_AH_XRayBooth", 19); W, H, T = 2.0, 2.10, .09; x0, x1, z0, z1 = -.42, .46, 1.18, 1.72
        for c, d in (((0, 0, z0 / 2), (W, T, z0)), ((0, 0, (H + z1) / 2), (W, T, H - z1)), (((-W / 2 + x0) / 2, 0, (z0 + z1) / 2), (x0 + W / 2, T, z1 - z0)), (((W / 2 + x1) / 2, 0, (z0 + z1) / 2), (W / 2 - x1, T, z1 - z0))): p.box(c, d, "enamel", 0, cuts=8)
        p.box(((x0 + x1) / 2, 0, (z0 + z1) / 2), (x1 - x0, .024, z1 - z0), "glass", 0)
        for s in (-1, 1):
            for z in (z0, z1): p.box(((x0 + x1) / 2, s * (T / 2 + .006), z), (x1 - x0 - .042, .014, .04), "steel", .003)
            for x in (x0, x1): p.box((x, s * (T / 2 + .006), (z0 + z1) / 2), (.04, .014, z1 - z0 + .06), "steel", .003)
            for x in (-W / 2 + .02, W / 2 - .02): p.box((x, s * (T / 2 + .004), H / 2), (.04, .010, H), "steel", .002)
            for k in range(8):
                for x in (-W / 2 + .02, W / 2 - .02): p.bolt((x, s * (T / 2 + .009), .15 + k * .26), (0, s, 0), .008)
        p.box((0, 0, .015), (W + .02, T + .05, .03), "steel", .004); p.box((0, 0, H + .012), (W + .02, T + .03, .024), "steel", .004); letters(p, "X-RAY   KEEP BEHIND SCREEN", (0, T / 2 + .001, .98), .050, "red")
        Y = -.34; p.box((0, Y, .42), (1.10, .46, .84), "enamel", .012); p.box((0, Y - .02, .90), (1.10, .40, .03), "steel", .004, Matrix.Rotation(.28, 4, "X"))
        S = Matrix.Translation((0, Y - .02, .918)) @ Matrix.Rotation(.28, 4, "X"); q = lambda *a: S @ V(*a)
        for k, x in enumerate((-.36, -.18)): C = S @ Matrix.Translation((x, .06, 0)); p.lathe([(0, .012), (.062, .012), (.068, .020), (.074, .020), (.074, 0), (0, 0)], "enamel", C, 36); p.cyl(C @ V(0, -.02, .014), C @ V(-.03 + .05 * k, .035, .014), .0016, "red", 6); [p.cyl(C @ V(.046 * math.cos(a), .046 * math.sin(a), .0125), C @ V(.056 * math.cos(a), .056 * math.sin(a), .0125), .0011, "dark", 5) for a in lin(.5, 2.64, 9)]
        for k in range(4): c = S @ Matrix.Translation((.02 + .10 * k, .07, 0)); p.lathe([(0, .030), (.016, .030), (.020, .010), (.030, .008), (.030, 0), (0, 0)], "dark", c, 24); p.box(c @ V(0, .008, .031), (.003, .016, .003), "paper", 0, S.to_3x3().to_4x4())
        for k in range(6): c = q(-.40 + .07 * k, -.09, .010); p.box(c, (.034, .022, .020), ("plastic", "plastic", "yellow", "plastic", "red", "plastic")[k], .003, S.to_3x3().to_4x4())
        p.tube([q(.40, -.05, .02), q(.44, -.14, .03), V(.52, Y - .24, .62), V(.44, Y - .25, .30), V(.40, Y - .24, .52), V(.36, Y - .25, .70)], .006, "rubber", 8, .10); p.cyl((.36, Y - .25, .70), (.35, Y - .25, .82), .015, "dark", 14, bev=.003); p.cyl((.35, Y - .25, .82), (.349, Y - .25, .835), .010, "red", 12)                            # the button on its lead
        return p.done(1.1, .6, [((.2, .06, 1.3), .30, 1), ((.5, .06, .9), .22, .9)])

    # ------------------------------------------------------------------ day room and desk
    def desk():
        """the nurses' desk: 2.4 long, a high front to the room (+y), the working side behind. On it: the paging microphone, a phone off its hook, a tape machine"""
        p = Prop("SM_AH_NursesDesk", 23); W, D, H = 2.40, .72, .74; F = 1.10; r = p.rng
        p.box((0, D / 2 - .02, F / 2), (W, .04, F), "enamel", .004, cuts=0); [p.box((0, D / 2 + .003, z), (W, .008, .07), m, .002) for z, m in ((.14, "steel"), (.86, "rubber"))]; p.box((0, D / 2 - .06, F + .015), (W + .06, .30, .032), "vinyl", .008); [p.box((s * (W / 2 - .02), 0, H / 2), (.04, D - .06, H), "enamel", .004) for s in (-1, 1)]
        p.box((0, -.05, H + .015), (W, D - .10, .032), "plastic", .006)
        for x in (-.78, .82):
            p.box((x, -.06, .37), (.46, D - .16, .66), "enamel", .006)
            for z, o in ((.60, 0), (.40, .11 if x > 0 else 0), (.16, 0)): p.box((x, -D / 2 + .035 - o, z), (.42, .02, .17 if z > .2 else .24), "enamel", .004); o and p.box((x, -D / 2 + .035 - o / 2, z - .07), (.40, o, .01), "enamel", 0); p.tube([(x - .06, -D / 2 + .025 - o, z), (x - .06, -D / 2 - .002 - o, z), (x + .06, -D / 2 - .002 - o, z), (x + .06, -D / 2 + .025 - o, z)], .005, "chrome", 8, .01)
        T = H + .031; x = -.30                                                                                                       # paging: a goose-neck on a box with a row of keys
        p.box((x, .02, T + .035), (.30, .20, .07), "dark", .008); [p.box((x - .11 + .044 * k, -.045, T + .073), (.032, .030, .012), "plastic" if k != 2 else "red", .003) for k in range(6)]; p.tube([(x - .08, .06, T + .07), (x - .08, .07, T + .22), (x - .05, .02, T + .34), (x - .03, -.05, T + .36)], .006, "chrome", 10, .08); p.cyl((x - .03, -.05, T + .36), (x - .02, -.10, T + .36), .015, "dark", 18, bev=.004); letters(p, "PAGE", (x + .06, -.081, T + .035), .022, "enamel", face=(0, -1, 0))
        x = .28; p.box((x, .0, T + .055), (.36, .28, .11), "steel", .008)                                                             # tape machine
        for s in (-1, 1): C = Matrix.Translation((x + s * .085, .02, T + .112)); p.lathe([(0, .012), (.016, .012), (.016, .004), (.070, .004), (.070, .001), (0, .001)], "plastic", C, 40); p.lathe([(.018, .010), (.018 + (.040 if s < 0 else .022), .010), (.018 + (.040 if s < 0 else .022), .004), (.018, .004)], "leather", C, 36); [p.box(C @ V(.045 * math.cos(a), .045 * math.sin(a), .013), (.030, .010, .0015), "chrome", 0, Matrix.Rotation(a, 4, "Z")) for a in (.4, 2.5, 4.6)]
        p.box((x, -.085, T + .118), (.12, .045, .018), "dark", .004); p.tube([(x - .13, .0, T + .121), (x - .05, -.085, T + .121), (x + .05, -.085, T + .121), (x + .11, .0, T + .121)], .0018, "leather", 5, .01); [p.box((x - .12 + .05 * k, -.147, T + .055), (.036, .014, .024), "plastic" if k != 4 else "red", .003) for k in range(6)]
        x = -.85; p.box((x, .02, T + .03), (.20, .22, .06), "dark", .012, Matrix.Rotation(.12, 4, "X")); p.lathe([(0, .018), (.045, .018), (.050, .010), (.050, 0), (0, 0)], "plastic", Matrix.Translation((x, -.01, T + .062)) @ Matrix.Rotation(.12, 4, "X"), 30)        # the phone, and its handset hanging off the edge
        E = V(x + .20, -D / 2 - .05, .42); p.tube([E + V(0, 0, -.11), E + V(0, -.012, -.05), E + V(0, -.012, .05), E + V(0, 0, .11)], .013, "dark", 12, .03); [p.cyl(E + V(0, .012, s * .10), E + V(0, -.022 + .034 + .004, s * .10), .028, "dark", 20, bev=.004) for s in (-1, 1)]
        def cord(t): a = V(x + .09, .0, T + .03); b = V(x + .14, -D / 2 - .01, T - .02); c = E + V(0, 0, -.11); q = a.lerp(b, min(t * 3, 1)) if t < 1 / 3 else b.lerp(c, (t - 1 / 3) * 1.5); return q + V(.009 * math.cos(t * 260), .009 * math.sin(t * 260), 0)
        p.tube([cord(t) for t in lin(0, 1, 420)], .0022, "dark", 5, 0)
        for k in range(16): a = r.uniform(-1.2, 1.2); q0 = V(r.uniform(.55, 1.05), r.uniform(-.22, .10), T + .001 + .0026 * k); p.sheet(lambda u, v: q0 + Matrix.Rotation(a, 3, "Z") @ V((u - .5) * .21, (v - .5) * .297, .010 * abs(u - .5) ** 2 * (k % 3)), 5, 5, "paper", .0003)
        for k in range(5): p.box((.50 + .012 * k, .30, F + .05 + .038 * k), (.24, .17, .036), ("leather", "purple", "dark", "red", "leather")[k], .003, Matrix.Rotation(.1 * k - .2, 4, "Z")); p.box((.50 + .012 * k, .298, F + .05 + .038 * k), (.232, .172, .028), "paper", 0, Matrix.Rotation(.1 * k - .2, 4, "Z"))                      # case files
        return p.done(1., .45, [((.1, -.2, T), .28, 1), ((-.3, .34, 1.1), .30, .9), ((-.4, -.05, T + .1), .14, .8)])
    def chair_shell(p, M, broken=False):
        """a moulded seat"""
        def f(u, v):
            t = v; x = (u - .5) * (.44 - .06 * max(0, t - .5)); e = abs(u - .5) * 2
            if t < .5: s = t * 2; y, z = .22 - .42 * s, .44 - .030 * math.sin(pi * s) + .035 * e ** 3 - .03 * max(0, .12 - s) * 8 * .6
            else: s = (t - .5) * 2; y, z = -.20 - .10 * s - .03 * math.sin(pi * s * .9) + .05 * e ** 3, .44 + .40 * s ** .9
            k = min(1, max(0, (abs(t - .5) - 0) / .10)); return M @ V(x, y + (1 - k) * .018, z + (1 - k) * .018)
        p.sheet(f, 18, 34, "vinyl", .006)
    def chairs(name="SM_AH_WaitingChairs", n=3):
        """three moulded seats on a beam, facing +y"""
        p = Prop(name, 29); L = .54 * n
        for k in range(n): chair_shell(p, Matrix.Translation(((k - (n - 1) / 2) * .54, 0, 0))); [p.tube([((k - (n - 1) / 2) * .54 + s * .10, .10, .415), ((k - (n - 1) / 2) * .54 + s * .08, -.02, .355), ((k - (n - 1) / 2) * .54 + s * .10, -.14, .415)], .010, "steel", 8, .04) for s in (-1, 1)]
        p.box((0, -.02, .335), (L - .06, .06, .04), "steel", .006)
        for s in (-1, 1): X = s * (L / 2 - .22); p.box((X, -.02, .19), (.05, .04, .30), "steel", .006); p.tube([(X, .24, .022), (X, .10, .05), (X, -.14, .05), (X, -.28, .022)], .016, "steel", 12, .05); [p.cyl((X, y, 0), (X, y, .024), .022, "rubber", 14, bev=.003) for y in (.24, -.28)]
        return p.done(1., .8, [((.5, 0, .44), .22, 1), ((.5, -.25, .7), .16, .8)])
    def stool_chair(down=False):
        """a stacking chair on its own, or on its back (it went over backwards: the feet are where they were)"""
        p = Prop("SM_AH_StackingChair" + ("_Down" if down else ""), 31); chair_shell(p, Matrix.Identity(4))
        for s in (-1, 1): p.tube([(s * .21, .22, .010), (s * .19, .17, .425), (s * .19, -.17, .425), (s * .21, -.25, .010)], .0095, "chrome", 12, .06); [p.cyl((s * .21, y, 0), (s * .21, y, .02), .014, "rubber", 12) for y in (.22, -.25)]
        p.cyl((-.19, .10, .425), (.19, .10, .425), .0085, "chrome", 10); p.cyl((-.19, -.12, .425), (.19, -.12, .425), .0085, "chrome", 10)
        if down: bmesh.ops.transform(p.bm, matrix=Matrix.Translation((0, -.25, .012)) @ Matrix.Rotation(1.74, 4, "X") @ Matrix.Translation((0, .25, 0)), verts=p.bm.verts); z = min(v.co.z for v in p.bm.verts); bmesh.ops.translate(p.bm, vec=(0, 0, .002 - z), verts=p.bm.verts)
        return p.done(1., .7, [((.05, 0, .44), .18, .9)])
    def television():
        """a set on a bracket, high on a wall: the origin is the middle of the back plate"""
        p = Prop("SM_AH_WardTelevision", 37); p.box((0, .012, 0), (.22, .024, .26), "steel", .004); p.tube([(0, .02, .02), (0, .22, .02)], .020, "steel", 12, 0); p.box((0, .36, -.055), (.40, .34, .016), "steel", .003); M = Matrix.Translation((0, .38, .165)) @ Matrix.Rotation(-.16, 4, "X")
        q = lambda *a: M @ V(*a); R = M.to_3x3().to_4x4(); p.box(q(0, .02, 0), (.56, .30, .43), "plastic", .018, R); p.box(q(0, -.17, -.01), (.40, .14, .30), "plastic", .03, R); p.box(q(-.05, .172, .01), (.42, .008, .35), "dark", .010, R)
        p.sheet(lambda u, v: q(-.05 + (u - .5) * .385, .174 + .014 * (1 - (2 * u - 1) ** 2) * (1 - (2 * v - 1) ** 2), .01 + (v - .5) * .30), 16, 14, "glass", .003); [p.cyl(q(.215, .165, .13 - .06 * k), q(.215, .188, .13 - .06 * k), .018, "chrome", 16, bev=.003) for k in range(2)]; [p.box(q(.215, .172, -.03 - .014 * k), (.07, .004, .005), "dark", 0, R) for k in range(9)]
        for s in (-1, 1): p.cyl(q(s * .02, -.05, .22), q(s * .22, -.10, .56), .0025, "chrome", 6)
        p.tube([(.05, .20, .05), (.12, .10, -.06), (.10, .02, -.30), (.10, .012, -.70)], .005, "rubber", 8, .06); return p.done(1., .5)
    def speaker():
        """a paging horn on a wall. The origin is the back plate"""
        p = Prop("SM_AH_PagingHorn", 41); p.box((0, .008, 0), (.10, .016, .14), "steel", .003); p.tube([(0, .01, 0), (0, .07, .0)], .014, "steel", 10, 0); M = Matrix.Translation((0, .085, 0)) @ Matrix.Rotation(-pi / 2 + .30, 4, "X") @ Matrix.Rotation(pi, 4, "Y") @ Matrix.Rotation(pi, 4, "Y")
        p.lathe([(0, -.045), (.045, -.045), (.050, -.035), (.050, .03), (.035, .045), (.040, .08), (.058, .12), (.090, .155), (.135, .18), (.142, .183), (.142, .186), (.134, .183), (.088, .158), (.0555, .122), (.0372, .081), (.0325, .048), (0, .048)], "tinplate", M, 48); p.lathe([(0, .06), (.022, .066), (.031, .11), (.026, .135), (0, .145)], "tinplate", M, 24)
        p.tube([(.02, .012, -.05), (.03, .012, -.30), (.03, .012, -.32)], .005, "plastic", 8, 0); return p.done(1.1, .9)
    def low_table():
        """magazines nobody will finish"""
        p = Prop("SM_AH_LowTable", 43); r = p.rng; p.box((0, 0, .42), (.95, .50, .026), "vinyl", .006); [p.tube([(s * .42, -.20, .0), (s * .42, -.20, .40), (s * .42, .20, .40), (s * .42, .20, .0)], .010, "chrome", 12, .04) for s in (-1, 1)]; p.box((0, 0, .20), (.80, .36, .010), "steel", .003)
        for k in range(8): a = r.uniform(-.8, .8); c = V(r.uniform(-.3, .3), r.uniform(-.12, .12), .434 + .004 * k); p.box(c, (.20, .27, .004), ("red", "purple", "paper", "yellow", "leather")[k % 5], .001, Matrix.Rotation(a, 4, "Z")); p.box(c + V(0, 0, .0022), (.15, .19, .0006), "paper", 0, Matrix.Rotation(a, 4, "Z"))
        p.lathe([(0, .002), (.026, .002), (.034, .085), (.036, .085), (.028, 0), (0, 0)], "paper", Matrix.Translation((.33, .15, .433)), 22); p.lathe([(0, .002), (.026, .002), (.034, .085), (.036, .085), (.028, 0), (0, 0)], "paper", Matrix.Translation((-.36, .10, .461)) @ Matrix.Rotation(pi / 2, 4, "Y"), 22); return p.done(1., .5, [((.1, 0, .43), .22, .9)])

    # ------------------------------------------------------------------ lift and stairs
    def lift():
        """what a bed lift's doors run in. In a 2 m stretch of wall, 3.2 high, opening 1.5 x 2.1. Placed like tile_wall. The doors and the car belong to AAHLift"""
        p = Prop("SM_AH_LiftDoors", 47); D = .22
        for x in (.125, 1.875): p.box((x, -D / 2 + .02, 1.049), (.25, D, 2.098), "steel", .008, cuts=0); p.box((x + (.128 if x < 1 else -.128), -D / 2, 1.05), (.012, D, 2.10), "steel", .002)
        p.box((1, -D / 2 + .02, 2.27), (2.0, D, .34), "steel", .008); p.box((1, -.03, 2.82), (2.0, .06, .76), "plaster", 0, cuts=8)
        p.box((1, -.10, .004), (1.5, .24, .008), "steel", .002); [p.box((1, y, .009), (1.48, .012, .004), "dark", 0) for y in (-.13, -.07)]
        p.box((1, .034, 2.30), (.52, .02, .15), "dark", .004); letters(p, "B   G   1   2", (1, .045, 2.30), .050, "plastic"); p.box((1.0 + .040, .046, 2.255), (.05, .003, .008), "red", 0)
        p.box((1.875, .036, 1.12), (.11, .012, .24), "steel", .004); [(p.cyl((1.875, .040, z), (1.875, .052, z), .024, "plastic", 24, bev=.003), p.lathe([(.026, .002), (.030, .004), (.034, .002), (.034, 0), (.026, 0)], "chrome", Matrix.Translation((1.875, .042, z)) @ Matrix.Rotation(-pi / 2, 4, "X"), 28)) for z in (1.17, 1.07)]
        letters(p, "BEDS AND THEATRE CASES ONLY", (1, .0205 + .001, 2.17), .030, "red"); return p.done(1.1, .75, [((1.86, .05, 1.1), .12, .9)])
    def lift_leaf():
        """one of its doors, .75 x 2.09, both faces alike. Origin: the bottom of the edge where they meet; it runs to -x"""
        p = Prop("SM_AH_LiftLeaf", 48); X = -.375; p.box((X, 0, 1.055), (.748, .035, 2.09), "steel", .004, cuts=12); r = p.rng
        for y in (-1, 1):
            [p.box((X, y * .0185, z), (.70, .003, .006), "dark", 0) for z in (.32, 1.02)]; p.box((-.006, y * .012, 1.055), (.010, .010, 2.08), "rubber", .001)
            for k in range(9): a, z, L = r.uniform(.03, .22), r.uniform(.7, 1.5), r.uniform(.05, .24); p.cyl((-a, y * .0182, z), (-a - .02, y * .0182, z + L), .0013, "dark", 4)          # somebody wanted to get in
        return p.done(1.0, .7, [((-.05, .02, 1.15), .34, 1), ((-.25, .02, .5), .20, .9), ((-.1, -.02, 1.0), .20, .8)])
    def lift_car():
        """the car: 1.70 wide, 2.30 deep, 2.24 high. Origin on the floor in the middle of the doorway; it goes back along -y from -.16"""
        p = Prop("SM_AH_LiftCar", 49); W, D0, D1, H = 1.72, -.15, -2.50, 2.24; Y = (D0 + D1) / 2; L = D0 - D1
        p.box((0, Y, -.012), (W, L, .024), "rubber", 0, cuts=8); [p.box((x, Y, .002), (.004, L, .004), "dark", 0) for x in lin(-.8, .8, 17)]
        for s in (-1, 1):
            for k in range(3): y = D1 + L * (k + .5) / 3; p.box((s * (W / 2), y, H / 2), (.02, L / 3 - .006, H), "steel", .003, cuts=6)
            p.tube([(s * (W / 2 - .01), D1 + .20, .92), (s * (W / 2 - .06), D1 + .20, .92), (s * (W / 2 - .06), D0 - .35, .92), (s * (W / 2 - .01), D0 - .35, .92)], .018, "chrome", 14, .03); p.box((s * (W / 2 - .018), Y, .28), (.016, L - .1, .16), "vinyl", .004); p.box((s * (.75 + .055), D0 - .012, H / 2), (.11, .024, H), "steel", .003)
        for k in range(2): p.box((-W / 4 + W / 2 * k, D1, H / 2), (W / 2 - .006, .02, H), "steel", .003, cuts=6)
        p.box((0, D1 + .06, .92), (1.4, .02, .05), "chrome", .006); [p.box((x, D1 + .035, .92), (.03, .05, .03), "steel", .003) for x in (-.6, .6)]
        p.box((0, D0 - .012, 2.17), (1.5, .024, .14), "steel", .003); p.box((0, Y, H + .01), (W, L, .02), "enamel", 0, cuts=6); p.box((0, Y, H - .012), (.62, .62, .02), "steel", .004); p.box((0, Y, H - .024), (.56, .56, .006), "panel", 0)
        M = Matrix.Rotation(-pi / 2, 4, "Z"); X = W / 2 - .012                                                                   # the buttons, on your right as you turn round
        p.box((-X, D0 - .30, 1.22), (.012, .16, .52), "steel", .004)
        for k, t in enumerate(("2", "1", "G", "B")): z = 1.38 - .09 * k; p.cyl((-X + .004, D0 - .32, z), (-X + .018, D0 - .32, z), .021, "plastic" if t != "B" else "red", 22, bev=.003); letters(p, t, (-X + .0065, D0 - .265, z), .024, "dark", face=(1, 0, 0))
        p.box((-X + .006, D0 - .30, 1.02), (.004, .11, .05), "dark", 0)
        # what was brought up in it last
        p.sheet(lambda u, v: V(-.35 + .9 * u + .05 * noise.noise(V(u * 5, v * 5, 1)), D1 + .55 + .62 * v + .05 * noise.noise(V(u * 5, v * 4, 7)), .006 + .035 * abs(noise.fractal(V(u * 4, v * 5, 3), 1, 2, 4))), 60, 44, "cloth", .002)
        return p.done(1.1, .8, [((.1, D1 + .85, .02), .55, 1), ((.3, D1, .9), .42, 1), ((-.86, D1 + .8, 1.0), .30, .9), ((.86, D0 - .7, 1.2), .24, .8), ((-.85, D0 - .30, 1.12), .10, .9)])
    def fuse():
        """a cartridge fuse lying down: 11 cm of china with brass ends"""
        p = Prop("SM_AH_PU_Fuse", 51); R, z = .0135, .0150; p.cyl((-.036, 0, z), (.036, 0, z), R, "paper", 36, bev=.0008)
        for s in (-1, 1): p.cyl((s * .030, 0, z), (s * .046, 0, z), R + .0012, "brass", 36, bev=.0012); p.box((s * .053, 0, z), (.018, .0035, .017), "brass", .0008)
        T = Matrix.Translation((0, 0, z)); p.sheet(lambda u, v: T @ V((u - .5) * .040, (R + .0004) * math.sin((v - .5) * 1.7), (R + .0004) * math.cos((v - .5) * 1.7)), 12, 12, "yellow", .0003); [p.sheet(lambda u, v, k=k: T @ V(-.014 + .007 * k + .003 * u, (R + .0008) * math.sin((v - .5) * 1.0), (R + .0008) * math.cos((v - .5) * 1.0)), 2, 8, "dark", .0002) for k in (0, 1, 3)]
        return p.done(.5, .1)
    def fuse_switch():
        """the handle on the box's switch, on its pivot"""
        p = Prop("SM_AH_FuseSwitch", 52); p.cyl((-.075, 0, 0), (.075, 0, 0), .009, "steel", 16); p.tube([(-.05, 0, 0), (-.05, .085, 0), (.05, .085, 0), (.05, 0, 0)], .010, "red", 12, .022); return p.done(.7, .3)
    def stair_gate():
        """the stairs, behind a folding steel gate somebody chained. Same 2 m stretch; flights going down behind it"""
        p = Prop("SM_AH_StairGate", 53); D = .22
        for x in (.10, 1.90): p.box((x, -D / 2 + .02, 1.069), (.20, D, 2.138), "enamel", .006, cuts=0)
        p.box((1, -D / 2 + .02, 2.24), (2.0, D, .20), "enamel", .006); p.box((1, -.03, 2.77), (2.0, .06, .86), "plaster", 0, cuts=8); n = 9
        for z in (.05, 2.08): p.box((1, -.06, z), (1.6, .05, .035), "steel", .004)
        for k in range(n + 1): x = .24 + k * 1.52 / n; p.box((x, -.06, 1.06), (.022, .016, 2.0), "steel", .003)
        for k in range(n):
            x0, x1 = .24 + k * 1.52 / n, .24 + (k + 1) * 1.52 / n
            for j in range(5): z = .16 + j * .38; p.box(((x0 + x1) / 2, -.045, z + .18), (math.hypot(x1 - x0, .34), .004, .020), "steel", .001, Matrix.Rotation(-math.atan2(.34, x1 - x0), 4, "Y")); p.box(((x0 + x1) / 2, -.073, z + .18), (math.hypot(x1 - x0, .34), .004, .020), "steel", .001, Matrix.Rotation(math.atan2(.34, x1 - x0), 4, "Y")); p.cyl((x0, -.08, z + .01), (x0, -.036, z + .01), .007, "steel", 8)
        for k in range(17): a = k / 16 * 2 * pi; c = V(1.68 + .085 * math.cos(a), -.055 + .05 * math.sin(a), 1.08 - .05 * math.sin(a / 2)); T = V(-math.sin(a), .6 * math.cos(a), 0).normalized(); U = V(0, 0, 1) if k % 2 else T.cross(V(0, 0, 1)); p.tube([c + T * .018 * math.cos(b) + U * .010 * math.sin(b) for b in lin(0, 2 * pi, 11)[:-1]], .0035, "steel", 6, 0, True)
        p.box((1.70, .012, .985), (.055, .022, .05), "brass", .006); p.tube([(1.683, .012, 1.005), (1.683, .012, 1.045), (1.717, .012, 1.045), (1.717, .012, 1.005)], .004, "chrome", 8, .012)
        for k in range(9): y, z = -.34 - .27 * k, -.02 - .17 * k; p.box((1, y, z - .05), (1.76, .30, .14), "plaster", .004); p.box((1, y + .138, z + .021), (1.70, .03, .006), "rubber", .001)                                          # the flight going down
        for x in (.12, 1.88): p.box((x, -1.5, 0.3), (.02, 2.9, 5.0), "plaster", 0, cuts=4)
        p.box((1, -1.5, 2.36), (1.8, 2.9, .04), "plaster", 0); p.box((1, -2.94, 0.3), (1.8, .02, 5.0), "plaster", 0, cuts=3); p.tube([(1.80, -.30, .95), (1.80, -2.75, -.62)], .020, "steel", 12, 0)
        return p.done(1.1, 1., [((1.5, -.05, 1.1), .30, 1), ((.6, -.05, .4), .25, .8)])
    def fuse_box():
        """the lift's supply: a wall cabinet with the door open and three empty holders. Origin: the middle of its back"""
        p = Prop("SM_AH_FuseBox", 59); W, H, D = .46, .62, .16
        for c, d in (((0, .004, 0), (W, .008, H)), ((-W / 2 + .004, D / 2, 0), (.008, D, H)), ((W / 2 - .004, D / 2, 0), (.008, D, H)), ((0, D / 2, H / 2 - .004), (W, D, .008)), ((0, D / 2, -H / 2 + .004), (W, D, .008))): p.box(c, d, "enamel", .002)
        M = Matrix.Translation((-W / 2, D, 0)) @ Matrix.Rotation(1.95, 4, "Z"); p.box(M @ V(W / 2, 0, 0), (W, .010, H), "enamel", .003, M.to_3x3().to_4x4(), cuts=0); f = (M.to_3x3() @ V(0, 1, 0)); letters(p, "LIFT  415 V", M @ V(W / 2, .007, .12), .040, "red", face=tuple(f)); p.box((0, .02, 0), (W - .06, .012, H - .08), "dark", .002)
        for k in range(3): x = -.12 + .12 * k; p.box((x, .045, .10), (.075, .05, .20), "plastic", .006); [p.box((x, .078, .10 + s * .065), (.030, .030, .022), "brass", .002) for s in (-1, 1)]; k == 1 and p.cyl((x, .085, .045), (x, .085, .155), .014, "paper", 18, bev=.002)
        p.box((0, .05, -.15), (.16, .06, .14), "dark", .006); p.cyl((0, .10, .255), (0, .115, .255), .012, "glass", 16)
        for k in range(6): x = -.17 + .066 * k; p.tube([(x, .035, .21), (x + .01, .05, .26), (x * .3, .06, .29), (x * .2, .06, .34)], .005, ("dark", "red", "yellow", "purple", "dark", "red")[k], 8, .03)
        p.cyl((0, .06, H / 2), (0, .06, H / 2 + 1.0), .022, "steel", 16); return p.done(1.1, 1.)

    def ceiling_day(): return B.ceiling("SM_AH_Ceiling_Day", 8, 8, {(3, 3), (4, 3), (9, 9), (10, 9)}, {(1, 7), (2, 7), (2, 8), (6, 6), (7, 6), (6, 7), (11, 2), (11, 3), (0, 0), (5, 11), (12, 12), (8, 1)}, {(3, 8), (7, 7), (10, 3), (1, 1), (5, 12)}, (((4.0, 4.0, .32), (4.8, 4.5, .3), .95), ((1.5, 5.0, .3), (2.1, 5.7, .3), .7), ((6.9, 1.6, .3), (7.4, 2.3, .3), .6), ((4.3, 3.8, .3), (3.5, 4.6, .3), .75)), 61, .26)
    def ceiling_wash(): return B.ceiling("SM_AH_Ceiling_Wash", 4, 6, {(3, 4), (4, 4)}, {(1, 7), (2, 7), (2, 8), (5, 1), (0, 3), (6, 9)}, {(1, 6), (5, 2)}, (((1.3, 4.6, .3), (1.9, 5.2, .3), .7), ((3.4, .8, .3), (2.9, 1.5, .3), .5)), 67, .25)
    S = {"sign_" + k: (lambda n=n, s=s: sign(n, s)) for k, n, s in (("wash", "SM_AH_Sign_Washroom", "WASHROOM"), ("bank", "SM_AH_Sign_TissueBank", "TISSUE BANK"), ("xray", "SM_AH_Sign_XRay", "X-RAY"), ("day", "SM_AH_Sign_DayRoom", "DAY ROOM"), ("lift", "SM_AH_Sign_Lift", "LIFT AND STAIRS"), ("ward", "SM_AH_Sign_Ward", "WARD 1"), ("cold", "SM_AH_Sign_ColdStore", "COLD STORE"))}
    return dict(S, casing=casing, casing_deep=lambda: casing("SM_AH_DoorCasing_Deep", .26), bath=bath, basin=basin, silver=silver, silver_broken=lambda: silver("SM_AH_WashMirror_Broken", True), dewar=dewar, dewar_open=lambda: dewar("SM_AH_Dewar_Open", True), specimens=specimens, bench=bench, xray_table=xray_table, booth=booth, desk=desk, chairs=chairs, chair=stool_chair, chair_down=lambda: stool_chair(True), television=television, speaker=speaker,
                low_table=low_table, lift=lift, liftleaf=lift_leaf, liftcar=lift_car, fuse=fuse, fuseswitch=fuse_switch, stairgate=stair_gate, fusebox=fuse_box, ceiling_day=ceiling_day, ceiling_wash=ceiling_wash)
