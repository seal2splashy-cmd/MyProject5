"""fittings.py - what's screwed to a building: pipes and where they drop, conduit into fuse boxes, radiators, vents, bulkhead lamps, and what gets left standing under all of it. Works it out from the plan; dressing.py adds it to a floor's
list and dressing_ue59.py puts it there. All of it's the Derelict Corridor sample's scans. Metres, x east, y north. A thing here is (kind, where, ("axes", which way its own x goes, which way its own z goes, the spot on it that goes there (cm)), scale along it, size)."""
import math

UP, DOWN = (0, 0, 1), (0, 0, -1)
R8, R4 = .08, .041                                                          # how fat the two kinds of pipe are
# what each kind of room gets. mains: fat pipes round so much of it. thin: thin ones. heat: a radiator every so many metres. box, vent, lamp: one every so many. junk: something against the wall every so many
NO = dict(mains=0, thin=0, heat=0, box=0, vent=0, lamp=0, junk=0)
OF = dict(
    hosp=dict(mains=.45, thin=.8, heat=8., vent=7., box=14.),
    # quarters
    hall=dict(thin=.5, heat=9., vent=8.), bed=dict(heat=6., thin=.35), bed2=dict(heat=6., thin=.35), lobby=dict(heat=7., vent=9.), wash=dict(mains=.55, thin=.8, heat=9., vent=8.), canteen=dict(heat=6., vent=9., thin=.3), kitchen=dict(mains=.6, thin=.7, vent=7., box=14.),
    cold=dict(mains=.8, thin=.5, box=12.), service=dict(mains=1., thin=.8, box=6., vent=8., lamp=7., junk=3.), dance=dict(heat=6., vent=10.), pool=dict(mains=.7, thin=.6, heat=9., vent=8.), cinema=dict(vent=9., heat=9.), chapel=dict(heat=6.), office=dict(heat=6., thin=.4, vent=9., box=20.), crawl=dict(mains=1.),
    # farm
    dock=dict(mains=.6, thin=.4, box=8., vent=9., lamp=8., junk=4.), wet=dict(mains=.8, thin=.9, box=12., vent=8.), tree=dict(mains=.5, box=12.), works=dict(mains=1., thin=.8, box=6., vent=8., lamp=7., junk=3.), run=dict(mains=1., thin=1., box=8., lamp=6.),
    # archive
    stack=dict(mains=.35, box=16., lamp=0), lift=dict(mains=.5, box=8., vent=8., junk=5.), cell=NO, farm=NO, theatre=dict(mains=.4, thin=.7, heat=8., vent=7., box=14.), guard=dict(heat=6., thin=.4, vent=8., box=12.),
    # lockdown
    big=dict(mains=.5, thin=.3, box=10., lamp=9., junk=6.), set=NO, behind=NO, foam=NO, dark=NO, gallery=dict(vent=10.), porch=dict(heat=8.))
SAY = dict(quarters=dict(promenade=NO, goods=dict(junk=2.)), farm=dict(hall_a=NO, hall_b=NO, hall_c=NO, hall_d=NO), archive=dict(lane=NO, wood=NO, farmhouse=NO), lockdown=dict(road=dict(mains=.6, thin=.4, box=9., lamp=0, junk=9., heat=0, vent=0), garden=NO, backstage=NO, numbers=NO, shaft=NO, lock=dict(mains=.25, box=12., junk=9., thin=0, lamp=0)))
BOXES = (("box_a", .28), ("box_b", .42), ("box_c", .40), ("box_d", .30), ("box_e", .22), ("box_f", .66))
JUNK = (("oil_a", .13), ("oil_b", .18), ("oil_d", .14), ("oil_e", .17), ("tin_d", .22), ("tin_a", .26), ("toolbox", .48), ("gas", .33), ("coil", .34), ("milk", .44), ("stool", .42), ("card_up", .8), ("plank", .3), ("stick", .3))


