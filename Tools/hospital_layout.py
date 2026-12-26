"""hospital_layout.py - where everything on the first floor goes. Metres, z up, yaw in degrees (anticlockwise from above).
Used by the Unreal map builder and by the offline preview, so both show the same rooms."""
import math, random

def room(x0, y0, w, d, doors=(), seed=0, blood=None, drain=None, ceiling=None, gaps=()):
    """w, d are multiples of 2. doors: (side 'S'/'E'/'N'/'W', index of the 2 m stretch). Returns [(prop, x, y, z, yaw)]"""
    r = random.Random(seed); out = []; nx, ny = w // 2, d // 2; last = [""]
    def wall():                                                             # two of the same hole side by side would give the kit away
        last[0] = r.choice([k for k in ("tiles_a", "tiles_c", "tiles_c", "tiles_b") if k != last[0] or k == "tiles_c"]); return last[0]
    top = lambda: r.choice(["plaster_a", "plaster_b"])
    runs = dict(S=[(x0 + 2 * k, y0, 0) for k in range(nx)], E=[(x0 + w, y0 + 2 * k, 90) for k in range(ny)], N=[(x0 + w - 2 * k, y0 + d, 180) for k in range(nx)], W=[(x0, y0 + d - 2 * k, -90) for k in range(ny)])
    for side, L in runs.items():
        for k, (x, y, a) in enumerate(L):
            if (side, k) in gaps: continue                                  # the other face of a doorway the next room has built
            if (side, k) in doors: out.append(("doorframe", x, y, 0, a)); continue
            out.append(("tiles_blood" if (side, k) == blood else wall(), x, y, 0, a)); out.append((top(), x, y, 2.1, a)); out.append(("skirting", x, y, 0, a))
    for i in range(nx):
        for j in range(ny): out.append(("floor_drain" if (i, j) == drain else r.choice(["floor_a", "floor_a", "floor_b"]), x0 + 2 * i, y0 + 2 * j, 0, 0))
    if ceiling: out.append((ceiling, x0, y0, 3.2, 0))
    return out

def theatre():
    """You wake up on the table. Origin is the south-west corner; 6 x 6 m. The doors are in the east wall."""
    o = room(0, 0, 6, 6, doors={("E", 1)}, seed=4, drain=(1, 1), ceiling="ceiling_theatre")
    o += [("table", 3.0, 3.0, 0, 8), ("lamp", 4.28, 3.42, 3.2, 200), ("trolley", 2.55, 1.72, 0, 10), ("iv", 1.75, 3.75, 0, 40), ("anaesthesia", 1.15, 2.55, 0, -62), ("lightbox", 2.2, .012, 1.62, 0), ("lightbox_dead", 3.2, .012, 1.62, 0), ("services", .012, 2.95, 1.4, -90), ("board", .012, 3.95, 1.52, -90), ("strap_floor", 2.62, 2.30, 0, 25),
          ("debris_a", .85, 1.35, 0, 0), ("debris_b", 3.0, 5.25, 0, 50), ("debris_c", 5.25, 4.35, 0, 110),
          ("cabinet", .45, 5.2, 0, -90), ("cabinet", .42, 4.6, 0, -84), ("trolley_empty", 5.30, 5.45, 0, 74), ("wheelchair", 4.9, .95, 0, 130), ("ceilinglight", 1.8, 4.5, 3.195, 0), ("ceilinglight", 4.2, 1.5, 3.195, 0),
          ("door", 6.03, 2.14, 0, 90 - 62), ("door", 6.03, 3.86, 0, -90 + 8)]
    return o

SCRUB = (6.2, 2.0); WARD = (10.4, -2.0)

