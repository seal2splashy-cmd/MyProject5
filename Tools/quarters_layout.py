"""quarters_layout.py - what stands where in the quarters, in the plan's metres (x east, y north; yaw anticlockwise). quarters_plan.py has the rooms and doors.
Read by build_quarters_ue59.py and by the offline preview. "h:" in front of a name is one of the hospital's meshes (build_hospital_ue59.py, MESH)."""
import json, math, os, random
import quarters_plan as P
R_ = P.ROOMS
# the floor's own looks. slot: texture, metres it covers, tint, metal, rough, grime, runs, low dirt, rust, film colour, pits
F1, F2 = (.085, .070, .048), (.050, .041, .028)
LOOKS = dict(
    q_carpet=("Carpet", 1.6, (.62, .60, .56), 0, .95, .8, 0, 0, 0, F2, .9), q_paper_a=("Paper_A", .8, (.62, .60, .54), 0, .82, 1., 1.1, .5, 0, F1, .25), q_paper_b=("Paper_B", .6, (.62, .60, .54), 0, .82, 1., 1.1, .5, 0, F1, .25), q_wood=("Wood", 1.2, (.72, .66, .60), 0, .42, .8, .5, .5, 0, F2, .2), q_lino=("Lino", 1.2, (.72, .70, .64), 0, .30, 1., 0, 0, 0, F2, .15),
    q_pooltile=("PoolTile", 1.6, (.72, .74, .70), 0, .13, .8, .8, .6, 0, (.075, .080, .045), .1), q_poolfloor=("PoolFloor", 1.0, (.70, .70, .64), 0, .24, 1., .4, 0, 0, F2, .2), q_kitchentile=("KitchenTile", 1.2, (.72, .70, .62), 0, .16, .9, .9, .8, 0, (.11, .080, .040), .1), q_paving=("Paving", 2.0, (.55, .54, .50), 0, .80, .9, 0, 0, 0, F2, .9), q_brick=("Brick", 1.2, (.60, .55, .50), 0, .85, .8, .7, .5, 0, F2, .9),
    q_ceiling=("Ceiling", 1.2, (.72, .70, .62), 0, .95, 1., .3, 0, 0, (.12, .085, .045), .6), q_turf=("Turf", .8, (.7, .7, .7), 0, .95, .5, 0, 0, 0, F2, .9), q_velvet=("Velvet", 1.0, (.60, .55, .55), 0, .90, .7, .2, .4, 0, F2, .4),
    q_concrete=(None, 1, (.20, .195, .175), 0, .85, 1., 1., .6, 0, F2, .9), q_plaster=(None, 1, (.42, .39, .30), 0, .88, 1., 1.1, .5, 0, F1, .7), q_green=(None, 1, (.075, .115, .070), 0, .45, 1., .8, .5, 1, F1, .3), q_boards=(None, 1, (.115, .070, .040), 0, .85, 1., .6, .3, 0, F2, .9), q_black=(None, 1, (.020, .018, .017), 0, .8, .6, .2, 0, 0, F2, .4),
    q_coping=(None, 1, (.46, .43, .35), 0, .55, 1., .7, .4, 0, F1, .5), q_trim=(None, 1, (.105, .052, .028), 0, .38, .8, .4, .4, 0, F2, .15), q_orange=(None, 1, (.36, .115, .022), 0, .40, .8, .5, .3, 0, F2, .15), q_cream=(None, 1, (.48, .42, .29), 0, .40, .9, .6, .4, 0, F1, .15), q_brown=(None, 1, (.105, .055, .030), 0, .75, .8, .4, .3, 0, F2, .5),
    q_quilt=("Carpet", 1.1, (.70, .62, .45), 0, .95, .8, .3, 0, 0, F1, .7), q_iron=(None, 1, (.035, .040, .036), .3, .5, .7, .4, .5, 1, F2, .5), q_leaf=(None, 1, (.045, .105, .030), 0, .42, 1., .2, 0, 0, F1, .1), q_wax=(None, 1, (.50, .43, .28), 0, .35, .4, .3, 0, 0, F2, .1), q_white=(None, 1, (.62, .60, .54), 0, .7, 1., .8, .3, 0, F1, .2))