def neg(v): return tuple(-c for c in v)
def cross(a, b): return a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]
def stood(out): return cross(UP, out)                                       # which way its x goes, if its back's its own -y and its top's up
def stuck(out): return cross(out, DOWN)                                     # and if its back's its own -z and its foot's +y. (The game's y goes the other way from the plan's, so these are the other way round from the book's)
def add(p, v, k=1.): return tuple(a + b * k for a, b in zip(p, v))


class Fit:
    """a floor's, from its dressing.Floor"""
    def __init__(s, F, name):
        s.F, s.R, s.name, s.n = F, __import__("random").Random("fittings " + name), name, 0

    def put(s, kind, p, x, z, at=(0, 0, 0), along=1., size=1.): s.F.things.append((kind, tuple(p), ("axes", tuple(x), tuple(z), tuple(at), along), 0., size)); s.n += 1

    # ---- a pipe: from a to b in a straight line, in metre lengths, with a clamp where two meet
    def straight(s, a, b, fat, side=None):
        L = math.dist(a, b)
        if L < .06: return
        d = tuple((q - p) / L for p, q in zip(a, b)); n = max(1, round(L / (1. if fat else 2.))); one = L / n; z = side or (UP if abs(d[2]) < .5 else (1, 0, 0))
        for k in range(n):
            s.put("pipe" if fat else "thin", add(a, d, k * one), d, z, (0, 0, 0), one * 1.004)
            if fat and k and (k % 2 == 0 or s.R.random() < .15): s.put("clamp", add(a, d, k * one), d, z)
    # ---- one that goes round corners: points, metres. An elbow takes up a bit of each side of it
    def run(s, P, fat):
        ka, kb = (.365, .42) if fat else (.13, .087); at = P[0]; before = 0.
        for i in range(1, len(P)):
            a, b = P[i - 1], P[i]; L = math.dist(a, b); d = tuple((q - p) / L for p, q in zip(a, b)); last = i == len(P) - 1
            start = add(a, d, before); end = b if last else add(b, d, -ka)
            if (L - before - (0 if last else ka)) < .02: return
            s.straight(start, end, fat)
            if last: return
            c = P[i + 1]; M = math.dist(b, c); e = tuple((q - p) / M for p, q in zip(b, c))
            s.put("elbow" if fat else "bend", b, neg(d), e, (-36.4, 0, 0) if fat else (-13., 0, 0)); before = kb      # its own nought is where the pipe it came from ends, and it looks back at it