def scrub_room():
    """Between the theatre and the ward, 4 x 4 m: two long sinks and the mirror. You see yourself here."""
    X, Y = SCRUB; o = room(X, Y, 4, 4, doors={("E", 0)}, seed=11, ceiling="ceiling_scrub", gaps={("W", 1)})
    o += [("sink", X + 2.0, Y + 3.985, 0, 180), ("mirror", X + 2.0, Y + 3.985, 1.56, 180), ("strip", X + 2.0, Y + 3.985, 2.055, 180), ("cabinet", X + .45, Y + 3.62, 0, 176), ("trolley_empty", X + 3.35, Y + 3.45, 0, 160), ("debris_a", X + 3.1, Y + 3.05, 0, 200), ("ceilinglight", X + 1.714, Y + 2.0, 3.195, 0), ("wheelchair", X + 2.25, Y + .45, 0, 12)]
    return o

def ward():
    """10 x 8 m, six beds, heads to the long walls. Whoever was in them isn't."""
    X, Y = WARD; o = room(X, Y, 10, 8, doors={("E", 2)}, seed=23, ceiling="ceiling_ward", gaps={("W", 1), ("N", 4)}); bed = 1.12
    for k, (x, kind, dx, a) in enumerate(((2.1, "bed", 0, 0), (5.0, "bed_bloody", .10, 3), (7.9, "bed_bare", -.05, -2))): o += [(kind, X + x + dx, Y + bed, 0, 90 + a), ("cabinet", X + x + .95, Y + .30, 0, (-4, 7, 2)[k])]
    for k, (x, kind, dx, dy, a) in enumerate(((2.1, "bed_bare", .55, .10, 3), (5.0, "bed", .55, .75, 24), (7.9, "bed_bloody", 0, .05, 2))): o += [(kind, X + x + dx, Y + 8 - bed - dy, 0, -90 + a), ("cabinet", X + (x - .95 if k else 3.30), Y + 7.70, 0, 180 + (3, -9, 0)[k])]
    o += [("curtain", X + 3.55, Y + 1.25, 0, 90), ("curtain_torn", X + 6.45, Y + 1.30, 0, 86), ("curtain_torn", X + 3.75, Y + 6.75, 0, 92), ("casing", X + 2.0, Y + 8, 0, 180), ("curtain", X + 6.60, Y + 6.70, 0, 90), ("iv", X + 4.1, Y + .75, 0, 70), ("iv", X + 6.9, Y + 6.1, 0, 200), ("wheelchair", X + 4.7, Y + 3.55, 0, 205), ("trolley", X + 8.6, Y + 2.75, 0, 102),
          ("debris_b", X + 3.7, Y + 3.0, 0, 15), ("debris_c", X + 1.0, Y + 1.1, 0, 60), ("debris_a", X + 9.2, Y + 2.0, 0, 300), ("debris_c", X + 6.9, Y + 7.0, 0, 190), ("lightbox_dead", X + .012, Y + 2.9, 1.62, -90), ("services", X + 5.0, Y + .012, 1.45, 0), ("services", X + 7.9, Y + 7.988, 1.45, 180),
          ("ceilinglight", X + 2.353 , Y + 4.0, 3.195, 0), ("ceilinglight", X + 7.647, Y + 4.0, 3.195, 0), ("ceilinglight", X + 5.294, Y + 1.538, 3.195, 0), ("ceilinglight", X + 5.294, Y + 6.462, 3.195, 0), ("door", X + 10.03, Y + 4.14, 0, 90 - 78), ("door", X + 10.03, Y + 5.86, 0, -90 + 31)]
    return o

CORRIDOR = (20.6, 2.0); COLD = (32.8, 0.0); DROP = (26.6, 3.0)            # the drop door stands across the corridor at DROP

