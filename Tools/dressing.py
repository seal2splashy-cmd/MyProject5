"""dressing.py - what time, water and people have done to a floor: leaks under what leaks, dirt where it gets swept to, patches, oil, rubble, cables. Works it out from the floor's plan, layout and rooms; dressing_ue59.py puts it there.
Metres, x east, y north.   python Tools/dressing.py lockdown [out.png]   counts it, and draws it"""
import ast
import importlib
import math
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ceilings
import clutter
import fittings
importlib.reload(fittings)
T = .06                                                                     # how far in from the plan's lines the walls stand
DOWN, UP = (0, 0, -1), (0, 0, 1)
NORMAL = dict(s=(0, 1, 0), n=(0, -1, 0), w=(1, 0, 0), e=(-1, 0, 0))
# a picture: how wide and high one is, in metres
SIZE = dict(leak_wide=(2.2, 2.2), leak_thick=(1.0, 2.0), leak_dry=(1.0, 2.0), leak_streaks=(1.0, 2.0), leak_wedge=(.9, 1.9), leak_point=(.34, 1.36), leak_spread=(1.7, 1.7), leak_rust=(.16, 1.25), leak_tiles=(1.9, .95), dirt=(2.4, .60), plaster=(1.2, 1.2), chase=(.55, 2.2), patch=(2.0, 1.0),
            dust=(1.5, 1.5), rubble=(1.1, 1.1), soil=(1.0, 1.0), mud=(4.2, 4.2), wash=(4.4, 4.4), oil=(1.8, .9), grate=(1.15, .575), rustpanel=(1.0, 2.0))
# what a wall's made of decides what shows on it: which leaks, one every so many metres; what's come off, one every so many; and what colour the water's gone
WALLS = dict(block=(("leak_wide", "leak_wide", "leak_streaks", "leak_thick", "leak_wedge", "leak_dry"), 5., ("plaster", "plaster", "chase"), 13., (1, 1, 1)), concrete=(("leak_wide", "leak_spread", "leak_wedge", "leak_thick", "leak_wide"), 5.5, ("plaster", "chase"), 18., (1, 1, 1)),
             tile=(("leak_tiles", "leak_dry", "leak_streaks"), 5.5, (), 0., (1, 1, 1)), plaster=(("leak_wide", "leak_spread", "leak_streaks"), 5.5, ("plaster",), 8., (1.15, .95, .72)), paper=(("leak_wide", "leak_wide", "leak_spread"), 6., ("plaster",), 9., (1.35, .98, .60)),
             steel=(("leak_rust", "leak_rust", "leak_streaks"), 4., (), 0., (1, 1, 1)), wood=(("leak_streaks",), 12., (), 0., (1, 1, 1)), none=((), 0., (), 0., (1, 1, 1)))
OF = dict(h_tile="tile", h_plaster="plaster", l_block="block", l_olive="block", l_slatsteel="steel", a_shutter="concrete", q_concrete="concrete", a_tile="tile", q_kitchentile="tile", q_pooltile="tile", f_white="tile", f_panel="steel", steel="steel", q_plaster="plaster", q_green="plaster", q_white="plaster", q_paper_a="paper", q_paper_b="paper", q_brick="block", q_wood="wood", l_ply="wood", f_hazard="steel")
SOFT = ("q_carpet", "l_lawn", "q_wood", "q_boards")
# things on a wall that weep: name, how far under its middle it starts, what comes out, how often
WEEP = (("lightbox", .28, ("leak_point",), .6), ("services", .3, ("leak_rust", "leak_point"), .8), ("mirror", .42, ("leak_point",), .5), ("strip", .1, ("leak_rust",), .6), ("h:speaker", .16, ("leak_point", "leak_rust"), .8), ("Beacon", .12, ("leak_rust", "leak_point"), .8), ("Bulkhead", .16, ("leak_rust", "leak_point"), .8), ("a:Bulkhead", .16, ("leak_rust", "leak_point"), .8), ("Sign_", .15, ("leak_rust",), .5), ("HornWall", 1.9, ("leak_streaks", "leak_rust"), .8), ("Fan", .5, ("leak_thick", "leak_dry"), .9), ("Rail", .1, ("leak_rust",), .8),
        ("KeyBox", .3, ("leak_rust",), .5), ("h:lightbox", .3, ("leak_point",), .5), ("Shut_", 2.2, (), 0.))