def room(T, r, x0, y0, w, d, h, style, sty, H, here, inset):
    """one room. H: the holes in its walls. here: what's in it already"""
    R, F = T.R, T.F; m = dict(NO, **OF.get(style, NO)); m.update(SAY.get(T.name, {}).get(r, {}))
    if not any(m.values()): return
    ceiling = h; trim = bool(sty[5])
    SIDES = dict(s=((x0, y0 + inset), (1, 0, 0), (0, 1, 0), w), n=((x0, y0 + d - inset), (1, 0, 0), (0, -1, 0), w), w=((x0 + inset, y0), (0, 1, 0), (1, 0, 0), d), e=((x0 + w - inset, y0), (0, 1, 0), (-1, 0, 0), d))
    long_ones = "sn" if w >= d else "we"; mains_side = R.choice(long_ones)
    for side, (o, u, out, L) in SIDES.items():
        def at(a, z, off=0.): return o[0] + u[0] * a + out[0] * off, o[1] + u[1] * a + out[1] * off, z
        near = []                                                           # what's on or against this wall: from, to, bottom, top
        for P_, lo, hi in here:
            A = [(q[0] - x0) if side in "sn" else (q[1] - y0) for q in P_]; off = [abs((q[1] - o[1]) if side in "sn" else (q[0] - o[0])) for q in P_]
            if min(off) < .30 and hi > .02: near.append((min(A), max(A), lo, hi))
        for q in F.things:                                                  # and the cables that are up already
            if q[2] == "wall" and abs((q[1][1] - o[1]) if side in "sn" else (q[1][0] - o[0])) < .1 and x0 < q[1][0] < x0 + w + .01 and y0 < q[1][1] < y0 + d + .01: c = (q[1][0] - x0) if side in "sn" else (q[1][1] - y0); near.append((c - 2.56, c + 2.56, q[1][2] - .14, q[1][2] + .14))
        taken = [(p - .10, q + .10, 0., hh + .12) for p, q, hh in H[side]] + near
        def free(a, b, lo, hi, gap=.05): return a > .06 and b < L - .06 and not any(p - gap < b and q + gap > a and l < hi and t > lo for p, q, l, t in taken)
        def take(a, b, lo, hi): taken.append((a, b, lo, hi))
        def stretch(z, half, least):                                        # the longest bits of wall with nothing at that height
            cut = sorted((p, q) for p, q, l, t in taken if l < z + half and t > z - half); o_, k = [], .06
            for p, q in cut + [(L - .06, L)]:
                if p - k > least: o_.append((k, p))
                k = max(k, q)
            return o_
        zt = min(h - (.24 if not trim else .30), 3.35 if h < 6 else 3.9)      # the mains go along the top, or as high as anybody'd put a ladder
        def ends(a, b, z, off, half, least, down):
            """along the wall from a to b. It doesn't stop in the air: it goes through the wall, or up through the ceiling, or down into the floor"""
            out_ = []
            for q, wall, sg in ((a, a < .10, 1), (b, b > L - .10, -1)):
                k = q + sg * R.uniform(half + .05, min(.55, (b - a) * .25)); far = 0. if sg > 0 else L
                if R.random() < down and h > 2. and free(k - half, k + half, 0., z - .3): take(k - half, k + half, 0., z); out_.append([at(k, 0., off), at(k, z, off)])
                elif wall: out_.append([at(far, z, off)])
                else: k = q + sg * half; out_.append([at(k, max(h + .02, z + least + .03), off), at(k, z, off)])
            return out_[0] + out_[1][::-1] if math.dist(out_[0][-1], out_[1][-1]) > .95 else None
        # ---- fat pipes
        if m["mains"] and (side == mains_side or R.random() < m["mains"] * .55) and R.random() < .35 + m["mains"] and h > 1.1:
            for a, b in stretch(zt, .16, 1.6)[:3]:
                P = ends(a, b, zt, .15, .16, .42, .62)
                if not P: continue
                T.run(P, True); take(a, b, zt - .16, zt + .16); k = a + .5
                while k < b - .3: T.put("bracket", at(k, zt - .135, 0.), neg(out), UP); k += R.uniform(1.7, 2.4)
                for p in P:
                    if p[2] < .01: F.decal("leak_rust" if R.random() < .5 else "dust", (p[0], p[1], 0.), (0, 0, 1), out, .55, .5, R.uniform(.5, .9))
        # ---- thin ones, lower, and they go where they like
        if m["thin"] and R.random() < m["thin"]:
            z = zt - R.uniform(.26, .40) if not trim else zt - .02
            for a, b in stretch(z, .07, 1.0)[:3]:
                P = ends(a, b, z, .062, .07, .09, .5)
                if not P: continue
                T.run(P, False); take(a, b, z - .07, z + .07)
        # ---- fuse boxes, and what goes into the top of them
        if m["box"]:
            a = m["box"] * R.uniform(.1, .9)
            while a < L - .4:
                k, wide = R.choice(BOXES); z = R.uniform(1.30, 1.65); half = wide / 2 + .04
                if free(a - half, a + half, z - .40, z + .42):
                    T.put(k, at(a, z, .004), *((stood(out), UP) if k in ("box_e", "box_f") else (stuck(out), out)), (7., 0, 0) if k == "box_f" else (0, 0, 0)); take(a - half, a + half, z - .4, z + .45)
                    top = h - .01
                    if free(a - .05, a + .05, z + .46, top): T.put("wire_up", at(a + R.uniform(-.05, .05), (z + .20 + top) / 2, .004), UP, cross(out, UP), (-128., 0, 0), (top - z - .20) / 2.56)
                    if R.random() < .6: F.decal("leak_rust", at(a + R.uniform(-.08, .08), z - .55), out, DOWN, .16, R.uniform(.5, .9), R.uniform(.5, .9))
                a += m["box"] * R.uniform(.6, 1.5)
        # ---- radiators
        if m["heat"]:
            a = m["heat"] * R.uniform(.15, .8) if L > 5 else L * R.uniform(.35, .65)
            while a < L - .5:
                for t in (0, .4, -.4, .8, -.8, 1.3, -1.3):
                    if free(a + t - .46, a + t + .46, .0, .80, .02):
                        a += t; T.put("heater", at(a, .10, .125), stood(out), UP, (0, 0, 0)); take(a - .46, a + .46, 0, .8)
                        for sg in (-.36, .36): T.straight(at(a + sg, 0., .125), at(a + sg, .17, .125), False)
                        F.decal("dirt", at(a, .42), out, UP, 1.0, .55, R.uniform(.35, .7)); break
                a += m["heat"] * R.uniform(.8, 1.4)
        # ---- vents, up by the ceiling
        if m["vent"]:
            a = m["vent"] * R.uniform(.2, .9)
            while a < L - .5:
                z = min(h - .32, 2.75)
                if free(a - .36, a + .36, z - .2, z + .2): T.put("vent", at(a, z, .003), stuck(out), out, (0, 0, 0)); take(a - .36, a + .36, z - .2, z + .2); F.decal("leak_streaks", at(a, z - .55), out, DOWN, .55, .9, R.uniform(.45, .8))
                a += m["vent"] * R.uniform(.7, 1.5)
        # ---- caged lamps that don't work
        if m["lamp"]:
            a = m["lamp"] * R.uniform(.2, .8)
            while a < L - .4:
                z = min(2.25, h - .5)
                if free(a - .12, a + .12, z - .2, z + .2): T.put("bulkhead", at(a, z, .004), stood(out), UP, (0, -.3, 0)); take(a - .12, a + .12, z - .2, z + .2)
                a += m["lamp"] * R.uniform(.8, 1.4)
        # ---- what gets left against the wall
        if m["junk"]:
            a = m["junk"] * R.uniform(.1, .9)
            while a < L - .5:
                n = R.choice((1, 2, 2, 3)); b = a
                for _ in range(n):
                    k, wide = R.choice(JUNK)
                    if free(b, b + wide, 0., .5, .0): off = wide / 2 + R.uniform(.04, .12) if k not in ("card_up",) else .24; F.thing(k, at(b + wide / 2, 0., off), "floor", R.uniform(0, 360) if k != "card_up" else {"s": 0, "n": 180, "w": -90, "e": 90}[side] + 180, 1.); take(b, b + wide, 0., .4)
                    b += wide + R.uniform(.02, .22)
                a = b + m["junk"] * R.uniform(.5, 1.5)


def floor(F):
    """everything on one floor, after dressing.py's had its go"""
    import furnish
    S, M = furnish._sizes(); T = Fit(F, F.name)
    B = [furnish._box(F.name, S, M, ("h:" + q[0] if F.name == "hospital" else q[0],) + tuple(q[1:])) for q in F.all if not q[0].startswith(F.skip)]; B = [b for b in B if b] + (__import__("clutter").boxes(F.name, False) if F.name != "hospital" else [])
    for r, v in F.P.ROOMS.items():
        x0, y0, w, d, h = v[:5]; H = F.holes(r, x0, y0, w, d); here = [b for b in B if any(x0 - .05 < p[0] < x0 + w + .05 and y0 - .05 < p[1] < y0 + d + .05 for p in b[0])]
        room(T, r, x0, y0, w, d, h, F.style.kind(r), F.style(r), H, here, F.inset)
    return T.n