def corridor():
    """12 x 2 m, out of the ward. A dead end, until you raise the door that somebody dropped across it"""
    X, Y = CORRIDOR; o = room(X, Y, 12, 2, seed=37, blood=("N", 1), ceiling=None, gaps={("W", 0), ("E", 0)})
    o += [("ceiling_corridor", X + 12, Y, 3.2, 90), ("trolley_empty", X + 1.35, Y + .42, 0, 6), ("wheelchair", X + 4.1, Y + 1.50, 0, 118), ("cabinet", X + 10.2, Y + .33, 0, 0), ("trolley", X + 9.3, Y + 1.58, 0, 186), ("debris_a", X + 2.9, Y + 1.0, 0, 20),
          ("debris_c", X + 8.2, Y + .8, 0, 130), ("lightbox_dead", X + 3.1, Y + .012, 1.62, 0), ("iv", X + 5.0, Y + .35, 0, 60), ("ceilinglight", X + 2.7, Y + 1.0, 3.195, 90), ("ceilinglight", X + 9.3, Y + 1.0, 3.195, 90), ("blastpanel", X + 4.6, Y + .012, 1.25, 0), ("blastpanel", X + 7.6, Y + 1.988, 1.25, 180)]
    return o

def cold_store():
    """6 x 6 m. Where they put the ones that didn't work. She was one of them."""
    X, Y = COLD; o = room(X, Y, 6, 6, doors={("W", 1), ("N", 1)}, seed=41, drain=(1, 1), blood=("E", 1), ceiling=None)
    o += [("ceiling_theatre", X + 6, Y + 6, 3.2, 180), ("ceilinglight", X + 4.2, Y + 1.5, 3.195, 0), ("ceilinglight", X + 1.8, Y + 4.5, 3.195, 0), ("bed_bare", X + 1.15, Y + 1.15, 0, 90), ("bed_bloody", X + 2.75, Y + 1.12, 0, 94), ("bed", X + 4.35, Y + 1.20, 0, 87),
          ("bed_bare", X + .85, Y + 4.90, 0, -88), ("bed_bloody", X + 4.75, Y + 4.30, 0, -112), ("curtain_torn", X + 1.55, Y + 5.0, 0, 92), ("door", X + 3.86, Y + 6.03, 0, 180 + 66), ("door", X + 2.14, Y + 6.03, 0, -9), ("sign_day", X + 3.0, Y + 5.988, 2.42, 180), ("curtain", X + 3.55, Y + 1.25, 0, 91), ("trolley", X + 5.5, Y + 3.2, 0, 84), ("cabinet", X + 5.6, Y + .4, 0, 90),
          ("anaesthesia", X + 5.4, Y + 5.45, 0, 215), ("debris_b", X + 3.2, Y + 3.3, 0, 70), ("debris_c", X + 1.6, Y + 3.0, 0, 10), ("strap_floor", X + 2.6, Y + 2.7, 0, 160)]
    return o

# ---- the back of the floor. The corridor runs behind everything, from the cold store to the lift
BACK = (14.8, 6.2); LIFT = (8.4, 6.2); DAY = (14.8, 8.4); XRAY = (22.84, 8.4); BANK = (28.88, 8.4); WASH = (34.92, 8.4)
LIFT_DOORS = (11.4, 12.2); FUSES = (13.15, 12.188, 1.50)
SHORT_CUT = (11.4, 6.10)                                                   # the bolted doors between the ward and the lift