# pictures and things that glow: texture, glow (nits), paint, rough, tint
PICTURES = dict(q_signs=("Signs", 0, .75, .5, (1, 1, 1)), q_sky=("Sky", 17., .5, .85, (1, .97, .90)), q_mural_a=("Mural_A", 0, .8, .8, (1, 1, 1)), q_mural_b=("Mural_B", 0, .8, .8, (1, 1, 1)), q_mural_c=("Mural_C", 0, .8, .8, (1, 1, 1)), q_screen=("Screen", 60., 0, .12, (1, 1, 1)),
                q_globe=(None, 900., .6, .3, (1, .76, .46)), q_window=("Windows", 46., .10, .16, (1, 1, 1)), q_blind=(None, 26., .6, .8, (1, .66, .30)), q_shade=(None, 60., .6, .8, (1, .60, .28)), q_flame=(None, 900., 0, .5, (1, .48, .12)))
NOT_NANITE = ("Street_S_Glass", "Street_N_Glass", "Bedside")

def wall(room, side, at, off=0.):
    """a point on a room's wall and the yaw of something with its back to it. at: metres in the plan, along the wall"""
    x, y, w, d = R_[room][:4]; t = .062 + off
    return dict(s=(at, y + t, 0), n=(at, y + d - t, 180), w=(x + t, at, -90), e=(x + w - t, at, 90))[side]
def front(sx, sy): return sx, sy

