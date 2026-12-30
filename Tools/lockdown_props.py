"""lockdown_props.py - what's on the first floor. Same rules as archive_props.py: metres, origin on the floor, one mesh, slots. Against a wall: wall at y = 0, facing +y. Hung things: origin where they hang from.
"World" ones (the sky, the lawn, the paint on the road) are in their room's own metres, so they go at its corner."""
import math, random
import bpy, bmesh
from mathutils import Vector, Matrix, noise
import lockdown_plan as P
pi = math.pi
SKY_IN, SKY_TOP, SKY_LONG = .34, 8.4, 54.                                              # how far in from the plan's line it stands, how high it goes, how much of it's one picture

def sky_u(x, y):
    """how far round the garden's walls (its own metres), from the south-west corner, anticlockwise"""
    w, d = P.ROOMS["garden"][2:4]; i = SKY_IN; a, b = w - 2 * i, d - 2 * i
    return x - i if y < i + .1 else a + y - i if x > w - i - .1 else 2 * a + b - (x - i) if y > d - i - .1 else 2 * a + 2 * b - (y - i)

def make(B):
    Base, lin = B.Prop, B.lin
    V = lambda *a: Vector(a); RZ = lambda a: Matrix.Rotation(a, 4, "Z"); RX = lambda a: Matrix.Rotation(a, 4, "X"); RY = lambda a: Matrix.Rotation(a, 4, "Y"); TR = lambda *a: Matrix.Translation(a); fr = lambda x, y, z, o=5: noise.fractal(V(x, y, z), 1, 2, o)
    class Prop(Base):
        def __init__(s, name, seed=0): super().__init__("SM_AH_L_" + name, seed); s.pics = []; s.own = {}
        def picture(s, c, r, u, w, h, slot, rect=(0, 0, 1, 1), n=1):
            c, r, u = Vector(c), Vector(r).normalized(), Vector(u).normalized(); b = bmesh.new(); G = [[b.verts.new(c + r * ((i / n - .5) * w) + u * ((j / n - .5) * h)) for j in range(n + 1)] for i in range(n + 1)]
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
    SCREEN = lambda k: ((k % 4) / 4, 1 - (k // 4 + 1) / 2, (k % 4 + 1) / 4, 1 - (k // 4) / 2)
    PAGE = lambda k: (k / 4, 0, (k + 1) / 4, 1)
    def crt(p, x, y, z, k, w=.44, tilt=0., yaw=0., slot="l_screens"):
        """a monitor: its face looks along +y (then turned)"""
        M = TR(x, y, z) @ RZ(yaw) @ RX(tilt); h = w * .78; R3 = M.to_3x3(); p.box((x, y, z), (w, w * .9, h), "enamel", .02, RZ(yaw) @ RX(tilt)); q = M @ V(0, w * .45 + .004, 0); p.box(q, (w * .90, .02, h * .88), "dark", .012, RZ(yaw) @ RX(tilt)); p.picture(M @ V(0, w * .45 + .0165, 0), R3 @ V(-1, 0, 0), R3 @ V(0, 0, 1), w * .78, h * .74, slot, SCREEN(k))
    def lamp(p, x, y, z, slot, r=.016, M=None): p.lathe([(0, r * 1.1), (r * .7, r * .95), (r, r * .4), (r, 0)], slot, TR(x, y, z) @ (M or Matrix()), 12)
    def bags(p, rows, w, h, seed, at=(0, 0)):
        """a wall of sandbags along x, w long, this many high"""
        r = random.Random(seed)
        for j in range(rows):
            n = int(w / .52) - (j % 2); z = .085 + .15 * j
            for i in range(n):
                x = -w / 2 + .26 + .52 * i + (j % 2) * .26; d = V(.52, .32, .19); b = bmesh.new(); bmesh.ops.create_uvsphere(b, u_segments=14, v_segments=9, radius=1)
                for v in b.verts: c = v.co; k = V(math.copysign(abs(c.x) ** .55, c.x), math.copysign(abs(c.y) ** .6, c.y), math.copysign(abs(c.z) ** .7, c.z)); v.co = V(k.x * d.x / 2, k.y * d.y / 2, k.z * d.z / 2 - .02 * (1 - abs(k.x)) * r.random()) * (1 + .06 * noise.noise(c * 3 + V(i, j, seed)))
                p._take(b, "f_burlap", TR(at[0] + x, at[1] + r.uniform(-.03, .03), z) @ RZ(r.gauss(0, .06)) @ RX(r.gauss(0, .05)))

    # ------------------------------------------------------------------ the garden
    GW, GD = P.ROOMS["garden"][2:4]
    def cuts(room="garden"):
        x0, y0, w, d = P.ROOMS[room][:4]; o = []
        for D in P.DOORS:
            if room in D[:2]: a, b, c, e = P.hole(D); o.append(("e" if a - x0 > w - .1 else "n", b - y0 if a == c else a - x0, e - y0 if a == c else c - x0, P.door_height(D)))
        return o
    def uv_sky(co, f=None): return (sky_u(co.x, co.y) / SKY_LONG, co.z / SKY_TOP)
    @prop
    def sky():
        """painted flats, two metres each, all the way round, with ways through where the doors are"""
        p = Prop("Sky", 1); i = SKY_IN; r = random.Random(3); H = [("e", a - .01, b + .01, h + .01) for s, a, b, h in cuts() if s == "e"] + [("w", P.LIFT_IN - P.ROOMS["garden"][1] - 1.24, P.LIFT_IN - P.ROOMS["garden"][1] + 1.24, 3.02)]; b = bmesh.new(); U = {}
        for side, A, Z, out in (("s", V(i, i), V(GW - i, i), V(0, 1)), ("e", V(GW - i, i), V(GW - i, GD - i), V(-1, 0)), ("n", V(GW - i, GD - i), V(i, GD - i), V(0, -1)), ("w", V(i, GD - i), V(i, i), V(1, 0))):
            L_ = (Z - A).length; e = (Z - A) / L_; n = round(L_ / 2.); fw = L_ / n
            for k in range(n):
                off = [r.uniform(-.012, .012), r.uniform(-.012, .012)]; bow = r.uniform(-.02, .05); loose = r.random() < .22; us = {fw * k + .006, fw * (k + 1) - .006} | {fw * k + fw * q / 8 for q in range(1, 8)}; vs = {.0, SKY_TOP} | {SKY_TOP * q / 14 for q in range(1, 14)}; cut = []
                for s, a, c, h in H:
                    if s != side: continue
                    a, c = sorted((a - i if side in "es" else GD - i - a, c - i if side in "es" else GD - i - c)); vs.add(h); cut.append((a, c, h)); us |= {q for q in (a, c) if fw * k + .006 < q < fw * (k + 1) - .006}
                us, vs = sorted(us), sorted(vs); G = {}
                for ui, u in enumerate(us):
                    for vi, v in enumerate(vs):
                        t = (u - fw * k) / fw; f = off[0] * (1 - t) + off[1] * t + bow * math.sin(pi * t) * math.sin(pi * v / SKY_TOP) * .6; f += .30 * max(0, t - .55) ** 2 * max(0, 1 - v / 3.) ** 1.5 * 2.2 if loose and not cut else 0; q = A + e * u + out * f; G[ui, vi] = b.verts.new((q.x, q.y, v)); w = A + e * u; U[G[ui, vi]] = (sky_u(w.x, w.y) / SKY_LONG if not (side == "w" and u > L_ - .01) else (2 * (GW + GD) - 8 * i) / SKY_LONG, v / SKY_TOP)
                for ui in range(len(us) - 1):
                    for vi in range(len(vs) - 1):
                        u, v = (us[ui] + us[ui + 1]) / 2, (vs[vi] + vs[vi + 1]) / 2
                        if any(a < u < c and v < h for a, c, h in cut): continue
                        b.faces.new((G[ui, vi], G[ui + 1, vi], G[ui + 1, vi + 1], G[ui, vi + 1]))
                x, y = A + e * (fw * k); z0 = max([0] + [h + .03 for a, c, h in cut if a - .03 < fw * k < c + .03]); p.box((x - out.x * .05, y - out.y * .05, (SKY_TOP + z0) / 2), (.05, .05, SKY_TOP - z0), "l_ply", 0)
            for s, a, c, h in H:                                                         # the edges of the holes: you see how thin it is
                if s != side: continue
                a, c = sorted((a - i if side in "es" else GD - i - a, c - i if side in "es" else GD - i - c)); M = RZ(math.atan2(e.y, e.x)); [p.box((*(A + e * q - out * (i / 2 - .02)), h / 2), (.03, i - .06, h), "l_ply", 0, M) for q in (a - .015, c + .015)]; p.box((*(A + e * ((a + c) / 2) - out * (i / 2 - .02)), h + .015), (c - a + .06, i - .06, .03), "l_ply", 0, M)
        keys = {tuple(round(c, 3) for c in v.co): uv for v, uv in U.items()}; bmesh.ops.delete(b, geom=[v for v in b.verts if not v.link_faces], context="VERTS"); p._take(b, "l_sky"); p.own["l_sky"] = lambda co, f: keys.get(tuple(round(c, 3) for c in co)) or uv_sky(co); return p.done(.35, 0)
    def lawn_h(x, y): near = min(1, min(x, GW - x, y, GD - y) / 2.); return .012 + near * max(0, .10 + .20 * fr(x * .14, y * .14, 3) + .02 * fr(x * 1.3, y * 1.3, 8)) * min(1, math.hypot(x - .3, y - (P.LIFT_IN - 20)) / 4.)
    @prop
    def lawn():
        p = Prop("Lawn", 2); b = bmesh.new(); n, m = 90, 96; G = [[b.verts.new((.07 + (GW - .14) * i / n, .07 + (GD - .14) * j / m, lawn_h(.07 + (GW - .14) * i / n, .07 + (GD - .14) * j / m))) for j in range(m + 1)] for i in range(n + 1)]; [b.faces.new((G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1])) for i in range(n) for j in range(m)]; p._take(b, "l_lawn"); return p.done(.3, 0)
    def tufts(p, n, seed, h, slot, where):
        r = random.Random(seed); b = bmesh.new()
        for _ in range(n):
            x, y = where(r); z = lawn_h(x, y)
            for _ in range(r.randint(6, 10)):
                t, l, k, w = r.uniform(0, 2 * pi), r.uniform(*h), r.uniform(.15, .7), r.uniform(.003, .006); u = V(math.cos(t), math.sin(t), 0); e = V(-u.y, u.x, 0) * w; c = V(x, y, z - .01) + u * r.uniform(0, .06); q = c + V(0, 0, l * .6) + u * l * k * .3; o = c + V(0, 0, l * (1 - .3 * k)) + u * l * k; vs = [b.verts.new(v) for v in (c - e, c + e, q + e * .7, q - e * .7, o)]; b.faces.new(vs[:4]); b.faces.new((vs[3], vs[2], vs[4]))
        p._take(b, slot, smooth=False)
    def worn(x, y):                                                                     # where they all walked: out of the lift, round, and back
        d = abs(math.hypot((x - 12.5) / 8.2, (y - 14) / 7.4) - 1) * 7.8; return min(d, abs(y - 14) if x < 5 else 9)
    for q in range(3):
        def grass(q=q):
            p = Prop("Grass_%d" % q, 3 + q)
            def w(r):
                while True:
                    x, y = r.uniform(.6, GW - .6), r.uniform(.6 + (GD - 1.2) * q / 3, .6 + (GD - 1.2) * (q + 1) / 3); d = worn(x, y)
                    if d > .55 + r.uniform(0, .5) and r.random() < .55 + .45 * (fr(x * .3, y * .3, 5) > -.1): return x, y
            tufts(p, 7600, 11 + q, (.04, .13), "l_blade", w); edge = lambda r: r.choice(((r.uniform(.5, GW - .5), r.uniform(.42, .9)), (r.uniform(.5, GW - .5), GD - r.uniform(.42, .9)), (GW - r.uniform(.42, .9), r.uniform(.5, GD - .5)), (r.uniform(.42, .9), r.uniform(.5, GD - .5))))
            def e(r):
                while True:
                    x, y = edge(r)
                    if not any((s == "e" and x > GW - 1.2 and a - .3 < y < c + .3) for s, a, c, h in cuts()) and not (x < 1.2 and abs(y - 14) < 1.7): return x, y
            tufts(p, 420, 31 + q, (.18, .42), "l_blade", e); r = random.Random(50 + q)
            for _ in range(46):                                                         # daisies. Plastic
                x, y = w(r); z = lawn_h(x, y) + r.uniform(.07, .13); p.cyl((x, y, z - .12), (x, y, z), .0018, "l_blade", 5); p.lathe([(0, .004), (.006, .003), (.007, 0)], "l_yellow", TR(x, y, z), 8); [p.box((x + .013 * math.cos(a), y + .013 * math.sin(a), z), (.015, .006, .0015), "q_white", 0, RZ(a)) for a in lin(0, 2 * pi * 7 / 8, 8)]
            return p.done(.15, 0)
        L["grass_%d" % q] = grass
    @prop
    def sunrail():
        """the way the sun goes, east to west: an arc of rail under the girders, in the garden's own metres"""
        p = Prop("SunRail", 6); pt = lambda t: V(23.5 - 21. * t, 9.5 + 9. * math.sin(pi * t), 7.95 - .25 * math.cos(pi * (2 * t - 1)) * 0); Q = [pt(t) for t in lin(0, 1, 41)]
        for o in (-.09, .09): p.tube([q + V(0, o, 0) for q in Q], .018, "steel", 8, .02)
        for q in Q[1::4]: p.box(q, (.06, .30, .04), "steel", .003); p.cyl(q, q + V(0, 0, .55), .010, "steel", 8)
        return p.done(.8, .8)
    @prop
    def sun():
        """hangs on its rail: a dish 1.5 across with a lamp in it and a yellow gel. The lamp looks along -z"""
        p = Prop("Sun", 7); p.box((0, 0, -.06), (.30, .26, .10), "steel", .01); p.cyl((0, 0, -.62), (0, 0, -.1), .022, "steel", 12); p.lathe([(.06, -.55), (.14, -.60), (.44, -.70), (.70, -.88), (.76, -.96), (.765, -.985), (.74, -.98), (.68, -.89), (.42, -.72), (.12, -.62)], "l_yellow", None, 56); p.lathe([(0, -.955), (.4, -.95), (.72, -.93)], "l_sun", None, 56); p.tube([(.05, 0, -.1), (.35, 0, -.25), (.40, .1, -.66)], .012, "rubber", 8, .1)
        for k in range(12): a = 2 * pi * k / 12; p.box((.90 * math.cos(a), .90 * math.sin(a), -.97), (.26, .07, .02), "l_yellow", .004, RZ(a))          # they gave it rays
        return p.done(.6, .4)
    def batten(name, on):
        """1.5 m of two tubes, hangs .45, white"""
        p = Prop(name, 8); [p.cyl((x, 0, -.40), (x, 0, 0), .004, "steel", 6) for x in (-.6, .6)]; p.box((0, 0, -.42), (1.56, .16, .06), "enamel", .008); [p.box((x, y, -.465), (.03, .035, .05), "enamel", .004) for x in (-.74, .74) for y in (-.045, .045)]; [p.cyl((-.73, y, -.475), (.73, y, -.475), .015, "l_tube" if on and not (on == 2 and y < 0) else "q_white", 14) for y in (-.045, .045)]; return p.done(.5, .3)
    L["batten"], L["batten_one"], L["batten_off"] = lambda: batten("Batten", 1), lambda: batten("Batten_One", 2), lambda: batten("Batten_Off", 0)
    @prop
    def tree():
        """an apple tree. Steel pole, plaster bark, cloth leaves. 4.4 high; the apples are the same apple"""
        p = Prop("Tree", 9); r = random.Random(5); T_ = [((0, 0, -.1), (.05, .02, 1.5), .15, .11)]; ends = []
        for k in range(6): a = k * 1.05 + r.uniform(-.2, .2); q = V(.05, .02, 1.3 + .12 * k); e = q + V(math.cos(a) * r.uniform(.8, 1.1), math.sin(a) * r.uniform(.8, 1.1), r.uniform(.7, 1.2)); T_.append((q, e, .06, .035)); ends.append(e); [ends.append(e2) or T_.append((q.lerp(e, .55), e2, .03, .015)) for e2 in (e + V(r.uniform(-.7, .7), r.uniform(-.7, .7), r.uniform(.2, .7)),)]
        [p.cyl(a, b, x, "a_bark", 14, y) for a, b, x, y in T_]; p.cyl((0, 0, -.02), (0, 0, .03), .30, "steel", 24, bev=.006); [p.bolt((.22 * math.cos(a), .22 * math.sin(a), .03), (0, 0, 1), .016) for a in lin(0, 2 * pi * 5 / 6, 6)]; b = bmesh.new()
        for _ in range(9500):
            e = r.choice(ends); d = V(r.gauss(0, 1), r.gauss(0, 1), r.gauss(0, .8)).normalized() * .72 * r.random() ** .4; c = e + d; n = (d + V(0, 0, .3) + V(r.gauss(0, .5), r.gauss(0, .5), r.gauss(0, .5))).normalized(); u = n.orthogonal().normalized(); u = Matrix.Rotation(r.uniform(0, 6.3), 3, n) @ u; w = n.cross(u); s = r.uniform(.04, .07); b.faces.new([b.verts.new(c + v) for v in (-u * s, w * s * .5, u * s + n * .01, -w * s * .5)])
        p._take(b, "l_leaf", smooth=False)
        for _ in range(16): e = r.choice(ends); c = e + V(r.uniform(-.5, .5), r.uniform(-.5, .5), r.uniform(-.6, .0)); p.lathe([(0, .036), (.02, .040), (.042, .015), (.038, -.02), (.015, -.036), (0, -.033)], "red", TR(*c), 14)
        return p.done(.5, .1)
    @prop
    def swing():
        """a frame, 2.2 high, one seat. The other chain's come off"""
        p = Prop("Swing", 10); [p.tube([(x, -.75, 0), (x, 0, 2.2), (x, .75, 0)], .032, "red", 14, .06) for x in (-1.3, 1.3)]; p.cyl((-1.32, 0, 2.2), (1.32, 0, 2.2), .032, "red", 16)
        for x in (-.72, -.28): p.cyl((x, 0, 2.2), (x, 0, .48), .008, "steel", 8)
        p.box((-.5, 0, .46), (.50, .20, .03), "q_wood", .008); p.cyl((.35, 0, 2.2), (.35, 0, .52), .008, "steel", 8); p.box((.36, 0, .30), (.03, .20, .46), "q_wood", .008, RY(.08)); p.tube([(.80, 0, 2.2), (.80, .02, 1.5), (.82, .05, 1.35)], .008, "steel", 8, .02); return p.done(1., 1.)
    @prop
    def picnic():
        """a blanket for four, laid. It's been laid a long time"""
        p = Prop("Picnic", 12); r = random.Random(4); p.sheet(lambda u, v: V((u - .5) * 2.0, (v - .5) * 1.7, .035 + .018 * fr(u * 4, v * 4, 1) + .02 * max(0, abs(u - .5) * 2 - .9)), 40, 34, "l_check", .006)
        for x, y in ((-.62, -.42), (.60, -.45), (-.60, .44), (.62, .42)): p.lathe([(0, 0), (.055, .002), (.115, .014), (.118, .019), (.055, .009), (0, .008)], "enamel", TR(x, y, .055), 32); p.lathe([(.034, 0), (.040, .09), (.036, .09), (.031, .006), (0, .005)], "enamel", TR(x + .19, y + .08, .055), 20); p.box((x - .16, y, .058), (.02, .19, .004), "tinplate", .001)
        p.lathe([(0, .0), (.14, 0), (.145, .07), (.13, .085), (0, .09)], "l_cake", TR(0, .03, .06), 36); [p.cyl((.07 * math.cos(a), .03 + .07 * math.sin(a), .15), (.07 * math.cos(a), .03 + .07 * math.sin(a), .20), .004, "red", 6) for a in lin(0, 2 * pi * 5 / 6, 6)]; p.box((-.05, .5, .16), (.46, .30, .20), "f_burlap", .02); p.tube([(-.25, .5, .26), (-.18, .5, .42), (.08, .5, .42), (.15, .5, .26)], .012, "f_burlap", 8, .1); return p.done(1., .2)
    @prop
    def bench():
        p = Prop("Bench", 13); [p.box((0, y, .44), (1.7, .085, .035), "q_boards", .006) for y in (.16, .27, .38, .49)]; [p.box((0, .10 - .05 * k, .62 + .13 * k), (1.7, .03, .09), "q_boards", .006, RX(.18)) for k in range(3)]; [p.tube([(x, .55, 0), (x, .52, .42), (x, .10, .42), (x, -.02, .92)], .024, "q_iron", 12, .06) or p.cyl((x, .10, .42), (x, .02, 0), .024, "q_iron", 12) for x in (-.7, .7)]; p.box((0, .083, .75), (.34, .008, .06), "brass", .002, RX(.18)); return p.done(1.1, .7)
    @prop
    def birdbox():
        """a post with a nesting box on it. There's a speaker in the box"""
        p = Prop("BirdBox", 14); p.box((0, 0, 1.0), (.08, .08, 2.0), "q_boards", .006); p.box((0, .02, 2.16), (.26, .22, .34), "q_boards", .008); [p.box((s * .09, .02, 2.38), (.26, .32, .025), "q_boards", .005, RY(s * .55)) for s in (-1, 1)]; p.cyl((0, .128, 2.20), (0, .136, 2.20), .055, "dark", 28); [p.box((0, .138, 2.20 + z), (.10, .004, .006), "steel", 0) for z in (-.03, -.01, .01, .03)]; p.tube([(.05, -.05, 1.98), (.05, -.05, .4), (.05, -.05, .02)], .007, "rubber", 8, .02); return p.done(.9, .4)
    @prop
    def tapedeck():
        """the birds: a tape machine on a trolley, a loop of tape round a broom handle"""
        p = Prop("TapeDeck", 15); [p.box((0, 0, z), (.70, .50, .03), "l_drab", .006) for z in (.20, .74)]; [p.box((x, y, .40), (.035, .035, .76), "l_drab", .004) for x in (-.33, .33) for y in (-.23, .23)]; [p.castor((x, y, .06), 0, .05) if hasattr(p, "castor") else None for x in (-.33, .33) for y in (-.23, .23)]
        p.box((0, 0, .96), (.56, .30, .42), "l_drab", .012); p.box((0, .152, .97), (.52, .008, .38), "tinplate", .003)
        for x in (-.13, .13): p.cyl((x, .156, 1.05), (x, .176, 1.05), .105, "l_black", 36, bev=.004); p.cyl((x, .176, 1.05), (x, .180, 1.05), .115, "tinplate", 36); [p.box((x + .06 * math.cos(a), .1815, 1.05 + .06 * math.sin(a)), (.05, .002, .035), "dark", 0, RY(-a)) for a in (.3, 2.4, 4.5)]
        [p.box((x, .165, .83), (.05, .02, .03), "l_black", .004) for x in lin(-.18, .10, 5)]; lamp(p, .19, .156, .83, "l_pilot", .012, RX(-pi / 2)); p.tube([(-.02, .19, 1.05), (.02, .19, .92), (.9, .19, .98), (.95, .19, 1.0), (.9, .19, 1.03), (.13, .19, 1.17)], .003, "l_black", 6, .02); p.cyl((.93, .10, 0), (.93, .10, 1.4), .014, "q_boards", 10); p.box((.93, .10, .02), (.30, .30, .04), "q_boards", .006); return p.done(1., .5)
    for k, hgt in enumerate((.30, .62, 1.15, 1.95)):
        def man(k=k, hgt=hgt):
            """somebody painted on the sky, this tall. Flat: goes against it, facing +y, feet at the origin"""
            p = Prop("Man_%d" % k, 16); b = bmesh.new(); S_ = hgt / 1000.; Q = [(-74, 4), (-80, 366), (-92, 366), (-128, 372), (-118, 560), (-98, 700), (-52, 772), (-26, 790), (-50, 830), (-52, 880), (-32, 922), (0, 934)]; Q = Q + [(-x, z) for x, z in Q[::-1][1:]] + [(12, 24), (0, 364), (-12, 24)]; b.faces.new([b.verts.new((-x * S_, .006, z * S_)) for x, z in Q]); bmesh.ops.triangulate(b, faces=b.faces[:]); p._take(b, "l_man", smooth=False); p.own["l_man"] = lambda co, f: ((k + .5 - co.x / S_ / 512) / 4, co.z / S_ / 1024); return p.done(.1, 0)
        L["man_%d" % k] = man
    def skyleaf(name, a, b, h, w):
        """a door with the sky on it. For AAHDoor: hinge at the origin, along +x. a: where the hinge is round the wall, b: where the other edge is"""
        p = Prop(name, 20); p.box((w / 2, 0, h / 2), (w, .035, h), "l_ply", .003); q = bmesh.new(); vs = [q.verts.new((x, s * .0185, z)) for s in (-1, 1) for x, z in ((0, 0), (w, 0), (w, h), (0, h))]; q.faces.new(vs[:4]); q.faces.new(vs[4:]); p._take(q, "l_sky", smooth=False); p.own["l_sky"] = lambda co, f: ((a + (b - a) * co.x / w) / SKY_LONG, co.z / SKY_TOP); p.cyl((w - .08, -.06, 1.0), (w - .08, .06, 1.0), .012, "brass", 10); return p.done(.35, .1)
    _d = [q for q in cuts() if q[0] == "e"]; su = lambda y: sky_u(GW - SKY_IN, y)
    L["skydoor"] = lambda: skyleaf("SkyDoor", su(_d[0][1]), su(_d[0][2]), 2.03, .86); L["skydoor_l"] = lambda: skyleaf("SkyDoor_L", su(_d[1][1]), su((_d[1][1] + _d[1][2]) / 2), 2.28, .88); L["skydoor_r"] = lambda: skyleaf("SkyDoor_R", su(_d[1][2]), su((_d[1][1] + _d[1][2]) / 2), 2.28, .88)

    # ------------------------------------------------------------------ behind it
    def flat(name, seed, w):
        """the back of a flat: a frame, a brace and a bag of sand to hold it. 4.2 high"""
        p = Prop(name, seed); h = 4.2; [p.box((x, .03, h / 2), (.07, .045, h), "l_pine", .003) for x in (-w / 2 + .04, w / 2 - .04)]; [p.box((0, .03, z), (w - .02, .045, .07), "l_pine", .003) for z in (.06, 1.4, 2.8, h - .05)]; [p.box((s * (w / 2 - .3), .058, z), (.62, .02, .06), "l_pine", .002, RY(s * .8)) for s in (-1, 1) for z in (.35, h - .32)]
        p.box((w * .22, .21, 1.25), (.05, .05, 2.55), "l_pine", .003, RX(.13)); p.box((w * .22, .36, .03), (.10, .22, .03), "steel", .003); bags(p, 1, .54, .2, seed, (w * .22, .36)); return p.done(1., .4)
    L["flat_a"], L["flat_b"] = lambda: flat("Flat_A", 21, 1.96), lambda: flat("Flat_B", 22, 1.5)
    @prop
    def paintpots():
        """sky, more sky, grass. A brush stuck to the lid"""
        p = Prop("PaintPots", 23); r = random.Random(3)
        for x, y, c in ((0, .1, "l_paint_sky"), (.26, .02, "l_paint_sky"), (-.22, .22, "l_paint_grass"), (.10, .34, "q_white")): p.lathe([(.10, 0), (.105, .02), (.105, .22), (.11, .23), (.10, .225), (.095, .16), (0, .155)], "tinplate", TR(x, y, 0), 28); p.lathe([(0, .0), (.094, 0)], c, TR(x, y, .165), 28); [p.box((x + .107 * math.cos(a), y + .107 * math.sin(a), .23 - q / 2), (.012, .012, q), c, .003, RZ(a)) for a, q in ((r.uniform(0, 6.3), r.uniform(.05, .20)) for _ in range(5))]
        p.box((.30, .30, .02), (.26, .05, .02), "q_boards", .004, RZ(.7)); p.sheet(lambda u, v: V(-.5 + 1.1 * u, -.2 + .8 * v, .004 + .008 * fr(u * 5, v * 5, 3)), 24, 18, "a_rag", .002); return p.done(.9, .4)

    # ------------------------------------------------------------------ the road
    OW, OH = 7.0, 4.4
    @prop
    def shutterframe():
        """across the road: 8 m wall to wall (x), 6 high, a hole 7.0 x 4.4 in it. It's .5 thick; the box is on +y"""
        p = Prop("ShutterFrame", 30); [p.box((x * 3.71, 0, 3.), (.44, .50, 6.), "a_shutter", .01) for x in (-1, 1)]; p.box((0, 0, OH + .79), (7.0, .50, 1.58), "a_shutter", .01)
        for s in (-1, 1): [p.box((s * 3.47, y, OH / 2), (.06, .05, OH), "steel", .004) for y in (-.09, .09)]; [p.box((s * 3.71, y * .256, .6 + 1.0 * k), (.44, .012, .42), "f_hazard", 0) for k in range(1) for y in (-1, 1)]; [p.box((s * 3.60, y * .262, z), (.18, .02, .5), "l_girder", .004) for y in (-1, 1) for z in (2.0, 3.8)]
        p.box((0, .40, OH + .42), (7.2, .34, .66), "l_drab", .02); p.cyl((3.72, .40, OH + .42), (3.95, .40, OH + .42), .16, "l_drab", 24, bev=.01); [p.box((0, y * .262, OH + .10), (7., .014, .20), "f_hazard", 0) for y in (-1, 1)]
        for y in (-1, 1): p.box((3.36 - .02, y * .30, 1.30), (.0, .0, .0), "steel", 0) if False else None; lamp(p, -3.71, y * .25, 2.6, "l_beaconoff", .07, RX(-y * pi / 2))
        p.box((0, 0, .008), (7., .50, .016), "steel", .002); return p.done(1.2, 1.)
    @prop
    def shutter():
        """what comes down. 6.96 wide, 4.42 high, bottom at the origin"""
        p = Prop("Shutter", 31); b = bmesh.new(); n = 44; R_ = []
        for k in range(n + 1):
            z = .14 + 4.28 * k / n
            for q in ((0., .0), (.35, .018), (.8, .016), (1., .0)) if k < n else ((0., .0),): R_.append((z + q[0] * 4.28 / n, q[1]))
        for s in (-1, 1): G = [(b.verts.new((-3.48, s * (.008 + y), z)), b.verts.new((3.48, s * (.008 + y), z))) for z, y in R_]; [b.faces.new((A[0], A[1], C[1], C[0]) if s < 0 else (A[1], A[0], C[0], C[1])) for A, C in zip(G, G[1:])]
        p._take(b, "l_slatsteel"); p.box((0, 0, .07), (6.96, .09, .14), "f_hazard", .006); p.box((0, 0, .008), (6.96, .06, .016), "rubber", 0); r = random.Random(4)
        for x, z, s in ((-1.6, 1.3, .5), (.9, 1.1, .7), (1.3, 1.6, .35)): p.lathe([(0, .055 * s), (.10 * s, .045 * s), (.22 * s, .0)], "l_slatsteel", TR(x, -.02, z) @ RX(pi / 2), 18)                       # something's been at it from the other side
        return p.done(1.1, 1., [((1.0, -.03, 1.2), .5, .9)])
    @prop
    def shutterbox():
        """for a 4 m hole in a wall: the box and the guides. Wall at y = 0"""
        p = Prop("ShutterBox", 131); p.box((0, .17, 4.78), (4.5, .34, .62), "l_drab", .02); [p.box((s * 2.04, .10, 2.24), (.08, .20, 4.48), "steel", .005) for s in (-1, 1)]; [p.box((s * 2.2, .012, 2.2), (.24, .02, 4.4), "f_hazard", 0) for s in (-1, 1)]; p.box((0, .16, .006), (4.1, .30, .012), "steel", 0); return p.done(1.2, 1.)
    @prop
    def striplamp():
        """hangs 1.5 m on two rods: a long trough with a tube in it, wire over it"""
        p = Prop("StripLamp", 32); [p.cyl((x, 0, -1.40), (x, 0, 0), .008, "steel", 8) for x in (-.8, .8)]; p.lathe([(.13, -.95), (.10, -.95)], "enamel", TR(0, 0, 0), 4) if False else None; b = bmesh.new(); pr = [(-.17, -1.52), (-.10, -1.42), (.10, -1.42), (.17, -1.52)]; A = [[b.verts.new((x, y, z)) for y, z in pr] for x in (-1.0, 1.0)]; [b.faces.new((A[0][i], A[1][i], A[1][i + 1], A[0][i + 1])) for i in range(3)]; bmesh.ops.solidify(b, geom=b.faces[:], thickness=.006); p._take(b, "enamel", smooth=False); [p.box((x, 0, -1.47), (.02, .28, .11), "enamel", .003) for x in (-1., 1.)]; p.cyl((-.95, 0, -1.485), (.95, 0, -1.485), .019, "l_tube", 14); [p.tube([(x, -.165, -1.52), (x, -.05, -1.545), (x, .05, -1.545), (x, .165, -1.52)], .003, "steel", 6, .02) for x in lin(-.9, .9, 10)]; return p.done(1., .7)
    @prop
    def jersey():
        """a concrete block to stop a lorry, or slow one down. 2 m"""
        p = Prop("Jersey", 33); b = bmesh.new(); pr = [(-.30, 0), (-.30, .08), (-.17, .30), (-.10, .82), (.10, .82), (.17, .30), (.30, .08), (.30, 0)]; A = [[b.verts.new((x, y, z)) for y, z in pr] for x in (-1, 1)]; n = len(pr); [b.faces.new((A[0][i], A[0][(i + 1) % n], A[1][(i + 1) % n], A[1][i])) for i in range(n)]; b.faces.new(A[0][::-1]); b.faces.new(A[1]); bmesh.ops.bevel(b, geom=b.edges[:], offset=.015, segments=2, affect="EDGES"); p._take(b, "a_shutter"); [p.tube([(x, -.02, .81), (x, -.02, .90), (x + .16, -.02, .90), (x + .16, -.02, .81)], .010, "steel", 8, .03) for x in (-.6, .44)]; [p.box((0 + .5 * k, s * .152, .56), (.25, .014, .22), "f_hazard", 0, RX(-s * .13)) for k in (-1, 1) for s in (-1, 1)]; return p.done(1.2, .8)
    @prop
    def sandwall(): p = Prop("SandWall", 34); bags(p, 7, 2.7, 1., 34); return p.done(1.1, 0)
    @prop
    def sandnest():
        p = Prop("SandNest", 35)
        for x, y, a, w in ((0, .9, 0, 2.2), (-1.25, .2, 1.1, 1.7), (1.25, .2, -1.1, 1.7)): q = Prop("t", 1); bags(q, 6, w, 1., int(9 + x)); q.bm.transform(TR(x, y, 0) @ RZ(a)); m = bpy.data.meshes.new("t"); q.bm.to_mesh(m); p.bm.from_mesh(m); bpy.data.meshes.remove(m)
        return p.done(1.1, 0)
    @prop
    def guardbox():
        """where you showed your pass: 1.7 square, 2.5 high, glass on three sides, a hatch"""
        p = Prop("GuardBox", 36); s = .85; [p.box((x * (s - .04), y * (s - .04), 1.22), (.08, .08, 2.44), "l_drab", .006) for x in (-1, 1) for y in (-1, 1)]; [p.box((0, y * (s - .02), .52), (1.62, .04, 1.04), "l_drab", .004) for y in (1,)]; [p.box((x * (s - .02), 0, .52), (.04, 1.62, 1.04), "l_drab", .004) for x in (-1, 1)]; p.box((0, 0, 2.47), (1.86, 1.86, .07), "l_drab", .012); [p.box((x * (s - .02), 0, 1.72), (.012, 1.5, 1.28), "glass", 0) for x in (-1, 1)]; p.box((-.42, s - .02, 1.72), (.72, .012, 1.28), "glass", 0); [p.box((0, y * (s - .02), z), (1.62, .05, .05), "l_drab", .004) for y in (1,) for z in (1.06, 2.38)]; [p.box((x * (s - .02), 0, z), (.05, 1.62, .05), "l_drab", .004) for x in (-1, 1) for z in (1.06, 2.38)]; p.box((0, s - .20, 1.0), (1.5, .40, .035), "q_wood", .006); p.box((0, 0, .03), (1.62, 1.62, .06), "q_boards", .004); p.box((.3, s - .22, 1.022), (.22, .30, .006), "paper", 0, RZ(.2)); p.cyl((0, 0, 2.36), (0, 0, 2.44), .10, "enamel", 20); lamp(p, 0, 0, 2.34, "l_pilot", .05, RX(pi)); return p.done(1.1, .8)
    @prop
    def roadpaint():
        """lines and bay letters, in the road's own metres"""
        p = Prop("RoadPaint", 37); r = random.Random(3); w, d = P.ROOMS["road"][2:4]; b = bmesh.new()
        def bar(x0, y0, x1, y1, s="l_yellowpaint"):
            q = bmesh.new(); nx, ny = max(1, int((x1 - x0) / .09)), max(1, int((y1 - y0) / .09)); G = [[q.verts.new((x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny, .0035)) for j in range(ny + 1)] for i in range(nx + 1)]
            for i in range(nx):
                for j in range(ny):
                    c = G[i][j].co
                    if fr(c.x * 1.1, c.y * 1.1, 2) + .5 * noise.noise(V(c.x * 9, c.y * 9, 1)) < .34: q.faces.new((G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1]))
            bmesh.ops.delete(q, geom=[v for v in q.verts if not v.link_faces], context="VERTS"); p._take(q, s, smooth=False)
        for y in (1.0, 7.0): bar(.3, y - .05, w - .3, y + .05)
        for k in range(14): bar(1 + 3.1 * k, 3.95, 2.6 + 3.1 * k, 4.05, "l_whitepaint")
        for n_, x in P.SHUTTERS[1:4]: [bar(x - 28 + s * .75 - .08, .6, x - 28 + s * .75 + .08, 7.4) for s in (-1, 1)]
        return p.done(.4, 0)
    def flood(name, on):
        """3 m of mast, two lamps, a drum of cable. They look along +y"""
        p = Prop(name, 38); [p.cyl((0, 0, .75), (.62 * math.cos(a), .62 * math.sin(a), .02), .020, "l_yellow", 10) for a in (.5, 2.6, 4.7)]; p.cyl((0, 0, .5), (0, 0, 2.9), .026, "steel", 14); p.box((0, 0, 2.90), (.95, .05, .05), "steel", .004)
        for x in (-.32, .32): M = TR(x, .06, 3.08) @ RX(-.35); p.box((x, .06, 3.08), (.46, .16, .36), "l_drab", .015, RX(-.35)); p.box(M @ V(0, .083, 0), (.42, .01, .32), "chrome", 0, RX(-.35)); p.box(M @ V(0, .092, 0), (.36, .008, .26), "l_flood" if on else "dark", 0, RX(-.35)); [p.box(M @ V(q, .10, 0), (.006, .006, .32), "steel", 0, RX(-.35)) for q in lin(-.15, .15, 4)]
        p.tube([(.05, 0, 2.8), (.05, .02, 1.2), (.08, .1, .1), (.4, .4, .02), (.8, .2, .012)], .012, "rubber", 8, .1); return p.done(1., .8)
    L["flood"], L["flood_off"] = lambda: flood("Flood", True), lambda: flood("Flood_Off", False)
    def beacon(name, on): p = Prop(name, 39); p.box((0, .05, 0), (.16, .10, .16), "l_drab", .01); p.lathe([(0, .16), (.05, .155), (.075, .12), (.08, 0)], "l_beacon" if on else "l_beaconoff", TR(0, .10, -.02) @ RX(-pi / 2), 28); [p.tube([(.085 * math.cos(a), .10, .085 * math.sin(a) - .02), (.085 * math.cos(a), .24, .085 * math.sin(a) - .02), (0, .285, -.02)], .004, "steel", 6, .04) for a in lin(0, pi * 1.5, 4)]; return p.done(.8, .6)
    L["beacon"], L["beacon_off"] = lambda: beacon("Beacon", True), lambda: beacon("Beacon_Off", False)

    # ------------------------------------------------------------------ the exchange
    def board(name, seed, cords):
        """a position on the switchboard: 1.9 wide, 2.5 high, the shelf's at .98"""
        p = Prop(name, seed); r = random.Random(seed); p.box((0, .20, .47), (1.88, .40, .94), "q_wood", .008); [p.box((x, .405, .46), (.84, .015, .72), "q_wood", .008) for x in (-.46, .46)]; p.box((0, .42, .965), (1.90, .84, .05), "q_wood", .010); p.box((0, .52, .993), (1.70, .46, .006), "a_leather", .002); p.box((0, .16, 1.75), (1.88, .32, 1.52), "q_wood", .010); p.box((0, .325, 1.80), (1.72, .012, 1.22), "l_black", .002); p.box((0, .20, 2.53), (1.92, .42, .06), "q_wood", .012)
        for i in range(18):
            for j in range(8): x, z = .80 - .094 * i, 1.32 + .125 * j; p.cyl((x, .33, z), (x, .342, z), .014, "brass", 10); p.cyl((x, .342, z), (x, .3435, z), .007, "dark", 8)
        [p.box((0, .334, 1.255 + .25 * j), (1.70, .006, .030), "q_white", 0) for j in range(5)]
        for i in range(9): lamp(p, .72 - .18 * i, .332, 2.36, "l_pilot" if r.random() < .3 else "l_beaconoff", .013, RX(-pi / 2))
        for i in range(cords):
            a = V(r.uniform(-.75, .75), .56 + .06 * (i % 2), 1.0); b = V(.80 - .094 * r.randrange(18), .35, 1.32 + .125 * r.randrange(8)); m = (a + b) / 2 + V(r.uniform(-.08, .08), .26, -.10); T_ = [a, a + V(0, 0, .06), m, b + V(0, .09, -.02), b + V(0, .05, 0)]; p.tube(T_, .0062, "l_black" if i % 3 else "red", 8, .14); p.cyl(b, b + V(0, .06, 0), .010, "brass", 10)
        for i in range(10): p.cyl((-.76 + .17 * i, .80, .99), (-.76 + .17 * i, .80, 1.045), .009, "brass", 10); p.box((-.76 + .17 * i, .70, .995), (.03, .05, .012), "l_black", .002)
        return p.done(.9, .1)
    L["board_a"], L["board_b"], L["board_c"] = lambda: board("Board_A", 41, 9), lambda: board("Board_B", 42, 15), lambda: board("Board_C", 43, 5)
    @prop
    def phone():
        """a desk phone without its receiver, .22 wide. The lamp on it's the game's"""
        p = Prop("Phone", 44); b = bmesh.new(); pr = [(-.09, 0), (.11, 0), (.10, .035), (.02, .085), (-.06, .095), (-.09, .07)]; A = [[b.verts.new((x, y, z)) for y, z in pr] for x in (-.105, .105)]; n = len(pr); [b.faces.new((A[0][i], A[0][(i + 1) % n], A[1][(i + 1) % n], A[1][i])) for i in range(n)]; b.faces.new(A[0][::-1]); b.faces.new(A[1]); bmesh.ops.recalc_face_normals(b, faces=b.faces); bmesh.ops.bevel(b, geom=b.edges[:], offset=.012, segments=3, affect="EDGES"); p._take(b, "l_black")
        M = TR(0, .060, .064) @ RX(-pi / 2 + .98 - .0) if False else TR(0, .062, .064) @ RX(-.56); p.lathe([(0, .008), (.030, .009), (.050, .010), (.054, .004), (.054, 0)], "q_cream", M, 36); [p.lathe([(0, .0012), (.0062, .0012)], "dark", M @ TR(.040 * math.cos(a), .040 * math.sin(a), .010), 10) for a in lin(.2, 5.2, 10)]; p.lathe([(0, .013), (.018, .012), (.019, .009)], "brass", M, 20)
        [p.box((x, -.035, .112), (.022, .035, .045), "l_black", .006) for x in (-.075, .075)]; [p.cyl((x, y, 0), (x, y, .006), .010, "rubber", 8) for x in (-.08, .08) for y in (-.06, .08)]; return p.done(.5, 0)
    @prop
    def handset():
        """lies along x, middle at the origin"""
        p = Prop("Handset", 45); p.tube([(-.095, 0, -.018), (-.06, 0, .014), (.06, 0, .014), (.095, 0, -.018)], .0135, "l_black", 14, .035); [p.lathe([(.022, .012), (.031, .0), (.033, -.022), (.026, -.028), (0, -.024)], "l_black", TR(x, 0, -.018), 24) for x in (-.098, .098)]; return p.done(.4, 0)
    @prop
    def wallphone(): p = Prop("WallPhone", 46); p.box((0, .05, 1.45), (.20, .10, .30), "l_black", .015); p.lathe([(0, .008), (.045, .010), (.05, 0)], "q_cream", TR(0, .101, 1.48) @ RX(-pi / 2), 30); [p.box((x, .11, 1.62), (.02, .05, .03), "l_black", .005) for x in (-.07, .07)]; p.box((0, .01, 1.45), (.30, .02, .46), "q_wood", .006); return p.done(.7, 0)
    @prop
    def baton():                                                                        # theirs: handle at the origin, the rest of it along +x. Rubber over steel, and it's been used
        p = Prop("Baton", 61); M = RY(pi / 2)
        p.lathe([(0, .0), (.0165, .0), (.0185, .004), (.0185, .012), (.0150, .018), (.0148, .026)] + [q for k in range(9) for q in ((.0160, .030 + k * .0125), (.0160, .037 + k * .0125), (.0147, .0395 + k * .0125))] + [(.0165, .146), (.0195, .149), (.0195, .158), (.0160, .161), (.0148, .166)], "l_black", TR(-.075, 0, 0) @ M, 28)
        p.lathe([(.0132, .166), (.0150, .170), (.0150, .180), (.0128, .184)], "steel", TR(-.075, 0, 0) @ M, 26)
        p.lathe([(.0135, .184), (.0146, .189), (.0150, .30), (.0156, .46), (.0162, .600), (.0158, .612), (.0135, .621), (.0075, .626), (0, .627)], "l_black", TR(-.075, 0, 0) @ M, 28)
        p.tube([(-.072, .0, .0), (-.085, .010, -.030), (-.080, .016, -.075), (-.062, .010, -.105), (-.052, -.006, -.078), (-.068, -.008, -.030), (-.072, .0, .0)], .0016, "l_zip", 6, .012)
        return p.done(1.2, .1)
    @prop
    def stool(): p = Prop("Stool", 47); p.lathe([(0, .62), (.15, .62), (.17, .59), (.165, .56), (0, .555)], "vinyl", None, 30); p.cyl((0, 0, .08), (0, 0, .56), .024, "chrome", 14); [p.tube([(0, 0, .12), (.18 * math.cos(a), .18 * math.sin(a), .09), (.24 * math.cos(a), .24 * math.sin(a), .0)], .016, "l_black", 10, .05) for a in lin(.3, .3 + 2 * pi * 4 / 5, 5)]; return p.done(.9, .5)

    # ------------------------------------------------------------------ control
    @prop
    def desk():
        """the desk that runs the floor: 4.8 along x, you stand on -y. The five shutter levers and the four switches are the game's: slots for them at x = -1.8 to 1.8"""
        p = Prop("Desk", 50); r = random.Random(5); b = bmesh.new(); pr = [(-.42, 0), (.42, 0), (.42, 1.22), (.30, 1.22), (.10, .96), (-.46, .84), (-.46, .78), (-.36, .74)]; A = [[b.verts.new((x, y, z)) for y, z in pr] for x in (-2.4, 2.4)]; n = len(pr); [b.faces.new((A[0][i], A[0][(i + 1) % n], A[1][(i + 1) % n], A[1][i])) for i in range(n)]; b.faces.new(A[0][::-1]); b.faces.new(A[1]); bmesh.ops.recalc_face_normals(b, faces=b.faces); bmesh.ops.bevel(b, geom=b.edges[:], offset=.012, segments=2, affect="EDGES"); p._take(b, "l_drab")
        top = lambda x, u, o=0.: V(x, -.44 + .52 * u, .846 + .118 * u + o); T_ = RX(math.atan2(.12, .56)); back = lambda x, u, o=0.: V(x, .105 + .19 * u - o * .8, .965 + .25 * u + o * .6); BK = RX(math.atan2(.26, .20))
        for x in lin(-1.8, 1.8, 5): p.box(top(x, .45, .004), (.50, .36, .012), "tinplate", .003, T_); p.box(top(x, .45, .011), (.05, .26, .006), "dark", 0, T_)
        for x in lin(-2.25, 2.25, 10): [p.box(top(x, u, .006), (.030, .030, .012), r.choice(("red", "q_cream", "l_black", "yellow")), .003, T_) for u in (.12, .24, .74, .88)]
        for i in range(44): x = -2.2 + .1023 * i; q = back(x, .72, .004); lamp(p, *q, r.choice(("l_pilot", "l_beaconoff", "l_pilot", "l_green")), .012, BK)
        for i in range(12): q = back(-2.1 + .38 * i, .30, .006); p.lathe([(0, .004), (.045, .004), (.052, .012), (.055, 0)], "tinplate", TR(*q) @ BK, 26); p.box(q + V(.008, -.006, .012), (.004, .002, .05), "red", 0, BK @ RZ(r.uniform(-1, 1)))
        [crt(p, x, .28, 1.42, k, .46, 0., pi) for x, k in ((-1.65, 1), (-.55, 4), (.55, 6), (1.65, 7))]; p.box((0, .02, .40), (4.5, .02, .60), "tinplate", .002) if False else None; p.lathe([(.03, 0), (.036, .09), (.032, .09), (.028, .005), (0, .004)], "enamel", TR(2.1, -.33, .872), 20); return p.done(1., .5)
    @prop
    def planwall():
        """the floor, lit from behind. 6.6 x 4, its bottom's .7 up"""
        p = Prop("PlanWall", 51); w, h = 6.4, 3.69; p.box((0, .06, .75 + h / 2), (w + .2, .12, h + .2), "l_drab", .012); p.picture((0, .1215, .75 + h / 2), (-1, 0, 0), (0, 0, 1), w, h, "l_plan"); [p.box((x, .13, .75 + h / 2), (.05, .05, h + .16), "steel", .005) for x in (-w / 2 - .03, w / 2 + .03, -w / 6, w / 6)]; [p.box((0, .13, z), (w + .1, .05, .05), "steel", .005) for z in (.72, .78 + h)]; return p.done(.6, .3)
    @prop
    def screenbank():
        """eight more, on a rack. 2.2 x 1.5, its bottom's 1.0 up"""
        p = Prop("ScreenBank", 52); [p.box((x, .26, 1.1), (.05, .5, 2.2), "steel", .004) for x in (-1.12, -.56, 0, .56, 1.12)]; [p.box((0, .26, z), (2.26, .5, .03), "steel", .004) for z in (1.0, 1.52, 2.04)]; [crt(p, -.84 + .56 * i, .30, 1.24 + .52 * j, (i * 3 + j * 5) % 8, .50) for i in range(4) for j in range(2)]; p.box((0, .26, .55), (2.2, .46, .78), "l_drab", .008); [p.box((-.8 + .4 * k, .495, .55), (.34, .012, .66), "tinplate", .003) for k in range(5)]; return p.done(1., .5)
    @prop
    def keybox():
        """the lock wants one of these turned at each end of the room, together. The key's the game's: at z = 1.31, y = .10"""
        p = Prop("KeyBox", 53); p.box((0, .045, 1.35), (.34, .09, .52), "l_yellow", .012); p.box((0, .092, 1.31), (.20, .012, .20), "tinplate", .003); p.lathe([(0, .012), (.030, .012), (.034, 0)], "brass", TR(0, .098, 1.31) @ RX(-pi / 2), 28); p.box((0, .112, 1.31), (.007, .004, .034), "dark", 0); p.box((0, .094, 1.49), (.24, .008, .09), "red", .002); p.tube([(0, .05, 1.60), (0, .05, 2.4), (0, .02, 3.6)], .014, "steel", 10, .05); return p.done(.8, .7)
    @prop
    def key(): p = Prop("Key", 54); p.cyl((0, 0, 0), (0, .05, 0), .005, "brass", 12); p.tube([(.028 * math.cos(a), .075, .028 * math.sin(a)) for a in lin(0, 2 * pi * 11 / 12, 12)], .005, "brass", 8, 0, True); p.box((0, .06, 0), (.012, .03, .012), "brass", .002); p.box((.0, .075, -.10), (.05, .004, .12), "red", .002); return p.done(.3, 0)
    @prop
    def codepad():
        """a post with four windows on a slope: the digits are the game's. 1.22 to the middle of them"""
        p = Prop("CodePad", 56); p.box((0, -.10, .52), (.30, .16, 1.04), "l_drab", .012); p.box((0, 0, 1.22), (.74, .22, .40), "l_yellow", .016); p.box((0, .112, 1.22), (.66, .010, .30), "l_black", .004)
        for k in range(4): x = .21 - .14 * k; [p.box((x + s * .058, .120, 1.22), (.008, .012, .22), "brass", .002) for s in (-1, 1)]; [p.box((x, .120, 1.22 + s * .108), (.124, .012, .008), "brass", .002) for s in (-1, 1)]; p.cyl((x, .118, 1.06), (x, .145, 1.06), .020, "l_black", 20, bev=.004)
        p.box((0, .118, 1.385), (.30, .006, .045), "red", .002); p.tube([(0, -.1, .1), (0, -.3, .03), (.3, -.7, .015)], .02, "steel", 10, .1); return p.done(.9, .7)
    @prop
    def wedge():
        """a doorstop. Origin's the middle of it"""
        p = Prop("Wedge", 57); b = bmesh.new(); Q = [(-.07, -.02), (.07, -.02), (.07, .022), (-.07, -.012)]; A = [[b.verts.new((x, y, z)) for x, z in Q] for y in (-.022, .022)]; [b.faces.new((A[0][i], A[0][(i + 1) % 4], A[1][(i + 1) % 4], A[1][i])) for i in range(4)]; b.faces.new(A[0][::-1]); b.faces.new(A[1]); bmesh.ops.recalc_face_normals(b, faces=b.faces); p._take(b, "l_pine", smooth=False); return p.done(1., 0)
    @prop
    def doorbolt():
        """a big brass one. Origin's the middle of it, on the door, facing +y"""
        p = Prop("DoorBolt", 58); p.box((0, .006, 0), (.20, .012, .07), "brass", .004); p.cyl((-.13, .022, 0), (.10, .022, 0), .010, "brass", 14); [p.box((x, .022, 0), (.02, .032, .034), "brass", .004) for x in (-.07, 0, .07)]; p.cyl((.03, .022, 0), (.03, .058, 0), .007, "brass", 12); p.lathe([(0, .018), (.010, .014), (.012, .004), (.006, 0)], "brass", TR(.03, .058, 0) @ RX(-pi / 2), 16); return p.done(.7, .1)
    @prop
    def leverhead(): p = Prop("LeverHead", 55); p.cyl((0, 0, 0), (0, 0, .17), .009, "chrome", 12); p.lathe([(0, .055), (.018, .05), (.026, .025), (.02, .0), (.009, -.004)], "red", TR(0, 0, .165), 22); return p.done(.3, .1)

    # ------------------------------------------------------------------ quarantine
    @prop
    def isolation():
        """a glass cell, 5 x 4 and 3.6 high. It's been left through the front, without the door. Front is +y"""
        p = Prop("Isolation", 60); r = random.Random(6); w, d, h = 5., 4., 3.6; [p.box((x * w / 2, y * d / 2, h / 2), (.09, .09, h), "enamel", .006) for x in (-1, 0, 1) for y in (-1, 1)]; [p.box((x * w / 2, 0, h / 2), (.09, .09, h), "enamel", .006) for x in (-1, 1)]; [p.box((0, y * d / 2, z), (w, .08, .08), "enamel", .006) for y in (-1, 1) for z in (.05, 1.0, h - .04)]; [p.box((x * w / 2, 0, z), (.08, d, .08), "enamel", .006) for x in (-1, 1) for z in (.05, 1.0, h - .04)]
        [p.box((x, -d / 2, .52), (w / 2 - .1, .03, .88), "enamel", .003) for x in (-w / 4, w / 4)]; [p.box((x * w / 2, y, .52), (.03, d / 2 - .1, .88), "enamel", .003) for x in (-1, 1) for y in (-d / 4, d / 4)]; [p.box((x, -d / 2, h / 2 + .48), (w / 2 - .1, .012, h - 1.14), "glass", 0) for x in (-w / 4, w / 4)]; [p.box((x * w / 2, y, h / 2 + .48), (.012, d / 2 - .1, h - 1.14), "glass", 0) for x in (-1, 1) for y in (-d / 4, d / 4)]; p.box((w / 4, d / 2, h / 2 + .48), (w / 2 - .1, .012, h - 1.14), "glass", 0); p.box((w / 4, d / 2, .52), (w / 2 - .1, .03, .88), "enamel", .003)
        p.box((-w / 4, d / 2 + .9, .14), (w / 2 - .1, .03, .88), "enamel", .003, RX(1.35)); p.box((-w / 4 + .3, d / 2 + .16, .98), (1.6, .08, .08), "enamel", .006, RX(.0) @ RY(.22) @ RZ(.25)); b = bmesh.new()
        for _ in range(420): t = r.uniform(0, 1); x, y = -w / 4 + r.gauss(0, .8), d / 2 + abs(r.gauss(.2, .9)); s = r.uniform(.01, .07); a = r.uniform(0, 6.3); vs = [b.verts.new((x + s * math.cos(a + q) * r.uniform(.5, 1), y + s * math.sin(a + q) * r.uniform(.5, 1), .008 + r.uniform(0, .01))) for q in (0, 2.1, 4.2)]; b.faces.new(vs)
        p._take(b, "glass", smooth=False)
        for x in lin(-w / 2 + .12, -.12, 9): z0 = 1.05 + .32 * r.random() ** 2; q = bmesh.new(); q.faces.new([q.verts.new(v) for v in ((x - .13, d / 2, 1.04), (x + .13, d / 2, 1.04), (x + r.uniform(-.1, .1), d / 2, z0 + .1))]); p._take(q, "glass", smooth=False)
        p.box((0, 0, h + .02), (w + .06, d + .06, .05), "enamel", .004); [p.box((x, 0, h - .03), (1.2, .22, .05), "l_tube", 0) for x in (-1.2, 1.2)]; p.lathe([(.10, 0), (.13, .05), (.13, .4), (.10, .42)], "steel", TR(1.8, -1.2, h + .05), 24); return p.done(1.1, .6, [((-w / 4, d / 2, .6), 1.0, .9), ((-w / 2, 0, 1.6), .7, .8)])
    def bodybag(name, seed, open_):
        """2 m, on the floor. The label's been left blank"""
        p = Prop(name, seed); b = bmesh.new(); nu, nv = 60, 26
        def f(u, v):
            x = (u - .5) * 2.04; a = v * 2 * pi; k = max(0, 1 - abs(2 * u - 1) ** 5) ** .5; body = .30 + .05 * math.exp(-((u - .30) / .12) ** 2) - .10 * max(0, u - .55); hz = (.12 + .07 * math.exp(-((u - .32) / .16) ** 2) + .05 * math.exp(-((u - .08) / .05) ** 2) + .045 * math.exp(-((u - .95) / .03) ** 2)) * k; c, s = math.cos(a), math.sin(a); w = .012 * fr(x * 5, a * 1.4, seed)
            return V(x, body * k * math.copysign(abs(c) ** .7, c) + w, max(.004, (hz if s > 0 else .02) * s + .02 + w * .6 * (s > 0)))
        G = [[b.verts.new(f(i / nu, j / nv)) for j in range(nv)] for i in range(nu + 1)]
        for i in range(nu):
            for j in range(nv):
                if open_ and 4 < i < 26 and 4 <= j <= 8: continue
                b.faces.new((G[i][j], G[i + 1][j], G[i + 1][(j + 1) % nv], G[i][(j + 1) % nv]))
        p._take(b, "l_zip"); [p.box((x, 0, f(x / 2.04 + .5, .25).z + .004), (.030, .012, .006), "brass", 0) for x in lin(-.88, .88, 52)] if not open_ else None; [p.tube([(x, s * .24, .06), (x, s * .36, .08), (x + .14, s * .36, .08), (x + .14, s * .24, .06)], .012, "l_zip", 6, .03) for x in (-.6, .3) for s in (-1, 1)]; p.box((.2, .10, .20 if not open_ else .17), (.12, .07, .002), "paper", 0, RX(.5)); return p.done(.9, .1, [((-.3, 0, .1), .6, .9)] if open_ else ())
    L["bag"], L["bag_open"] = lambda: bodybag("BodyBag", 61, False), lambda: bodybag("BodyBag_Open", 62, True)
    @prop
    def sheeting():
        """a tunnel of plastic sheet on a frame: 1.7 wide, 3 long (y), 2.3 high. You walk through it"""
        p = Prop("Sheeting", 63); [p.tube([(-.85, y, 0), (-.85, y, 2.3), (.85, y, 2.3), (.85, y, 0)], .018, "steel", 10, .05) for y in (.03, 1.5, 2.97)]; [p.cyl((x, 0, z), (x, 3, z), .014, "steel", 10) for x, z in ((-.85, 2.28), (.85, 2.28), (-.85, 1.2), (.85, 1.2))]
        for s in (-1, 1): p.sheet(lambda u, v, s=s: V(s * (.87 + .02 * math.sin(u * 19) * (1 - v) + .015 * math.sin(u * 7 + v * 3)), .03 + 2.94 * u, .02 + 2.24 * v), 44, 12, "f_strip", .002)
        p.sheet(lambda u, v: V(-.85 + 1.7 * u, .03 + 2.94 * v, 2.31 - .05 * math.sin(pi * u) * (1 + .4 * math.sin(v * 15))), 12, 30, "f_strip", .002); r = random.Random(3)
        for y in (.05, 2.95): [p.sheet(lambda u, v, x=x, y=y: V(x + .20 * u, y + .03 * math.sin(v * 5 + x * 9), 2.24 - 2.1 * v), 2, 12, "f_strip", .002) for x in lin(-.84, .64, 8) if r.random() < .55 and abs(x + .1) > .3]
        return p.done(1., .4)
    @prop
    def suitrail():
        """four yellow suits on a rail, 2 m. One of them's still got its boots on"""
        p = Prop("SuitRail", 64); p.cyl((-1.05, .30, 1.85), (1.05, .30, 1.85), .016, "steel", 12); [p.tube([(x, .02, 1.85), (x, .30, 1.85)], .016, "steel", 10, 0) for x in (-1., 1.)]
        for k, x in enumerate((-.72, -.24, .26, .74)):
            p.lathe([(.02, .10), (.10, .03), (.14, -.06), (.17, -.30), (.16, -.75), (.17, -.80), (.10, -.79)], "yellow", TR(x, .30, 1.72) @ RZ(.3 * k) @ Matrix.Diagonal((1.25, .62, 1, 1)), 26); [p.tube([(x + s * .16, .30, 1.62), (x + s * .24, .31, 1.35), (x + s * .25, .33, 1.02)], .050, "yellow", 14, .1) for s in (-1, 1)]; [p.tube([(x + s * .08, .30, .98), (x + s * .09, .30, .6), (x + s * .09, .31, .22)], .068, "yellow", 14, .1) for s in (-1, 1)]; p.lathe([(0, .13), (.06, .12), (.10, .06), (.10, -.05), (.07, -.09)], "yellow", TR(x, .32, 1.86 - .06), 24); p.box((x, .425, 1.80), (.13, .02, .09), "glass", .008)
            if k == 2: [p.box((x + s * .09, .36, .06), (.10, .27, .12), "l_black", .03) for s in (-1, 1)]
        return p.done(1., .2, [((.26, .3, .9), .4, .8)])

    # ------------------------------------------------------------------ where the voice comes from
    def horn(p, M, s=1.):
        """a grey horn, its mouth along +y from M"""
        T_ = M @ RX(-pi / 2); p.lathe([(.03 * s, -.02 * s), (.05 * s, .10 * s), (.10 * s, .30 * s), (.20 * s, .48 * s), (.30 * s, .56 * s), (.31 * s, .575 * s), (.295 * s, .572 * s), (.19 * s, .49 * s), (.09 * s, .31 * s), (.04 * s, .12 * s), (0, .11 * s)], "l_horn", T_, 30); p.lathe([(0, -.16 * s), (.07 * s, -.15 * s), (.085 * s, -.10 * s), (.085 * s, -.02 * s), (.03 * s, 0)], "l_black", T_, 22)
    def cab(p, x, y, z, w, d, h, yaw=0., cones=1):
        """a speaker in a box, face along +y"""
        M = TR(x, y, z) @ RZ(yaw); p.box(M @ V(0, -d / 2, h / 2), (w, d, h), "q_wood", .008, RZ(yaw)); p.box(M @ V(0, .002, h / 2), (w - .05, .012, h - .05), "l_black", .002, RZ(yaw))
        for k in range(cones): r_ = min(w, h / cones) * .40; p.lathe([(r_, .012), (r_ * .97, .016), (r_ * .90, .006), (r_ * .35, -.05), (r_ * .28, -.045), (0, -.03)], "dark" if k % 2 else "l_cone", M @ TR(0, .006, h * (k + .5) / cones) @ RX(-pi / 2), 30)
    def hornwall(name, seed, n):
        """4 m wide, 6 high: whatever they could find that talks, bolted to a frame"""
        p = Prop(name, seed); r = random.Random(seed); [p.box((x, .06, 3.), (.07, .07, 6.), "steel", .004) for x in lin(-1.9, 1.9, 4)]; [p.box((0, .10, z), (3.95, .06, .06), "steel", .004) for z in lin(.4, 5.8, 6)]; got = []
        for _ in range(900):
            s = r.choice((.55, .8, 1., 1.3)); q = r.random(); x, z = r.uniform(-1.75, 1.75), r.uniform(.4, 5.6); R_ = .33 * s if q < .62 else .34
            if any(math.hypot(x - a, z - c) < (R_ + e) * .93 for a, c, e in got): continue
            got.append((x, z, R_)); 
            if q < .62: horn(p, TR(x, .30 + .1 * s, z) @ RZ(r.uniform(-.5, .5)) @ RX(r.uniform(-.45, .15)), s); p.cyl((x, .08, z), (x, .3, z), .018, "steel", 8)
            else: cab(p, x, .44, z - .24, .46, .30, .48, r.uniform(-.15, .15), r.choice((1, 2)))
            if len(got) >= n: break
        for _ in range(16): a = r.choice(got); c = r.choice(got); p.tube([(a[0], .2, a[1]), ((a[0] + c[0]) / 2, .24, min(a[1], c[1]) - r.uniform(.1, .5)), (c[0], .2, c[1])], .008, "l_black", 6, .3)
        [p.tube([(x, .14, 6.), (x + .05, .20, 3.), (x - .1, .18, .1), (x + .3, .5, .02)], .016, "l_black", 8, .3) for x in lin(-1.5, 1.5, 7)]; return p.done(1., .6)
    L["hornwall_a"], L["hornwall_b"] = lambda: hornwall("HornWall_A", 70, 60), lambda: hornwall("HornWall_B", 71, 44)
    @prop
    def cabs():
        """a stack of them, 2.1 x 3.1"""
        p = Prop("Cabs", 72); r = random.Random(4)
        for j, z in enumerate((0, .9, 1.7, 2.45)): [cab(p, x + r.uniform(-.02, .02), .40 + r.uniform(-.05, .05), z, .66, .5, (.88, .78, .73, .60)[j], r.uniform(-.05, .05), 1 + (i + j) % 3) for i, x in enumerate((-.70, 0, .70)) if not (j == 3 and i == 0)]
        return p.done(1., .1)
    @prop
    def cablefall():
        """14 m of it, out of the roof, and across the floor to wherever he's sitting"""
        p = Prop("CableFall", 73); r = random.Random(5)
        for k in range(34): a = r.uniform(0, 6.3); q = r.uniform(.03, .22); e = r.uniform(0, 6.3); w = r.uniform(.9, 3.2); p.tube([(q * math.cos(a) * 2, q * math.sin(a) * 2, 13.9), (q * math.cos(a), q * math.sin(a), 9), (q * math.cos(a) * 1.4, q * math.sin(a) * 1.4, 3), (q * 2 * math.cos(e), q * 2 * math.sin(e), .25), (w * .5 * math.cos(e), w * .5 * math.sin(e), .03), (w * math.cos(e + .5), w * math.sin(e + .5), .02)], r.choice((.010, .014, .020)), "l_black" if k % 5 else "red", 7, .6)
        [p.lathe([(.26, z - .05), (.28, z), (.26, z + .05)], "steel", None, 24) for z in (4., 7.5, 11.)]; return p.done(.7, .3)
    @prop
    def amprack():
        """.6 x .7, 2.1 high, warm. Its back's to the wall"""
        p = Prop("AmpRack", 74); r = random.Random(9); [p.box((x, y, 1.05), (.04, .04, 2.1), "l_drab", .004) for x in (-.28, .28) for y in (.04, .64)]; p.box((0, .34, 2.09), (.60, .66, .03), "l_drab", .004)
        for j in range(8):
            z = .16 + .24 * j; p.box((0, .33, z + .10), (.52, .56, .21), "l_drab", .005); p.box((0, .645, z + .10), (.56, .012, .215), "tinplate" if j % 3 else "l_black", .002); [p.lathe([(0, .02), (.016, .02), (.018, 0)], "l_black", TR(-.20 + .08 * q, .651, z + .06) @ RX(-pi / 2), 14) for q in range(4)]; [p.lathe([(0, .055), (.012, .05), (.015, .02), (.012, 0)], "l_valve", TR(.10 + .045 * q, .655, z + .12) @ RX(-.9), 12) for q in range(3)] if j % 2 else p.lathe([(0, .004), (.045, .004), (.05, 0)], "q_cream", TR(.17, .651, z + .11) @ RX(-pi / 2), 24); lamp(p, -.22, .651, z + .15, "l_pilot" if r.random() < .8 else "l_beaconoff", .009, RX(-pi / 2))
        return p.done(1., .4)
    @prop
    def cabletray(): p = Prop("CableTray", 75); r = random.Random(2); [p.box((0, y, .02), (3., .02, .07), "steel", .002) for y in (-.25, .25)]; [p.box((x, 0, 0), (.03, .5, .015), "steel", .002) for x in lin(-1.4, 1.4, 10)]; [p.tube([(-1.5, y, .03 + r.uniform(0, .05)), (-.4, y + r.uniform(-.05, .05), .03 + r.uniform(0, .06)), (.6, y + r.uniform(-.05, .05), .03 + r.uniform(0, .06)), (1.5, y, .03 + r.uniform(0, .05))], r.choice((.009, .013, .018)), "l_black" if k % 6 else "red", 7, .3) for k, y in enumerate(lin(-.21, .21, 22))]; [p.cyl((x, y, .05), (x, y, 1.), .008, "steel", 6) for x in (-1.2, 1.2) for y in (-.25, .25)]; return p.done(1., .5)
    @prop
    def wirebox():
        """a room's wire, where it goes into the wall. Cut it (the game's got the wire) and he can't hear you in there. 1.4 up"""
        p = Prop("WireBox", 76); p.box((0, .05, 1.4), (.30, .10, .40), "l_yellow", .010); p.box((0, .102, 1.4), (.22, .008, .30), "l_black", .002); [p.cyl((x, .104, z), (x, .122, z), .011, "brass", 10) for x in (-.06, .06) for z in (1.30, 1.50)]; p.tube([(0, .05, 1.6), (0, .05, 2.3), (0, .03, 3.2)], .012, "steel", 8, .02); p.box((-.17, .10, 1.4), (.012, .10, .36), "l_yellow", .003, RZ(.9)); return p.done(.9, .7)

    # ------------------------------------------------------------------ the barracks
    def helmet(p, M, s=1.):
        """theirs: a bucket with a slot in it"""
        p.lathe([(0, .30), (.06, .295), (.115, .26), (.142, .19), (.145, .05), (.150, -.03), (.142, -.03), (.137, .05)], "l_drab", M @ Matrix.Diagonal((s, s * 1.12, s, 1)), 36); p.box(M @ V(0, .150 * s, .125 * s), (.20 * s, .05 * s, .045 * s), "l_visor", .006, M.to_3x3().to_4x4()); [p.box(M @ V(q * .11 * s, .10 * s, .02 * s), (.05 * s, .10 * s, .09 * s), "steel", .008, M.to_3x3().to_4x4() @ RZ(-q * .6)) for q in (-1, 1)]; p.box(M @ V(0, .02 * s, .30 * s), (.03 * s, .22 * s, .03 * s), "l_drab", .006, M.to_3x3().to_4x4())
    @prop
    def armourstand():
        """nobody's in it. 1.9 high, facing +y"""
        p = Prop("ArmourStand", 80); p.cyl((0, 0, .04), (0, 0, 1.55), .03, "q_boards", 12); [p.box((0, 0, .03), (d, .08, .06), "q_boards", .006, RZ(a)) for d, a in ((.7, .78), (.7, -.78))]; p.cyl((-.34, 0, 1.42), (.34, 0, 1.42), .024, "q_boards", 12); helmet(p, TR(0, .0, 1.60), 1.05)
        for z, w, d in ((1.32, .46, .30), (1.12, .43, .28), (.95, .40, .26)): p.lathe([(.19, -.105), (.21, -.09), (.22, 0), (.21, .09), (.17, .105)], "l_drab", TR(0, 0, z) @ Matrix.Diagonal((w * 2.3, d * 2.3, 1, 1)), 30)
        [p.lathe([(0, .10), (.08, .085), (.125, .03), (.13, -.05), (.12, -.05)], "l_drab", TR(s * .33, 0, 1.40) @ RY(s * .5), 24) for s in (-1, 1)]; [p.box((x, .02, .78), (.17, .30, .26), "l_drab", .012, RX(.0)) for x in (-.13, .13)]; p.box((0, .335 * .9, 1.30), (.20, .012, .10), "yellow", .002); return p.done(1.1, .8)
    @prop
    def helmetshelf(): p = Prop("HelmetShelf", 81); [p.box((0, .19, z), (1.9, .36, .03), "q_boards", .004) for z in (1.25, 1.78)]; [p.box((x, .19, z - .10), (.03, .34, .17), "steel", .003) for x in (-.8, .8) for z in (1.25, 1.78)]; [helmet(p, TR(-.72 + .48 * k, .19, z + .045) @ RZ(.2 * ((k * 7 + int(z * 3)) % 3 - 1)), .95) for k in range(4) for z in (1.265, 1.795) if (k, z > 1.5) != (2, True)]; return p.done(1.1, .7)
    @prop
    def chalkboard(): p = Prop("Chalkboard", 82); w, h = 3.0, 1.6; p.box((0, .02, 1.0 + h / 2), (w + .12, .04, h + .12), "q_wood", .008); p.picture((0, .0415, 1.0 + h / 2), (-1, 0, 0), (0, 0, 1), w, h, "l_chalk"); p.box((0, .08, .97), (w, .10, .025), "q_wood", .005); [p.cyl((x, .09, .99), (x + .05, .095, .99), .006, "q_white", 8) for x in (-.5, .1, .8)]; return p.done(.7, 0)
    @prop
    def dummy():
        """something on a post to practise on: a coat, stuffed, with a bag for a head. It's wearing your number"""
        p = Prop("Dummy", 83); p.cyl((0, 0, 0), (0, 0, 1.75), .045, "q_boards", 12); p.lathe([(.10, -.42), (.20, -.38), (.21, -.1), (.24, .18), (.17, .30), (.06, .34)], "f_burlap", TR(0, 0, 1.18) @ Matrix.Diagonal((1.05, .66, 1, 1)), 28); p.lathe([(0, .16), (.08, .14), (.11, .04), (.10, -.06), (.05, -.13)], "f_burlap", TR(0, 0, 1.68), 24); [p.tube([(s * .20, 0, 1.44), (s * .48, .04, 1.40), (s * .74, .06, 1.42)], .055, "f_burlap", 12, .1) for s in (-1, 1)]; [p.box((x, .165, z), (.012, .02, l), "l_black", 0, RY(a)) for x, z, l, a in ((-.05, 1.3, .3, .3), (.06, 1.25, .26, -.5), (0, 1.1, .2, 1.2))]; p.picture((0, .168, 1.36), (-1, 0, 0), (0, 0, 1), .15, .10, "a_digits", (4 / 11, 0, 5 / 11, 1)); p.box((0, 0, .03), (.8, .08, .06), "q_boards", .005); p.box((0, 0, .03), (.08, .8, .06), "q_boards", .005); return p.done(1.1, .2, [((0, .1, 1.3), .3, .9)])

    # ------------------------------------------------------------------ numbers
    @prop
    def organ():
        """the voice that reads them: eleven windpipes on a board, a bellows, and a tongue for each number. 2.2 wide, 2.4 high"""
        p = Prop("Organ", 90); r = random.Random(3); p.box((0, .22, .50), (2.2, .44, 1.0), "q_wood", .012); p.box((0, .05, 1.70), (2.2, .08, 1.40), "q_wood", .010); p.box((0, .30, 1.02), (2.24, .60, .04), "q_wood", .008); p.cyl((-1.0, .28, 1.12), (1.0, .28, 1.12), .045, "brass", 18)
        for k in range(11):
            x = -.92 + .184 * k; h = .50 + .22 * math.sin(k * .9 + 1) ** 2; n = 12
            p.cyl((x, .28, 1.12), (x, .26, 1.22), .016, "brass", 10)
            for j in range(n): z = 1.22 + h * j / n; p.lathe([(.024, 0), (.034, .006), (.036, h / n * .4), (.033, h / n * .72), (.024, h / n * .9)], "f_gut", TR(x + .006 * math.sin(j + k), .26 + .004 * math.cos(j * 2.), z), 16)
            z = 1.22 + h; p.lathe([(.034, 0), (.060, .03), (.066, .075), (.050, .11), (.030, .12), (.022, .10), (.0, .06)], "f_flesh", TR(x, .26, z) @ RX(-.5), 22); q = V(x, .30, z + .09); p.tube([q, q + V(0, .07, .025), q + V(.004, .13, -.01), q + V(0, .165, -.05)], .017, "f_flesh", 12, .04); p.box((x, .60, 1.045), (.10, .10, .006), "q_cream", .002)
            [p.box((x + s * .045, .20, z + .02), (.012, .10, .012), "steel", .002) for s in (-1, 1)]
        for k in range(9): p.box((-.55 + .0, .47, .20 + .07 * k), (.90 - .03 * (k % 2) * 2, .40, .045), "a_leather", .012)
        p.box((-.55, .47, .85), (.96, .46, .03), "q_wood", .006); p.tube([(-.55, .50, .86), (-.55, .52, 1.0), (-.98, .40, 1.05), (-1.0, .28, 1.12)], .03, "a_leather", 12, .08); p.tube([(.30, .46, .90), (.60, .52, .60), (.80, .50, .30), (.86, .46, .02)], .012, "f_gut", 8, .1); return p.done(.8, .3, [((0, .3, 1.3), .7, .5)])
    @prop
    def mictable():
        """the microphone it reads into, and the page"""
        p = Prop("MicTable", 91); p.box((0, 0, .74), (1.3, .70, .04), "q_wood", .008); [p.cyl((x, y, 0), (x, y, .73), .020, "steel", 12) for x in (-.58, .58) for y in (-.28, .28)]; p.box((0, 0, .762), (1.1, .56, .005), "a_leather", .001); p.lathe([(0, .02), (.07, .018), (.075, 0)], "l_black", TR(.1, .12, .765), 26); p.tube([(.1, .12, .78), (.1, .12, .98), (.1, .04, 1.08)], .009, "chrome", 10, .05); p.lathe([(0, .07), (.028, .06), (.036, .02), (.036, -.03), (.02, -.045), (0, -.045)], "chrome", TR(.1, .0, 1.11) @ RX(1.1), 24); p.picture((-.28, -.05, .768), (1, 0, 0), (0, 1, 0), .24, .34, "l_orders", PAGE(1)); p.lathe([(.05, 0), (.09, .30), (.10, .32), (.085, .30), (.04, .02)], "l_shade", TR(.48, .16, 1.0), 26); p.tube([(.48, .16, .76), (.48, .16, 1.28)], .008, "brass", 10, 0); return p.done(.7, .1)
    @prop
    def tapes():
        """shelves of tape in tins, every one a day"""
        p = Prop("Tapes", 92); r = random.Random(8); w, h = 1.8, 2.2; [p.box((x, .17, h / 2), (.03, .34, h), "l_drab", .003) for x in (-w / 2, w / 2)]; [p.box((0, .17, z), (w, .34, .025), "l_drab", .003) for z in lin(.10, h - .02, 7)]
        for z in lin(.10, h - .02, 7)[:-1]:
            x = -w / 2 + .05
            while x < w / 2 - .05:
                t = r.choice((.024, .024, .032)); lean = r.uniform(-.04, .04)
                if r.random() < .86: p.cyl((x, .17, z + .148), (x + t * .9, .17, z + .148), .132, "tinplate" if r.random() < .8 else "l_drab", 24); p.box((x + t * .45, .303, z + .148), (t * .7, .004, .09), "paper", 0)
                x += t
        return p.done(1., .5)
    @prop
    def yournumber():
        """a number, a metre and a half across, on flaps. It isn't yours until it is"""
        p = Prop("YourNumber", 93); p.box((0, .07, 0), (1.7, .14, .72), "l_drab", .012); n = "0417"
        for k, c in enumerate(n): x = .585 - .39 * k; p.box((x, .146, 0), (.37, .012, .56), "l_black", .003); p.picture((x, .1535, 0), (-1, 0, 0), (0, 0, 1), .35, .52, "a_digits", (int(c) / 11, 0, (int(c) + 1) / 11, 1)); p.box((x, .155, 0), (.37, .004, .006), "dark", 0)
        lamp(p, .80, .14, .28, "l_beacon", .03, RX(-pi / 2)); return p.done(.7, .4)

    # ------------------------------------------------------------------ armoury, stores
    @prop
    def meshwall():
        """2 m of cage, 2.6 high"""
        p = Prop("MeshWall", 100); [p.box((x, 0, 1.3), (.05, .05, 2.6), "l_drab", .004) for x in (-1, 1)]; [p.box((0, 0, z), (2., .05, .05), "l_drab", .004) for z in (.05, 1.3, 2.57)]; n = 30
        for s in (-1, 1):
            for k in range(-int(2.5 / .11), int(2. / .11)):
                a, b = V(-1 + .11 * k, 0, .06), V(-1 + .11 * k + 2.5, 0, 2.56); a, b = (a, b) if s > 0 else (V(-a.x, 0, a.z), V(-b.x, 0, b.z)); q = []
                for u in (a, b):
                    d = b - a; t = min(max((max(-.98, min(.98, u.x)) - a.x) / d.x, 0), 1); q.append(a + d * t)
                if (q[1] - q[0]).length > .05: p.cyl(q[0], q[1], .0028, "steel", 5, caps=False)
        return p.done(1., .9)
    def ammo(name, seed, lid):
        p = Prop(name, seed); r = random.Random(seed); w, d, h = .62, .36, .30; [p.box((0, y * (d / 2 - .01), h / 2), (w, .02, h), "l_drab", .003) for y in (-1, 1)]; [p.box((x * (w / 2 - .01), 0, h / 2), (.02, d, h), "l_drab", .003) for x in (-1, 1)]; p.box((0, 0, .015), (w, d, .03), "l_drab", 0); [p.tube([(x * (w / 2 + .005), -.06, h * .7), (x * (w / 2 + .035), -.05, h * .55), (x * (w / 2 + .035), .05, h * .55), (x * (w / 2 + .005), .06, h * .7)], .008, "f_burlap", 8, .03) for x in (-1, 1)]; p.box((0, d / 2 + .001, h * .55), (.34, .003, .08), "yellow", 0)
        if lid: p.box((0, 0, h + .012), (w + .02, d + .02, .028), "l_drab", .005); [p.box((x, d / 2 + .012, h - .03), (.05, .016, .08), "steel", .003) for x in (-.2, .2)]
        else: p.box((0, -d / 2 - .10, h + .12), (w + .02, .028, d), "l_drab", .005, RX(.5)); [p.cyl((r.uniform(-.27, .27), r.uniform(-.14, .14), .05 + r.uniform(0, .05)), (r.uniform(-.27, .27), r.uniform(-.14, .14), .06 + r.uniform(0, .05)), .006, "brass", 7) for _ in range(40)]
        return p.done(1., .6)
    L["ammo"], L["ammo_open"] = lambda: ammo("Ammo", 101, True), lambda: ammo("Ammo_Open", 102, False)
    @prop
    def sentrybase():
        """a tripod for one of Control's guns: turns at z = 1.02"""
        p = Prop("SentryBase", 103); [p.tube([(0, 0, .78), (.24 * math.cos(a), .24 * math.sin(a), .74), (.62 * math.cos(a), .62 * math.sin(a), .03)], .030, "l_drab", 12, .1) or p.box((.62 * math.cos(a), .62 * math.sin(a), .02), (.18, .14, .04), "steel", .006, RZ(a)) for a in (.52, 2.62, 4.71)]; p.cyl((0, 0, .60), (0, 0, .98), .07, "steel", 24, bev=.006); p.cyl((0, 0, .98), (0, 0, 1.02), .13, "l_drab", 32, bev=.006); p.tube([(0, -.08, .7), (0, -.3, .3), (.2, -.6, .03), (.7, -.9, .015)], .014, "rubber", 8, .1); return p.done(1., .8)
    @prop
    def sentrygun():
        """its pivot's at the origin; it fires along +y"""
        p = Prop("SentryGun", 104); [p.box((x, 0, .13), (.03, .16, .26), "l_drab", .006) for x in (-.14, .14)]; p.box((0, -.04, .22), (.24, .52, .18), "l_drab", .014); p.box((.19, -.05, .20), (.13, .34, .24), "l_drab", .010)
        for k in range(6): a = 2 * pi * k / 6; p.cyl((.045 * math.cos(a), .20, .23 + .045 * math.sin(a)), (.045 * math.cos(a), .86, .23 + .045 * math.sin(a)), .013, "steel", 12)
        [p.cyl((0, y, .23), (0, y + .025, .23), .072, "steel", 26) for y in (.22, .50, .80)]; p.cyl((0, -.30, .22), (0, -.44, .22), .07, "l_black", 20); p.box((-.17, .10, .30), (.09, .20, .09), "l_black", .008); p.lathe([(0, .012), (.032, .010), (.036, 0)], "l_beacon", TR(-.17, .20, .30) @ RX(-pi / 2), 20); [p.box((.19 - .02 * k, .05 - .002 * k, .33 + .0 * k), (.012, .06, .03), "brass", 0) for k in range(4)]; return p.done(.9, .7)
    @prop
    def timber():
        """a rack of planks, 3 m, and some doors nobody wants"""
        p = Prop("Timber", 105); r = random.Random(3); [p.box((x, .30, 1.0), (.07, .07, 2.0), "steel", .004) for x in (-1.2, 1.2)]; [p.box((x, .30, z), (.06, .60, .05), "steel", .004) for x in (-1.2, 1.2) for z in (.30, .95, 1.6)]
        for z in (.30, .95, 1.6):
            for k in range(3):
                y = .06
                while y < .54: w = r.choice((.10, .14, .18)); (p.box((r.uniform(-.12, .12), y + w / 2, z + .045 + .034 * k), (r.uniform(2.6, 3.1), w - .008, .030), "l_pine" if r.random() < .7 else "q_boards", .003, RZ(r.gauss(0, .006))) if r.random() < .93 else None); y += w
        return p.done(1., .6)
    def barricade(name, seed, n):
        """planks across a doorway 1.8 wide. Its back's at y = 0 (the wall's face), it's nailed on from +y"""
        p = Prop(name, seed); r = random.Random(seed)
        for k in range(n): z = .28 + 1.9 * k / max(1, n - 1); a = r.uniform(-.13, .13); p.box((r.uniform(-.06, .06), .02 + .016 * (k % 2), z), (2.35 + r.uniform(-.15, .15), .032, r.uniform(.15, .21)), "l_pine" if k % 3 else "q_boards", .004, RY(a)); [p.cyl((s * r.uniform(1.0, 1.1), .03, z - s * 1.05 * math.tan(a) + q), (s * 1.05, .046 + .016 * (k % 2), z - s * 1.05 * math.tan(a) + q), .006, "steel", 8) for s in (-1, 1) for q in (-.04, .04)]
        return p.done(.9, .4)
    for n in range(1, 6): L["planks_%d" % n] = lambda n=n: barricade("Planks_%d" % n, 110 + n, n)
    @prop
    def wirecoil(): p = Prop("WireCoil", 116); r = random.Random(4); [p.tube([(x + .012 * math.sin(k), .34 * math.cos(a), .36 + .34 * math.sin(a)) for k, a in enumerate(lin(0, 2 * pi * 23 / 24, 24))], .0032, "steel", 5, 0, True) for x in lin(-.42, .42, 26)]; [p.box((r.uniform(-.42, .42), .34 * math.cos(a), .36 + .34 * math.sin(a)), (.05, .004, .004), "steel", 0, RZ(r.uniform(0, 3)) @ RX(r.uniform(0, 3))) for a in (r.uniform(0, 6.3) for _ in range(260))]; return p.done(.6, 1.2)

    # ------------------------------------------------------------------ the turbine hall
    @prop
    def turbine():
        """9.4 m along x, 3.4 high: the casing, the generator, the pipe that comes up out of the floor. The shaft's at z = 1.75. Nothing's turning until you've turned it on"""
        p = Prop("Turbine", 120); p.box((0, 0, .30), (9.4, 3.0, .60), "a_shutter", .03); [p.box((0, y, .62), (9.2, .22, .10), "l_girder", .006) for y in (-1.2, 1.2)]; M = TR(0, 0, 1.75) @ RY(pi / 2)
        p.lathe([(.35, -4.30), (.62, -4.28), (.68, -4.15), (.70, -3.6), (.95, -3.45), (1.0, -2.9), (1.28, -2.7), (1.38, -1.5), (1.40, -.5), (1.30, -.25), (.60, -.15), (.42, -.12)], "l_turbine", M, 64); p.lathe([(.42, .55), (1.05, .58), (1.12, .70), (1.12, 3.2), (1.05, 3.32), (.50, 3.36), (.48, 3.9), (.40, 4.0), (0, 4.02)], "l_turbine", M, 64); p.cyl((-.2, 0, 1.75), (.62, 0, 1.75), .17, "steel", 36)
        for x in (-4.2, -3.45, -2.7, -.35): R_ = {-4.2: .72, -3.45: .99, -2.7: 1.36, -.35: 1.42}[x]; p.cyl((x - .05, 0, 1.75), (x + .05, 0, 1.75), R_ + .05, "l_turbine", 64, bev=.012); [p.bolt((x + .05, (R_ + .01) * math.cos(a), 1.75 + (R_ + .01) * math.sin(a)), (1, 0, 0), .022) for a in lin(0, 2 * pi * 27 / 28, 28)]
        p.box((-2.35, 0, 1.75), (4.1, 3.02, .11), "l_turbine", .01); [p.bolt((x, y, 1.81), (0, 0, 1), .026) for x in lin(-4.2, -.5, 17) for y in (-1.45, 1.45)]; [p.box((x, 0, 1.0), (.26, 2.0, .9), "l_turbine", .02) for x in (-4.0, -.4, .9, 3.0)]
        for k in range(20): a = pi * (k + .5) / 20; p.box((1.95, 1.135 * math.cos(a), 1.75 + 1.135 * math.sin(a)), (2.2, .02, .05), "l_turbine", .003, RX(a))
        p.tube([(-1.7, 0, 2.9), (-1.7, 0, 3.9), (-1.7, 1.9, 3.9), (-1.7, 1.9, .3)], .30, "q_white", 26, .55); [p.lathe([(.30, -.03), (.40, -.03), (.40, .03), (.30, .03)], "steel", TR(-1.7, 0, z), 30) for z in (3.15,)]; wheel(p, (-1.7, 1.45, 3.0), .24) if False else None
        [p.lathe([(0, .012), (.10, .010), (.115, 0)], "q_cream", TR(x, -1.52, 2.2) @ RX(pi / 2), 28) for x in (-3.4, -3.05, -2.7)]; p.box((-3.05, -1.47, 2.2), (1.1, .06, .34), "l_drab", .01); p.box((3.9, 0, 1.2), (.5, .8, 1.2), "l_drab", .02); [p.cyl((x, y, .6), (x, y, 1.62), .021, "l_yellow", 10) for x in lin(-4.6, 4.6, 7) for y in (-1.46,)]; [p.cyl((-4.6, -1.46, z), (4.6, -1.46, z), .021, "l_yellow", 10) for z in (1.1, 1.62)]; return p.done(1.2, 1., [((.2, .1, 1.5), .5, .8)])
    @prop
    def coupling():
        """the bit that goes round: a flange with bolts, on the shaft (along x)"""
        p = Prop("Coupling", 121); [p.cyl((x, 0, 0), (x + .07, 0, 0), .36, "steel", 48, bev=.01) for x in (-.09, .02)]; [p.cyl((-.14, .27 * math.cos(a), .27 * math.sin(a)), (.14, .27 * math.cos(a), .27 * math.sin(a)), .030, "steel", 10) for a in lin(0, 2 * pi * 7 / 8, 8)]; p.box((0, .34, 0), (.16, .10, .05), "red", .006); return p.done(1., .8)
    @prop
    def switchgear():
        """the board: 3.6 wide, 2.5 high. The big knife switch (the game's) is at x = 0, z = 1.35"""
        p = Prop("SwitchGear", 122); r = random.Random(4); [p.box((x, .30, 1.25), (1.18, .60, 2.5), "l_drab", .012) for x in (-1.2, 0, 1.2)]; p.box((0, .605, 1.35), (.86, .02, 1.10), "l_slate", .006); [p.box((x, .64, z), (.07, .06, .10), "brass", .006) for x in (-.24, 0, .24) for z in (1.10, 1.62)]
        for X_ in (-1.2, 1.2): [p.lathe([(0, .012), (.12, .010), (.135, 0)], "q_cream", TR(X_ + x, .602, 2.0) @ RX(-pi / 2), 30) for x in (-.32, 0, .32)]; [p.box((X_ + x, .607, 2.03), (.006, .003, .10), "l_black", 0, RY(r.uniform(-.8, .8))) for x in (-.32, 0, .32)]; [lamp(p, X_ - .4 + .16 * k, .602, 1.72, r.choice(("l_beaconoff", "l_beaconoff", "l_pilot")), .022, RX(-pi / 2)) for k in range(6)]; p.box((X_, .602, .85), (1.0, .012, 1.2), "l_drab", .004); [p.box((X_, .612, .45 + .06 * k), (.6, .012, .025), "dark", 0) for k in range(8)]; p.box((X_ + .44, .63, 1.0), (.03, .04, .20), "chrome", .006)
        [p.tube([(x, .30, 2.5), (x, .30, 3.6), (x, .1, 5.2)], .05, "steel", 12, .1) for x in lin(-1.5, 1.5, 7)]; return p.done(1.1, .8)
    @prop
    def bladeswitch(): p = Prop("BladeSwitch", 123); [p.box((x, .03, .26), (.035, .012, .56), "brass", .003) for x in (-.24, 0, .24)]; p.box((0, .035, .55), (.60, .04, .05), "l_black", .008); p.cyl((0, .05, .56), (0, .20, .60), .020, "l_black", 14); p.cyl((-.28, .0, 0), (.28, .0, 0), .014, "brass", 12); return p.done(.6, .1)
    def truss(name, seed, L_):
        """a roof truss, along x, 1.2 deep, its top chord at the origin"""
        p = Prop(name, seed); [p.box((0, y, z), (L_, .10, .10), "l_girder", .006) for y in (-.09, .09) for z in (-.05, -1.15)]; n = round(L_ / 1.2); [p.box((-L_ / 2 + L_ * (k + .5) / n, 0, -.60), (.07, .06, math.hypot(1.1, L_ / n)), "l_girder", .004, RY((1 if k % 2 else -1) * math.atan2(L_ / n, 1.1))) for k in range(n)]; [p.box((-L_ / 2 + L_ * k / n, 0, -(.05 if k % 2 else 1.15)), (.34, .23, .20), "l_girder", .004) for k in range(n + 1)]; return p.done(1.2, 1.2)
    L["truss_22"], L["truss_16"] = lambda: truss("Truss_22", 124, 21.7), lambda: truss("Truss_16", 125, 15.7)
    @prop
    def rooflight():
        """3 x 2 of dirty glass in the ceiling, daylight behind it. The daylight's a lamp"""
        p = Prop("RoofLight", 126); p.picture((0, 0, -.02), (1, 0, 0), (0, -1, 0), 3., 2., "l_sky_dead"); [p.box((x, 0, -.05), (.05, 2.06, .08), "l_girder", .004) for x in lin(-1.5, 1.5, 5)]; [p.box((0, y, -.05), (3.06, .05, .08), "l_girder", .004) for y in (-1, 0, 1)]; return p.done(1.2, 1.)
    @prop
    def nest():
        """what it sleeps in: feathers, wool, cable, somebody's shirt. 2 m across, sits on a truss"""
        p = Prop("Nest", 127); r = random.Random(6); b = bmesh.new()
        for k in range(900): a = r.uniform(0, 6.3); q = r.gauss(.72, .13); z = .16 + r.gauss(0, .10); c = V(q * math.cos(a), q * math.sin(a), z); d = V(-math.sin(a), math.cos(a), r.gauss(0, .35)).normalized(); l = r.uniform(.12, .5); n = V(r.gauss(0, 1), r.gauss(0, 1), r.gauss(0, 1)).normalized().cross(d) * r.uniform(.006, .02); b.faces.new([b.verts.new(v) for v in (c - d * l - n, c - d * l + n, c + d * l + n, c + d * l - n)])
        p._take(b, "f_hair", smooth=False); [p.tube([(r.uniform(.5, .9) * math.cos(a + q), r.uniform(.5, .9) * math.sin(a + q), .1 + .08 * q) for q in (0, .7, 1.4, 2.1)], .012, "l_black", 6, .2) for a in lin(0, 5.5, 9)]; p.sheet(lambda u, v: V(-.5 + u, -.45 + .9 * v, .10 + .05 * fr(u * 4, v * 4, 2)), 20, 18, "cloth", .003); return p.done(.8, 0, [((0, 0, .1), .5, .8)])

    # ------------------------------------------------------------------ the lock
    @prop
    def bigleaf():
        """half of the way out: 4.1 along +x from its outer edge, 9.1 high, .7 thick; +y is the lock. The other one's this turned round and mirrored by symmetry"""
        p = Prop("BigLeaf", 130); w, h = 4.1, 9.1; c = w / 2; p.box((c, 0, h / 2), (w, .56, h), "l_doorsteel", .03)
        for s in (-1, 1):
            [p.box((c, s * .33, z), (w - .25, .14, .34), "l_girder", .02) for z in (.45, 2.3, 4.55, 6.8, 8.65)]; [p.box((x, s * .33, h / 2), (.26, .14, h - .3), "l_girder", .02) for x in (.25, w - .28)]; [p.box((c, s * .30, z), (.16, .08, 1.7), "l_girder", .01, RY(q)) for z, q in ((1.38, .9), (3.42, -.9), (5.68, .9), (7.72, -.9))]
            for z in (.45, 2.3, 4.55, 6.8, 8.65): [p.bolt((x, s * .40, z + q), (0, s, 0), .030) for x in lin(.5, w - .5, 9) for q in (-.10, .10)]
        for z in (1.38, 3.42, 5.68, 7.72): p.cyl((w - .9, .0, z), (w + .16, .0, z), .13, "chrome", 28, bev=.02); p.cyl((w - .55, .28, z), (w - .55, .46, z), .30, "l_drab", 34, bev=.02); [p.bolt((w - .55 + .22 * math.cos(a), .46, z + .22 * math.sin(a)), (0, 1, 0), .024) for a in lin(0, 2 * pi * 7 / 8, 8)]
        [p.box((w - .05, s * .30, .8 + 1.0 * k), (.10, .05, .5), "f_hazard", 0) for k in range(8) for s in (-1, 1)]; [p.box((x, .41, z), (.02, .012, l), "dark", 0, RY(a)) for x, z, l, a in ((1.6, 1.3, .8, .2), (1.7, 1.3, .9, .16), (1.82, 1.32, .8, .22), (2.6, 1.0, .5, -.6), (2.7, 1.05, .6, -.55))]; return p.done(1.2, 1.1, [((2.2, .35, 1.1), .8, .9)])
    @prop
    def bigframe():
        """round it: 8 wide, 9 high, on the lock's wall. x is along the wall, +y into the lock"""
        p = Prop("BigFrame", 131); [p.box((s * 4.42, .22, 4.9), (.84, .56, 9.8), "l_girder", .03) for s in (-1, 1)]; p.box((0, .22, 9.42), (9.7, .60, .84), "l_girder", .03); [p.box((s * 4.42, .505, .6 + 1.15 * k), (.80, .012, .55), "f_hazard", 0) for s in (-1, 1) for k in range(8)]; [p.box((0, y, .02), (12., .10, .05), "steel", .004) for y in (-.18, .10)]; p.box((0, .52, 9.42), (3.4, .06, .62), "l_black", .01)
        for s in (-1, 1): p.cyl((s * 5.4, .5, 1.3), (s * 5.4, 1.1, 1.3), .62, "l_drab", 40, bev=.03); p.box((s * 5.4, .8, .35), (1.5, .9, .70), "a_shutter", .02); p.tube([(s * 5.4, .8, 1.9), (s * 5.4, .6, 4.), (s * 4.9, .4, 6.)], .06, "steel", 12, .2)
        return p.done(1.2, 1.1)
    for k in range(10):
        def nixie(k=k):
            """a digit, .46 high, lit. It hangs in the box over the door"""
            p = Prop("Digit_%d" % k, 132); w, h, t = .25, .44, .05; seg = dict(a=((0, 0, h / 2), (w, t)), g=((0, 0, 0), (w, t)), d=((0, 0, -h / 2), (w, t)), f=((w / 2, 0, h / 4), (t, h / 2)), b=((-w / 2, 0, h / 4), (t, h / 2)), e=((w / 2, 0, -h / 4), (t, h / 2)), c=((-w / 2, 0, -h / 4), (t, h / 2))); on = ("abcdef", "bc", "abged", "abgcd", "fgbc", "afgcd", "afgedc", "abc", "abcdefg", "abfgcd")[k]
            [p.box(seg[q][0], (seg[q][1][0] - .012, .02, seg[q][1][1] - .012), "l_digit", .004) for q in on]; return p.done(.1, 0)
        L["digit_%d" % k] = nixie
    @prop
    def cargoshaft():
        """where it comes up: 6 wide, 5 deep behind the wall (y from 0 to -5), 9 up, 3 down. The platform's the game's"""
        p = Prop("CargoShaft", 142); [p.box((s * 3.1, -2.5, 3.), (.2, 5.2, 12.), "a_shutter", 0) for s in (-1, 1)]; p.box((0, -5.1, 3.), (6.4, .2, 12.), "a_shutter", 0); p.box((0, -2.5, 9.05), (6.4, 5.2, .1), "l_night", 0); p.box((0, -2.5, -3.05), (6.4, 5.2, .1), "l_night", 0); p.box((0, -.10, 7.15), (6.4, .16, 3.9), "a_shutter", 0); p.box((0, -.10, -1.5), (6.4, .16, 2.94), "a_shutter", 0); [p.box((s * 2.92, -2.5, 3.), (.10, .16, 12.), "l_girder", .006) for s in (-1, 1)]; [p.box((0, -4.95, z), (6., .16, .2), "l_girder", .006) for z in (-1, 2, 5, 8)]; [p.cyl((x, -2.5, 0), (x, -2.5, 9), .022, "steel", 8) for x in (-1.4, -1.2, 1.2, 1.4)]
        p.box((0, .05, 5.32), (6.7, .22, .26), "f_hazard", .01); [p.box((s * 3.14, .05, 2.6), (.26, .22, 5.2), "f_hazard", .01) for s in (-1, 1)]; return p.done(1.2, 1., [((0, -5., 1.), 2.2, .9), ((2.9, -2, 1.), 1.4, .8)])
    @prop
    def cargogate():
        """a lattice, 5.96 x 5.2, that goes up. Bottom at the origin"""
        p = Prop("CargoGate", 143); [p.box((x, 0, 2.6), (.05, .05, 5.2), "l_yellow", .004) for x in lin(-2.95, 2.95, 13)]; [p.box((0, .03, z), (5.96, .03, .06), "l_yellow", .004) for z in lin(.05, 5.15, 9)]; p.box((0, 0, .06), (5.96, .10, .12), "f_hazard", .006); return p.done(1.1, 1.1)
    @prop
    def cargofloor(): p = Prop("CargoFloor", 144); p.box((0, -2.5, -.08), (5.9, 4.9, .16), "a_tread", .01); [p.box((s * 2.9, -2.5, .5), (.06, 4.8, .06), "l_yellow", .006) for s in (-1, 1)]; [p.box((s * 2.9, y, .25), (.06, .06, .5), "l_yellow", .006) for s in (-1, 1) for y in (-.3, -2.5, -4.7)]; return p.done(1.2, 1., [((0, -2.5, 0), 2.2, 1.)])
    @prop
    def tunnel():
        """the other side of the door: 8 wide, 9 high, twelve metres of ramp going up into the light. x is across, it goes along -y"""
        p = Prop("Tunnel", 145); r_ = lambda y: -y * .16; q = math.atan(.16); [p.box((0, -6. + s * .02, z + .96), (8.3, 12.3, .2), "a_shutter", .0, RX(-q), cuts=5) for z, s in ((-.10, 1), (9.2, -1))]; [p.box((s * 4.15, -6., 5.5), (.2, 12., 11.4), "a_shutter", .0, cuts=5) for s in (-1, 1)]
        p.picture((0, -12., 6.5), (-1, 0, 0), (0, 0, 1), 8.1, 9.1, "l_day"); r = random.Random(2); [p.box((s * 3.9, y, .1 + r_(y)), (.2, .8, .24), "f_hazard", .01) for s in (-1, 1) for y in (-1.5, -4.5, -7.5)]
        for _ in range(60): y = -r.uniform(3, 11.6); x = r.uniform(-3.8, 3.8); s = r.uniform(.03, .16); p.box((x, y, r_(y) + s * .3), (s, s * 1.4, s * .8), "a_stone", .01, RZ(r.uniform(0, 3)))
        return p.done(1., .2)
    @prop
    def rails():
        """a pair of rails set in the floor, 4 m of them (y)"""
        p = Prop("Rails", 146); [p.box((x, 2, .012), (.07, 4, .024), "steel", .004) for x in (-.72, .72)]; [p.box((x, 2, .004), (.16, 4, .008), "dark", 0) for x in (-.72, .72)]; return p.done(1., 1.)

    # ------------------------------------------------------------------ the gallery, the porch
    @prop
    def lantern():
        """a roof light in the gallery: 5 x 4. There's a sky in it. There isn't"""
        p = Prop("Skylight", 150); p.picture((0, 0, .0), (1, 0, 0), (0, -1, 0), 5., 4., "l_sky_pale"); [p.box((x, 0, -.05), (.05, 4.1, .10), "q_white", .005) for x in lin(-2.5, 2.5, 6)]; [p.box((0, y, -.05), (5.1, .05, .10), "q_white", .005) for y in lin(-2, 2, 5)]; [p.box((s * 2.56, 0, -.10), (.10, 4.3, .24), "q_white", .01) for s in (-1, 1)]; [p.box((0, s * 2.06, -.10), (5.2, .10, .24), "q_white", .01) for s in (-1, 1)]; return p.done(.5, .1)
    def frame(name, seed, w, h):
        """a gold frame with nothing in it, hung with its middle at 1.7"""
        p = Prop(name, seed); z = 1.75; [p.box((x * w / 2, .05, z), (.12, .08, h + .24), "brass", .025) for x in (-1, 1)]; [p.box((0, .05, z + s * h / 2), (w + .24, .08, .12), "brass", .025) for s in (-1, 1)]; p.box((0, .012, z), (w, .016, h), "q_velvet", 0); p.box((0, .03, z - h / 2 - .24), (.26, .01, .08), "brass", .002); return p.done(.8, 0)
    L["frame_a"], L["frame_b"] = lambda: frame("Frame_A", 151, 1.5, 1.1), lambda: frame("Frame_B", 152, .8, 1.1)
    @prop
    def ropes(): p = Prop("Ropes", 153); [p.lathe([(0, .03), (.15, .02), (.16, 0)], "brass", TR(x, 0, 0), 28) or p.cyl((x, 0, 0), (x, 0, .94), .018, "brass", 14) or p.lathe([(0, .05), (.03, .035), (.032, 0), (.018, -.02)], "brass", TR(x, 0, .95), 18) for x in (-.9, .9)]; p.tube([(-.9, 0, .88), (-.45, 0, .64), (0, 0, .56), (.45, 0, .64), (.9, 0, .88)], .020, "red", 12, .3); return p.done(.6, .1)
    @prop
    def gallerybench(): p = Prop("GalleryBench", 154); p.cushion((0, 0, .42), (1.7, .55, .12), "a_leather", .012, True, 3); p.box((0, 0, .33), (1.66, .50, .06), "q_wood", .008); [p.box((x, 0, .15), (.07, .46, .30), "q_wood", .008) for x in (-.7, .7)]; return p.done(.9, 0)
    HY = 9.4                                                                            # the front of the house: this far up the porch, in its own metres
    @prop
    def housefront():
        """the front of somebody's house, from inside. 11.88 across (x from .06), its inside face is at y = 0. A door hole in the middle, .98 x 2.08, and a frosted window each side"""
        p = Prop("HouseFront", 160); w = 11.88; c = w / 2; H = 4.; holes = [(c - .49, c + .49, 0, 2.08), (c - 3.1, c - 1.5, .85, 2.25), (c + 1.5, c + 3.1, .85, 2.25)]; xs = sorted({0., w, *[q for h in holes for q in h[:2]]}); zs = sorted({0., .95, H, *[q for h in holes for q in h[2:]]})
        for x0, x1 in zip(xs, xs[1:]):
            for z0, z1 in zip(zs, zs[1:]):
                x, z = (x0 + x1) / 2, (z0 + z1) / 2
                if any(a < x < b and e < z < f for a, b, e, f in holes): continue
                p.box((x, .012, z), (x1 - x0, .024, z1 - z0), "q_wood" if z < .95 else "q_paper_b", 0); p.box((x, .20, z), (x1 - x0, .04, z1 - z0), "q_brick", 0)
        for a, b, e, f in holes: [p.box((q, .10, (e + f) / 2), (.05, .26, f - e + .06), "q_white", .004) for q in (a, b)]; [p.box(((a + b) / 2, .10, q), (b - a + .1, .26, .05), "q_white", .004) for q in ((e, f) if e else (f,))]; [p.box((q, -.012, (e + f) / 2), (.10, .03, f - e + .16), "q_trim", .006) for q in (a - .03, b + .03)]; p.box(((a + b) / 2, -.012, f + .05), (b - a + .16, .03, .10), "q_trim", .006); p.box(((a + b) / 2, -.03, e - .02), (b - a + .2, .10, .04), "q_trim", .006) if e else None
        for a, b, e, f in holes[1:]: p.box(((a + b) / 2, .108, (e + f) / 2), (b - a, .008, f - e), "dark", 0); p.picture(((a + b) / 2, .100, (e + f) / 2), (1, 0, 0), (0, 0, 1), b - a, f - e, "l_frost", (0, 0, .5, 1) if a < c else (.5, 0, 1, 1)); [p.box((a + (b - a) * q / 4, .10, (e + f) / 2), (.03, .04, f - e), "q_white", .003) for q in (1, 2, 3)]; p.box(((a + b) / 2, .10, e + (f - e) * .66), (b - a, .04, .03), "q_white", .003)
        [p.box((w / 2 + s * (w / 4 + .3), -.012, .95), (w / 2 - .62, .03, .07), "q_trim", .006) for s in (-1, 1)]; [p.box((w / 2 + s * (w / 4 + .3), -.010, .09), (w / 2 - .62, .022, .17), "q_trim", .006) for s in (-1, 1)]; p.lathe([(0, .02), (.05, .018), (.06, 0)], "brass", TR(c + .75, .23, 1.3) @ RX(-pi / 2), 24); return p.done(.9, 0)
    @prop
    def housedoor():
        """a front door, green, four panels and a letterbox. For AAHDoor: hinge at the origin, along +x, .95 x 2.05"""
        p = Prop("HouseDoor", 161); w, h = .95, 2.05; p.box((w / 2, 0, h / 2), (w, .042, h), "l_doorgreen", .004); [p.box((w / 2 + x, s * .022, z), (.30, .014, q), "l_doorgreen", .008) for s in (-1, 1) for x in (-.20, .20) for z, q in ((.48, .62), (1.50, .74))]; p.box((w / 2, -.024, 1.0), (.28, .012, .07), "brass", .004); p.box((w / 2, .024, 1.0), (.28, .012, .07), "brass", .004); [p.lathe([(0, .055), (.026, .05), (.030, .03), (.014, .02), (.012, 0)], "brass", TR(w - .08, s * .021, 1.0) @ RX(-s * pi / 2), 22) for s in (-1, 1)]; p.cyl((w - .10, -.03, 1.42), (w - .10, -.05, 1.42), .024, "brass", 18); p.box((w - .17, -.035, 1.72), (.20, .018, .020), "brass", .004); p.lathe([(0, .004), (.012, .004), (.014, 0)], "brass", TR(w / 2, -.021, 1.52) @ RX(pi / 2), 14); return p.done(.8, .1)
    @prop
    def coatstand():
        """hooks, coats, an umbrella, a mirror. 1.5 wide. They're all one size"""
        p = Prop("CoatHooks", 162); p.box((0, .02, 1.70), (1.5, .04, .16), "q_wood", .008); [p.tube([(x, .04, 1.72), (x, .11, 1.70), (x, .12, 1.76)], .008, "brass", 8, .03) for x in lin(-.6, .6, 6)]
        for x, c in ((-.6, "a_rag"), (-.36, "l_black"), (.12, "l_drab"), (.36, "a_rag")): p.sheet(lambda u, v, x=x: V(x + (.13 + .10 * v) * math.cos(2 * pi * u) * (1 - .55 * max(0, .12 - v) / .12), .13 + (.07 + .03 * v) * math.sin(2 * pi * u) + .010 * math.sin(u * 31), 1.72 - 1.02 * v), 34, 14, c, .004)
        p.lathe([(.13, 0), (.14, .5), (.13, .5), (.12, .02), (0, .02)], "q_iron", TR(.66, .20, 0), 26); p.tube([(.64, .18, .05), (.70, .20, .80), (.70, .24, .86), (.66, .25, .84)], .010, "q_wood", 8, .03); return p.done(1., .1)
    @prop
    def doormat(): p = Prop("DoorMat", 163); p.box((0, 0, .012), (.95, .55, .024), "f_burlap", .006); return p.done(1.2, 0)
    @prop
    def halltable(): p = Prop("HallTable", 164); p.box((0, .19, .76), (.95, .36, .035), "q_wood", .008); [p.box((x, y, .37), (.045, .045, .74), "q_wood", .006) for x in (-.42, .42) for y in (.05, .33)]; p.box((0, .19, .68), (.88, .32, .12), "q_wood", .006); p.lathe([(0, 0), (.05, 0), (.075, .06), (.05, .13), (.03, .17), (.045, .20)], "enamel", TR(-.28, .19, .778), 26); [p.tube([(-.28, .19, .95), (-.28 + .05 * math.cos(a), .19 + .05 * math.sin(a), 1.12), (-.28 + .13 * math.cos(a), .19 + .12 * math.sin(a), 1.17)], .003, "a_dead", 5, .04) for a in lin(0, 5.4, 7)]; p.picture((.22, .19, .7785), (1, 0, 0), (0, 1, 0), .17, .24, "l_orders", PAGE(0)); return p.done(1., 0)
    @prop
    def porchlamp(): p = Prop("PorchLamp", 165); p.tube([(0, 0, 0), (0, .14, .02), (0, .20, -.06)], .010, "brass", 10, .06); p.lathe([(.02, 0), (.09, -.05), (.10, -.14), (.07, -.19), (0, -.20)], "l_shade", TR(0, .20, -.05), 28); return p.done(.7, .2)
    for k in range(16):
        def s_(k=k): p = Prop("Sign_%d" % k, 72); p.box((0, .012, 0), (1.44, .02, .38), "steel", .004); p.picture((0, .0235, 0), (-1, 0, 0), (0, 0, 1), 1.40, .35, "l_signs", PLATE(k)); return p.done(.7, .4)
        L["sign_%d" % k] = s_
    for k in range(4):
        def o_(k=k): p = Prop("Orders_%d" % k, 73); p.box((0, .008, 0), (.36, .016, .50), "q_wood", .004); p.picture((0, .0175, 0), (-1, 0, 0), (0, 0, 1), .32, .45, "l_orders", PAGE(k)); return p.done(.7, 0)
        L["orders_%d" % k] = o_
    return L
