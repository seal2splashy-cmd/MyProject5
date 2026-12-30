"""clutter.py - what's been left standing about in the big rooms: shelving, cabinets, barrels, pallets, rubbish. All scans (dressing_ue59.py has the meshes). Along the walls, out of the way of doors, pickups and where anybody walks;
reach.py counts it as solid. Metres. python Tools/clutter.py   says how much there is on each floor
A group is made facing its wall: u along it, v out from it."""
import importlib
import math
import random

SIZE = dict(shelf=(2.04, .77, 1.8), cabinet=(.68, .53, 1.74), ecab=(1.30, .33, 1.63), rcab=(1.02, .24, .98), tcrate=(.84, .67, .77), pallet=(1.16, .77, .127), table=(1.53, .87, .77), truck=(.52, .64, 1.05), beam=(3.07, .23, .24), board=(3.0, .23, .05), barrel_a=(.62, .62, .9), barrel_b=(.62, .62, .9), bag_a=(.80, .75, .55), bag_b=(.80, .75, .55),
            dustbin=(.52, .52, .9), boxes=(.70, .60, .5), food=(.8, .8, .1), paper=(.5, .4, .25), fchair=(.55, .55, .85), toolbox=(.46, .23, .28), oil_a=(.12, .06, .2), oil_b=(.18, .08, .22), oil_d=(.13, .06, .25), tin_d=(.2, .18, .2), tin_a=(.25, .15, .09), milk=(.41, .31, .27), stool=(.39, .36, .58), gas=(.31, .31, .45), coil=(.33, .29, .05), cup=(.1, .1, .1), can=(.1, .1, .1))
SOLID = ("shelf", "cabinet", "ecab", "rcab", "tcrate", "pallet", "table", "truck", "beam", "barrel_a", "barrel_b", "dustbin", "boxes", "fchair")
STAND = dict(s=180, n=0, w=90, e=-90)                                      # a scan's front is the game's +y, and that's the plan's -y


