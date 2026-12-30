"""archive_props.py - what's in the archive. Same rules as farm_props.py: metres, origin on the floor, one mesh, slots. Against a wall: wall at y = 0, facing +y. Hung things: origin where they hang from.
"World" ones (ground, cloths, partitions, numbers) are in their room's own metres, so they go at its corner."""
import math, random
import bpy, bmesh
from mathutils import Vector, Matrix, noise
import archive_plan as P
pi = math.pi

def make(B):
    Base, lin = B.Prop, B.lin
    V = lambda *a: Vector(a); RZ = lambda a: Matrix.Rotation(a, 4, "Z"); RX = lambda a: Matrix.Rotation(a, 4, "X"); RY = lambda a: Matrix.Rotation(a, 4, "Y"); TR = lambda *a: Matrix.Translation(a); fr = lambda x, y, z, o=5: noise.fractal(V(x, y, z), 1, 2, o)
    class Prop(Base):
        def __init__(s, name, seed=0): super().__init__("SM_AH_A_" + name, seed); s.pics = []; s.own = {}
        def picture(s, c, r, u, w, h, slot, rect=(0, 0, 1, 1), n=1, round=False):
            c, r, u = Vector(c), Vector(r).normalized(), Vector(u).normalized(); b = bmesh.new()
            if round: b.faces.new([b.verts.new(c + r * (math.cos(k * pi / 32) * w / 2) + u * (math.sin(k * pi / 32) * h / 2)) for k in range(64)]); n = 0
            G = [] if round else [[b.verts.new(c + r * ((i / n - .5) * w) + u * ((j / n - .5) * h)) for j in range(n + 1)] for i in range(n + 1)]
            for i in range(n):
                for j in range(n): b.faces.new((G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1]))
            s._take(b, slot, smooth=False); s.pics.append((c, r, u, w, h, B.SLOTS.index(slot), rect))
        def done(s, grime=1., rust=.35, bloods=(), clean=()):
            pics = s.pics; ob = super().done(grime, rust, bloods, clean); me = ob.data; L = me.uv_layers[0].data
            if pics or s.own:
                S = {}
                for q in pics: S.setdefault(q[5], []).append(q)
                own = {B.SLOTS.index(k): f for k, f in s.own.items()}
                for f in me.polygons:
                    if f.material_index in own:
                        for li in f.loop_indices: L[li].uv = own[f.material_index](me.vertices[me.loops[li].vertex_index].co, f)
                        continue
                    for c, r, u, w, h, m, (a0, b0, a1, b1) in S.get(f.material_index, ()):
                        d = f.center - c
                        if abs(d.dot(r)) < w / 2 and abs(d.dot(u)) < h / 2 and abs(d.dot(r.cross(u))) < .01:
                            for li in f.loop_indices: e = me.vertices[me.loops[li].vertex_index].co - c; L[li].uv = (a0 + (a1 - a0) * (e.dot(r) / w + .5), b0 + (b1 - b0) * (e.dot(u) / h + .5))
                            break
            return ob
    L = {}
    def prop(f): L[f.__name__] = f; return f
    PLATE = lambda k: ((k % 2) / 2, 1 - (k // 2 + 1) / 8, (k % 2 + 1) / 2, 1 - (k // 2) / 8)
    CARD = lambda k: ((k % 4) / 4, 1 - (k // 4 + 1) / 2, (k % 4 + 1) / 4, 1 - (k // 4) / 2)
    def wheel(p, c, r, m="steel", spokes=5, y=(0, 1, 0)):
        """a hand wheel standing off a face that looks along +y"""
        x, yy, z = c; n = 40; p.tube([(x + r * math.cos(2 * pi * k / n), yy, z + r * math.sin(2 * pi * k / n)) for k in range(n)], .017, m, 10, 0, True); [p.cyl((x, yy, z), (x + r * math.cos(a), yy, z + r * math.sin(a)), .011, m, 8) for a in (2 * pi * (k + .25) / spokes for k in range(spokes))]; p.cyl((x, yy - .14, z), (x, yy + .02, z), .035, m, 18, bev=.005)
    def plate(p, x, y, z, k, w=.62):                                                    # VAULT number, up on the frame
        s = str(k); h = .22; p.box((x, y - .012, z), (w + .04, .022, h + .04), "brass", .004); q = h * .667
        for i, c in enumerate(s): X = x + ((len(s) - 1) / 2 - i) * q; p.picture((X, y + .0005, z), (-1, 0, 0), (0, 0, 1), q, h, "a_digits", (int(c) / 11, 0, (int(c) + 1) / 11, 1))
        side = (w - q * len(s)) / 2
        for sg in (-1, 1): p.picture((x + sg * (w - side) / 2, y + .0005, z), (-1, 0, 0), (0, 0, 1), side, h, "a_digits", (10.2 / 11, 0, 10.6 / 11, 1))

    # ------------------------------------------------------------------ the vaults
    W, H, F_ = 2.5, 2.9, .34
    @prop
    def vaultframe():
        """goes in a vault's doorway, on the plan's line. +y is the hall. The leaf's hinge is at x = -1.42, y = .37"""
        p = Prop("VaultFrame", 1)
        for x in (-1, 1): p.box((x * (W / 2 + .13), 0, H / 2 + .10), (.30, 2 * F_, H + .20), "a_vault", .02)
        p.box((0, 0, H + .13), (W + .56, 2 * F_, .30), "a_vault", .02); p.box((0, 0, .012), (W + .02, 2 * F_, .024), "steel", .003); [p.box((0, y, .026), (W, .10, .004), "f_hazard", 0) for y in (-.26, .26)]
        for x in (-1, 1):
            for z in lin(.35, 2.55, 6): p.cyl((x * (W / 2 - .021), .05, z), (x * (W / 2 - .010), .05, z), .040, "dark", 18)                 # where the bolts go
            for z in lin(.15, 2.95, 9): p.bolt((x * (W / 2 + .13), F_, z), (0, 1, 0), .017)
        for x in lin(-1.2, 1.2, 9): p.bolt((x, F_, H + .20), (0, 1, 0), .017)
        for z in (.55, 2.35): p.cyl((-1.42, .40, z - .20), (-1.42, .40, z + .20), .055, "steel", 22, bev=.008); p.box((-1.36, .345, z), (.18, .03, .34), "steel", .006)
        return p.done(1.1, .8)
    def clawed(p, y, goes, r):
        """nails, four at a time: in deep, skidding out as they give, metal turned up bright along both sides. (x, z, which way, how long, how hard)"""
        cut, burr = bmesh.new(), bmesh.new()
        for x, z, way, L, hard in goes:
            bend = r.uniform(-.55, .55); reach = (.0, .018, .020, -.004)
            for f in range(4):
                if r.random() < .12: continue
                n = 22; l = L * r.uniform(.6, 1.) * (1 - .14 * abs(f - 1.4)); w0 = .0021 * (.6 + .6 * hard) * r.uniform(.75, 1.3); ph = r.uniform(0, 6); a = way + (f - 1.5) * r.uniform(.015, .05)
                P = V(x + (f - 1.5) * .0205 * math.sin(-way) - reach[f] * math.cos(way), 0, z + (f - 1.5) * .0205 * math.cos(way) - reach[f] * math.sin(way)); rows = []; gap = r.random() < .3 and r.randint(9, 15)
                for q in range(n + 1):
                    t = q / n; b = a + bend * t * t + .05 * math.sin(t * 9 + ph) + r.gauss(0, .035); P = P + V(math.cos(b), 0, math.sin(b)) * (l / n); N = V(-math.sin(b), 0, math.cos(b)); w = w0 * min(1, t * 9) ** .5 * (1 - t) ** .6 * (1 + .30 * math.sin(t * 31 + ph) + r.gauss(0, .12)) + .00025
                    if gap and gap <= q <= gap + 1: w *= .12
                    h = .0016 * hard * (1 - .7 * t) * r.uniform(.5, 1.4); rows.append((P, N, w, h))
                for m, prof in ((cut, ((-1., .0004), (0, .0003), (1., .0004))), (burr, ((-1.9, .0002), (-1.25, 1), (-.9, .0005))), (burr, ((.9, .0005), (1.25, 1), (1.9, .0002)))):
                    G = [[m.verts.new(P + N * (u * w) + V(0, y - (h if k == 1 else k), 0)) for u, k in prof] for P, N, w, h in rows]
                    for A, B_ in zip(G[:-1], G[1:]):
                        for c0 in range(2): m.faces.new((A[c0], A[c0 + 1], B_[c0 + 1], B_[c0]))
        for m in (cut, burr):
            bmesh.ops.recalc_face_normals(m, faces=m.faces[:]); m.normal_update()
            if sum(fc.normal.y for fc in m.faces) > 0: bmesh.ops.reverse_faces(m, faces=m.faces[:])
        p._take(cut, "dark"); p._take(burr, "chrome")
    @prop
    def vaultleaf():
        """hinge at the origin; shut it runs along +x; its outside looks along +y"""
        p = Prop("VaultLeaf", 2); w = 2.78; T_ = .26; c = w / 2 + .03; p.box((c, -.005 + T_ / 2, 1.50), (w, T_, 2.96), "a_vault", .03); p.box((c, -.10, 1.50), (W - .06, .22, 2.80), "steel", .02)
        for z in (.42, 1.50, 2.58): p.box((c, T_ + .015, z), (w - .3, .05, .16), "a_vault", .010)
        for x in (.45, 2.39): p.box((x, T_ + .012, 1.50), (.14, .044, 2.5), "a_vault", .010)
        for z in lin(.35, 2.55, 6): p.cyl((c + W / 2 - .05, -.10, z), (c + W / 2 + .06, -.10, z), .034, "chrome", 20, bev=.006)
        for x in lin(.25, 2.6, 8): [p.bolt((x, T_, z), (0, 1, 0), .016) for z in (.13, 2.87)]
        wheel(p, (c, T_ + .17, 1.16), .30, "steel", 5); p.cyl((c, T_, 1.16), (c, T_ + .06, 1.16), .12, "steel", 28, bev=.012); [p.box((c + s * .52, T_ + .05, 1.16), (.70, .035, .05), "chrome", .006) for s in (-1, 1)]
        p.cyl((c, T_ - .01, 2.02), (c, T_ + .05, 2.02), .19, "a_vault", 32, bev=.012); p.cyl((c, T_ + .04, 2.02), (c, T_ + .054, 2.02), .125, "dark", 28); [p.bolt((c + .158 * math.cos(a), T_ + .05, 2.02 + .158 * math.sin(a)), (0, 1, 0), .012) for a in lin(0, 2 * pi * 7 / 8, 8)]
        for z in (.55, 2.35): p.cyl((0, .03, z - .19), (0, .03, z - .02), .052, "steel", 20); p.box((.10, .03, z), (.26, .06, .30), "steel", .01)
        r = random.Random(29); clawed(p, -.2105, [(c + r.gauss(x, .05), r.gauss(z, .05), a + r.gauss(0, .10), L * r.uniform(.8, 1.25), d) for x, z, a, L, d in
            ((.22, 1.42, -1.72, .52, 1.), (.40, 1.38, -1.50, .40, .8), (.02, 1.30, -1.85, .34, .6), (.62, 1.16, -1.35, .30, .9), (1.02, 1.32, -1.50, .30, 1.), (1.06, 1.02, -1.62, .22, .8), (1.03, .74, -1.45, .26, .9), (-.42, .98, -2.05, .40, .7), (-.10, .62, -1.55, .24, .5), (.55, .50, -1.10, .20, .6))], r)          # somebody's been at it, on the inside. With what they had
        return p.done(1.1, .8)
    def shut(name, seed, what):
        """a vault nobody's opening: 2.2 x 2.8 on the wall"""
        p = Prop(name, seed); r = random.Random(seed); w, h = 1.84, 2.36
        for x in (-1, 1): p.box((x * 1.03, .11, 1.36), (.22, .22, 2.72), "a_vault", .014)
        p.box((0, .11, 2.62), (2.28, .22, .26), "a_vault", .014); p.box((0, .03, .02), (2.2, .30, .04), "steel", .004)
        if what == "bulge":                                                             # something inside has been at it
            b = bmesh.new(); n = 46; q = [(r.uniform(-.55, .55), r.uniform(.7, 2.0), r.uniform(.16, .30), r.uniform(.05, .12)) for _ in range(7)]
            def f(u, v): x, z = (u - .5) * w, .08 + v * h; k = sum(a * math.exp(-((x - X) ** 2 + (z - Z) ** 2) / (s * s)) for X, Z, s, a in q); e = min(u, 1 - u, v, 1 - v); return V(x, .17 + .10 * min(1, e * 6) * math.exp(-((x / .8) ** 2 + ((z - 1.3) / 1.) ** 2)) + k * min(1, e * 8), z)
            G = [[b.verts.new(f(i / n, j / n)) for j in range(n + 1)] for i in range(n + 1)]
            for i in range(n):
                for j in range(n): b.faces.new((G[i][j], G[i][j + 1], G[i + 1][j + 1], G[i + 1][j]))
            p._take(b, "a_vault"); wheel(p, (.05, .52, 1.12), .22, "steel", 5)
        else:
            p.box((0, .12, .08 + h / 2), (w, .16, h), "a_vault", .02); [p.box((0, .205, z), (w - .2, .03, .11), "a_vault", .008) for z in (.40, 1.30, 2.22)]; [p.cyl((-.94, .20, z - .13), (-.94, .20, z + .13), .038, "steel", 18, bev=.006) for z in (.5, 2.0)]; wheel(p, (.10, .33, 1.06), .22, "steel", 5); p.cyl((.10, .2, 1.06), (.10, .24, 1.06), .09, "steel", 24, bev=.01)
            z = 1.76; p.cyl((0, .19, z), (0, .235, z), .15, "a_vault", 28, bev=.01); p.cyl((0, .225, z), (0, .238, z), .10, "a_port" if what == "lit" else "dark", 24); [p.bolt((.125 * math.cos(a), .235, z + .125 * math.sin(a)), (0, 1, 0), .010) for a in lin(0, 2 * pi * 5 / 6, 6)]
            if what == "lit": [p.box((x, .2385, z), (l, .001, .012), "dark", 0, RY(a)) for x, l, a in ((-.03, .13, 1.2), (.0, .15, 1.3), (.03, .14, 1.45), (.055, .10, 1.7))]                              # fingers? it's only there on some of them
        if what == "chained":
            for a, z0, z1 in ((0, .55, 1.95), (1, 1.95, .55)):
                n = 46
                for k in range(n): t = (k + .5) / n; c = V(-1.02 + 2.04 * t, .285 + .02 * a + .05 * math.sin(pi * t), z0 + (z1 - z0) * t - .10 * math.sin(pi * t)); M = TR(*c) @ RY(-math.atan2(z1 - z0, 2.04)) @ RX(pi / 2 * (k % 2)); p.tube([M @ V(x, y, 0) for x, y in ((-.034, -.014), (.034, -.014), (.034, .014), (-.034, .014))], .0062, "steel", 6, .013, True)
            p.box((.0, .37, 1.18), (.11, .05, .13), "brass", .012); [p.box((x, .21, z), (.10, .03, .30), "q_iron", .004) for x in (-.93, .93) for z in (.8, 1.7)]
        for x in (-1, 1): [p.bolt((x * 1.03, .22, z), (0, 1, 0), .013) for z in lin(.12, 2.62, 7)]
        p.box((.66, .215, 1.55), (.24, .02, .30), "brass", .003); p.picture((.66, .2262, 1.55), (-1, 0, 0), (0, 0, 1), .20, .25, "a_cards", CARD({"bulge": 7, "lit": 5, "chained": 7}.get(what, 6)))
        return p.done(1.2, .9)
    for k, q in (("plain", "Plain"), ("lit", "Lit"), ("bulge", "Bulge"), ("chained", "Chained")): L["shut_" + k] = lambda k=k, q=q: shut("Shut_" + q, 3 + len(k), k)
    @prop
    def leverbox():
        """shuts the vault it's wired to. Against a wall, .5 up"""
        p = Prop("LeverBox", 8); p.box((0, .09, 1.15), (.34, .18, .62), "a_vault", .012); p.box((0, .187, 1.15), (.26, .012, .52), "f_hazard", .004); p.box((0, .196, 1.15), (.05, .012, .40), "dark", .003); p.cyl((.10, .19, 1.42), (.10, .215, 1.42), .020, "steel", 16); p.tube([(0, .08, 1.46), (0, .08, 2.6)], .020, "steel", 12, 0); return p.done(1., .7)
    @prop
    def lever(): p = Prop("Lever", 9); p.cyl((-.05, 0, 0), (.05, 0, 0), .030, "steel", 18, bev=.004); p.box((0, .06, .10), (.026, .02, .24), "steel", .004, RX(-.35)); p.cyl((-.06, .105, .215), (.06, .105, .215), .020, "red", 18, bev=.006); return p.done(.7, .5)
    for k in range(5):
        def c_(k=k): p = Prop("DoorCard_%d" % k, 10); p.box((0, .012, 1.48), (.38, .024, .48), "brass", .005); p.picture((0, .0245, 1.48), (-1, 0, 0), (0, 0, 1), .33, .43, "a_cards", CARD(k)); p.box((0, .03, 1.73), (.30, .05, .025), "brass", .006); return p.done(.6, .2)
        L["doorcard_%d" % k] = c_
    @prop
    def numbers():
        """every plate in the stack, in the hall's own metres"""
        import archive_layout as Y
        p = Prop("Numbers", 11)
        for k, x, s, z, open_ in Y.vault_spots():
            b = bmesh.new(); q = Prop("t", 1); plate(q, 0, (.225 if not open_ else .345), 2.62 if not open_ else 3.03, k, .52 if not open_ else .70); M = TR(x, 0, z) if s else TR(x, 12., z) @ RZ(pi); y0 = .0 if open_ else .062
            M = TR(x, y0, z) if s else TR(x, 12. - y0, z) @ RZ(pi)
            q.bm.transform(M); me = bpy.data.meshes.new("q"); q.bm.to_mesh(me); p.bm.from_mesh(me); bpy.data.meshes.remove(me)
            for c, r, u, w, h, m, rect in q.pics: p.pics.append((M @ c, (M.to_3x3() @ r), u, w, h, m, rect))
        return p.done(.7, .2)

    # ------------------------------------------------------------------ the gantries
    def rail(p, x0, y0, x1, y1, z=0.):
        n = max(1, round(math.hypot(x1 - x0, y1 - y0) / 1.5)); [p.cyl((x0 + (x1 - x0) * k / n, y0 + (y1 - y0) * k / n, z), (x0 + (x1 - x0) * k / n, y0 + (y1 - y0) * k / n, z + 1.08), .021, "steel", 12) for k in range(n + 1)]; [p.cyl((x0, y0, z + q), (x1, y1, z + q), r, "steel", 12) for q, r in ((1.08, .024), (.56, .016))]
        L_ = math.hypot(x1 - x0, y1 - y0); p.box(((x0 + x1) / 2, (y0 + y1) / 2, z + .06), (L_, .010, .12), "steel", 0, RZ(math.atan2(y1 - y0, x1 - x0)))
    def deck(name, seed, railed, broke=False):
        """3 m along x, 1.5 out from the wall (y 0 to 1.5). The top's at z = 0"""
        p = Prop(name, seed); d = 1.5
        if broke:
            p.box((-.75, d / 2, -.02), (1.5, d, .04), "a_tread", .003); p.box((.55, d / 2 + .1, -.52), (1.4, d, .04), "a_tread", .003, RY(.72) @ RX(.12)); p.tube([(-1.5, d, 1.08), (-.2, d, 1.08), (.5, d + .1, .5), (1.0, d + .2, -.8)], .024, "steel", 12, .3); [p.cyl((x, d, 0), (x, d, 1.08), .021, "steel", 12) for x in (-1.5, 0)]
        else: p.box((0, d / 2, -.02), (3.0, d, .04), "a_tread", 0)
        [p.box((0 if not broke else -.75, y, -.13), (3.0 if not broke else 1.5, .08, .18), "steel", .004) for y in (.08, d - .05)]
        for x in (-1.5, 0): p.box((x, d / 2, -.12), (.07, d, .14), "steel", .004); p.tube([(x, .02, -1.05), (x, .06, -1.05), (x, d - .12, -.20)], .028, "steel", 12, .04); p.box((x, .012, -1.0), (.16, .024, .30), "steel", .004)
        if railed and not broke: rail(p, -1.5, d - .03, 1.5, d - .03)
        return p.done(1.2, 1.)
    L["gantry"], L["gantry_bare"], L["gantry_broken"] = lambda: deck("Gantry", 12, True), lambda: deck("Gantry_Bare", 13, False), lambda: deck("Gantry_Broken", 14, True, True)
    @prop
    def bridge():
        """across the hall between the gantries: 9 m along y from its origin, 1.5 wide. The top's at z = 0"""
        p = Prop("Bridge", 15); p.box((0, 4.5, -.02), (1.5, 9.0, .04), "a_tread", 0); [p.box((x, 4.5, -.15), (.09, 9.0, .24), "steel", .005) for x in (-.70, .70)]; [p.box((0, y, -.12), (1.4, .07, .14), "steel", .004) for y in lin(.5, 8.5, 9)]; [rail(p, x, 0, x, 9) for x in (-.72, .72)]; return p.done(1.2, 1.)
    @prop
    def gantrystair():
        """from the floor at x = 0 up 4 m at x = 5.2, 1 m wide (y 0 to 1), and a landing 1.2 on"""
        p = Prop("GantryStair", 16); n = 20; R_, G_ = 4. / n, 5.2 / n
        for k in range(n - 1): p.box((G_ * (k + .5) + .01, .5, R_ * (k + 1) - .02), (G_ + .03, .94, .04), "a_tread", .003)
        p.box((5.64, .5, 3.98), (1.42, 1.0, .04), "a_tread", 0); a = math.atan2(4, 5.2); l = math.hypot(4, 5.2)
        for y in (.015, .985): p.box((2.6, y, 1.92), (l + .1, .03, .26), "steel", .004, RY(-a)); [p.cyl((G_ * k, y, R_ * k), (G_ * k, y, R_ * k + 1.0), .018, "steel", 12) for k in (1, 5, 9, 13, 17)]; p.cyl((G_, y, R_ + 1.0), (G_ * n, y, 4. + 1.05), .022, "steel", 12); p.cyl((G_, y, R_ + .5), (G_ * n, y, 4. + .52), .015, "steel", 12)
        rail(p, 6.33, 0, 6.33, 1, 4.0); rail(p, 5.24, .985, 6.33, .985, 4.0); [p.cyl((x, y, 0), (x, y, 3.96), .04, "steel", 14) for x in (5.3, 6.28) for y in (.05, .95)]; return p.done(1.2, 1.)
    @prop
    def crane():
        """rides the hall's rails, 12 m across y; the hook hangs 5 m"""
        p = Prop("Crane", 17); [p.box((x, 6, 0), (.22, 11.2, .44), "q_orange", .008) for x in (-.45, .45)]; [p.box((0, y, .0), (1.5, .34, .30), "q_iron", .01) for y in (.75, 11.25)]; p.box((0, 7.4, .34), (1.3, 1.1, .5), "q_iron", .02); p.cyl((-.5, 7.4, .4), (.5, 7.4, .4), .19, "steel", 28); [p.cyl((x, 7.4, -4.3), (x, 7.4, .3), .008, "steel", 6) for x in (-.09, .09)]; p.box((0, 7.4, -4.45), (.30, .20, .40), "q_orange", .02)
        p.tube([(0, 7.4, -4.6), (0, 7.4, -4.85), (.16, 7.4, -4.95), (.14, 7.4, -5.18), (-.08, 7.4, -5.20), (-.15, 7.4, -5.05)], .034, "steel", 14, .09); return p.done(1.2, 1.)
    @prop
    def biglamp():
        """hangs 3 m; the shade's .9 across"""
        p = Prop("BigLamp", 18); p.cyl((0, 0, -2.5), (0, 0, 0), .012, "rubber", 8); p.lathe([(.05, -2.42), (.10, -2.46), (.12, -2.62), (.30, -2.74), (.45, -2.96), (.455, -2.97), (.44, -2.965), (.29, -2.76), (.10, -2.66)], "enamel", None, 48); p.lathe([(0, -2.86), (.07, -2.84), (.10, -2.78), (.08, -2.70), (.05, -2.66)], "a_bulb", None, 24); return p.done(.9, .7)

    @prop
    def bulkhead(): p = Prop("Bulkhead", 18); p.box((0, .30, 0), (.10, .60, .08), "q_iron", .008); p.box((0, .42, .02), (.24, .15, .12), "a_vault", .014); p.lathe([(0, -.13), (.05, -.12), (.075, -.08), (.08, 0)], "a_bulb", TR(0, .42, -.03), 24); [p.tube([(.085 * math.cos(a), .42 + .085 * math.sin(a), -.03), (.085 * math.cos(a), .42 + .085 * math.sin(a), -.13), (0, .42, -.175)], .004, "q_iron", 6, .05) for a in (.8, 2.4, 3.9, 5.5)]; return p.done(1., .8)

    # ------------------------------------------------------------------ paper
    @prop
    def board():
        """the register: 6 x 3.2, a hole for a lamp by each number, and a shelf under it. Its bottom's .75 up"""
        p = Prop("Board", 19); w, h = 6., 3.0; p.box((0, .05, .72 + h / 2 + .06), (w + .24, .10, h + .24), "q_wood", .014); p.picture((0, .1015, .78 + h / 2), (-1, 0, 0), (0, 0, 1), w, h, "a_board"); [p.box((x, .11, .78 + h / 2), (.07, .06, h + .12), "brass", .008) for x in (-w / 2 - .03, w / 2 + .03)]; [p.box((0, .11, z), (w + .13, .06, .07), "brass", .008) for z in (.75, .81 + h)]
        p.box((0, .22, .66), (w + .2, .42, .05), "q_wood", .01); [p.box((x, .18, .33), (.08, .32, .66), "q_wood", .008) for x in lin(-2.9, 2.9, 5)]
        r = random.Random(5); lit = {8: "red", 30: "red", 16: "red", 4: "red"}
        for k in range(120):
            if k in lit: continue                                                       # those four are the game's
            x, z = w / 2 - (k % 15 + .5) * w / 15, .78 + h - (k // 15 + .72) * h / 8; p.lathe([(0, .030), (.018, .026), (.026, .012), (.027, 0)], "a_lampon" if r.random() < .8 else "dark", TR(x, .102, z) @ RX(-pi / 2), 12)
        return p.done(.8, .3)
    @prop
    def regdesk():
        """a counter you sign at, 4 x .8, brass on top. The clerk sat on -y"""
        p = Prop("RegDesk", 20); p.box((0, 0, .52), (4.0, .74, 1.04), "q_wood", .012); [p.box((x, .378, .55), (.84, .02, .74), "q_wood", .010) for x in lin(-1.45, 1.45, 4)]; p.box((0, .02, 1.07), (4.12, .86, .05), "q_wood", .012); p.box((0, .02, 1.097), (3.9, .62, .005), "a_leather", .002); p.box((0, .02, .06), (4.04, .80, .12), "q_wood", .008); [p.cyl((x, .30, 1.09), (x, .30, 1.62), .014, "brass", 12) for x in lin(-1.95, -.5, 6)]; p.cyl((-1.97, .30, 1.62), (-.48, .30, 1.62), .018, "brass", 12)
        p.box((1.2, .05, 1.12), (.62, .42, .05), "a_leather", .008); p.box((1.2, .05, 1.147), (.58, .39, .006), "paper", .001); p.lathe([(0, 0), (.05, 0), (.055, .03), (.03, .05), (.012, .07), (0, .072)], "brass", TR(.55, .1, 1.10), 28); return p.done(.9, .2)
    def cabinet(name, seed, pulled):
        """card drawers: 1.8 wide, 2.2 high"""
        p = Prop(name, seed); r = random.Random(seed); D_ = .46; p.box((0, D_ / 2, .10), (1.8, D_, .20), "q_wood", .006); p.box((0, D_ / 2, 2.17), (1.86, D_ + .05, .07), "q_wood", .012); p.box((0, .012, 1.16), (1.78, .02, 1.96), "q_wood", 0); nx, nz = 9, 14; w, h = 1.76 / nx, 1.92 / nz
        [p.box((-.88 + w * i, D_ / 2, 1.17), (.012, D_ - .01, 1.94), "q_wood", 0) for i in range(nx + 1)]; [p.box((0, D_ / 2, .20 + h * j), (1.76, D_ - .01, .010), "q_wood", 0) for j in range(nz + 1)]; b0 = B.SLOTS
        for i in range(nx):
            for j in range(nz):
                x, z = -.88 + w * (i + .5), .20 + h * (j + .5); out = 0
                if pulled and r.random() < .22: out = r.choice((.06, .12, .24, .36))
                if pulled and r.random() < .06: continue                                # gone
                y = D_ - .012 + out; p.box((x, y, z), (w - .020, .020, h - .018), "q_wood", .003); p.box((x, y + .0112, z + .018), (.086, .004, .042), "brass", .001); p.picture((x, y + .0138, z + .018), (-1, 0, 0), (0, 0, 1), .074, .032, "a_labels", (lambda k: ((k % 4) / 4 + .01, 1 - (k // 4) / 4 - .17, (k % 4 + 1) / 4 - .01, 1 - (k // 4) / 4 - .03))(r.randrange(16))); p.cyl((x, y + .01, z - .034), (x, y + .032, z - .034), .009, "brass", 10, .012)
                if out > .05: [p.box((x + s * (w / 2 - .016), y - out / 2, z - .01), (.008, out, h - .045), "q_wood", 0) for s in (-1, 1)]; p.box((x, y - out / 2, z - h / 2 + .016), (w - .03, out, .006), "q_wood", 0); [p.box((x + r.uniform(-.004, .004), y - .02 - .011 * k, z - .012 + r.uniform(-.004, .010)), (w - .046, .0016, h - .05), "paper", 0, RX(r.uniform(-.1, .1))) for k in range(int(out / .011))]
        return p.done(.8, .2)
    L["drawers"], L["drawers_open"] = lambda: cabinet("Drawers", 21, False), lambda: cabinet("Drawers_Open", 22, True)
    @prop
    def cardsfloor():
        """cards, all over the floor: 2.4 across"""
        p = Prop("CardsFloor", 23); r = random.Random(23)
        for k in range(240): a, q = r.uniform(0, 2 * pi), r.uniform(0, 1) ** .7 * 1.25; x, y, t = q * math.cos(a), q * math.sin(a) * .8, r.uniform(0, 2 * pi); up = V(r.uniform(-.06, .06), r.uniform(-.06, .06), 1).normalized(); rr = (V(math.cos(t), math.sin(t), 0) - up * up.dot(V(math.cos(t), math.sin(t), 0))).normalized(); p.picture((x, y, .004 + .00012 * k + r.uniform(0, .006)), rr, up.cross(rr), .13, .13 * .72, "a_cards", CARD(r.randrange(8)))
        return p.done(.6, 0)
    def shelf(name, seed, tall, gaps):
        """files, 2 m wide, tall. .4 deep"""
        p = Prop(name, seed); r = random.Random(seed); D_ = .42; n = int((tall - .16) / .40); [p.box((x, D_ / 2, tall / 2), (.045, D_, tall), "q_wood", .005) for x in (-.98, .98)]; p.box((0, .010, tall / 2), (1.96, .016, tall), "q_wood", 0); p.box((0, D_ / 2, tall - .02), (2.04, D_ + .04, .05), "q_wood", .008); p.box((0, D_ / 2 - .02, .06), (1.94, D_ - .04, .12), "q_wood", 0)
        for j in range(n):
            z = .13 + .40 * j; p.box((0, D_ / 2, z), (1.93, D_ - .01, .026), "q_wood", .003); a, e = -.95, .95
            if gaps and r.random() < .45: a, e = (a, r.uniform(-.3, .6)) if r.random() < .5 else (r.uniform(-.6, .3), e)
            o = r.uniform(0, .5); w = e - a; k = r.uniform(0, 1); p.box(((a + e) / 2, .19, z + .013 + .15), (w, .29, .30), "q_brown", 0); p.picture(((a + e) / 2, .3365, z + .013 + .163), (-1, 0, 0), (0, 0, 1), w, .326, "a_files", (k, 0, k + w, 1))
            if gaps and w < 1.7: x = e + .13 if e < .9 else a - .13; p.box((x, .19, z + .04), (.22, .28, .05), "q_brown", .004, RZ(r.uniform(-.2, .2))); p.box((x + .01, .19, z + .085), (.21, .28, .04), "paper", .003, RZ(r.uniform(-.3, .3)))
        return p.done(.9, .1)
    L["shelf"], L["shelf_gaps"], L["shelf_tall"] = lambda: shelf("Shelf", 24, 2.6, False), lambda: shelf("Shelf_Gaps", 25, 2.6, True), lambda: shelf("Shelf_Tall", 26, 4.2, True)
    @prop
    def ladder(): p = Prop("Ladder", 27); a = .22; [p.box((x, .55, 2.0), (.045, .09, 4.1), "q_wood", .006, RX(a)) for x in (-.24, .24)]; [p.cyl((-.24, .55 - (z - 2.0) * math.tan(a), z), (.24, .55 - (z - 2.0) * math.tan(a), z), .017, "q_wood", 12) for z in lin(.3, 3.8, 12)]; return p.done(.9, .2)
    @prop
    def readingtable():
        """3.2 x 1.2, two lamps with green shades, papers"""
        p = Prop("ReadingTable", 28); r = random.Random(1); p.box((0, 0, .75), (3.2, 1.2, .05), "q_wood", .012); p.box((0, 0, .7765), (2.9, .94, .004), "a_leather", .001); [p.box((x, y, .36), (.09, .09, .72), "q_wood", .010) for x in (-1.45, 1.45) for y in (-.48, .48)]; [p.box((0, y, .68), (2.8, .03, .10), "q_wood", .004) for y in (-.48, .48)]
        for x in (-.8, .8): p.lathe([(0, 0), (.09, 0), (.092, .012), (.03, .03), (.012, .05), (.011, .30), (0, .31)], "brass", TR(x, 0, .778), 28); p.lathe([(.03, .40), (.05, .398), (.13, .33), (.155, .275), (.152, .272), (.12, .32), (.04, .385)], "a_shade", TR(x, 0, .778), 36); p.lathe([(0, .30), (.03, .31), (.035, .34), (0, .37)], "a_bulb", TR(x, 0, .778), 16)
        for k in range(9): p.box((r.uniform(-1.3, 1.3), r.choice((-.32, .32)) + r.uniform(-.08, .08), .781 + .0005 * k), (.21, .297, .0012), "paper", 0, RZ(r.uniform(-.5, .5)))
        for x, y, n in ((-1.25, .1, 5), (.2, .3, 3)): [p.box((x, y, .795 + .035 * k), (.25, .33, .033), "q_brown" if k % 2 else "a_leather", .003, RZ(r.uniform(-.2, .2))) for k in range(n)]
        return p.done(.9, .1)
    @prop
    def yourfile():
        """a file with your number on it, open"""
        p = Prop("YourFile", 29); p.box((-.13, 0, .004), (.26, .34, .006), "q_brown", .002, RZ(.02)); p.box((.13, 0, .004), (.26, .34, .006), "q_brown", .002, RZ(-.02)); [p.box((.13 + .002 * k, .003 * k, .010 + .001 * k), (.21, .297, .001), "paper", 0, RZ(.02 * k)) for k in range(4)]; p.picture((.13, 0, .0145), (1, 0, 0), (0, 1, 0), .20, .27, "a_cards", CARD(6)); p.box((-.13, .05, .0085), (.09, .11, .001), "dark", 0); p.box((-.13, .05, .0095), (.075, .095, .0006), "paper", 0); return p.done(.5, 0)

    # ------------------------------------------------------------------ a lane at night. x, y are the room's
    def ground(name, seed, room, f, slot, nx, ny):
        x0, y0, w, d = P.ROOMS[room][:4]; p = Prop(name, seed); b = bmesh.new(); G = [[b.verts.new((.07 + (w - .14) * i / nx, .07 + (d - .14) * j / ny, f(.07 + (w - .14) * i / nx, .07 + (d - .14) * j / ny))) for j in range(ny + 1)] for i in range(nx + 1)]; groups = {}
        for i in range(nx):
            for j in range(ny): groups.setdefault(slot((G[i][j].co + G[i + 1][j + 1].co) / 2), []).append((G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1]))
        for s in groups:
            q = bmesh.new(); M = {}
            for f4 in groups[s]: q.faces.new([M.setdefault(v, None) or M.__setitem__(v, q.verts.new(v.co)) or M[v] for v in f4])
            p._take(q, s)
        b.free(); return p
    def lane_x(y): return 10.5 + (6. - 10.5) * (lambda t: t * t * (3 - 2 * t))(min(max((y - 3.) / 15., 0), 1)) + 1.1 * math.sin(y * .42) * math.sin(min(max(y / 22, 0), 1) * pi)
    def lane_h(x, y):
        o = abs(x - lane_x(y)); bank = min(max((o - 1.75) / 1.5, 0), 1); bank = bank * bank * (3 - 2 * bank); near = min(1, min(y, 22 - y) / 1.6); rut = -.035 * math.exp(-((o - .72) / .17) ** 2); return .012 + near * (rut + .035 + bank * (.62 + .22 * fr(x * .5, y * .5, 1)) + .03 * fr(x * 1.6, y * 1.6, 4))
    L["laneground"] = lambda: ground("LaneGround", 30, "lane", lane_h, lambda c: "a_road" if abs(c.x - lane_x(c.y)) < 1.65 + .18 * fr(c.x, c.y, 2) else "a_verge", 130, 140).done(.9, 0)
    def tufts(p, f, n, seed, slot="a_grass", h=(.10, .34), where=None):
        r = random.Random(seed); b = bmesh.new()
        for _ in range(n):
            x, y = where(r)
            z = f(x, y)
            for _ in range(r.randint(5, 9)):
                t, l, k, w = r.uniform(0, 2 * pi), r.uniform(*h), r.uniform(.2, .8), r.uniform(.003, .006); u = V(math.cos(t), math.sin(t), 0); e = V(-u.y, u.x, 0) * w; c = V(x, y, z - .01) + u * r.uniform(0, .05); m = c + V(0, 0, l * .6) + u * l * k * .3; q = c + V(0, 0, l * (1 - .3 * k)) + u * l * k; vs = [b.verts.new(v) for v in (c - e, c + e, m + e * .7, m - e * .7, q)]; b.faces.new(vs[:4]); b.faces.new((vs[3], vs[2], vs[4]))
        p._take(b, slot, smooth=False)
    @prop
    def lanegrass():
        p = Prop("LaneGrass", 31)
        def w(r):
            while True:
                x, y = r.uniform(.5, 19.5), r.uniform(.5, 21.5)
                if abs(x - lane_x(y)) > 1.7 + r.uniform(0, .5): return x, y
        tufts(p, lane_h, 3600, 3, where=w); return p.done(.4, 0)
    def hedge(name, seed):
        """2.6 m of hawthorn, 2.2 high, nothing on it but thorns"""
        p = Prop(name, seed); r = random.Random(seed); b = bmesh.new()
        def twig(a, d, l, w, k):
            q = a; dd = V(*d)
            for s in range(3):
                e = q + dd.normalized() * l / 3 + V(r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1, 1)) * l * .09; t = (e - q).normalized(); x = t.orthogonal().normalized(); y = t.cross(x); n = 5 if w > .008 else 3; A_ = [b.verts.new(q + (x * math.cos(2 * pi * i / n) + y * math.sin(2 * pi * i / n)) * w) for i in range(n)]; w2 = w * .78; B_ = [b.verts.new(e + (x * math.cos(2 * pi * i / n) + y * math.sin(2 * pi * i / n)) * w2) for i in range(n)]
                for i in range(n): b.faces.new((A_[i], A_[(i + 1) % n], B_[(i + 1) % n], B_[i]))
                q, w = e, w2
                if k and (s or k < 3):
                    for _ in range(r.randint(2, 3)): v = V(r.uniform(-1, 1), r.uniform(-.8, .8), r.uniform(-.1, 1)); v = (v + dd.normalized() * .5).normalized(); (abs(q.x) < 1.35 and abs(q.y) < .55 and q.z < 2.25) and twig(q, v, l * r.uniform(.5, .75), w * .62, k - 1)
        for i in range(9): twig(V(-1.15 + .29 * i + r.uniform(-.06, .06), r.uniform(-.12, .12), -.1), (r.uniform(-.25, .25), r.uniform(-.2, .2), 1), r.uniform(1.0, 1.35), .024, 4)
        p._take(b, "a_bark"); return p.done(.7, 0)
    L["hedge_a"], L["hedge_b"] = lambda: hedge("Hedge_A", 32), lambda: hedge("Hedge_B", 33)
    def stone(p, c, d, seed, slot="a_stone"):
        b = bmesh.new(); bmesh.ops.create_cube(b, size=1); bmesh.ops.subdivide_edges(b, edges=b.edges[:], cuts=3, use_grid_fill=True)
        for v in b.verts: q = v.co.copy(); l = max(abs(q.x), abs(q.y), abs(q.z)); k = q.normalized() * .62; q = q.lerp(k, .35); v.co = V(q.x * d[0], q.y * d[1], q.z * d[2]) * (1 + .09 * noise.noise(q * 4 + V(seed, 0, 0)))
        p._take(b, slot, TR(*c) @ RZ(noise.noise(V(seed, 3, 1)) * .3) @ RX(noise.noise(V(seed, 1, 7)) * .15))
    @prop
    def drystone():
        """2 m of wall, 1.1 high"""
        p = Prop("DryStone", 34); r = random.Random(34); z = .0; k = 0
        for j in range(6):
            h = r.uniform(.15, .20); x = -1.02
            while x < .98: w = min(r.uniform(.16, .40), 1.04 - x); [stone(p, (x + w / 2, s * (.13 - .012 * j) + r.uniform(-.02, .02), z + h / 2), (w * 1.12, .30, h * 1.18), k * 1.7 + s) for s in (-1, 1)]; k += 1; x += w
            z += h * .94
        x = -1.0
        while x < .98: w = r.uniform(.10, .16); stone(p, (x + w / 2, 0, z + .10), (w * 1.1, .42, .27), k * 1.3 + 9); k += 1; x += w
        return p.done(.9, 0)
    @prop
    def gate():
        """five bars, 2.7 wide, and its posts"""
        p = Prop("Gate", 35); [p.box((x, 0, .62), (.17, .17, 1.50), "q_boards", .012) for x in (-1.42, 1.42)]; [p.box((0, 0, z), (2.62, .035, .085), "q_boards", .006, RY(.012)) for z in (.28, .47, .67, .89, 1.14)]; [p.box((x, .03, .70), (.085, .035, 1.0), "q_boards", .006) for x in (-1.26, 0, 1.26)]; p.box((-.62, .03, .70), (1.55, .03, .08), "q_boards", .005, RY(-.62)); return p.done(1., .3)
    @prop
    def signpost():
        """BLYTH 3, and the other way it doesn't say"""
        p = Prop("SignPost", 36); p.cyl((0, 0, -.2), (0, 0, 2.5), .055, "enamel", 18); p.lathe([(0, .10), (.07, .03), (.075, 0), (.055, -.02)], "enamel", TR(0, 0, 2.5), 20); [p.box((s * .52, 0, z), (.95, .03, .20), "enamel", .006, RY(s * .03)) for s, z in ((1, 2.30), (-1, 2.05))]; return p.done(1.1, .9)
    @prop
    def moon():
        """a lamp in a paper drum, on a wire. 1.5 across, hangs .9 down, faces -z a bit"""
        p = Prop("Moon", 37); M = TR(0, 0, -.95) @ RX(.5); p.lathe([(.76, .10), (.77, 0), (.76, -.10), (.74, -.10)], "tinplate", M, 56); b = bmesh.new(); n, R_ = 64, 14; G = [[b.verts.new(M @ V(.745 * i / R_ * math.cos(2 * pi * k / n), .745 * i / R_ * math.sin(2 * pi * k / n), -.10 - .03 * (1 - (i / R_) ** 2))) for k in range(n)] for i in range(1, R_ + 1)]; c = b.verts.new(M @ V(0, 0, -.13))
        for k in range(n): b.faces.new((c, G[0][(k + 1) % n], G[0][k])); [b.faces.new((G[i][k], G[i][(k + 1) % n], G[i + 1][(k + 1) % n], G[i + 1][k])) for i in range(R_ - 1)]
        p._take(b, "a_moon"); [p.cyl((x, 0, -.6 + .0), (x, 0, 0), .005, "steel", 6) for x in (-.5, .5)]; p.tube([(0, .1, 0), (0, .1, -.5), (0, 0, -.85)], .010, "rubber", 8, .1); return p.done(.6, .3)
    def cloth(name, seed, room, slot, inset=.42):
        """a painted sky all the way round, hung on a pipe, with ways through where the doors are"""
        x0, y0, w, d, h = P.ROOMS[room][:5]; p = Prop(name, seed); top = h - .52; per = 2 * (w + d) - 8 * inset; at = 0.; b = bmesh.new(); r = random.Random(seed); U = {}; H_ = [(D, P.hole(D)) for D in P.OPEN if room in D[:2]]
        for (ax, ay), (bx, by), out in (((inset, inset), (w - inset, inset), (0, 1)), ((w - inset, inset), (w - inset, d - inset), (-1, 0)), ((w - inset, d - inset), (inset, d - inset), (0, -1)), ((inset, d - inset), (inset, inset), (1, 0))):
            L_ = math.hypot(bx - ax, by - ay); ux, uy = (bx - ax) / L_, (by - ay) / L_; cuts = []
            for D, (hx0, hy0, hx1, hy1) in H_:
                if (hy0 == hy1) != (uy == 0): continue
                wall = hy0 - y0 if uy == 0 else hx0 - x0; mine = ay if uy == 0 else ax
                if abs(wall - mine) > inset + .1: continue
                q = sorted(((hx0 - x0 - ax) * ux + (hy0 - y0 - ay) * uy, (hx1 - x0 - ax) * ux + (hy1 - y0 - ay) * uy)); m = .16 if D[2] > 2 else .06; cuts.append((q[0] - m, q[1] + m, P.door_height(D) + (.14 if D[2] > 2 else .06)))
            us = sorted({round(v, 3) for v in lin(0, L_, int(L_ / .10) + 1)} | {round(v, 3) for c in cuts for v in c[:2]}); vs = sorted({round(v, 3) for v in lin(.02, top, 24)} | {round(c[2], 3) for c in cuts}); G = {}
            for i, a in enumerate(us):
                for j, z in enumerate(vs):
                    f = min(1, a / .3, (L_ - a) / .3) * (.045 * math.sin(a * 5.1 + .6 * math.sin(a * 1.3 + seed)) + .016 * math.sin(a * 13.7)) * (.35 + .65 * (1 - z / top))
                    for c in cuts: f *= min(1, max(0, max(c[0] - a, a - c[1]) / .3 if z < c[2] else 1))
                    v = b.verts.new((ax + ux * a + out[0] * f, ay + uy * a + out[1] * f, z)); G[i, j] = v; U[v] = ((at + a) / per * max(1, round(per / (top * 3))), z / top)
            for i in range(len(us) - 1):
                for j in range(len(vs) - 1):
                    a, z = (us[i] + us[i + 1]) / 2, (vs[j] + vs[j + 1]) / 2
                    if any(c[0] < a < c[1] and z < c[2] for c in cuts): continue
                    b.faces.new((G[i, j], G[i + 1, j], G[i + 1, j + 1], G[i, j + 1]))
            p.cyl((ax, ay, top + .03), (bx, by, top + .03), .024, "steel", 10); [p.cyl((ax + ux * a, ay + uy * a, top + .03), (ax + ux * a, ay + uy * a, h), .005, "steel", 5) for a in lin(.5, L_ - .5, max(2, int(L_ / 2.5)))]; at += L_
        keys = {tuple(round(c, 4) for c in v.co): uv for v, uv in U.items()}; loose = [v for v in b.verts if not v.link_faces]; bmesh.ops.delete(b, geom=loose, context="VERTS"); p._take(b, slot)
        def uv(co, f):
            k = keys.get(tuple(round(c, 4) for c in co))
            if k is None: k = (0, co.z / top)
            return k
        p.own[slot] = uv; return p.done(.5, .3)
    L["cloth_lane"] = lambda: cloth("Cloth_Lane", 38, "lane", "a_sky_lane"); L["cloth_wood"] = lambda: cloth("Cloth_Wood", 39, "wood", "a_sky_wood")

    # ------------------------------------------------------------------ a wood
    def wood_h(x, y): near = min(1, min(y, 22 - y) / 1.8); return .015 + near * (.16 + .22 * fr(x * .22, y * .22, 7) + .05 * fr(x * 1.2, y * 1.2, 2))
    L["woodground"] = lambda: ground("WoodGround", 40, "wood", lambda x, y: max(.012, wood_h(x, y)), lambda c: "a_litter", 150, 138).done(.6, 0)
    @prop
    def bracken():
        """last year's, gone over"""
        import archive_layout as Y
        p = Prop("Bracken", 41); r = random.Random(41); b = bmesh.new(); T_ = [(x - 60, y - 42) for x, y, *_ in Y.TREES]
        for _ in range(230):
            while True:
                x, y = r.uniform(.8, 23.2), r.uniform(.8, 21.2)
                if min(math.hypot(x - 13.5, y - 1.), math.hypot(x - 14., y - 21.)) > 2.2 and fr(x * .3, y * .3, 11) > -.12: break
            z = max(.012, wood_h(x, y))
            for _ in range(r.randint(3, 5)):
                t, l = r.uniform(0, 2 * pi), r.uniform(.45, .85); u = V(math.cos(t), math.sin(t), 0); e = V(-u.y, u.x, 0); q = [V(x, y, z - .02) + u * l * s * .85 + V(0, 0, l * (.95 * s - .85 * s * s)) for s in lin(0, 1, 9)]
                for a, c in zip(q, q[1:]): w = .004; vs = [b.verts.new(v) for v in (a - e * w, a + e * w, c + e * w, c - e * w)]; b.faces.new(vs)
                for i in range(2, 9):
                    for s in (-1, 1): a = q[i]; k = l * .20 * (1 - (i - 2) / 8); c = a + e * s * k + u * k * .35 - V(0, 0, k * .25); vs = [b.verts.new(v) for v in (a - u * .012, a + u * .022, c)]; b.faces.new(vs if s > 0 else vs[::-1])
        p._take(b, "a_dead", smooth=False); return p.done(.4, 0)
    def tree(name, seed, r0, horn=False):
        """a dead fir, 8.6 m, up into the steel"""
        p = Prop(name, seed); r = random.Random(seed); b = bmesh.new(); n, m = 26, 60; ph = r.uniform(0, 6); path = lambda z: V(.14 * math.sin(z * .5 + ph) - .14 * math.sin(ph), .12 * math.sin(z * .37 + ph * 2) - .12 * math.sin(ph * 2), z); G = []
        for j in range(m + 1):
            z = -.25 + 8.85 * (j / m) ** 1.25; k = r0 * (1 - .055 * z) * (1 + 1.1 * math.exp(-(z + .25) / .28)); c = path(z); ring = []
            for i in range(n): a = 2 * pi * i / n; root = 1 + .34 * math.exp(-(z + .25) / .35) * math.sin(a * 5 + ph) + .055 * noise.noise(V(math.cos(a) * 3, math.sin(a) * 3, z * .8 + seed)) + .05 * abs(math.sin(a * 9 + .6 * noise.noise(V(z, seed, 1)))); ring.append(b.verts.new(c + V(math.cos(a), math.sin(a), 0) * k * root))
            G.append(ring)
        for A_, B_ in zip(G, G[1:]):
            for i in range(n): b.faces.new((A_[i], A_[(i + 1) % n], B_[(i + 1) % n], B_[i]))
        p._take(b, "a_bark")
        for k in range(26):
            z = 1.7 + 6.6 * (k + r.random()) / 26; a = r.uniform(0, 2 * pi); l = r.uniform(.2, .5) if z < 3.2 else r.uniform(.4, 1.5); c = path(z); u = V(math.cos(a), math.sin(a), 0); q = r0 * (1 - .055 * z); p.tube([c + u * q * .8, c + u * (q + l * .5) + V(0, 0, -.05 * l), c + u * (q + l) + V(0, 0, r.uniform(-.25, .08) * l)], .014 * (1 - .05 * z) + .006, "a_bark", 6, .1 * l)
            if l > .7:
                for s in (-1, 1): d = u * .6 + V(-u.y, u.x, 0) * s; f = c + u * (q + l * .55) + V(0, 0, -.05 * l); p.tube([f, f + d * l * .3 + V(0, 0, -.06)], .006, "a_bark", 5, 0)
        if horn: c = path(3.1); p.box(tuple(c + V(0, -r0 - .02, 0)), (.10, .12, .24), "steel", .008); M = TR(*(c + V(0, -r0 - .10, .02))) @ RX(pi / 2 - .22) ; p.lathe([(.03, 0), (.04, .12), (.07, .24), (.13, .34), (.21, .40), (.215, .40), (.13, .33), (.06, .22), (.02, .1)], "enamel", M, 36); p.tube([c + V(.05, -r0 * .9, 0), path(4.8) + V(.05, -r0 * .85, 0), path(8.5) + V(.05, -r0 * .7, 0)], .007, "rubber", 6, 0)
        return p.done(.5, .3)
    for k, r0 in enumerate((.17, .22, .14, .27)): L["tree_%d" % k] = lambda k=k, r0=r0: tree("Tree_%d" % k, 42 + k, r0)
    L["tree_horn"] = lambda: tree("Tree_Horn", 47, .23, True)
    @prop
    def log():
        """came down across the way, 4.6 long"""
        p = Prop("Log", 48); b = bmesh.new(); n, m = 24, 40; G = []
        for j in range(m + 1): x = -2.3 + 4.6 * j / m; k = .24 - .02 * j / m * 3; G.append([b.verts.new((x, k * math.cos(a) * (1 + .06 * noise.noise(V(x, math.cos(a) * 2, math.sin(a) * 2))), .20 + .06 * math.sin(x) + k * math.sin(a) * (1 + .08 * noise.noise(V(x * 2, a, 3))))) for a in (2 * pi * i / n for i in range(n))])
        for A_, B_ in zip(G, G[1:]):
            for i in range(n): b.faces.new((A_[(i + 1) % n], A_[i], B_[i], B_[(i + 1) % n]))
        b.faces.new(G[0]); b.faces.new(G[-1][::-1]); p._take(b, "a_bark"); r = random.Random(2)
        for k in range(12): x, a = r.uniform(-1.6, 2.2), r.uniform(.2, 2.9); l = r.uniform(.2, .8); p.tube([(x, .2 * math.cos(a), .2 + .2 * math.sin(a)), (x + .1, (.2 + l) * math.cos(a), .2 + (.2 + l) * math.sin(a))], .013, "a_bark", 6, 0)
        return p.done(.6, 0)

    # ------------------------------------------------------------------ a farmhouse, brought here a board at a time. x, y are the room's (16 x 22)
    @prop
    def farmwalls():
        """what divides it: kitchen south, parlour north-west, bedroom north-east, the stairs between, and a passage to the back"""
        import archive_layout as Y
        p = Prop("FarmWalls", 50); h = 3.0
        for x0, y0, x1, y1, holes in Y.WALLS:
            L_ = math.hypot(x1 - x0, y1 - y0); a = math.atan2(y1 - y0, x1 - x0); M = RZ(a); at = lambda s, o=0.: V(x0 + math.cos(a) * s - math.sin(a) * o, y0 + math.sin(a) * s + math.cos(a) * o, 0); spans = []; s = 0.
            for q, w in sorted(holes): spans.append((s, q - w / 2, 0)); spans.append((q - w / 2, q + w / 2, 2.05)); s = q + w / 2
            spans.append((s, L_, 0))
            for s0, s1, z0 in spans:
                if s1 - s0 < .01: continue
                c = at((s0 + s1) / 2); n = max(1, int((s1 - s0) / .5))
                for z_, zt, m, t in ((max(z0, 0), .92, "q_wood", .115), (max(z0, .92), h, "q_paper_b", .10)):
                    if zt > z_: p.box((c.x, c.y, (z_ + zt) / 2), (s1 - s0, t, zt - z_), m, 0, M)
                if not z0: p.box((c.x, c.y, .08), (s1 - s0, .15, .16), "q_trim", .006, M); p.box((c.x, c.y, .93), (s1 - s0, .16, .06), "q_trim", .006, M)
            for q, w in holes: [p.box((*at(q + s * (w / 2 + .03)).xy, 1.05), (.09, .17, 2.1), "q_trim", .008, M) for s in (-1, 1)]; p.box((*at(q).xy, 2.09), (w + .18, .17, .10), "q_trim", .008, M)
        return p.done(1.2, 0)
    @prop
    def hearth():
        """a chimney breast 2.2 wide, a fire that's nearly out, a pot"""
        p = Prop("Hearth", 51); [p.box((x, .32, 1.5), (.46, .64, 3.0), "q_brick", .01) for x in (-.87, .87)]; p.box((0, .32, 2.35), (1.30, .64, 1.30), "q_brick", .01); p.box((0, .03, .85), (1.28, .05, 1.7), "q_black", 0); p.box((0, .40, 1.62), (2.4, .84, .10), "q_boards", .014); p.box((0, .60, .04), (2.3, .9, .08), "a_stone", .012)
        r = random.Random(3); [p.cyl((r.uniform(-.4, .1), .22 + .07 * k, .14 + .05 * (k % 2)), (r.uniform(.1, .45), .24 + .07 * k, .16 + .05 * (k % 3)), .045, "q_black", 12) for k in range(5)]; [stone(p, (r.uniform(-.38, .38), r.uniform(.16, .5), r.uniform(.09, .16)), (.07, .07, .05), k, "a_ember") for k in range(26)]
        p.cyl((0, .30, 1.0), (0, .30, 1.7), .010, "q_iron", 8); p.lathe([(0, .52), (.20, .54), (.27, .66), (.27, .82), (.24, .92), (.27, .94), (.25, .94), (.22, .92), (.24, .82), (.24, .68), (0, .60)], "q_iron", TR(0, .30, 0), 40); p.tube([(-.25, .30, .92), (-.22, .30, 1.12), (0, .30, 1.20), (.22, .30, 1.12), (.25, .30, .92)], .010, "q_iron", 8, .1); p.cyl((0, .30, .86), (0, .30, .862), .238, "bagblood", 32); return p.done(1.2, .5)
    @prop
    def farmstair():
        """goes up into the ceiling and stops: 13 steps, .95 wide, along +x from the origin. Under it there's a cupboard, and its door isn't shut. That's +y"""
        p = Prop("FarmStair", 52); n = 13; R_, G_ = .215, .25
        for k in range(n): p.box((G_ * (k + .5), 0, R_ * (k + 1) - .015), (G_ + .03, .95, .03), "q_boards", .005); p.box((G_ * k + .01, 0, R_ * (k + .5)), (.02, .95, R_), "q_boards", 0)
        b = bmesh.new(); P_ = [(0, 0), (G_ * n, 0), (G_ * n, R_ * n)]
        for y in (-.485, ): q = [b.verts.new((x, y, z)) for x, z in P_]; b.faces.new(q)
        q = [b.verts.new((x, .485, z)) for x, z in ((0, 0), (1.55, 0), (1.55, 1.28))]; b.faces.new(q[::-1]); q = [b.verts.new((x, .485, z)) for x, z in ((2.35, 0), (3.25, 0), (3.25, 2.79), (2.35, 2.02))]; b.faces.new(q[::-1]); q = [b.verts.new((x, .485, z)) for x, z in ((1.55, 1.28), (2.35, 1.95), (2.35, 2.02))]; b.faces.new(q[::-1]); p._take(b, "q_wood", smooth=False)
        p.box((3.24, 0, 1.4), (.04, .97, 2.8), "q_wood", 0); M = TR(1.56, .49, 0) @ RZ(.95); b = bmesh.new(); q = [b.verts.new(M @ V(x, 0, z)) for x, z in ((0, .02), (.78, .02), (.78, 1.92), (0, 1.27))]; b.faces.new(q); bmesh.ops.solidify(b, geom=b.faces[:], thickness=.03); p._take(b, "q_boards", smooth=False); p.cyl(tuple(M @ V(.70, -.05, 1.0)), tuple(M @ V(.70, .05, 1.0)), .022, "brass", 14)
        [p.cyl((G_ * k + .12, .44, R_ * k), (G_ * k + .12, .44, R_ * k + .92), .016, "q_wood", 10) for k in range(1, n)]; p.cyl((.2, .44, 1.08), (3.1, .44, 3.55), .026, "q_wood", 14); r = random.Random(4); [p.tube([(r.uniform(1.7, 3.0), r.uniform(-.35, .3), .03 + .02 * k), (r.uniform(1.7, 3.0), r.uniform(-.35, .3), .05 + .02 * k)], .018, "f_bone", 8, 0) for k in range(9)]; return p.done(1.2, .2, [((1.95, .4, .1), .6, 1), ((1.95, .6, 1.), .5, .8)])
    @prop
    def window():
        """a sash window with a yard painted behind it, and a lamp behind that. Sill at .9"""
        p = Prop("Window", 53); w, h = 1.05, 1.35; z = .9 + h / 2; p.picture((0, .012, z), (-1, 0, 0), (0, 0, 1), w, h, "a_window"); [p.box((x, .05, z), (.09, .10, h + .18), "q_trim", .008) for x in (-w / 2 - .02, w / 2 + .02)]; [p.box((0, .05, q), (w + .14, .10, .09), "q_trim", .008) for q in (.88, .92 + h)]; p.box((0, .09, .87), (w + .3, .20, .04), "q_trim", .008); p.box((0, .055, z), (w, .05, .05), "q_trim", .006); p.box((0, .05, z), (.035, .04, h), "q_trim", .004)
        for s in (-1, 1): p.sheet(lambda u, v, s=s: V(s * (.62 - .22 * u - .05 * v * u), .13 + .035 * math.sin(u * 17), 2.42 - 1.52 * v), 18, 8, "a_rag", .003)
        p.cyl((-.75, .13, 2.43), (.75, .13, 2.43), .012, "q_iron", 10); return p.done(1.1, .1)
    @prop
    def hooks():
        """an iron bar with five hooks, hangs .9 from the ceiling, 2 m"""
        p = Prop("Hooks", 54); p.cyl((-1, 0, -.45), (1, 0, -.45), .018, "q_iron", 12); [p.cyl((x, 0, -.45), (x, 0, 0), .010, "q_iron", 8) for x in (-.8, .8)]; [p.tube([(x, 0, -.43), (x, 0, -.60), (x, .03, -.72), (x, .10, -.74), (x, .12, -.64)], .009, "steel", 8, .04) for x in lin(-.75, .75, 5)]; return p.done(1.2, .9, [((0, 0, -.7), .7, 1)])
    @prop
    def dresser():
        p = Prop("Dresser", 55); r = random.Random(7); p.box((0, .24, .45), (1.5, .48, .90), "q_wood", .010); [p.box((x, .487, .40), (.44, .015, .60), "q_wood", .008) for x in (-.48, 0, .48)]; [p.box((x, .487, .80), (.44, .015, .13), "q_wood", .006) for x in (-.48, 0, .48)]; [p.cyl((x, .49, z), (x, .515, z), .014, "brass", 12) for x in (-.48, 0, .48) for z in (.80, .45)]; p.box((0, .015, 1.45), (1.5, .03, 1.1), "q_wood", 0); [p.box((x, .11, 1.45), (.03, .22, 1.1), "q_wood", .004) for x in (-.735, .735)]
        for z in (1.18, 1.50, 1.82):
            p.box((0, .11, z), (1.46, .22, .022), "q_wood", .003)
            for x in lin(-.58, .58, 6):
                if r.random() < .7: p.lathe([(0, .0), (.06, .002), (.10, .016), (.102, .02), (.06, .008), (0, .006)], "enamel", TR(x, .06, z + .115) @ RX(-pi / 2 + .18), 28)
        p.box((0, .12, 2.02), (1.58, .28, .05), "q_wood", .01); return p.done(1.1, .1)

    # ------------------------------------------------------------------ a cage in a quiet room
    @prop
    def cage():
        """7 x 7 x 5, bars all round and across the top, a way in (1.1) in the middle of +y"""
        p = Prop("Cage", 56); s, h = 3.5, 5.0
        for x in lin(-s, s, 36):
            p.cyl((x, -s, 0), (x, -s, h), .019, "q_iron", 8)
            if abs(x) > .56: p.cyl((x, s, 0), (x, s, h), .019, "q_iron", 8)
            else: p.cyl((x, s, 2.2), (x, s, h), .019, "q_iron", 8)
            [p.cyl((q, x, 0), (q, x, h), .019, "q_iron", 8) for q in (-s, s)]
        for z in (.05, 2.2, 3.6, h): [p.box((0, y, z), (2 * s + .1, .05, .07), "q_iron", .005) for y in ((-s, s) if z > .1 else (-s,))]; [p.box((x, 0, z), (.05, 2 * s, .07), "q_iron", .005) for x in (-s, s)]
        for x in (-1, 1): p.box((x * (s + .56) / 2, s, .05), (s - .56, .05, .07), "q_iron", .005); p.box((x * .59, s, 1.1), (.07, .07, 2.2), "q_iron", .006)
        [p.cyl((x, -s, h), (x, s, h), .016, "q_iron", 8) for x in lin(-s, s, 22)]; [p.box((0, y, h), (2 * s, .05, .07), "q_iron", .005) for y in (-1.2, 1.2)]; return p.done(1.1, 1.)
    @prop
    def cagedoor():
        """a leaf for AAHDoor: hinge edge at the origin, along +x, 1.06 x 2.1"""
        p = Prop("CageDoor", 57); [p.cyl((x, 0, .03), (x, 0, 2.10), .016, "q_iron", 8) for x in lin(.03, 1.03, 8)]; [p.box((.53, 0, z), (1.06, .04, .06), "q_iron", .005) for z in (.05, 1.05, 2.08)]; p.box((.95, 0, 1.05), (.20, .07, .24), "q_iron", .01); return p.done(1., 1.)
    @prop
    def irondoor():
        """a leaf for AAHDoor: hinge edge at the origin, along +x, .86 x 2.03. Iron, riveted, and nobody's painted it"""
        p = Prop("IronDoor", 59); p.box((.43, 0, 1.015), (.86, .05, 2.03), "q_iron", .004); [p.box((.43, s * .028, z), (.86, .010, .10), "q_iron", .003) for s in (-1, 1) for z in (.06, 1.02, 1.97)]; [p.box((x, s * .028, 1.015), (.09, .010, 2.0), "q_iron", .003) for s in (-1, 1) for x in (.045, .815)]
        for s in (-1, 1): [p.bolt((x, s * .033, z), (0, s, 0), .011) for x in lin(.05, .81, 7) for z in (.06, 1.02, 1.97)]; [p.bolt((x, s * .033, z), (0, s, 0), .011) for x in (.045, .815) for z in lin(.22, 1.82, 9) if abs(z - 1.02) > .06]; p.tube([(.72, s * .03, .92), (.72, s * .085, .94), (.72, s * .085, 1.16), (.72, s * .03, 1.18)], .010, "steel", 10, .03)
        return p.done(1.1, 1.)
    @prop
    def wedges():
        """2 x 2 m of foam teeth, .42 deep: nothing you say comes back"""
        p = Prop("Wedges", 58); b = bmesh.new(); n = 6; q = 2. / n; r = random.Random(8)
        for i in range(n):
            for j in range(n):
                if r.random() < .03: continue
                x, z = -1 + q * i, q * j; d = .42 + r.uniform(-.015, .015); e = .012; y0 = .06
                for k in range(3):
                    a0, a1 = k / 3, (k + 1) / 3; m = (a0 + a1) / 2; f = (lambda u, v, y: (x + e + (q - 2 * e) * u, y, z + e + (q - 2 * e) * v)) if (i + j) % 2 else (lambda u, v, y: (x + e + (q - 2 * e) * v, y, z + e + (q - 2 * e) * u)); A_ = [b.verts.new(f(*c)) for c in ((a0, 0, y0), (a1, 0, y0), (a1, 1, y0), (a0, 1, y0), (m, 0, d), (m, 1, d))]
                    for c in ((0, 4, 5, 3), (4, 1, 2, 5), (0, 1, 4), (3, 5, 2)): b.faces.new([A_[c_] for c_ in c])
        bmesh.ops.recalc_face_normals(b, faces=b.faces[:]); p._take(b, "a_foam", smooth=False); p.box((0, .03, 1.), (2., .06, 2.), "a_foam", 0); return p.done(.8, 0)

    # ------------------------------------------------------------------ what each of them likes
    @prop
    def lantern():
        """a storm lantern: .34 high, stands"""
        p = Prop("Lantern", 60); p.lathe([(0, 0), (.075, 0), (.08, .012), (.075, .05), (.045, .065), (.04, .08)], "a_vault", None, 28); p.lathe([(.040, .08), (.052, .12), (.052, .17), (.038, .21)], "glass", None, 24); p.lathe([(0, .10), (.010, .11), (.013, .13), (.006, .155), (0, .165)], "a_flame", None, 12); p.lathe([(.040, .21), (.05, .215), (.045, .25), (.02, .27), (0, .275)], "a_vault", None, 24); [p.tube([(x, 0, .05), (x * 1.25, 0, .10), (x * 1.25, 0, .22), (x * .6, 0, .26)], .005, "a_vault", 8, .03) for x in (-.07, .07)]; p.tube([(-.07, 0, .23), (-.08, 0, .31), (0, 0, .35), (.08, 0, .31), (.07, 0, .23)], .003, "steel", 6, .04); return p.done(1., .7)
    @prop
    def bucket():
        """it's full"""
        p = Prop("Bucket", 61); p.lathe([(0, 0), (.105, 0), (.145, .27), (.152, .275), (.148, .28), (.140, .272), (.103, .01), (0, .008)], "tinplate", None, 36); p.lathe([(0, .235), (.137, .235)], "bagblood", None, 32); p.tube([(-.148, 0, .25), (-.15, 0, .30), (-.08, .0, .40), (.08, 0, .40), (.15, 0, .30), (.148, 0, .25)], .004, "steel", 8, .06); return p.done(1., .8, [((.1, .1, .2), .15, 1), ((-.05, -.13, .1), .12, 1)])
    @prop
    def handbell(): p = Prop("HandBell", 62); p.lathe([(0, .135), (.025, .133), (.036, .115), (.045, .07), (.062, .025), (.078, .0), (.074, .002), (.056, .03), (.038, .08), (0, .12)], "brass", None, 36); p.lathe([(0, .13), (.012, .135), (.010, .16), (.017, .20), (.014, .245), (.006, .255), (0, .256)], "q_wood", None, 20); p.cyl((0, 0, .02), (0, 0, .10), .004, "steel", 6); return p.done(.7, .2)
    @prop
    def lurerack():
        """an iron rack for what they're fed: 2 m, three shelves, hooks"""
        p = Prop("LureRack", 63); [p.box((x, y, 1.0), (.04, .04, 2.0), "q_iron", .004) for x in (-.98, .98) for y in (.03, .47)]; [p.box((0, .25, z), (2.0, .48, .02), "a_tread", 0) for z in (.25, .85, 1.45, 1.98)]; r = random.Random(9)
        for k in range(5): x = -.75 + .36 * k; p.lathe([(0, 0), (.06, 0), (.065, .14), (.05, .17), (.05, .18), (0, .18)], "tinplate" if k % 2 else "enamel", TR(x, .25 + r.uniform(-.06, .06), .26), 24)
        return p.done(1.1, 1.)
    @prop
    def hutch():
        """something small was kept in it: 1.0 x .7 x .8, wire on the front. Stacks"""
        p = Prop("Hutch", 64); [p.box((0, y, .40), (1.0, .02, .80), "q_boards", 0) for y in (.01,)]; [p.box((0, .35, z), (1.0, .70, .02), "q_boards", .003) for z in (.01, .79)]; [p.box((x, .35, .40), (.02, .70, .80), "q_boards", .003) for x in (-.49, .49)]; [p.cyl((x, .69, .02), (x, .69, .78), .003, "steel", 5) for x in lin(-.46, .46, 20)]; [p.cyl((-.48, .69, z), (.48, .69, z), .003, "steel", 5) for z in lin(.05, .75, 12)]; p.box((0, .69, .40), (.03, .03, .78), "q_boards", .003); r = random.Random(2)
        for _ in range(90): x, y, t, l = r.uniform(-.42, .42), r.uniform(.08, .62), r.uniform(0, 6.3), r.uniform(.08, .2); p.tube([(x, y, .03), (x + l * math.cos(t), y + l * .5 * math.sin(t), .05)], .0022, "a_dead", 4, 0)
        return p.done(1.2, .7, [((.2, .5, .05), .25, .9)])
    @prop
    def scale():
        """a platform you stand on, 2 x 2 and .09 up, and a dial on a post at the back (-y). The needle's its own"""
        p = Prop("Scale", 65); p.box((0, 0, .045), (2.0, 2.0, .09), "a_vault", .012); p.box((0, 0, .092), (1.86, 1.86, .006), "a_tread", 0); p.box((0, -1.16, .10), (.60, .36, .20), "a_vault", .014); p.box((0, -1.16, 1.0), (.22, .16, 1.70), "a_vault", .014); M = TR(0, -1.10, 2.10) @ RX(-pi / 2); p.lathe([(0, -.16), (.42, -.16), (.47, -.10), (.47, .02), (.45, .05), (.43, .05), (.43, .02), (0, .02)], "a_vault", M, 64); p.picture((0, -1.0785, 2.10), (-1, 0, 0), (0, 0, 1), .86, .86, "a_dial", round=True); return p.done(.9, .8)
    @prop
    def needle(): p = Prop("Needle", 66); p.box((0, .004, .15), (.012, .004, .40), "red", .001); p.cyl((0, 0, 0), (0, .014, 0), .024, "brass", 20); return p.done(.2, 0)

    # ------------------------------------------------------------------ guards, and what was going up
    @prop
    def bunk():
        p = Prop("Bunk", 67); [p.box((x, y, .85), (.05, .05, 1.70), "q_iron", .004) for x in (-.98, .98) for y in (.04, .82)]
        for z in (.40, 1.25): [p.box((0, y, z), (1.96, .04, .07), "q_iron", .004) for y in (.04, .82)]; p.cushion((0, .43, z + .11), (1.90, .76, .14), "q_quilt", .02, True, int(z * 9)); p.cushion((-.72, .43, z + .22), (.40, .55, .11), "cloth", .02, True, 5)
        [p.cyl((.98, y, z), (.98, y + .001, z), .001, "q_iron", 4) for y, z in ((.3, .6),)]; [p.cyl((1.0, .30, z), (1.0, .60, z), .012, "q_iron", 10) for z in lin(.5, 1.5, 4)]; [p.cyl((1.0, y, .3), (1.0, y, 1.7), .012, "q_iron", 10) for y in (.30, .60)]; return p.done(1.1, .7)
    @prop
    def gunrack():
        """empty but for one, and that's bent"""
        p = Prop("GunRack", 68); p.box((0, .03, 1.2), (1.6, .06, 1.3), "q_green", .008); [p.box((0, .11, z), (1.5, .10, .05), "q_wood", .006) for z in (.75, 1.55)]; [p.box((x, .16, z), (.03, .03, .05), "rubber", .006) for x in lin(-.66, .66, 13) for z in (.80, 1.60)]; p.tube([(.33, .14, .70), (.33, .14, 1.25), (.36, .16, 1.55), (.50, .22, 1.72)], .014, "steel", 12, .12); p.box((.33, .14, .72), (.045, .06, .30), "q_wood", .012); p.box((.33, .14, .98), (.05, .05, .22), "steel", .006); p.tube([(-.7, .20, .9), (0, .24, .86), (.7, .20, .9)], .006, "steel", 6, .3); return p.done(1., .6)
    def case(name, seed, d, slats):
        """something's in it"""
        p = Prop(name, seed); r = random.Random(seed); w, l, h = d; [p.box((x, 0, h / 2), (.03, l - .06, h - .04), "q_boards", 0) for x in (-w / 2 + .03, w / 2 - .03)]; [p.box((0, y, h / 2), (w - .06, .03, h - .04), "q_boards", 0) for y in (-l / 2 + .03, l / 2 - .03)]; [p.box((0, 0, z), (w - .04, l - .04, .03), "q_boards", 0) for z in (.06, h - .03)]
        for x in (-1, 1): [p.box((x * (w / 2 - .05), y * (l / 2 - .005), h / 2), (.12, .04, h), "q_boards", .005) for y in (-1, 1)]; [p.box((x * (w / 2 - .005), y * (l / 2 - .05), h / 2), (.04, .12, h), "q_boards", .005) for y in (-1, 1)]
        for z in (.08, h / 2, h - .06): [p.box((0, y * (l / 2 - .002), z), (w, .036, .13), "q_boards", .005) for y in (-1, 1)]; [p.box((x * (w / 2 - .002), 0, z), (.036, l, .13), "q_boards", .005) for x in (-1, 1)]
        for q in (-.28, .28): p.box((q * w, 0, h + .004), (.05, l + .05, .006), "q_iron", 0); [p.box((q * w, y * (l / 2 + .022), h / 2), (.05, .006, h), "q_iron", 0) for y in (-1, 1)]
        p.picture((0, l / 2 + .0195, h * .72), (-1, 0, 0), (0, 0, 1), .34, .34, "a_cards", CARD(6)) if slats else None; return p.done(1.2, .6)
    L["case_big"], L["case_small"], L["case_long"] = lambda: case("Case_Big", 69, (1.7, 1.5, 2.0), True), lambda: case("Case_Small", 70, (.95, .8, .75), False), lambda: case("Case_Long", 71, (.9, 2.3, .8), True)
    for k in range(16):
        def s_(k=k): p = Prop("Sign_%d" % k, 72); p.box((0, .012, 0), (1.44, .02, .38), "steel", .004); p.picture((0, .0235, 0), (-1, 0, 0), (0, 0, 1), 1.40, .35, "a_signs", PLATE(k)); return p.done(.7, .4)
        L["sign_%d" % k] = s_
    return L