# how much of everything: a floor's own, and the rooms that are different
NONE = dict(leaks=0, off=0, dirt=0, rubble=0, mud=0, oil=0, bits=0, cables=0, grates=0)
MUCH = dict(
    hospital=(dict(leaks=1.2, off=.8, dirt=1.1, rubble=.22, mud=.5, oil=0, bits=.07, cables=0, grates=0), {}),
    lockdown=(dict(leaks=1., off=1., dirt=1., rubble=.35, mud=.6, oil=0, bits=.10, cables=0, grates=0), dict(garden=NONE, numbers=NONE, backstage=dict(leaks=0, off=0, rubble=.05, mud=.3, cables=1), road=dict(oil=1.2, grates=9., rubble=.55, mud=1., cables=1), lock=dict(oil=1.4, grates=11., rubble=.5, mud=1.), turbine=dict(oil=2.2, rubble=.5, mud=1.), shaft=dict(leaks=0, off=0, rubble=.4),
              loft=dict(leaks=.5, cables=1, rubble=.1), back_s=dict(cables=1, rubble=.4), barracks=dict(cables=1), armoury=dict(oil=.5), stores=dict(oil=.8, cables=1), gallery=dict(leaks=.5, off=.4, dirt=.4, rubble=.1, mud=.2, bits=0), porch=dict(leaks=.4, off=.4, dirt=.5, rubble=.05, mud=0, bits=0))),
    quarters=(dict(leaks=.8, off=.8, dirt=.7, rubble=.10, mud=.4, oil=0, bits=.12, cables=0, grates=0), dict(promenade=dict(leaks=.3, off=.4, rubble=.06, bits=.2), arrival=dict(leaks=.5), departure=dict(leaks=.5), crawl_a=dict(rubble=.6, bits=0), crawl_b=dict(rubble=.6, bits=0), back=dict(rubble=.3, cables=1), goods=dict(rubble=.3, oil=.6, cables=1), plant=dict(rubble=.4, oil=2., cables=1), pool=dict(leaks=1.4, off=1.2), washrooms=dict(leaks=1.3), laundry=dict(leaks=1.2), kitchen=dict(leaks=1.2))),
    farm=(dict(leaks=1., off=1., dirt=1., rubble=.15, mud=.9, oil=0, bits=.05, cables=0, grates=0), dict(nitro=dict(oil=1., cables=1, rubble=.4), pump=dict(oil=2., cables=1, rubble=.4), compost=dict(mud=2., rubble=.4), furnace=dict(oil=.8, rubble=.6, cables=1), smoke=dict(leaks=1.4, rubble=.5), tunnel_n=dict(cables=1, rubble=.4), tunnel_s=dict(cables=1, rubble=.4), loading=dict(oil=1.5), office=dict(mud=.3, bits=.3), control=dict(mud=.3, bits=.2), rest=dict(mud=.3, bits=.3))),
    archive=(dict(leaks=1.1, off=1., dirt=1., rubble=.25, mud=.6, oil=0, bits=.12, cables=0, grates=0), dict(lane=NONE, wood=NONE, stack=dict(leaks=.8, rubble=.4, oil=.5), cage=dict(rubble=.5, mud=1.), platform=dict(rubble=.5, mud=1.), back_n=dict(cables=1, rubble=.4), back_s=dict(cables=1, rubble=.4), farmhouse=dict(rubble=.12, bits=0, mud=.3), reading=dict(rubble=.12, bits=.25), index=dict(rubble=.12, bits=.25))))
# holes that aren't in the plan's list of doors: room, side, from, to, how high
MORE = dict(quarters=[("arrival", "w", 39., 41., 3.2), ("departure", "e", 39., 41., 3.2)], farm=[("arrival", "w", 36., 38., 3.2), ("depart", "e", 36., 38., 3.2)], archive=[("arrival", "w", 35., 37., 3.2), ("depart", "e", 35., 37., 3.2)], lockdown=[("garden", "w", 33., 35., 3.2), ("lock", "e", 30., 38., 9.), ("lock", "s", 89., 95., 5.2)])
RUBBLE = ("crumbs_a", "crumbs_b", "crumbs_c", "crumbs_d", "crumbs_e", "crumbs_f")
HEAPS = ("heap_a", "heap_b", "gravel")
BITS = dict(hospital=("paper", "cup_b", "news", "cup"), lockdown=("news", "cup", "can", "card", "paper"), quarters=("news", "cup", "cup_b", "can", "paper", "card"), farm=("cup", "can", "card"), archive=("paper", "news", "card", "paper"))