def back_corridor():
    """24 x 2 m. Every room you haven't been in opens off it, and the way out is at the far end"""
    X, Y = BACK; o = room(X, Y, 24, 2, seed=53, blood=("S", 5), gaps={("W", 0), ("S", 10), ("N", 1), ("N", 3), ("N", 6), ("N", 10)})
    o += [("ceiling_corridor", X + 12, Y, 3.2, 90), ("ceiling_corridor", X + 24, Y, 3.2, 90), ("casing", X + 20, Y, 0, 0), ("casing_deep", X, Y + 2, 0, -90)] + [("casing", x, Y + 2, 0, 180) for x in (X + 4.0, X + 12.02, X + 18.04, X + 22.06)]
    o += [("sign_day", X + 3.0, Y + 1.988, 2.42, 180), ("sign_xray", X + 11.02, Y + 1.988, 2.42, 180), ("sign_bank", X + 17.04, Y + 1.988, 2.42, 180), ("sign_wash", X + 21.06, Y + 1.988, 2.42, 180), ("sign_cold", X + 21.0, Y + .012, 2.42, 0), ("sign_lift", X + .012, Y + 1.0, 2.42, -90)]
    o += [("ceilinglight", X + a, Y + 1.0, 3.195, 90) for a in (2.7, 9.3, 14.7, 21.3)] + [("speaker", X + 6.4, Y + .012, 2.55, 0), ("speaker", X + 18.9, Y + .012, 2.55, 0)]
    return o + [("bed_bloody", X + 13.4, Y + 1.42, 0, 176), ("chairs", X + 7.6, Y + .36, 0, 0), ("chair", X + 9.3, Y + .55, 0, 70), ("trolley_empty", X + 5.2, Y + 1.62, 0, 184), ("iv", X + 14.9, Y + 1.7, 0, 40), ("cabinet", X + 16.3, Y + .33, 0, 3), ("wheelchair", X + 18.6, Y + 1.45, 0, 200),
                ("debris_a", X + 4.6, Y + .7, 0, 30), ("debris_c", X + 11.6, Y + .5, 0, 200), ("debris_b", X + 17.9, Y + .6, 0, 100), ("lightbox_dead", X + 15.6, Y + .012, 1.62, 0), ("fusebox", X + 23.988, Y + 1.0, 1.55, 90)]

def day_room():
    """8 x 8 m. Six chairs in a ring, all but one pushed over backwards; a television; the desk that runs the speakers; two pillars, which are what there is to stand behind"""
    X, Y = DAY; o = room(X, Y, 8, 8, doors={("S", 1)}, seed=59, blood=("N", 2), ceiling="ceiling_day"); cx, cy = X + 2.5, Y + 5.75
    o += [("desk", X + 1.30, Y + 1.98, 0, -90), ("chair", X + .48, Y + 2.25, 0, -72), ("board", X + .012, Y + 1.9, 1.6, -90), ("cabinet", X + .40, Y + 3.95, 0, -90), ("speaker", X + .012, Y + 3.2, 2.5, -90), ("television", X + 6.1, Y + 7.988, 2.05, 180), ("low_table", X + 6.3, Y + 6.3, 0, 8),
          ("chairs", X + 6.55, Y + 4.55, 0, 3), ("chairs", X + 6.35, Y + 3.15, 0, -5), ("chairs", X + 7.62, Y + 1.5, 0, 90), ("services", X + 7.988, Y + 4.4, 1.45, 90), ("wheelchair", X + 4.7, Y + 6.95, 0, 215), ("iv", X + 5.85, Y + 2.0, 0, 10), ("trolley", X + 5.0, Y + .55, 0, 4)]
    for k in range(6): a = k * math.pi / 3 + .35; q = 1.15 + (.30 if k != 4 else 0); o.append(("chair_down" if k != 4 else "chair", cx + q * math.cos(a), cy + q * math.sin(a), 0, math.degrees(a) + 90 + (0, 14, -9, 20, 0, -16)[k]))
    for px, py in ((X + 4.5, Y + 1.25), (X + 4.5, Y + 4.0)): o += [(k, x, y, z, a) for x, y, a in ((px, py + 1, 0), (px + 1, py, 180), (px, py, 90), (px + 1, py + 1, -90)) for k, z in (("tiles_1m", 0), ("plaster_1m", 2.1))]
    return o + [("strip", X + 2.9, Y + 7.988, 2.10, 180), ("debris_a", X + 3.7, Y + 3.7, 0, 45), ("debris_b", X + 1.1, Y + 7.2, 0, 10), ("debris_c", X + 6.9, Y + .9, 0, 80), ("ceilinglight", X + 2.4615, Y + 2.1538, 3.195, 0), ("ceilinglight", X + 6.1538, Y + 5.8462, 3.195, 0), ("door", X + 2.14, Y - .03, 0, -58), ("door", X + 3.86, Y - .03, 0, 180 + 12), ("lightbox_dead", X + 7.988, Y + 6.2, 1.62, 90)]