def groups(R):
    """name -> (how long, how deep, [(kind, u, v, z, turn)]), made new every time"""
    j = lambda a=.05: R.uniform(-a, a); spin = lambda: R.uniform(0, 360)
    def barrels():
        n = R.choice((2, 3, 3, 4)); P = [(0, 0), (.68, .04), (.33, .62), (1.36, .02)][:n]; return max(p[0] for p in P) + .66, 1.3 if n > 2 else .72, [(R.choice(("barrel_a", "barrel_b")), .33 + u + j(), .36 + v + j(), 0, spin()) for u, v in P]
    def pallets():
        n = R.choice((2, 3, 4, 6)); o = [("pallet", .62 + j(.03), .44 + j(.03), .126 * k, R.choice((0, 180)) + R.uniform(-4, 4)) for k in range(n)]; L = 1.25
        if R.random() < .6: o.append(("tcrate", 1.85 + j(), .44 + j(), 0, R.uniform(-12, 12))); L = 2.35
        if R.random() < .5: o.append((R.choice(("milk", "coil", "toolbox")), .6 + j(.2), .42 + j(.1), .126 * n, spin()))
        return L, .95, o
    def shelving():
        n = R.choice((1, 1, 2)); o = [("shelf", 1.03 + 2.06 * k, .40, 0, R.uniform(-1.5, 1.5)) for k in range(n)]; L = 2.08 * n
        if R.random() < .7: o.append(("boxes", L + .42, .36 + j(), 0, R.uniform(-15, 15))); L += .82
        return L, .85, o
    def cabinets():
        k = R.choice(("cabinet", "cabinet", "ecab", "rcab")); n = R.choice((1, 2, 3)) if k == "cabinet" else 1; w, d, _ = SIZE[k]; o = [(k, w / 2 + (w + .02) * i, d / 2 + .02 + (R.uniform(0, .05) if n > 1 else 0), 0, R.uniform(-2, 2)) for i in range(n)]; L = (w + .02) * n
        if R.random() < .4: o.append(("dustbin", L + .34, .32, 0, spin())); L += .66
        return L, d + .1, o
    def bench():
        o = [("table", .78, .46, 0, R.uniform(-3, 3))]; [o.append((R.choice(("oil_a", "oil_b", "oil_d", "tin_a", "tin_d", "toolbox", "milk", "cup", "can")), .28 + .33 * k + j(), .42 + j(.16), .768, spin())) for k in range(4) if R.random() < .8]
        if R.random() < .6: o.append((R.choice(("stool", "fchair")), .7 + j(.3), 1.12 + j(.1), 0, 180 + R.uniform(-50, 50)))
        return 1.6, 1.45, o
    def rubbish():
        n = R.choice((3, 4, 5)); o = [(R.choice(("bag_a", "bag_b")), .42 + .62 * (i % 3) + j(.1), .40 + .55 * (i // 3) + j(.06), 0 if i < 5 else .3, spin()) for i in range(n)]; L = 2.0
        if R.random() < .5: o.append(("dustbin", L + .3, .34, 0, spin())); L += .62
        if R.random() < .6: o.append(("food", .9 + j(.3), 1.0, 0, spin()))
        [o.append((R.choice(("can", "cup")), R.uniform(.1, L), R.uniform(.7, 1.2), 0, spin())) for _ in range(3)]; return L, 1.25, o
    def parcels():
        o = [("boxes", .40, .36, 0, R.uniform(-8, 8)), ("boxes", 1.14, .38, 0, R.uniform(-12, 12))]; L = 1.55
        if R.random() < .5: o.append(("truck", 1.90, .42, 0, R.uniform(-20, 20))); L = 2.25
        return L, .8, o
    def papers():
        n = R.choice((4, 5, 7)); return .55 * ((n + 1) // 2), .95, [("paper", .28 + .53 * (i // 2) + j(), .26 + .42 * (i % 2) + j(), 0, spin()) for i in range(n)]
    def steel():
        n = R.choice((2, 3)); o = [("beam", 1.55 + j(.1), .16 + .26 * i, 0, R.uniform(-2, 2)) for i in range(n)]; o += [("board", 1.55 + j(.15), .2 + .24 * i + j(.02), .235 if i < n else 0, R.uniform(-4, 4)) for i in range(R.choice((1, 2, 3)))]; return 3.2, .30 * n + .2, o
    return dict(barrels=barrels, pallets=pallets, shelving=shelving, cabinets=cabinets, bench=bench, rubbish=rubbish, parcels=parcels, papers=papers, steel=steel)


WORK = ("barrels", "pallets", "shelving", "cabinets", "bench", "rubbish", "steel", "barrels")
STORE = ("pallets", "shelving", "parcels", "pallets", "barrels", "rubbish", "cabinets")
DESK = ("cabinets", "papers", "parcels", "papers", "shelving")
# which rooms, what sort, and one every so many metres of wall
WHERE = dict(
    quarters=dict(plant=(WORK, 6.), laundry=(("rubbish", "cabinets", "bench", "parcels"), 9.), kitchen=(("rubbish", "cabinets", "bench"), 10.), changing=(("rubbish", "cabinets"), 12.), washrooms=(("rubbish", "cabinets"), 13.), departure=(("parcels", "rubbish"), 14.), dressing=(("parcels", "papers"), 11.), pool=(("rubbish", "pallets"), 24.)),
    farm=dict(nitro=(WORK, 6.), pump=(WORK, 6.), compost=(("barrels", "rubbish", "pallets", "bench"), 7.), nave=(STORE, 9.), arrival=(STORE, 9.), depart=(STORE, 8.), loading=(STORE, 9.), smoke=(("barrels", "steel", "bench"), 9.), furnace=(("barrels", "steel", "rubbish"), 9.), pens=(("barrels", "rubbish", "steel"), 10.), butchery=(("bench", "rubbish", "barrels"), 13.), cold=(("shelving", "barrels"), 12.), control=(DESK, 12.), gallery=(("pallets", "barrels"), 10.)),
    archive=dict(arrival=(STORE, 9.), register=(DESK, 13.), stack=(STORE, 13.), cage=(WORK, 10.), platform=(STORE, 9.), reading=(("papers", "parcels", "papers"), 13.), index=(DESK, 10.), feeding=(("barrels", "rubbish", "bench", "pallets"), 9.), weighing=(("cabinets", "parcels", "bench", "rubbish"), 9.), depart=(STORE, 8.), guards=(("cabinets", "rubbish", "bench"), 11.), theatre=(("cabinets", "rubbish"), 15.)),
    lockdown=dict(road=(("barrels", "steel", "rubbish", "pallets"), 11.), exchange=(DESK, 12.), control=(DESK, 12.), quarantine=(("cabinets", "rubbish", "barrels"), 10.), barracks=(("rubbish", "cabinets", "parcels"), 11.), armoury=(STORE, 11.), stores=(STORE, 8.), turbine=(WORK, 7.), lock=(WORK, 9.)))
_kept = {}


def big(floor):
    """[(kind, x, y, z, yaw)]"""
    if floor in _kept: return _kept[floor]
    if floor not in WHERE: return []
    import furnish, dressing
    Y = importlib.import_module(floor + "_layout"); P = Y.P; S, M = furnish._sizes(); out = []
    B = [b for b in (furnish._box(floor, S, M, q) for q in Y.props() if not q[0].startswith(("Room", "Sky", "Mural", "Street", "Lawn", "RoadPaint", "Ground", "Sign", "Pendant"))) if b and b[1] < 1.9 and b[2] > .05]
    keep = [(q[1], q[2], 1.25) for q in getattr(Y, "PICKUPS", ())]
    for who in list((getattr(Y, "FOES", {}) or {}).values()) + [getattr(Y, k, ()) for k in ("RESIDENTS", "WARDENS")]:
        for q in who: keep.append((q[0], q[1], 1.5)); keep += [(x, y, 1.2) for x, y in (q[3] if len(q) > 3 else ())]
    F = type("F", (), dict(name=floor, P=P)); F.tall = staticmethod(getattr(P, "door_height", None) or importlib.import_module(floor + "_rooms_heights").door_height if hasattr(P, "door_height") else (lambda D: 2.1))
    for r, (kinds, every) in WHERE[floor].items():
        x0, y0, w, d = P.ROOMS[r][:4]; R = random.Random("clutter %s %s" % (floor, r)); make = groups(R); H = dressing.Floor.holes(F, r, x0, y0, w, d); last = None; T = .075
        for side in "snwe":
            L = w if side in "sn" else d; a = every * R.uniform(.15, .7)
            def at(u, v): return (x0 + u, y0 + (T + v if side == "s" else d - T - v)) if side in "sn" else (x0 + (T + v if side == "w" else w - T - v), y0 + u)
            while a < L - 1.:
                name = R.choice([k for k in kinds if k != last] or kinds); long, deep, bits = make[name](); done = False
                for t in (0, .6, -.6, 1.3, -1.3, 2.1, -2.1):
                    b = a + t
                    if b < .15 or b + long > L - .15 or any(p - .95 < b + long and q + .95 > b for p, q, _ in H[side]): continue
                    foot = [at(b - .12, 0), at(b + long + .12, 0), at(b + long + .12, deep + 1.05), at(b - .12, deep + 1.05)]; tight = [at(b - .05, 0), at(b + long + .05, 0), at(b + long + .05, deep + .1), at(b - .05, deep + .1)]
                    if any(furnish._meet(foot, q[0]) > .0 for q in B) or any(min(math.dist((x, y), at(u, v)) for u in (b, b + long / 2, b + long) for v in (0, deep)) < k for x, y, k in keep): continue
                    # and a door in another wall that it'd stand in front of
                    if any(math.dist(at(b + long * s, deep / 2), c) < 1.5 + deep / 2 for s in (0, .5, 1) for c in _doors(H, x0, y0, w, d)): continue
                    # which way along the wall u goes, seen from the room: north and west walls run the other way, but it's all the same to a barrel
                    for k, u, v, z, turn in bits: x, y = at(b + u, v); out.append((k, x, y, z, STAND[side] + turn))
                    B.append((tight, 0., 1.)); done = True; last = name; a = b + long; break
                a += every * R.uniform(.6, 1.4) if done else 1.5
    _kept[floor] = out
    return out


def _doors(H, x0, y0, w, d):
    o = []
    for p, q, _ in H["s"]: o.append((x0 + (p + q) / 2, y0))
    for p, q, _ in H["n"]: o.append((x0 + (p + q) / 2, y0 + d))
    for p, q, _ in H["w"]: o.append((x0, y0 + (p + q) / 2))
    for p, q, _ in H["e"]: o.append((x0 + w, y0 + (p + q) / 2))
    return o


def boxes(floor, solid=True):
    """like furnish._box: what stands on the floor, for whoever has to get past it"""
    o = []
    for k, x, y, z, yaw in big(floor):
        if solid and k not in SOLID: continue
        a, b, h = SIZE[k]; t = math.radians(yaw); u = (math.cos(t) * a / 2, math.sin(t) * a / 2); v = (-math.sin(t) * b / 2, math.cos(t) * b / 2)
        o.append(([(x + i * u[0] + j * v[0], y + i * u[1] + j * v[1]) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))], z, z + h))
    return o


if __name__ == "__main__":
    import collections
    for f in WHERE: b = big(f); print(f, len(b), dict(collections.Counter(q[0] for q in b)))