def styles(floor):
    """what every room's made of, without needing Blender to read it"""
    env = {}
    for n in ast.parse(open(os.path.join(HERE, floor + "_rooms.py"), encoding="utf-8").read()).body:
        if isinstance(n, ast.Assign) and getattr(n.targets[0], "id", "") in ("S", "STYLE") or isinstance(n, ast.FunctionDef) and n.name == "style":
            exec(compile(ast.Module([n], []), floor, "exec"), env)
    of = env.get("style") or (lambda r: env["S"][env["STYLE"][r]])
    of.kind = lambda r: next(k for k, v in env["S"].items() if v == of(r))
    return of


class Floor:
    inset = T
    skip = ("Room", "Sky", "RoadPaint", "Lawn", "Grass")

    def __init__(s, floor, seed=1):
        s.name, s.P, s.Y = floor, importlib.import_module(floor + "_plan"), importlib.import_module(floor + "_layout")
        s.tall = getattr(s.P, "door_height", None) or importlib.import_module(floor + "_rooms_heights").door_height
        s.style, s.r, s.decals, s.things = styles(floor), random.Random("%s %d" % (floor, seed)), [], []
        s.all = [(q[0], q[1], q[2], q[3], q[4]) for q in s.Y.props()]
        for r, v in s.P.ROOMS.items():
            s.room(r, *v[:5])
        for k, x, y, z, yaw in clutter.big(floor): s.thing(k, (x, y, z), "floor", yaw)
        fittings.floor(s)

    # ---- the two kinds of things it makes
    def decal(s, kind, p, face, down, w, h, much, tint=(1, 1, 1)): s.decals.append((kind, tuple(p), face, down, w, h, much, tint))
    def thing(s, kind, p, how, turn, size=1.): s.things.append((kind, tuple(p), how, turn, size))

    def holes(s, r, x0, y0, w, d):
        H = dict(s=[], n=[], w=[], e=[])
        for D in s.P.DOORS:
            if r in D[:2]:
                ax, ay, bx, by = s.P.hole(D)
                if ay == by: H["s" if abs(ay - y0) < 1e-6 else "n"].append((ax - x0, bx - x0, s.tall(D)))
                else: H["w" if abs(ax - x0) < 1e-6 else "e"].append((ay - y0, by - y0, s.tall(D)))
        for q, side, a, b, hh in MORE.get(s.name, ()):
            if q == r: o = x0 if side in "sn" else y0; H[side].append((a - o, b - o, hh))
        return H

    def room(s, r, x0, y0, w, d, h):
        T = s.inset
        much = dict(NONE, **MUCH[s.name][0]); much.update(MUCH[s.name][1].get(r, {})); R = s.r; floor, low, rail, up, ceiling = s.style(r)[:5]; H = s.holes(r, x0, y0, w, d)
        here = [q for q in s.all if x0 < q[1] < x0 + w and y0 < q[2] < y0 + d and not q[0].startswith(s.skip)]
        low_things = [(q[1], q[2]) for q in here if q[3] < .9]
        def clear(x, y, gap): return all(math.hypot(x - a, y - b) > gap for a, b in low_things)
        for side, n in NORMAL.items():
            L = w if side in "sn" else d
            def at(a, z, out=0.): return (x0 + a, y0 + (T + out if side == "s" else d - T - out), z) if side in "sn" else (x0 + (T + out if side == "w" else w - T - out), y0 + a, z)
            def door(a, gap): return any(p - gap < a < q + gap for p, q, _ in H[side])
            kinds, every, gone, often, tint = WALLS[OF.get(up if rail < h - .4 else low, "none")]; top = h - (.10 if s.style(r)[5] else .03)
            along = (1, 0, 0) if side in "sn" else (0, 1, 0)
            # ---- down from the ceiling
            if kinds and much["leaks"]:
                a = every / much["leaks"] * R.uniform(.15, .9)
                while a < L - .3:
                    k = R.choice(kinds); W, Q = SIZE[k]; q = R.uniform(.8, 1.3) * (1.3 if h > 4.5 else .85 if h < 2.8 else 1.); q = min(q, (h - .3) / Q)
                    s.decal(k, at(a, top - Q * q / 2), n, DOWN, W * q * R.uniform(.85, 1.2), Q * q, R.uniform(.55, 1.), tint); a += every / much["leaks"] * R.uniform(.5, 1.6)
            # ---- out of what's screwed to it
            for name, x, y, z, yaw in here:
                a, off = (x - x0, abs(at(0, 0)[1] - y)) if side in "sn" else (y - y0, abs(at(0, 0)[0] - x))
                if off > .42 or z < .9: continue
                for pre, under, what, p in WEEP:
                    if name.startswith(pre) and what and R.random() < p * min(1., much["leaks"]):
                        for b in ((-.40, .40) if pre == "Sign_" else (R.uniform(-.06, .06),)):
                            k = R.choice(what); W, Q = SIZE[k]; q = R.uniform(.6, 1.15); q = min(q, max(.3, (z - under) / Q)); s.decal(k, at(a + b, z - under - Q * q / 2), n, DOWN, W * R.uniform(.8, 1.3), Q * q, R.uniform(.55, .95))
                        break
            # ---- what's come off
            if gone and much["off"]:
                a = often / much["off"] * R.uniform(.1, 1.)
                while a < L - .4:
                    k = R.choice(gone); W, Q = SIZE[k]; q = R.uniform(.6, 1.25) * (.6 if OF.get(low) == "tile" else 1.); z = R.uniform(rail + .25, h - .45) if OF.get(low) == "tile" else R.uniform(.45, min(2.1, h - .8)) if k == "plaster" else R.uniform(1.0, min(2.2, h - 1.1))
                    if not door(a, .5):
                        s.decal(k, at(a, z), n, R.choice((DOWN, UP, along, tuple(-c for c in along))) if k == "plaster" else DOWN, W * q, Q * q, R.uniform(.8, 1.))
                        if floor not in SOFT: s.decal("dust", at(a + R.uniform(-.2, .2), 0., .42), UP, n, 1.3 * q, 1.0 * q, R.uniform(.35, .8))
                        [s.thing(R.choice(RUBBLE), at(a + R.uniform(-.5, .5), 0., R.uniform(.12, .35)), "floor", R.uniform(0, 360), R.uniform(.5, .95)) for _ in range(R.randint(1, 3)) if min(w, d) > 2.4]
                    a += often / much["off"] * R.uniform(.5, 1.6)
            # ---- along the bottom, where nobody can get a broom in
            a = T
            while a < L - .5 and much["dirt"]:
                l = min(R.uniform(1.8, 3.2), L - T - a); m = a + l / 2
                if not any(p - .05 < m + l / 2 and m - l / 2 < q + .05 for p, q, _ in H[side]):
                    if R.random() < .60 * much["dirt"]: q = R.uniform(.24, .55); s.decal("dirt", at(m, q / 2), n, UP, l, q, R.uniform(.5, 1.))
                    if R.random() < .75 * much["dirt"] and floor not in ("l_lawn",): q = R.uniform(.35, .95); s.decal("dirt", at(m, 0., q / 2), UP, n, l, q, R.uniform(.5, 1.) * (.6 if floor in SOFT else 1.))
                a += l
            # ---- crumbs and litter, up against it
            a = R.uniform(.2, 2.)
            while a < L - .2 and much["rubble"]:
                off = R.uniform(.10, .22) if min(w, d) < 3 else R.uniform(.12, .55); p = at(a, 0., off)
                if not door(a, .75) and clear(p[0], p[1], .45):
                    big = min(w, d) > 5 and R.random() < .22; s.thing(R.choice(HEAPS) if big else R.choice(RUBBLE), p, "floor", R.uniform(0, 360), R.uniform(.55, 1.) if big else R.uniform(.45, 1.1))
                    if big and floor not in SOFT: s.decal(R.choice(("dust", "soil")), p, UP, n, 1.5, 1.4, R.uniform(.5, .9))
                a += R.uniform(.5, 1.6) / much["rubble"]
            a = R.uniform(.5, 5.)
            while a < L - .3 and much["bits"]:
                p = at(a, 0., R.uniform(.12, .8 if min(w, d) > 3 else .2))
                if not door(a, .6) and clear(p[0], p[1], .4): s.thing(R.choice(BITS[s.name]), p, "floor", R.uniform(0, 360), 1.)
                a += R.uniform(.5, 1.6) / much["bits"]
            # ---- cables: along the wall, over the doors
            if much["cables"] and side in ("sn" if w >= d else "we"):
                z = min(h - .42, 2.86 if h > 3.6 else 2.56 if h > 2.9 else 2.18); n5 = int((L - .3) / 5.12); a = (L - n5 * 5.12) / 2 + 2.56
                usual = R.choice(("wire_thin", "wire_med", "wire_thin"))
                for k in range(n5):                                         # one run of them, that somebody's cut into here and there
                    if R.random() < .95: s.thing(R.choice((usual, usual, usual, "wire_one", "wire_thin_loose" if h > 3.2 and not door(a, 2.4) else usual)), at(a, z), "wall", n)
                    a += 5.12
        # ---- what's come down out of the ceiling (ceilings.py): most of it's where it landed
        if ceiling == ceilings.HUNG:
            for i, j, k in ceilings.gone(s.name, r, w, d, h, x0, y0):
                x, y = x0 + (i + .5) * ceilings.SIZE, y0 + (j + .5) * ceilings.SIZE
                t = R.uniform(0, 6.28)
                if k: s.thing("slab_d", (x, y, h + .02), ("axes", (math.cos(t), math.sin(t), 0), UP, (0, 0, 23.), 1.), 0., .55)
                if R.random() < .75: s.thing(R.choice(("slab_a", "slab_b", "slab_c")), (min(max(x + R.uniform(-.35, .35), x0 + .45), x0 + w - .45), min(max(y + R.uniform(-.35, .35), y0 + .45), y0 + d - .45), 0.), "floor", R.uniform(0, 360), .58)
                [s.thing(R.choice(RUBBLE), (min(max(x + R.uniform(-.5, .5), x0 + .2), x0 + w - .2), min(max(y + R.uniform(-.5, .5), y0 + .2), y0 + d - .2), 0.), "floor", R.uniform(0, 360), R.uniform(.3, .6)) for _ in range(R.randint(1, 3))]
                s.decal(R.choice(("dust", "rubble", "dust")), (x, y, 0.), UP, (math.cos(t), math.sin(t), 0), R.uniform(1.2, 1.8), R.uniform(1.2, 1.8), R.uniform(.6, .95) * (.6 if floor in SOFT else 1.))
        # ---- the floor itself
        area = w * d; flat = lambda: (math.cos(R.uniform(0, 6.28)), math.sin(R.uniform(0, 6.28)), 0); spot = lambda e=.5: (x0 + R.uniform(e, w - e), y0 + R.uniform(e, d - e), 0.)
        def lay(k, p, q, m, tall=1.): t = R.uniform(0, 6.28); s.decal(k, p, UP, (math.cos(t), math.sin(t), 0), SIZE[k][0] * q, SIZE[k][1] * q * tall, m)
        if floor != "l_lawn":
            for _ in range(int(area / 22. * much["mud"] + R.random())): lay(R.choice(("mud", "wash", "wash")), spot(1.), R.uniform(.55, 1.1), R.uniform(.25, .60) * (.55 if floor in SOFT else 1.))
            for _ in range(int(area / 70. * much["oil"] + R.random() * (much["oil"] > 0))): lay("oil", spot(1.4), R.uniform(.4, 1.25), R.uniform(.55, .9), R.uniform(.8, 1.5))
            if floor in ("l_slab", "a_terrazzo", "f_resin", "q_concrete") and much["off"]:
                for _ in range(int(area / 80. + R.random())): lay("patch", spot(1.2), R.uniform(.6, 1.2), R.uniform(.6, .95))
            if much["grates"]:
                for k in range(int(max(w, d) / much["grates"])):
                    c = (k + .5) * max(w, d) / int(max(w, d) / much["grates"]); p = (x0 + c, y0 + d / 2 + .55, 0.) if w > d else (x0 + w / 2 + .55, y0 + c, 0.)
                    if clear(p[0], p[1], 1.2): s.decal("grate", p, UP, (0, 1, 0), *SIZE["grate"], 1.)
        # ---- and over your head
        if much["cables"] and h < 9:
            wide = w >= d; L = w if wide else d; n5 = int((L - .4) / 5.12); z = 5.02 if r == "road" else h - .20
            for off in ((.72, min(w, d) - .95) if min(w, d) > 4 else (min(w, d) * .30,)):
                for k in range(n5):
                    if R.random() < .75: a = (L - n5 * 5.12) / 2 + 2.56 + 5.12 * k; s.thing(R.choice(("cable_a", "cable_b", "cable_c", "cable_c")) if h > 3.6 else "cable_a", (x0 + a, y0 + off, z) if wide else (x0 + off, y0 + a, z), "over", 0. if wide else 90.)