def xray_room():
    """6 x 6 m. The table, and a lead screen to stand behind"""
    X, Y = XRAY; o = room(X, Y, 6, 6, doors={("S", 1)}, seed=61, blood=("E", 1), drain=(2, 0), ceiling="ceiling_theatre")
    return o + [("xray_table", X + 4.05, Y + 3.25, 0, 90), ("booth", X + 1.85, Y + 4.93, 0, -90), ("lightbox", X + .95, Y + .012, 1.62, 0), ("lightbox_dead", X + .012, Y + 1.2, 1.62, -90), ("lightbox_dead", X + .012, Y + 2.2, 1.62, -90), ("cabinet", X + .42, Y + 3.1, 0, -88), ("trolley", X + 5.45, Y + .75, 0, 80), ("chair", X + .75, Y + 4.6, 0, -60),
                ("wheelchair", X + 2.55, Y + 1.55, 0, 40), ("iv", X + 5.3, Y + 4.9, 0, 0), ("curtain_torn", X + 4.6, Y + 5.55, 0, 4), ("debris_c", X + 2.9, Y + 3.3, 0, 60), ("debris_a", X + 5.1, Y + 2.0, 0, 210), ("ceilinglight", X + 1.8, Y + 4.5, 3.195, 0), ("ceilinglight", X + 4.2, Y + 1.5, 3.195, 0), ("services", X + 5.988, Y + 4.1, 1.45, 90),
                ("door", X + 2.14, Y - .03, 0, -14), ("door", X + 3.86, Y - .03, 0, 180 + 71)]

def tissue_bank():
    """6 x 6 m. Nitrogen tanks along two walls, jars along the third. They kept what they cut off you"""
    X, Y = BANK; o = room(X, Y, 6, 6, doors={("S", 1)}, seed=67, drain=(1, 1), ceiling=None); o.append(("ceiling_theatre", X + 6, Y + 6, 3.2, 180))
    o += [("dewar", X + .62 + .97 * k, Y + 5.45, 0, -90 + (4, -6, 3, 0, -8)[k]) for k in range(5) if k != 2] + [("dewar_open", X + 2.62, Y + 5.30, 0, -96), ("dewar", X + .56, Y + 3.55, 0, 5), ("dewar", X + .60, Y + 2.35, 0, -4)]
    return o + [("specimens", X + 5.985, Y + 1.15, 0, 90), ("specimens", X + 5.985, Y + 2.45, 0, 90), ("specimens", X + 5.985, Y + 3.75, 0, 90), ("bench", X + 3.2, Y + 3.25, 0, 180), ("chair", X + 3.3, Y + 2.2, 0, 150), ("trolley_empty", X + 4.6, Y + 1.0, 0, 30), ("cabinet", X + .42, Y + .9, 0, -92), ("debris_b", X + 1.7, Y + 1.5, 0, 0), ("debris_c", X + 4.7, Y + 4.7, 0, 90),
                ("ceilinglight", X + 4.2, Y + 1.5, 3.195, 0), ("ceilinglight", X + 1.8, Y + 4.5, 3.195, 0), ("board", X + 5.2, Y + .012, 1.6, 0), ("door", X + 2.14, Y - .03, 0, -80), ("door", X + 3.86, Y - .03, 0, 180 + 40)]