def props():
    o = []; r = random.Random(19)
    def a(n, x, y, z=0., yaw=0., tag=None): o.append((n, x, y, z, yaw, tag))
    def w(n, room, side, at, z=0., off=0., turn=0., tag=None): x, y, q = wall(room, side, at, off); a(n, x, y, z, q + turn, tag)
    for q, (x, y, *_) in R_.items(): a("Room_" + q, x, y)
    a("Street_S", 18, 34, tag="Day"); a("Street_N", 18, 34, tag="Day"); a("Street_S_Glass", 18, 34); a("Street_N_Glass", 18, 34); a("Numbers", 0, 0)
    for k in range(8): a("Sky_%d" % (k % 3), 18 + 8 * k, 34, tag="Day")
    a("Mural_A", 18.06, 40, 3.38, -90); a("Mural_B", 81.94, 40, 3.38, 90)
    for k in range(9): a("LampPost", 21.8 + 7.1 * k, 37.4 if k % 2 else 42.6, 0, 90, "Day")
    for k in range(8):
        x = 25.4 + 7.1 * k; a("StreetBench", x, 42.4 if k % 2 else 37.6, 0, 180 * (k % 2) if False else (180 if k % 2 == 0 else 0)); a("PlasticPalm", x + 1.7, 42.4 if k % 2 else 37.6, 0, 70 * k)
        if k % 2: a("Bin", x - 1.4, 42.4 if k % 2 else 37.6)
    a("h:speaker", 18.06, 36.0, 3.0, -90); a("h:speaker", 81.94, 44.2, 3.0, 90)
    # arrivals
    a("h:lift", 6.062, 41., 0, -90); w("Notice_6", "arrival", "w", 42.6, 1.6); w("Notice_1", "arrival", "s", 9.2, 1.6); w("Notice_7", "arrival", "s", 13.6, 1.6); w("Desk", "arrival", "n", 11., 0, 1.3, 180); a("h:chair", 11.0, 43.2, 0, 8); w("FilingCabinet", "arrival", "n", 13.2); [w("Armchair", "arrival", "s", x, 0, .45) for x in (8.6, 10.0, 12.6)]; a("PlasticPalm", 16.8, 43.2, 0, 20); a("PlasticPalm", 16.8, 36.8, 0, 200)
    for x in (9., 15.): a("h:ceilinglight", x, 40, 3.195, 0, "Day")
    # departures
    a("h:lift", 95.938, 39., 0, 90); w("Notice_1", "departure", "e", 42.2, 1.6); w("Notice_4", "departure", "e", 37.8, 1.6); a("PlasticPalm", 95.1, 44.9); a("PlasticPalm", 95.1, 35.0, 0, 90); w("h:chairs", "departure", "n", 88.); w("h:chairs", "departure", "s", 92.6); [a("h:ceilinglight", x, 40, 3.995, 0, "Day") for x in (85.6, 90.)]
    # corridors: sconces between the doors, and what's been left out
    for hall in ("dorm_a", "dorm_b", "dorm_c", "dorm_d"):
        x, y, ww, d = R_[hall][:4]
        for k in range(int(ww / 4) + 1):
            for side in "sn":
                if (k + (side == "n")) % 2 == 0 and x + .8 < x + 4 * k < x + ww - .3: w("Sconce", hall, side, x + 4 * k, 1.72, tag="Day")
        if hall != "dorm_b": a("LaundryTrolley", x + ww * (.30 if hall == "dorm_a" else .68), y + 1.45, 0, 4)
        if hall != "dorm_d": a("Boxes", x + (.46 if x < 10 else ww - .46), y + 1., 0, 91)            # (across the end: there's a door each side)
    for k, y in enumerate((48.5, 56.0, 59.9, 68.5)): w("Sconce", "link", "we"[k % 2], y, 1.72, tag="Day")
    w("Notice_0", "link", "w", 50.2, 1.6); w("Notice_3", "link", "e", 62.6, 1.6); a("VentGrille", 18.75, 58.2, 0, 24)
    # bedrooms
    n = 0
    for row in range(1, 5):
        for k in range(1, 8):
            n += 1; q = "bed_%d%d" % (row, k); x, y = R_[q][:2]; up = row % 2 == 1; far, near = ("s", "n") if up else ("n", "s"); sg = 1 if up else -1; yf = y if up else y + 4; yn = y + 4 if up else y; s = random.Random(n * 7)
            slept = lambda: "Bed_Slept" if s.random() < .55 else "Bed_Made"
            if n == 19: w("Bed_Made", q, far, x + .62)
            else: w(slept(), q, far, x + .62); w(slept(), q, far, x + 3.38)
            lit = n in LAMPS; w("Bedside", q, far, x + 1.36 if n != 19 else x + 1.36, tag="Day" if lit else "Dead"); door_low = k % 2 == 1; wx = "e" if door_low else "w"; w("Wardrobe_Ajar" if n in (9, 14, 24) else "Wardrobe", q, wx, yn - sg * .72)
            if s.random() < .5: a("Armchair", x + (3.42 if not door_low else .58), yn - sg * 1.32, 0, (180 if up else 0) + s.uniform(-22, 22))
            over = s.uniform(0, 360) if s.random() < .35 else None; box = s.random() < .4
            if box: a("Boxes", x + 2.0 + s.uniform(-.2, .2), yf + sg * 2.66, 0, s.uniform(-20, 20))
            if over is not None: a("h:chair_down", x + 2.05, yf + sg * (1.1 if box else 2.8), 0, over)
    # canteen: one table's gone
    for i in range(5):
        for j in range(3):
            if (i, j) != (2, 1): a("CanteenTable_Laid" if (i * 3 + j * 5) % 4 else "CanteenTable", 39.6 + 4.2 * i, 48.9 + 4.3 * j, 0, r.uniform(-2, 2))
            a("Pendant", 39.6 + 4.2 * i, 48.9 + 4.3 * j, 4.6, 0, "Day" if (i + j) % 2 == 0 else "Dead")
    [a("Counter", 45.2 + 2.02 * k, 63.2, 0, 180) for k in range(5)]; w("Notice_3", "canteen", "w", 52., 1.8); w("Notice_1", "canteen", "e", 58., 1.8); w("Notice_4", "canteen", "s", 41., 1.8); w("h:speaker", "canteen", "w", 56., 3.2); a("Bin", 37., 47.); a("h:chair_down", 48.6, 55.3, 0, 60)
    # kitchen, cold, the back way
    [w("Range", "kitchen", "n", x) for x in (39.2, 41.25, 43.3)]; [a("WorkTable", x, y, 0, yaw) for x, y, yaw in ((40.5, 70., 0), (43.4, 70., 2), (47.4, 67.6, 90))]; w("h:sink", "kitchen", "w", 71.); w("PantryShelves", "kitchen", "s", 47.5); a("HookRail", 48.9, 71.2, 3.2, 0); [a("h:ceilinglight", x, y, 3.195, 0, t) for x, y, t in ((41., 69., "Day"), (47.4, 69., "Dead"))]
    [w("PantryShelves", "pantry", "s", x) for x in (54.2, 56.2, 58.2)]; [w("PantryShelves", "pantry", "n", x) for x in (53.4, 55.4)]; [a("HookRail", 56., y, 3.0, 0) for y in (67.6, 69.4, 71.2)]; a("h:ceilinglight", 54.5, 68.5, 2.995, 0, "Bad_Pantry")
    a("Boxes", 34.1, 65.68, 0, 2); a("Boxes", 63.2, 69.2, 0, -80); a("Boxes", 62.9, 66.7, 0, 100)
    # dance hall
    [w("MirrorWall", "dance", "n", x) for x in (69.6, 71.6, 73.6, 75.6, 77.6, 79.6, 81.6)]; a("MirrorOnWheels", 73.5, 52., 0, 24); a("MirrorOnWheels", 78.6, 56.5, 0, 205); a("MirrorBall", 74., 55., 5.0, 0); [a("h:chair", 65. + 1.2 * k, 47.1 if 65. + 1.2 * k < 70 else 47.1, 0, r.uniform(-14, 14)) for k in range(4)]; [w("h:chair", "dance", "e", 48. + 1.3 * k, 0, .5, r.uniform(-20, 20)) for k in range(9) if k != 5]; a("h:chair_down", 80.8, 53.6, 0, 40)
    w("Notice_4", "dance", "w", 50., 1.8); w("h:speaker", "dance", "w", 60., 3.2); a("Boxes", 65., 62.6, 0, 60)
    [w("DressingTable", "dressing", "n", x, tag="Day" if x == 70. else "Dead") for x in (66., 68., 70., 72.)]; [a("h:chair", x, 70.7, 0, 180 + r.uniform(-25, 25)) for x in (66., 68., 70.2)]; [w("Wardrobe_Ajar", "dressing", "e", y) for y in (66., 67.3, 68.6)]; w("Wardrobe", "dressing", "s", 71.); a("Boxes", 74., 71., 0, 0)
    # changing, baths
    [w("Lockers", "changing", "s", 18.9 + 1.22 * k) for k in range(5)]; [w("Lockers", "changing", "s", 28.2 + 1.22 * k) for k in range(3)]; [w("HookBench", "changing", "n", x) for x in (19.4, 27.4, 29.8)]; w("HookBench", "changing", "w", 30.); [a("HookBench", 21.5 + 2.02 * k, 30.0 + (.02 if t else 0), 0, t) for k in range(2) for t in (0, 180)] if False else None; [w("Lockers", "changing", "e", 28.2 + 1.22 * k) for k in range(4)]; [a("h:ceilinglight", x, 30, 2.795, 0, t) for x, t in ((21.4, "Day"), (28., "Bad_Changing"))]; w("Notice_2", "changing", "n", 24.8, 1.6)
    a("PoolLadder", 11.4, 9.98); a("PoolLadder", 11.4, 22.02, 0, 180); a("PoolLadder", 20., 22.02, 0, 180); a("LifeguardChair", 15.6, 23.7, 0, 180); a("Mural_C", 4.062, 16., 2.55, -90); w("Notice_2", "pool", "e", 20., 1.7); w("h:speaker", "pool", "e", 23., 3.4); a("h:chair_down", 21., 8., 0, 30); [w("HookBench", "pool", "s", x) for x in (14.1, 18.1)]
    # plant, laundry
    a("Boiler", 38.6, 8.6, 0, 0); a("Boiler", 38.6, 12.0, 0, 180); a("DrainPipe", 32.062, 17.2, 0, -90); w("PantryShelves", "plant", "e", 17.); a("WorkTable", 42.9, 15.2, 0, 90); a("h:ceilinglight", 36., 15.5, 3.995, 0, "Bad_Plant"); a("Boxes", 34.2, 6.8, 0, 10)
    [w("Washer", "laundry", "e", 21.4 + 1.15 * k) for k in range(8)]; [a("Press", 38.6 + 2.7 * k, 28.6, 0, 0) for k in range(3)]; [a("Press", 38.6 + 2.7 * k, 25.2, 0, 180) for k in range(3)]; [a("LaundryTrolley", *q) for q in ((47.8, 23., 0, 70), (48.6, 29.4, 0, 10), (37.4, 31.8, 0, 100), (43.2, 21.4, 0, 4))]; [a("h:ceilinglight", x, y, 3.995, 0, t) for x, y, t in ((40., 27., "Day"), (47., 27., "Day"), (47., 22.4, "Dead"))]; w("Notice_5", "laundry", "w", 27., 1.7)
    # pictures and games
    a("PictureScreen", 54.062, 27., 0, -90)
    for k in range(4): [a("CinemaSeats", 58.6 + 1.25 * k, y, 0, 90) for y in (23.0, 25.4, 28.6, 31.0) if not (k == 3 and y == 31.0)]
    [a("Arcade_On" if y == 27.4 else "Arcade_Off", 71.93, y, 0, 90) for y in (22.0, 23.0, 24.0, 27.4, 29.5, 30.5, 31.5)]; w("Notice_4", "cinema", "s", 60., 1.8); a("h:chair_down", 69.7, 27.2, 0, 200)
    # staff room, chapel, offices
    w("h:television", "common", "w", 14., 1.9); [a("Armchair", x, y, 0, yaw) for x, y, yaw in ((57.6, 12.4, 70), (57.9, 14.2, 95), (57.4, 16., 120))]; a("h:low_table", 56.2, 14.2, 0, 84); [a("h:chair", *q) for q in ((63.4, 12.0, 0, 10), (65., 12.1, 0, -8), (64.2, 14.1, 0, 186))]; a("CanteenTable", 64.2, 13.1, 0, 0) if False else a("WorkTable", 64.2, 13.0, 0, 0); w("Lockers", "common", "s", 60.); w("Lockers", "common", "s", 61.25); w("Notice_7", "common", "n", 60., 1.6); [a("h:ceilinglight", x, 14, 3.195, 0, t) for x, t in ((58.6, "Day"), (67., "Bad_Common"))]
    [a("Pew", x, y, 0, -90) for x in (75.2, 76.6, 78.0, 79.4, 80.8) for y in (11.9, 18.2) if not (x == 75.2 and y == 11.9)]; a("CarvedGuest", 84.9, 15., 0, 90); [a("Candles", *q) for q in ((83.9, 14.2, 0, 0), (83.9, 15.9, 0, 90), (84.9, 13.4, 0, 30), (84.8, 16.7, 0, 200), (83.3, 15.1, 0, 70), (75.4, 15., 0, 10))]; a("Register", 73.9, 14.3, 0, -90); [a("Candles", *q) for q in ((77.3, 8.6, 0, 50), (80.2, 8.7, 0, 160), (77.0, 21.3, 0, 20), (80.4, 21.4, 0, 250), (73.3, 14.5, 0, 110))]
    [a("Desk", *q) for q in ((77.4, 28.6, 0, 90), (80.6, 28.8, 0, -90))]; [w("FilingCabinet", "office", "e", 29.2 + .49 * k) for k in range(8)]; [w("FilingCabinet", "office", "w", 24. + .49 * k) for k in range(9)]; [a("h:chair", *q) for q in ((76.5, 28.5, 0, -80), (81.6, 28.9, 0, 100))]; a("h:ceilinglight", 79., 27., 2.995, 0, "Day"); w("Boxes", "office", "n", 81.5, 0, .4)
    a("TannoyConsole", 95.93, 28., 0, 90); a("h:chair", 94.3, 28.1, 0, -86); a("Desk", 87., 32.7, 0, 180); [w("FilingCabinet", "tannoy", "s", 85. + .5 * k) for k in range(5)]; a("h:ceilinglight", 90., 28., 2.995, 0, "Bad_Tannoy"); w("h:speaker", "tannoy", "n", 86., 2.4)
    # washrooms
    [w("Cubicle_Open" if k in (2, 5) else "Cubicle", "washrooms", "n", 13.2 + 1.03 * k) for k in range(8)]
    for k in range(4): x = 13.0 + 1.1 * k; w("h:basin", "washrooms", "s", x); w("h:silver" if k != 2 else "h:silver_broken", "washrooms", "s", x, 1.5)
    for k in range(3): x = 22.6 + 1.1 * k; w("h:basin", "washrooms", "s", x); w("h:silver", "washrooms", "s", x, 1.5)
    [w("Lockers", "washrooms", "e", y) for y in (74., 75.25)]; w("Notice_2", "washrooms", "w", 76., 1.6); [a("h:ceilinglight", x, 75.6, 2.795, 0, t) for x, t in ((16., "Day"), (24., "Bad_Wash"))]
    import furnish; o += furnish.more("quarters")
    return [q for q in o if q]