class Hospital(Floor):
    """the first one was put together out of two-metre pieces, so its rooms have to be asked for"""
    inset = .022
    skip = ("tiles", "plaster", "floor", "doorframe", "skirting", "ceiling", "door", "casing", "blast")

    def __init__(s, seed=1):
        s.name, s.Y = "hospital", importlib.import_module("hospital_layout")
        s.r, s.decals, s.things = random.Random("hospital %d" % seed), [], []
        got, room = [], s.Y.room
        def spy(x0, y0, w, d, doors=(), *a, **k):
            got.append((x0, y0, w, d, list(doors) + list(k.get("gaps", ())), k.get("seed", 0)))
            return room(x0, y0, w, d, doors, *a, **k)
        s.Y.room = spy
        try:
            s.all = [(q[0], q[1], q[2], q[3], q[4]) for q in s.Y.floor_one()]
        finally:
            s.Y.room = room
        s.style = lambda r: ("h_floor", "h_tile", 2.1, "h_plaster", "h_ceiling", None, 0)
        s.P = type("P", (), dict(ROOMS={}))
        s.gaps = {}
        for k, (x, y, w, d, doors, _) in enumerate(got):
            r = "%02d" % k
            s.P.ROOMS[r] = (x, y, w, d, 3.2)
            H = s.gaps[r] = dict(s=[], n=[], w=[], e=[])
            for side, i in doors:
                a = 2. * i if side in "SE" else (w if side == "N" else d) - 2. * i - 2.
                H[side.lower()].append((a, a + 2., 2.3))
        for r, v in s.P.ROOMS.items():
            s.room(r, *v)
        s.style.kind = lambda r: "hosp"
        for q in s.all:                                                    # what came down made a cloud, and it settled
            if q[0].startswith("debris"):
                t = s.r.uniform(0, 6.28); w = s.r.uniform(2.3, 3.); s.decal("dust", (q[1], q[2], 0.), UP, (math.cos(t), math.sin(t), 0), w, w * s.r.uniform(.8, 1.), s.r.uniform(.55, .8))
        fittings.floor(s)

    def holes(s, r, *a): return s.gaps[r]