def washroom():
    """4 x 6 m. Two rows of basins with their backs to the walls, so the mirrors face each other. Two baths"""
    X, Y = WASH; o = room(X, Y, 4, 6, doors={("S", 0)}, seed=71, blood=("N", 0), drain=(1, 1), ceiling="ceiling_wash")
    for k, y in enumerate((1.35, 2.35, 3.35)): o += [("basin", X + .012, Y + y, 0, -90), ("silver_broken" if k == 1 else "silver", X + .010, Y + y, 1.50, -90), ("basin", X + 3.988, Y + y, 0, 90), ("silver", X + 3.990, Y + y, 1.50, 90)]
    return o + [("bath", X + 1.05, Y + 5.985, 0, 180), ("bath", X + 2.95, Y + 5.985, 0, 180), ("curtain_torn", X + 2.0, Y + 4.95, 0, 90), ("strip", X + .012, Y + 1.85, 2.10, -90), ("strip", X + 3.988, Y + 2.85, 2.10, 90), ("strip", X + 1.05, Y + 5.988, 2.10, 180), ("wheelchair", X + 2.75, Y + .75, 0, 160), ("debris_c", X + 2.1, Y + 3.0, 0, 0), ("ceilinglight", X + 2.2857, Y + 2.7, 3.195, 0),
                ("door", X + .14, Y - .03, 0, -66), ("door", X + 1.86, Y - .03, 0, 180 + 85), ("trolley_empty", X + 3.6, Y + 4.25, 0, 95)]

def lift_lobby():
    """6 x 6 m. The lift, with no power, and the stairs behind a gate"""
    X, Y = LIFT; o = room(X, Y, 6, 6, doors={("E", 0), ("S", 1)}, seed=73, blood=("W", 0), ceiling="ceiling_theatre", gaps={("N", 1), ("W", 1)})
    return o + [("lift", X + 4, Y + 6, 0, 180), ("stairgate", X, Y + 4, 0, -90), ("bed_bare", X + 2.7, Y + 4.55, 0, 82), ("wheelchair", X + 5.2, Y + 4.6, 0, 250), ("chairs", X + .42, Y + 1.0, 0, -90), ("trolley_empty", X + 5.5, Y + 2.75, 0, 88), ("speaker", X + 5.988, Y + 3.4, 2.5, 90), ("cabinet", X + 5.55, Y + 3.6, 0, 92),
                ("debris_a", X + 1.6, Y + 1.7, 0, 0), ("debris_b", X + 4.1, Y + 2.9, 0, 120), ("ceilinglight", X + 1.8, Y + 4.5, 3.195, 0), ("ceilinglight", X + 4.2, Y + 1.5, 3.195, 0), ("sign_ward", X + 3.0, Y + .012, 2.42, 0), ("door", X + 6.03, Y + .14, 0, 90 - 75), ("door", X + 6.03, Y + 1.86, 0, -90 + 20), ("lightbox_dead", X + 1.2, Y + 5.988, 1.62, 180)]

def floor_one(): return theatre() + scrub_room() + ward() + corridor() + cold_store() + back_corridor() + day_room() + xray_room() + tissue_bank() + washroom() + lift_lobby()