LAMPS = (1, 3, 6, 8, 11, 13, 16, 19, 20, 22, 25, 27)                 # the bedrooms with a lamp still on

def lights():
    """kind, x, y, z, lumens, kelvin or colour, reach m, tag, extra. Rects look straight down unless aim is given. Day goes out at lights out, Night comes on, Bad_ is dying, Always is"""
    o = []; W, D_ = (1.0, .74, .42), None
    for k in range(8): o.append(("rect", 22. + 8 * k, 40., 5.25, 7600., 5600, 14., "Day", dict(w=6., h=7.)))
    for k in range(9): [o.append(("point", 21.8 + 7.1 * k, (37.4 if k % 2 else 42.6) + s * .42, 2.62, 560., 2700, 9., "Day", dict(r=14.))) for s in (-1, 1)]
    for n, x, y, z, yaw, tag in props():
        f = (math.cos(math.radians(yaw + 90)), math.sin(math.radians(yaw + 90)))
        if tag in (None, "Dead"): continue
        if n == "h:ceilinglight": big = z > 3.9; o.append(("rect", x, y, z - .08, 4000. if big else 2300., 5200, 13. if big else 9.5, tag, dict(w=1.1, h=.5)))
        elif n == "Sconce": o.append(("point", x + f[0] * .12, y + f[1] * .12, z + .10, 460., 2700, 7.5, tag, dict(r=4.)))
        elif n == "Pendant": o.append(("spot", x, y, z - 1.0, 3800., 2900, 8.5, tag, dict(cone=64., aim=(x, y, 0))))
        elif n == "Bedside": c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)); o.append(("point", x - .08 * c - .2 * s, y - .08 * s + .2 * c, .84, 340., 2600, 6.5, tag, dict(r=6.)))
        elif n == "DressingTable": o.append(("rect", x + f[0] * .14, y + f[1] * .14, 1.4, 700., 2700, 9., tag, dict(w=1.1, h=.8, aim=(x + f[0], y + f[1], 1.2))))
    o += [("rect", x, 16., 4.9, 2900., 5600, 15., t, dict(w=.4, h=5.)) for x, t in ((10., "Day"), (18., "Day"), (26., "Bad_Pool"))]
    o += [("rect", 9.2, y, -1.5, 620., (.25, .85, .75), 13., "Day", dict(w=.8, h=.4, aim=(20., y, -1.7))) for y in (13., 19.)]
    o += [("spot", 74., 62.6, 4.05, 7000., (1., .35, .22), 18., "Day", dict(cone=26., aim=(74., 55., 3.9))), ("spot", 66., 48., 4.1, 7000., (.95, .62, .36), 20., "Day", dict(cone=40., aim=(75., 56., 0.))), ("spot", 82., 48., 4.1, 4500., (.55, .60, 1.), 20., "Day", dict(cone=36., aim=(72., 57., 0.)))]
    o += [("rect", x, 55., 4.4, 3000., 2900, 15., "Day", dict(w=1.6, h=1.6)) for x in (69., 79.)]
    o += [("spot", 71.4, 27., 3.5, 5200., (.80, .92, 1.), 22., "Day", dict(cone=13., aim=(54.1, 27., 2.15)))]          # the projector's running. There's no film in it
    o += [("rect", 55.4, 27., 2.4, 1200., 6800, 16., "Day", dict(w=6., h=2.6, aim=(66., 27., 1.)))]
    o += [("rect", 71.35, 27.4, 1.32, 42., (.25, 1., .62), 5., "Always", dict(w=.5, h=.36, aim=(69., 27.4, 1.2)))]
    o += [("point", x, y, .55, l, 1850, 7., "Always", dict(r=9., flicker=1)) for x, y, l in ((83.7, 14.3, 260.), (83.7, 15.9, 260.), (75.4, 15., 90.), (77.3, 8.75, 170.), (80.2, 8.85, 170.), (77.0, 21.15, 170.), (80.4, 21.25, 170.))]
    o += [("rect", 57.0 - .9, 14., 1.9, 26., (.45, .62, 1.), 6., "Always", dict(w=.5, h=.4, aim=(60., 14., 1.)))]
    o += [("spot", 10.60, 42.74, 1.17, 210., 2700, 4., "Always", dict(cone=62., aim=(10.66, 42.52, .76)))]                      # the lamp on the desk in arrivals: that's where your card is
    # when it's out: exits, and not many
    red = (1., .06, .03); o += [("point", x, y, z, 30., red, 7., "Night", dict(r=5.)) for x, y, z in ((18.7, 40., 3.2), (81.3, 40., 3.0), (48., 45., 3.0), (48., 47., 3.2), (19., 47., 2.4), (19., 58., 2.4), (19., 71., 2.4), (72., 47.2, 2.6), (24., 33., 2.6), (26.2, 25.3, 2.8), (12., 25., 4.4), (45.4, 33.3, 3.), (61.4, 33.3, 3.), (76.6, 33.3, 2.7), (40., 74.6 - 1.2, 2.9), (86., 40., 3.), (10., 40., 3.), (4., 53., 2.3), (30.6, 53., 2.3), (4., 65., 2.3), (30.6, 65., 2.3))]
    return o