def floor(name): return Hospital() if name == "hospital" else Floor(name)


def draw(F, out):
    from PIL import Image, ImageDraw
    X0 = min(v[0] for v in F.P.ROOMS.values()) - 1; Y0 = min(v[1] for v in F.P.ROOMS.values()) - 1; X1 = max(v[0] + v[2] for v in F.P.ROOMS.values()) + 1; Y1 = max(v[1] + v[3] for v in F.P.ROOMS.values()) + 1; K = 22
    im = Image.new("RGB", (int((X1 - X0) * K), int((Y1 - Y0) * K)), (24, 24, 26)); D = ImageDraw.Draw(im); q = lambda x, y: ((x - X0) * K, (Y1 - y) * K)
    for x, y, w, d, *_ in F.P.ROOMS.values(): D.rectangle([*q(x, y + d), *q(x + w, y)], fill=(52, 52, 54), outline=(150, 150, 140))
    COL = dict(leak=(90, 150, 230), dirt=(120, 90, 50), plas=(230, 210, 170), chas=(230, 210, 170), dust=(200, 190, 150), mud=(90, 74, 54), wash=(76, 72, 62), oil=(10, 10, 12), grat=(200, 90, 40), patc=(130, 130, 130), soil=(70, 50, 30))
    for k, p, f, dn, w, h, m, t in sorted(F.decals, key=lambda e: -e[4] * e[5]):
        c = next((v for a, v in COL.items() if k.startswith(a)), (255, 0, 255))
        if f[2]:
            a, b = (dn[0] * h / 2, dn[1] * h / 2), (-dn[1] * w / 2, dn[0] * w / 2); D.polygon([q(p[0] + i * a[0] + j * b[0], p[1] + i * a[1] + j * b[1]) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))], fill=c)
        else: b = (-f[1] * w / 2, f[0] * w / 2); D.line([q(p[0] - b[0], p[1] - b[1]), q(p[0] + b[0], p[1] + b[1])], fill=c, width=6 if k.startswith("leak") else 3)
    for k, p, how, turn, z in F.things: r = 8 if k in HEAPS else 4; c = (240, 70, 60) if k in RUBBLE + HEAPS else (240, 230, 90) if how == "floor" else (90, 230, 120); a = q(p[0], p[1]); D.ellipse([a[0] - r, a[1] - r, a[0] + r, a[1] + r], fill=c)
    im.save(out)


if __name__ == "__main__":
    import collections
    for f in sys.argv[1:2] or MUCH:
        F = floor(f); print(f, len(F.decals), "decals", dict(collections.Counter(q[0] for q in F.decals))); print("   ", len(F.things), "things", dict(collections.Counter(q[0] for q in F.things)))
        if len(sys.argv) > 2: draw(F, sys.argv[2])