def back_decals():
    """something heavy went from the ring of chairs to the lift, and came back for more"""
    r = random.Random(9); o = []; X, Y = DAY; cx, cy = X + 2.5, Y + 5.75
    def drag(P, w=.44, L=1.35):
        for (a, b), (c, d) in zip(P, P[1:]):
            n = max(1, round(math.hypot(c - a, d - b) / 1.05)); [o.append(("Smear", a + (c - a) * (k + .5) / n, b + (d - b) * (k + .5) / n + r.uniform(-.06, .06), 0, "up", math.degrees(math.atan2(d - b, c - a)) + r.uniform(-9, 9), w, L)) for k in range(n)]
    o += [("Pool", cx, cy, 0, "up", 30, 1.9, 1.9), ("Pool", cx + .5, cy - .4, 0, "up", 130, 1.2, 1.2)] + [("Smear", cx + .8 * math.cos(a), cy + .8 * math.sin(a), 0, "up", math.degrees(a), .34, 1.1) for a in [k * math.pi / 3 + .35 for k in range(6)]]
    drag([(cx, cy), (X + 3.3, Y + 3.0), (X + 3.0, Y + .2), (X + 2.4, Y - 1.1), (X - 1.0, Y - 1.2), (LIFT[0] + 3.4, LIFT[1] + 4.6), (LIFT[0] + 3.0, LIFT[1] + 5.7)])
    X, Y = BACK; o += [("Spatter", X + 10.9, Y + .022, .9, 0, 0, 1.2, 1.2), ("Pool", X + 13.2, Y + 1.0, 0, "up", 70, 1.1, 1.1), ("Drops", X + 15.0, Y + .9, 0, "up", 0, .8, .8), ("Smear", X + 19.6, Y + 1.0, 0, "up", 12, .38, 1.5), ("Smear", X + 5.0, Y + .022, .95, 0, 6, .22, .9), ("Smear", X + 6.1, Y + .022, 1.02, 0, -4, .22, .9)]
    X, Y = XRAY; o += [("Pool", X + 3.6, Y + 2.2, 0, "up", 10, 1.0, 1.0), ("Drops", X + 3.0, Y + 1.1, 0, "up", 40, .8, .8), ("Smear", X + 1.0, Y + 3.9, 0, "up", 80, .36, 1.3)]
    X, Y = BANK; o += [("Drops", X + 3.4, Y + 1.6, 0, "up", 0, .9, .9), ("Pool", X + 2.9, Y + 4.5, 0, "up", 200, .9, .9), ("Smear", X + 4.9, Y + 3.0, 0, "up", 85, .34, 1.4)]
    X, Y = WASH; o += [("Pool", X + 1.1, Y + 3.9, 0, "up", 0, 1.2, 1.2), ("Smear", X + 1.0, Y + 2.7, 0, "up", 88, .38, 1.5), ("Smear", X + 1.0, Y + 1.3, 0, "up", 93, .36, 1.5), ("Drops", X + .9, Y + 2.35, 0, "up", 20, .6, .6), ("Spatter", X + 1.0, Y + 5.978, 1.1, 180, 0, 1.0, 1.0)] + [("BareFoot_%s" % "LR"[k % 2], X + 2.35 + (.10 if k % 2 else -.10), Y + .3 + .5 * k, 0, "up", 90, .115, .27) for k in range(9)]
    X, Y = LIFT; o += [("Pool", X + 3.0, Y + 5.55, 0, "up", 90, 1.4, 1.4), ("Spatter", X + .022, Y + 1.0, 1.2, -90, 0, 1.3, 1.3), ("Smear", X + 1.0, Y + 3.1, 0, "up", 150, .36, 1.4), ("Drops", X + 1.8, Y + 3.6, 0, "up", 0, .8, .8)]
    return o

def corridor_decals():
    """the same drag mark, back and forth, back and forth"""
    X, Y = CORRIDOR; o = [("Smear", X + .8 + 1.15 * k, Y + 1.0 + .28 * math.sin(k * 1.9), 0, "up", 90 + (-1) ** k * 9 + 90 * 0, .42, 1.6) for k in range(10)]
    return o + [("Pool", DROP[0] - .55, DROP[1] - .1, 0, "up", 40, .9, .9), ("Spatter", X + 5.55, Y + .022, .85, 0, 0, 1.0, 1.0), ("Smear", X + 2.6, Y + 1.988, .72, 180, 88, .30, 1.0), ("Drops", X + 4.4, Y + .7, 0, "up", 10, .6, .6)]

def cold_decals():
    X, Y = COLD; r = random.Random(5); o = [("Smear", X + 3 + 1.5 * math.cos(a), Y + 3 + .9 * math.sin(a), 0, "up", math.degrees(math.atan2(.9 * math.cos(a), -1.5 * math.sin(a))) + 90, .42, 1.5) for a in [k * math.pi / 4.5 + .2 for k in range(9)]]
    return o + [("Pool", X + 2.75, Y + 1.7, 0, "up", 15, 1.3, 1.3), ("Pool", X + 4.0, Y + 4.1, 0, "up", 80, 1.0, 1.0), ("Smear", X + .5, Y + 3.0, 0, "up", 90, .42, 1.6), ("Drops", X + 4.9, Y + 2.6, 0, "up", 0, .7, .7), ("Spatter", X + 5.978, Y + 2.9, .7, 90, 0, 1.2, 1.2)]