def doors():
    """x, y, turn (0: the wall runs east-west), width, height, two leaves"""
    o = []
    import quarters_rooms_heights as H
    for d in P.DOORS:
        if d[2] > 2 or d[2] == .6: continue
        x0, y0, x1, y1 = P.hole(d); o.append((d[0], d[1], (x0 + x1) / 2, (y0 + y1) / 2, 0 if y0 == y1 else 90, d[2], H.door_height(d), d[2] > 1))
    return o
LIFT_IN, LIFT_OUT, START = (6.06, 40.), (95.94, 40.), (5.0, 40.)
CLOCKS = dict(bath=(9.012, 16., -1.35, -90), dinner=(43.6, 63.92, 1.35, 180), bed=(20.75, 60.062, 1.35, 0))        # bath: on the end wall, under two and a half metres of water
VALVE = (32.062 + .62, 17.2, 1.10, -90); WATER_TOP = -.16
CARD = (10.72, 42.46, .775)
# the chapel: which way they're sitting and where. All of them look at the altar (east)
HOODED = [("SIT", 78.0, 12.45), ("HUNCH", 79.4, 17.65), ("SIT", 80.8, 11.45), ("HUNCH", 76.6, 18.65), ("KNEEL", 82.0, 15.5)]
HOODED_SPARE = [(76.6, 12.4), (75.2, 17.7), (78.0, 18.6), (79.4, 11.6), (80.8, 17.7)]; CHAPEL = (78.4, 15.0); CHAPEL_GIFTS = (81.7, 13.9)
RESIDENTS = [(4.2, 53., 90), (13., 65., -90), (26., 53., 180), (19., 60., 0), (45., 55.6, 30), (55., 51., 200), (30., 40., 90), (60., 39.4, -90), (74.4, 59., 10), (64., 16., 0), (79., 25., 180), (46., 23., 90)]
# the ones who don't keep the hours (AHTenants.h)
LODGER, HAT_MAN = (26., 50.), (50., 41.)                                    # the lodger takes the nearest wardrobe that isn't shut
DROWNED = (13., 16., -1.35, 0)
CUBICLES = (13.2 + 1.03 * 2, 13.2 + 1.03 * 5); RED_BLUE = (16.80, 77.72, -90)
PAPERS = [(k, x + dx, 80. - dy, z) for x in CUBICLES for k, dx, dy, z in (("RED", .40, .62, .72), ("BLUE", .40, .84, .72), ("CHAIN", -.19, .16, 1.03))]
TABLE = (48.0, 53.2, 0)                                                     # where one of the tables should be
KNOCKERS = [(4., 59., 16.5, 59., 0), (30.8, 59., 21.2, 59., 180), (14.5, 59.35, 3.2, 59.35, 180)]
DINNER = (43.75, 53.02, .775, 30)
# things to hit with: a floor's got what it would have. What you find goes up with you (AHMemory.h)
WINDOWS = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "quarters_windows.json")))          # the lit ones over the shops: x, y, z, which way they look. Written by build_quarters_blender.py
PICKUPS = [("CROWBAR", 42.95, 14.72, .902, 86), ("FIRE_AXE", 47.4, 67.6, .902, 84), ("GUN", 80.55, 28.42, .762, 35), ("MAGAZINE", 11.6, 42.3, .762, 20), ("BANDAGE", 19.3, 30.1, 0, 0), ("TIN", 55.1, 64.35, .64, 0), ("TIN", 57.3, 64.35, 1.11, 0), ("TIN", 47.2, 64.3, .64, 0), ("ORGAN", 43.2, 70.1, .902, 30), ("BLOOD_BAG", 57., 72.6, 0, 0), ("MAGAZINE", 77.4, 28.9, .762, 0), ("MAGAZINE", 64.4, 13.1, .902, 50), ("BANDAGE", 15.2, 72.4, .85, 0), ("BATTERY", 86.8, 32.6, .762, 0), ("BATTERY", 42.9, 15.4, .902, 0),
           ("MAGAZINE", 25.4, 50.6, 0, 0), ("TIN", 7.2, 57., 0, 0), ("BANDAGE", 12.1, 67.6, 0, 0), ("BLOOD_BAG", 29.5, 61., 0, 0), ("TIN", 70.1, 71.6, .757, 0), ("MAGAZINE", 82.3, 47.4, 0, 0), ("BANDAGE", 79.6, 11., .47, 0), ("BATTERY", 18.8, 59.3, 0, 0), ("TIN", 38.6, 23.1, 0, 0), ("BANDAGE", 95.0, 36.4, 0, 0)]