def scrub_decals():
    X, Y = SCRUB; return [("Smear", X + .35, Y + 1.05, 0, "up", 8, .40, .9), ("Drops", X + 1.4, Y + 1.15, 0, "up", 30, .7, .7), ("Smear", X + 2.35, Y + 1.2, 0, "up", -4, .34, 1.3), ("Smear", X + 3.6, Y + 1.0, 0, "up", -10, .36, 1.1), ("Drops", X + 2.05, Y + 3.2, 0, "up", 0, .6, .6), ("Smear", X + 3.99, Y + 2.35, 1.15, 90, -20, .20, .5)] + [("BareFoot_%s" % "LR"[k % 2], X + .25 + .52 * k, Y + (1.42 if k % 2 else 1.20) + .02 * k, 0, "up", 3 + 4 * (k % 2), .115, .27) for k in range(7)]

def ward_decals():
    X, Y = WARD; return [("Smear", X + .6, Y + 4.9, 0, "up", 14, .36, 1.3), ("Smear", X + 1.9, Y + 4.6, 0, "up", -28, .34, 1.4), ("Smear", X + 3.2, Y + 3.6, 0, "up", -46, .36, 1.5), ("Pool", X + 4.9, Y + 2.35, 0, "up", 100, 1.1, 1.1), ("Drops", X + 4.2, Y + 2.7, 0, "up", 45, .9, .9), ("Spatter", X + 5.0, Y + .022, 1.15, 0, 0, 1.2, 1.2), ("Pool", X + 7.95, Y + 5.6, 0, "up", 0, .7, .7), ("Smear", X + 9.99, Y + 4.7, 1.15, 90, 5, .24, .6)] + [("BareFoot_%s" % "LR"[k % 2], X + .1 + .56 * k, Y + (4.95 if k % 2 else 5.17), 0, "up", 0, .115, .27) for k in range(17)]

def theatre_decals():
    """(texture, x, y, z, facing, turn, width, length). facing 'up' or the wall's yaw. Old blood: it all came off the table, ran down one side
    and was dragged out through the doors. The bare footprints are newer: they start at the cut straps, and they aren't yours."""
    o = [("Pool", 3.22, 2.48, 0, "up", 20, .95, .95), ("Drops", 3.05, 2.30, 0, "up", 70, .8, .8), ("Spatter", 3.55, 2.25, 0, "up", 200, .7, .7)]
    P = [(3.62, 2.52), (4.35, 2.62), (5.10, 2.86), (5.85, 3.02)]
    for k in range(3): (a, b), (c, d) = P[k], P[k + 1]; o.append(("Smear", (a + c) / 2, (b + d) / 2, 0, "up", math.degrees(math.atan2(d - b, c - a)), .50 - .06 * k, 1.15 * math.hypot(c - a, d - b)))
    o += [("Smear", 5.99, 1.55, 1.10, 90, 12, .22, .55), ("Drops", 5.99, 1.62, .55, 90, 0, .35, .5)]
    x, y, h = 2.35, 2.12, 0.0                                              # barefoot, short steps, round the head of the table and out
    for k, (px, py) in enumerate([(2.20, 2.28), (2.42, 2.02), (2.98, 2.16), (3.42, 1.86), (3.98, 2.06), (4.42, 2.02), (4.92, 2.38), (5.40, 2.44), (5.78, 2.86)]):
        q = [(2.20, 2.28), (2.42, 2.02), (2.98, 2.16), (3.42, 1.86), (3.98, 2.06), (4.42, 2.02), (4.92, 2.38), (5.40, 2.44), (5.78, 2.86), (6.2, 3.0)][min(k + 2, 9)]
        o.append(("BareFoot_R" if k % 2 else "BareFoot_L", px, py, 0, "up", math.degrees(math.atan2(q[1] - py, q[0] - px)), .115, .27))
    return o
