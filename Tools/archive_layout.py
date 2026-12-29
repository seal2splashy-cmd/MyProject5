"""archive_layout.py - what stands where in the archive, in the plan's metres (x east, y north; yaw anticlockwise). Read by build_archive_ue59.py and the offline preview.
"h:" the hospital's meshes, "q:" the quarters', "f:" the farm's."""
import math, random
import archive_plan as P
R_ = P.ROOMS
F1, F2 = (.075, .066, .050), (.045, .038, .030)
# slot: texture, metres it covers, tint, metal, rough, grime, runs, low dirt, rust, film colour, pits
LOOKS = dict(
    a_shutter=("Shutter", 2.4, (.40, .40, .39), 0, .86, 1., 1.2, .7, 0, F1, .6), a_terrazzo=("Terrazzo", 1.2, (.60, .60, .57), 0, .20, 1., 0, 0, 0, F2, .15), a_tile=("Tile", .9, (.80, .84, .80), 0, .11, .9, .7, .7, 0, F1, .1), a_tread=("Tread", .3, (.60, .60, .60), .8, .42, 1., 0, 0, 1, F2, .3),
    a_bark=("Bark", 1.0, (.62, .60, .58), 0, .95, .4, .2, .3, 0, F2, .9), a_litter=("Litter", 1.5, (.75, .74, .72), 0, .92, .2, 0, 0, 0, F2, .9), a_road=("Road", 3.0, (.62, .62, .62), 0, .55, .3, 0, 0, 0, F2, .9), a_verge=("Verge", 1.5, (.70, .72, .66), 0, .95, .2, 0, 0, 0, F2, .8),
    a_vault=(None, 1, (.105, .130, .112), 0, .40, 1., .9, .5, 1, F1, .35), a_leather=(None, 1, (.020, .058, .040), 0, .45, .7, .1, 0, 0, F1, .5), a_stone=(None, 1, (.085, .082, .072), 0, .92, .7, .3, .3, 0, F2, .9), a_foam=(None, 1, (.050, .050, .056), 0, .98, .5, .1, .2, 0, F1, .8),
    a_dead=(None, 1, (.185, .098, .040), 0, .9, .2, 0, 0, 0, F2, .3), a_grass=(None, 1, (.125, .120, .055), 0, .85, .2, 0, 0, 0, F2, .3), a_rag=(None, 1, (.20, .155, .105), 0, .95, 1., .6, .3, 0, F1, .5))
# texture, glow (nits), how much of it's paint, rough, tint
PICTURES = dict(a_digits=("Digits", 0, .8, .4, (1, 1, 1)), a_cards=("Cards", 0, .8, .8, (1, 1, 1)), a_board=("Board", 0, .8, .35, (1, 1, 1)), a_labels=("Labels", 0, .8, .8, (1, 1, 1)), a_files=("Files", 0, .75, .7, (1, 1, 1)), a_signs=("Signs", 0, .8, .4, (1, 1, 1)), a_dial=("Dial", 1.2, .8, .2, (1, .96, .86)),
                a_window=("Window", 11., .6, .8, (1, .92, .80)), a_sky_lane=("Cloth_Lane", 1.6, .9, .95, (1, .86, .60)), a_sky_wood=("Cloth_Wood", 2.2, .9, .95, (1, .90, .72)), a_port=(None, 26., .4, .3, (1, .10, .04)), a_bulb=(None, 900., .4, .4, (1, .80, .55)), a_lampon=(None, 12., .5, .3, (.35, 1, .45)), a_shade=(None, 26., .5, .25, (.10, .62, .28)),
                a_moon=(None, 70., .5, .8, (.72, .84, 1)), a_ember=(None, 90., .2, .8, (1, .22, .03)), a_flame=(None, 900., 0, .5, (1, .52, .16)))
TWO_SIDED = ("a_dead", "a_grass", "a_rag", "a_sky_lane", "a_sky_wood")
NOT_NANITE = ("Lantern",)
# the vaults that are open, and whose: room -> number
OWN = dict(lane=9, farmhouse=31, wood=17, theatre=5, cage=40, platform=0)
CARDS = dict(lane=0, farmhouse=1, wood=2, theatre=3, cage=4)

def wall(room, side, at, off=0.):
    x, y, w, d = R_[room][:4]; t = .062 + off
    return dict(s=(at, y + t, 0), n=(at, y + d - t, 180), w=(x + t, at, -90), e=(x + w - t, at, 90))[side]
def middle(a, b):
    for d in P.DOORS:
        if set(d[:2]) == {a, b}: q = P.hole(d); return (q[0] + q[2]) / 2, (q[1] + q[3]) / 2

def vault_spots():
    """every vault door in the stack: number, x (from the hall's corner), on the south wall?, z, is it one of the open ones"""
    own = {}
    for r, n in OWN.items(): x, y = middle("stack", r); own[(round(x - 24, 2), y == 30)] = n
    left = [n for n in range(1, 121) if n not in OWN.values()]; o = []
    for lv in range(3):
        for s in (True, False):
            for k in range(20):
                x = 1.5 + 3 * k
                if lv == 0 and (x, s) in own: o.append((own[(x, s)], x, s, 0., own[(x, s)] != 0)); continue
                if lv == 0 and s and abs(x - 25.5) < .1: continue                        # the guards' way in
                o.append((left.pop(0), x, s, 4. * lv, False))
    return o

WALLS = [(.08, 9., 15.92, 9., [(4.4, 1.), (9.9, 1.), (14., .95)]), (7.5, 9., 7.5, 21.92, [(9.6, 1.)]), (12., 9., 12., 21.92, [(8.2, .95)])]      # the farmhouse's, in its own metres

def _trees():
    r = random.Random(17); o = []; a, b = middle("stack", "wood"), middle("wood", "back_n")
    def way(x, y): t = min(max((y - 42) / 22, 0), 1); return abs(x - (a[0] + (b[0] - a[0]) * t + 2.6 * math.sin(t * math.pi * 2)))
    for _ in range(4000):
        x, y = r.uniform(61.2, 82.8), r.uniform(43.3, 62.7)
        if way(x, y) < 1.25 or math.hypot(x - a[0], y - a[1]) < 3.4 or math.hypot(x - b[0], y - b[1]) < 2.4 or any(math.hypot(x - q[0], y - q[1]) < 1.75 for q in o) or (abs(x - 66.5) < 2.6 and abs(y - 53.) < 1.): continue
        o.append((x, y, r.uniform(0, 360), r.choice(("Tree_0", "Tree_1", "Tree_2", "Tree_2", "Tree_3"))))
        if len(o) >= 66: break
    for i in (9, 27, 44): o[i] = (*o[i][:2], r.uniform(0, 360), "Tree_Horn")
    return o
TREES = _trees()

def _in_the_way(n, x, y, z):
    if z > 1.6 or n.startswith(("Room", "Sign", "h:ceil", "h:speak", "h:lift", "Vault", "Gantry", "Bridge", "Lane", "Wood", "Cloth", "Farm", "Numbers", "Cage", "Tree", "Bracken", "Shut", "DoorCard", "Cards", "Wedges", "BigLamp", "Crane", "Scale", "Needle", "h:lamp")): return False
    for d in P.OPEN:
        x0, y0, x1, y1 = P.hole(d); cx, cy = (x0 + x1) / 2, (y0 + y1) / 2; hx, hy = ((x1 - x0) / 2 + .5, 1.3) if y0 == y1 else (1.3, (y1 - y0) / 2 + .5)
        if abs(x - cx) < hx and abs(y - cy) < hy: return True
    return False

def props():
    """mesh, x, y, z, yaw, tag, scale"""
    o = []; r = random.Random(44)
    def a(n, x, y, z=0., yaw=0., tag=None, s=1.): o.append((n, x, y, z, yaw, tag, s))
    def w(n, room, side, at, z=0., off=0., turn=0., tag=None, s=1.): x, y, q = wall(room, side, at, off); a(n, x, y, z, q + turn, tag, s)
    def lamp(room, x, y, tag="Always", yaw=0): a("h:ceilinglight", x, y, R_[room][4] - .005 - (.30 if room in ("reading", "index", "register") else 0), yaw, tag)
    for q in P.BUILT: a("Room_" + q, *R_[q][:2])
    # ---- the stack
    a("Numbers", 24, 30)
    for n, x, s, z, open_ in vault_spots():
        X, Y_, yaw = (24 + x, 30.062, 0) if s else (24 + x, 41.938, 180)
        if open_: continue
        k = (n * 7 + 3) % 23; kind = "Shut_Bulge" if k in (4, 15) else "Shut_Lit" if k in (1, 8, 12, 19) else "Shut_Chained" if k in (6, 10, 21) else "Shut_Plain"
        a("Shut_Plain" if n == 0 else kind, X, Y_, z, yaw)
    for q in OWN:
        if q == "platform": continue
        x, y = middle("stack", q); a("VaultFrame", x, y, 0, 0 if y == 30 else 180); s = 1 if y == 30 else -1; a("DoorCard_%d" % CARDS[q], x - s * 1.78, y + s * (.062 + .32) if False else y + s * .062, 0, 0 if y == 30 else 180)
    for lv, z in ((1, 4.), (2, 8.)):
        for s in (True, False):
            for k in range(20):
                x = 25.5 + 3 * k; bare = (lv == 1 and ((s and k == 15) or (not s and k == 0) or k in (0, 11, 19)))
                a("Gantry_Broken" if lv == 2 and (k, s) in ((6, True), (13, False)) else "Gantry_Bare" if bare else "Gantry", x, 30.062 if s else 41.938, z, 0 if s else 180)
    for x in (24.85, 58.5, 83.15): a("Bridge", x, 31.5, 4.)
    a("GantryStair", 31.4, 40.42, 0, 180); a("GantryStair", 65.6, 31.58, 0, 0)
    for k, x in enumerate((30., 42., 54., 66., 78.)): a("BigLamp", x, 36., 11.3, 0, None if k == 3 else "Bad_Stack" if k == 1 else "Always")
    [a("Bulkhead", 24. + x, 30.062 if s else 41.938, 3.72, 0 if s else 180) for s, xs in ((True, (3., 15., 27., 36., 48.)), (False, (6., 18., 24., 42., 57.))) for x in xs]; a("Crane", 47.5, 30., 10.62); a("Case_Big", 46.4, 35.4, 0, 14); a("Case_Small", 48.0, 34.4, 0, -8); a("Case_Long", 44.6, 37.4, 0, 80); a("Case_Small", 48.2, 38.0, 0, 30); a("f:Pallet", 61.4, 38.6, 0, 6); a("Case_Big", 69.6, 37.2, 0, 96); a("Case_Small", 71.2, 36.6, 0, 12); a("h:trolley_empty", 38.8, 34.0, 0, 40)
    a("Case_Long", 28.0, 34.0, 0, 6); a("CardsFloor", 27.2, 36.6, .003, 40); a("CardsFloor", 40.6, 37.0, .003, 200); a("Case_Small", 80.2, 38.4, 0, 0); a("Case_Small", 80.3, 38.3, .75, 24); [w("h:speaker", "stack", s, 39.9, 6.4) for s in "we"]; w("Sign_2", "stack", "w", 32.6, 2.5); w("Sign_3", "stack", "e", 32.9, 2.5); w("Sign_8", "stack", "w", 39.2, 2.5)
    a("Sign_9", 49.5, 30.062, 2.62, 0); a("Case_Small", 54.8, 31.0, 4., 12)
    # ---- accessions, and the register
    a("h:lift", .062, 37., 0, -90); w("Sign_0", "arrival", "n", 5., 2.2); lamp("arrival", 5., 36.); a("Case_Big", 2.0, 38.6, 0, 4); a("Case_Small", 3.5, 38.9, 0, -8); a("Case_Small", 1.2, 33.0, 0, 86); a("f:Pallet", 7.6, 33.2, 0, 4); a("h:trolley_empty", 6.0, 38.8, 0, 90); w("q:Lockers", "arrival", "s", 4.4); w("q:Lockers", "arrival", "s", 5.65); w("h:speaker", "arrival", "e", 38.9, 2.6); a("q:Desk", 8.6, 38.6, 0, 180); a("h:chair", 8.6, 39.4, 0, 184)
    w("Board", "register", "w", 31.5); a("RegDesk", 19.0, 36.4, 0, 90); a("h:chair", 20.1, 35.8, 0, 96); a("h:chair_down", 20.8, 38.0, 0, 30); w("Sign_1", "register", "w", 39.4, 2.3); w("Sign_4", "register", "n", 19.6, 2.3); w("Sign_5", "register", "s", 14.4, 2.3); w("Sign_8", "register", "e", 32.0, 2.3); [w("Shelf_Gaps", "register", "s", x) for x in (20.4, 22.6)]; w("Shelf", "register", "n", 12.4); w("Shelf_Gaps", "register", "n", 22.4)
    [w("q:FilingCabinet", "register", "e", 40.0 + .5 * k) for k in range(6)]; a("CardsFloor", 14.6, 34.0, .003, 0); a("CardsFloor", 21.2, 40.2, .003, 100); a("f:Console", 22.9, 30.9, 0, 90) if False else None; [lamp("register", x, y, t) for x, y, t in ((14.4, 38.0, "Always"), (20.6, 38.0, "Bad_Reg"))]; w("h:speaker", "register", "w", 34.0, 3.0); a("q:PlasticPalm", 11., 43.2); a("q:PlasticPalm", 23.4, 32.9, 0, 120); a("q:Bin", 17.6, 34.0)
    # ---- the reading room
    for y in (49.0, 53.6, 58.2): a("ReadingTable", 17.0, y, 0, r.uniform(-2, 2)); [a("h:chair" if r.random() < .8 else "h:chair_down", 17.0 + x, y + s * 1.0, 0, (0 if s < 0 else 180) + r.uniform(-20, 20)) for x in (-1., .1, 1.1) for s in (-1, 1) if r.random() < .8]
    [w("Shelf_Tall", "reading", "w", y) for y in (46.6, 48.7, 50.8, 52.9, 55.0, 57.1, 59.2, 61.3, 63.4)]; [w("Shelf_Tall", "reading", "e", y) for y in (46.6, 48.7, 50.8, 52.9, 55.0, 57.1, 59.2, 61.3)]; [w("Shelf_Tall", "reading", "n", x) for x in (12.0, 14.1, 16.2, 18.3, 20.4)]; a("Ladder", 10.55, 53.0, 0, -90); a("Ladder", 23.45, 57.0, 0, 90)
    a("YourFile", 17.6, 57.95, .782, 8); a("CardsFloor", 20.8, 47.4, .003, 60); a("CardsFloor", 13.2, 61.6, .003, 160); a("CardsFloor", 18.4, 61.9, .003, 20); w("Sign_14", "reading", "s", 12.6, 2.4); [lamp("reading", 17., y, t, 90) for y, t in ((46.6, "Always"), (61.4, "Bad_Read"))]; a("q:Armchair", 21.6, 62.6, 0, 150); a("q:Boxes", 12.2, 45.2, 0, 20)
    # ---- the card index: walls of it, and two rows down the middle
    for k, y in enumerate((14.4, 16.3, 18.2, 20.1, 22.0, 23.9, 25.8)): w("Drawers_Open" if k in (1, 4) else "Drawers", "index", "w", y); w("Drawers_Open" if k in (2, 5) else "Drawers", "index", "e", y) if y > 15 else None
    [w("Drawers" if k % 2 else "Drawers_Open", "index", "s", x) for k, x in enumerate((12.4, 14.3, 16.2, 18.1, 20.0))]
    for y in (17.4, 19.3, 21.2, 23.1): [(a("Drawers_Open" if (x > 17) == (y > 20) else "Drawers", x, y, 0, -90), a("Drawers", x, y, 0, 90)) for x in (15.0, 19.2)]
    [a("CardsFloor", x, y, .003 + .001 * k, 70 * k) for k, (x, y) in enumerate(((17.1, 18.), (17.0, 22.2), (12.6, 20.6), (21.6, 16.0), (17.2, 25.6)))]; a("Ladder", 21.8, 24.4, 0, 90); [lamp("index", 17.1, y, t, 90) for y, t in ((16., "Bad_Index"), (24.4, "Always"))]; w("Sign_5", "index", "n", 13.2, 2.3)
    # ---- vault 9: a lane
    X, Y_ = 24, 42; a("LaneGround", X, Y_); a("LaneGrass", X, Y_); a("Cloth_Lane", X, Y_); a("Moon", 38.6, 57.4, 6.85, 20)
    import math as m
    def lx(y): t = min(max((y - 3.) / 15., 0), 1); return 10.5 - 4.5 * t * t * (3 - 2 * t) + 1.1 * m.sin(y * .42) * m.sin(min(max(y / 22, 0), 1) * m.pi)
    for k in range(7): y = 2.9 + 2.55 * k; q = (lx(y + .4) - lx(y - .4)) / .8; a("Hedge_A" if k % 2 else "Hedge_B", X + lx(y) + 3.3, Y_ + y, .42, 90 - m.degrees(m.atan(q)))
    for k in range(6): y = 5.4 + 2.0 * k; q = (lx(y + .4) - lx(y - .4)) / .8; a("DryStone", X + lx(y) - 3.0, Y_ + y, .40, 90 - m.degrees(m.atan(q)))
    a("Gate", X + lx(18.6) - 3.1, Y_ + 18.4, .42, 96); a("SignPost", X + lx(3.6) - 2.6, Y_ + 3.4, .3, 24); a("Hedge_A", 41.8, 46.0, .5, 20); a("Hedge_B", 42.2, 49.0, .5, 80); a("Hedge_A", 42.2, 53.6, .5, 96); a("Tree_3", 39.6, 50.4, .3, 40, None, .72); a("Tree_1", 26.4, 61.6, .3, 10, None, .72); a("Tree_0", 26.2, 46.6, .3, 70, None, .74)
    # ---- vault 31: a farmhouse
    X, Y_ = 44, 42; a("FarmWalls", X, Y_); a("Hearth", X + .062, Y_ + 4.6, 0, -90); a("FarmStair", X + 8.1, Y_ + 17.0, 0, -90); [a("Hooks", X + x, Y_ + y, 2.79, yaw) for x, y, yaw in ((4.4, 5.2, 0), (11.6, 3.6, 90), (3.8, 14.0, 90))]
    a("f:Block", X + 4.6, Y_ + 5.2, 0, 4); a("Dresser", X + 13.4, Y_ + .07, 0, 0); a("q:Range", X + 15.9, Y_ + 5.4, 0, 90); a("h:sink", X + 15.93, Y_ + 7.6, 0, 90); a("Window", X + 3.2, Y_ + .07, 0, 0); a("Window", X + 15.93, Y_ + 3.0, 0, 90); a("q:WorkTable", X + 11.8, Y_ + 5.8, 0, 88); [a("h:chair", X + x, Y_ + y, 0, q) for x, y, q in ((10.6, 5.2, -80), (13.0, 6.2, 96))]; a("h:chair_down", X + 10.4, Y_ + 7.6, 0, 60); a("Bucket", X + 5.9, Y_ + 5.5, 0, 0); a("q:Boxes", X + 1.0, Y_ + 7.9, 0, 80); a("f:Trough", X + 1.6, Y_ + 1.3, 0, 90)
    a("q:Armchair", X + 2.6, Y_ + 17.6, 0, 200); a("q:Armchair", X + 5.0, Y_ + 17.9, 0, 160); a("q:WorkTable", X + 3.7, Y_ + 12.0, 0, 2); [a("h:chair", X + x, Y_ + y, 0, q) for x, y, q in ((2.8, 11.1, 0), (4.6, 11.0, 8), (3.6, 12.9, 176))]; a("Window", X + .07, Y_ + 12.4, 0, -90); a("Window", X + 3.6, Y_ + 21.93, 0, 180); a("h:television", X + 6.7, Y_ + 20.6, 0, 160); a("Dresser", X + 7.43, Y_ + 14.6, 0, 90); a("f:Bedding", X + 2.0, Y_ + 20.0, 0, 20, None, .8)
    a("q:Bed_Slept", X + 14.4, Y_ + 19.6, 0, 90) ; a("q:Wardrobe", X + 13.2, Y_ + 9.1, 0, 0) if False else a("q:Wardrobe", X + 15.9, Y_ + 13.2, 0, 90); a("Window", X + 15.93, Y_ + 16.8, 0, 90); a("q:Bedside", X + 15.5, Y_ + 21.2, 0, 180); a("h:chair", X + 13.0, Y_ + 15.6, 0, 40)
    # ---- vault 17: a wood
    X, Y_ = 60, 42; a("WoodGround", X, Y_); a("Bracken", X, Y_); a("Cloth_Wood", X, Y_); [a(n, x, y, 0, yaw) for x, y, yaw, n in TREES]; a("Log", 66.5, 53., .05, 12); a("h:chair", 64.4, 58.6, .12, 200)
    # ---- vault 5: where you woke
    a("h:table", 32., 22., 0, 90); a("h:lamp", 32., 22., 3.595, 0); [a("h:trolley", x, y, 0, q) for x, y, q in ((30.6, 23.0, 20), (33.6, 21.0, 110))]; a("h:anaesthesia", 33.9, 23.4, 0, 215); a("h:iv", 30.8, 21.0); w("h:mirror", "theatre", "w", 22., 0); w("h:lightbox", "theatre", "e", 21., 1.3); w("h:lightbox_dead", "theatre", "e", 22.5, 1.3); w("h:board", "theatre", "e", 24.6, 1.2); [w("h:sink", "theatre", "e", y) for y in (16.4, 17.6)]
    [w("h:tiles_blood", "theatre", "w", 18.) for _ in ()]; a("h:curtain_torn", 28.4, 26.2, 0, 0); a("h:curtain", 35.8, 26.4, 0, 0); a("h:wheelchair", 26.0, 28.0, 0, 130); a("h:bed_bloody", 36.4, 28.4, 0, 90); a("h:strap_floor", 31.4, 21.2, .002, 30); lamp("theatre", 32., 17., "Bad_Theatre"); lamp("theatre", 27., 26., "Always"); w("h:specimens", "theatre", "s", 34.4); a("h:trolley_empty", 26.4, 16.2, 0, 70); a("h:cabinet", 38.8, 28.6, 0, 180)
    # ---- the guards
    [w("Bunk", "guards", "w", y) for y in (16.4, 18.8, 21.2)]; w("GunRack", "guards", "e", 20.4); w("GunRack", "guards", "e", 22.4); [w("q:Lockers", "guards", "e", 24.6 + 1.25 * k) for k in range(3)]; a("q:WorkTable", 48.0, 21.6, 0, 3); a("q:WorkTable", 49.7, 21.7, 0, 1); [a("h:chair", x, y, 0, q) for x, y, q in ((47.6, 20.6, 4), (49.9, 20.6, -6), (47.8, 22.7, 176), (49.6, 22.8, 190))]; a("h:chair_down", 51.4, 22.4, 0, 80); [w("h:television", "guards", "w", y, 0, .5) for y in (24.2, 25.6, 27.0)]; a("h:chair", 41.9, 25.6, 0, 90); w("h:sink", "guards", "s", 52.6); w("q:HookBench", "guards", "s", 43.6)
    [lamp("guards", x, 22., t) for x, t in ((44., "Always"), (52., "Bad_Guards"))]; w("Sign_12", "guards", "s", 50.4, 2.2); w("q:Boxes", "guards", "s", 54.6, 0, .5); a("q:Bin", 46.4, 22.6); a("q:Armchair", 54.4, 18.0, 0, 250); w("q:PunchClock", "guards", "n", 46.6, 1.35); a("q:PlasticPalm", 41., 29.2)
    # ---- vault 40: a cage
    a("Cage", 63., 20.4); [a("f:Bedding", *q) for q in ((61.6, 18.6, 0, 20), (64.4, 21.4, 0, 100))]; a("f:Trough", 65.6, 18.4, 0, 90); a("h:chair", 66.6, 26.6, 0, 200)
    n0, s0 = middle("stack", "cage"), middle("cage", "back_s")
    for row in range(4):
        for k in range(7):
            x = 57. + 2 * k
            if not (row < 2 and abs(x - n0[0]) < 2.6): w("Wedges", "cage", "n", x, .02 + 1.98 * row)
            if not (row < 2 and abs(x - s0[0]) < 1.6): w("Wedges", "cage", "s", x, .02 + 1.98 * row)
        for k in range(7): [w("Wedges", "cage", s, 16. + 2 * k, .02 + 1.98 * row) for s in "we"]
    # ---- feeding
    [w("LureRack", "feeding", "e", y) for y in (47., 49.4, 51.8)]; w("h:sink", "feeding", "w", 46.); w("h:sink", "feeding", "w", 47.2); [w("Hutch", "feeding", "w", 50.2 + 1.05 * k, .8 * j) for k in range(8) for j in range(2) if (k * 3 + j * 5) % 7 != 4]; a("f:Block", 91., 50.6, 0, 88); a("f:Block", 91., 54.4, 0, 92); [a("Hooks", 91., y, 3.55, 90) for y in (50.6, 54.4)]; [w("q:PantryShelves", "feeding", "n", x) for x in (90.6, 92.8)]; w("h:dewar_open", "feeding", "e", 55.4, 0, .4); w("f:Jars", "feeding", "e", 58.4); w("f:Jars", "feeding", "e", 60.4)
    [a("Bucket", *q) for q in ((90.2, 52.4, 0, 0), (96.8, 46.2, 0, 40))]; w("Sign_6", "feeding", "w", 44.0, 2.3); w("Sign_13", "feeding", "n", 95.4, 2.3); [lamp("feeding", 91., y, t, 90) for y, t in ((47., "Always"), (56., "Bad_Feed"), (63., "Always"))]; a("f:Trough", 86.2, 61.0, 0, 90); a("q:LaundryTrolley", 94.6, 63.2, 0, 10); a("Case_Small", 96.8, 64.6, 0, 0)
    # ---- weighing
    a("Scale", 91., 21.0, 0, 0); w("Sign_7", "weighing", "w", 21., 2.3); [w("q:FilingCabinet", "weighing", "e", 15. + .5 * k) for k in range(7)]; a("q:Desk", 95.6, 21.2, 0, 90); a("h:chair", 94.4, 21.2, 0, 90); a("Case_Big", 86.2, 26.8, 0, 6); a("Case_Long", 86.0, 23.6, 0, 86); a("Case_Small", 87.9, 27.4, 0, 20); a("h:wheelchair", 88.2, 16.4, 0, 50); w("h:chairs", "weighing", "s", 91.4); [lamp("weighing", 91., y, t, 90) for y, t in ((16., "Bad_Weigh"), (25.6, "Always"))]; a("Case_Small", 96.4, 27.0, 0, 90); w("Sign_15", "weighing", "e", 25.4, 2.2)
    # ---- dispatch
    a("h:lift", 97.938, 35., 0, 90); w("Sign_3", "depart", "e", 39.2, 2.2); w("Sign_3", "depart", "n", 87., 2.6); [lamp("depart", 91., y) for y in (33.6, 38.6)]; [a("Case_Big", *q) for q in ((86.2, 40.6, 0, 3), (94.6, 40.4, 0, 92))]; a("Case_Long", 86.2, 31.6, 0, 2); a("Case_Long", 86.3, 31.7, .8, 8); [a("Case_Small", *q) for q in ((95.8, 31.4, 0, 0), (94.6, 31.5, 0, 20), (95.4, 31.5, .75, -12))]; w("h:speaker", "depart", "w", 39.8, 3.4); a("f:Pallet", 88.8, 31.4, 0, 90); a("h:trolley_empty", 93.6, 38.2, 0, 60)
    # ---- second time round: what a place collects
    [a("Hutch", 88.2 + 1.05 * k, 57.6 + (.36 if j else -.36), .8 * m, 0 if j else 180) for k in range(5) for j in range(2) for m in range(2) if (k * 5 + j * 3 + m * 7) % 9 != 2]; [a("f:Rail", 88. + 2 * k, 48.6, 3.98, 0) for k in range(4)]; [a("f:Carcass_%d" % (k % 2), 88.2 + 1.5 * k, 48.6, 3.25, 50 * k) for k in range(4)]; [a("f:Crate", *q) for q in ((86.4, 58.6, 0, 88), (86.4, 58.6, .64, 80), (95.8, 57.6, 0, 6), (89.6, 61.6, 0, 20))]; a("f:Trough", 93.2, 61.0, 0, 0); w("Shelf_Gaps", "feeding", "s", 86.4); w("Shelf_Gaps", "feeding", "s", 95.6); a("h:trolley", 89.2, 52.6, 0, 70); a("h:trolley", 92.8, 50.8, 0, 10); a("Case_Small", 86.2, 63.4, 0, 84); a("f:Bedding", 95.2, 60.6, 0, 30, None, .7)
    a("q:CanteenTable", 44.6, 26.2, 0, 90) if False else a("q:WorkTable", 44.8, 26.4, 0, 90); [a("q:Armchair", x, y, 0, q) for x, y, q in ((43.4, 23.6, 80), (43.5, 27.6, 104), (54.6, 27.2, 200))]; [w("Shelf_Gaps", "guards", "n", x) for x in (42.6, 53.4)]; w("q:FilingCabinet", "guards", "s", 45.4); w("q:FilingCabinet", "guards", "s", 45.9); a("h:low_table", 53.4, 18.8, 0, 30); [w("q:Lockers", "guards", "w", y) for y in (15.0,)]; a("Case_Small", 41.0, 23.0, 0, 90); a("q:Desk", 52.0, 27.6, 0, 180); a("h:chair", 52.0, 28.6, 0, 180)
    a("f:Heap", 58.4, 43.9, 0, 0, None, .0001) if False else None; a("q:Bin", 56.2, 50.3, 0, 0); a("f:Crate", 45.2, 44.0, 0, 88); a("q:LaundryTrolley", 57.6, 49.8, 0, 20); a("h:low_table", 47.8, 60.6, 0, 10); a("q:Boxes", 44.8, 52.2, 0, 90); a("q:Boxes", 59.2, 52.2, 0, -90); a("f:Bedding", 57.2, 57.4, 0, 60, None, .7); a("q:Bedside", 44.7, 58.0, 0, -90)
    [w("Shelf", "weighing", "s", x) for x in (86.2, 95.8)]; [w("Shelf_Gaps", "weighing", "w", y) for y in (15.6, 17.8)]; a("Case_Small", 88.0, 25.2, 0, 12); a("f:Pallet", 95.8, 28.4, 0, 0); a("h:chair", 89.0, 20.0, 0, 80)
    a("h:trolley", 29.4, 19.0, 0, 40); a("h:iv", 34.6, 24.6, 0, 60); w("h:sink", "theatre", "e", 18.8); a("h:bed_bare", 26.0, 25.0, 0, 90); a("h:dewar", 39.2, 26.8, 0, 0); a("h:dewar_open", 39.2, 25.8, 0, 40)
    # ---- behind
    for q, y in (("back_n", 65.), ("back_s", 13.)): [a("h:ceilinglight", 24. + k, y, 2.395, 0, "Always" if k in (4, 28, 54) else "Bad_B%d%s" % (k, q[-1])) for k in (4, 16, 28, 41, 54)]; [w("Sign_12", q, "n" if q == "back_n" else "s", x, 1.7) for x in (38., 62.)]; a("Case_Small", 41., y + (.55 if q == "back_n" else -.55), 0, 90); a("Case_Small", 60.6, y + (.5 if q == "back_n" else -.5), 0, 84)
    import furnish; o += [q + (1.,) for q in furnish.more("archive")]
    return [q for q in o if not _in_the_way(*q[:4])]

# levers: room whose vault it shuts, where, which way it faces. One in the hall by each door, one in the passage behind
def levers():
    o = []
    for q in ("lane", "farmhouse", "wood", "theatre"):
        x, y = middle("stack", q); s = 1 if y == 30 else -1; o.append((q, x + s * 1.80, y + s * .062, 0 if s > 0 else 180))
        b = "back_n" if s < 0 else "back_s"; x, y = middle(q, b); x += .95; o.append((q, x, y + (.062 if b == "back_n" else -.062), 0 if b == "back_n" else 180))
    return o
BOARD_LAMPS = {n: (10.062 + .108, 31.5 - 3. + ((n - 1) % 15 + .5) * .4, .78 + 3. - ((n - 1) // 15 + .72) * 3. / 8) for n in (9, 31, 17, 5)}
def papers():
    """which, x, y, z, yaw: what you look at to read it"""
    o = []
    for q, t in (("lane", "SHUCK"), ("farmhouse", "RAWHEAD"), ("wood", "CALLER"), ("theatre", "FETCH"), ("cage", "HUSH")):
        x, y = middle("stack", q); s = 1 if y == 30 else -1; o.append((t, x - s * 1.78, y + s * .10, 1.48, 0 if s > 0 else 180))
    return o + [("LEDGER", 18.95, 37.6, 1.14, 90), ("INDEX", 15.55, 19.3, 1.2, 90), ("YOURS", 17.6, 57.95, .80, 0)]
LIFT_IN, LIFT_OUT, START = (.06, 36.), (97.94, 36.), (-1.0, 36.)
def lights():
    """kind, x, y, z, lumens, kelvin or colour, reach m, tag, extra"""
    o = []
    for n, x, y, z, yaw, tag, s in props():
        if n == "h:ceilinglight" and tag: big = z > 3.3; o.append(("rect", x, y, z - .08, 5200. if big else 2400., 4300, 15. if big else 10., tag, dict(w=1.1, h=.5)))
        elif n == "BigLamp" and tag: o.append(("spot", x, y, z - 2.9, 34000., 3500, 24., tag, dict(cone=58., aim=(x + .01, y, 0.))))
        elif n == "ReadingTable": o += [("point", x + q, y, 1.12, 620., 2700, 6.5, "Always" if (q > 0) == (y > 50) else "Bad_Desk%d" % int(y), dict(r=4.)) for q in (-.8, .8)]
        elif n == "Window": c, q = math.cos(math.radians(yaw + 90)), math.sin(math.radians(yaw + 90)); o.append(("rect", x + .22 * c, y + .22 * q, 1.55, 900., 3300, 9., "Always", dict(w=.9, h=1.2, aim=(x + 3 * c, y + 3 * q, .9))))
    o += [("spot", 38.4, 56.9, 5.15, 30000., (.78, .86, 1.), 30., "Always", dict(cone=74., aim=(32.5, 51.5, 0.)))]
    o += [("spot", x, y, 8.3, 21000., (.84, .98, .86), 20., t, dict(cone=40., aim=(x + 1.2, y - 1.6, 0.))) for x, y, t in ((66., 56., "Always"), (76.4, 50.6, "Always"), (70.6, 47.4, "Bad_Wood"), (79.0, 59.6, "Always"))]
    o += [("point", 44.95, 46.6, .55, 1400., 1850, 10., "Always", dict(r=14., flicker=1)), ("point", 48.6, 47.2, 2.3, 900., 2700, 10., "Bad_Farm", dict(r=4.)), ("point", 54.2, 60.6, 2.4, 700., 2700, 9., "Always", dict(r=4.)), ("point", 59.4, 62.9, .85, 380., 2500, 7., "Always", dict(r=6.)), ("point", 47.6, 54.0, 2.3, 420., 2700, 8., "Bad_Parlour", dict(r=4.))]
    o += [("spot", 32., 22., 2.5, 6500., 5200, 11., "Always", dict(cone=48., aim=(32.01, 22., 0.))), ("spot", 63., 20.4, 7.4, 14000., 4600, 14., "Always", dict(cone=34., aim=(63.01, 20.4, 0.))), ("point", 91., 19.95, 2.4, 60., 3200, 5., "Always", dict(r=6.))] + [("point", x, y, 5.6, 700., 4100, 13., "Always", dict(r=20.)) for x, y in ((57.4, 25.4), (68.6, 15.4))]
    o += [("point", 24. + x, 30.5 if s else 41.5, 3.72, 190., 2800, 6.5, "Always", dict(r=5.)) for s, xs in ((True, (3., 15., 27., 36., 48.)), (False, (6., 18., 24., 42., 57.))) for x in xs]          # bulkheads, under the gantries
    red = (1., .05, .03); o += [("point", 24 + x, 30.45 if s else 41.55, z + 1.76, 60., red, 4.2, "Exit", dict(r=5.)) for n, x, s, z, op in vault_spots() if not op and n and (n * 7 + 3) % 23 in (1, 8, 12, 19) and z < 8]
    o += [("point", 24 + k, 36., 7.6, 2600., 3000, 18., "Always", dict(r=30.)) for k in (6., 30., 54.)]
    return o
def doors():
    """a, b, x, y, turned, width, height, two leaves, iron (they won't touch those)"""
    o = []
    for d in P.OPEN:
        if d[2] > 1.85: continue
        x0, y0, x1, y1 = P.hole(d); o.append((d[0], d[1], (x0 + x1) / 2, (y0 + y1) / 2, 0 if y0 == y1 else 90, d[2], P.door_height(d), d[2] > 1, d[0] in P.VAULTS and d[1].startswith("back")))
    return o
# out. Their vaults are standing empty
FOES = dict(Shuck=[(75., 34.2, 180)], Rawhead=[(92.4, 59.8, 0)], Caller=[(20.6, 15.8, 90)], Borrowed=[(47.6, 20.55, 0)], Hush=[(62.6, 19.8, 0)])
# what they like: kind, x, y, z. Lanterns, buckets and bells, in Feeding, and one of each nearer
LURES = [("LANTERN", 97.6, 46.7, .87), ("LANTERN", 97.6, 47.5, .87), ("LANTERN", 21.4, 36.9, 0), ("BLOOD", 97.6, 49.1, .87), ("BLOOD", 97.6, 49.8, .87), ("BLOOD", 40.8, 28.4, 0), ("BELL", 97.6, 51.5, .87), ("BELL", 97.6, 52.1, .87), ("BELL", 19.1, 35.4, 1.10)]
PICKUPS = [("GUN", 49.35, 21.88, .902, 200), ("CROWBAR", 44.8, 26.1, .902, 84), ("MAGAZINE", 48.2, 21.7, .902, 10), ("MAGAZINE", 49.9, 21.5, .902, 60), ("BANDAGE", 34.0, 21.2, .93, 0), ("BATTERY", 16.4, 53.4, .782, 0), ("TIN", 55.6, 47.9, .902, 0), ("MAGAZINE", 55.2, 31.0, 4., 0), ("BANDAGE", 79.8, 41.0, 4., 0), ("BLOOD_BAG", 90.9, 54.2, .885, 0), ("BLOOD_BAG", 91.2, 50.4, .885, 20), ("BATTERY", 95.7, 21.6, .762, 0), ("MAGAZINE", 58.2, 61.6, 0, 0), ("BANDAGE", 13.2, 24.8, 0, 0), ("TIN", 54.2, 17.0, 0, 0), ("MAGAZINE", 26.4, 28.6, 0, 0), ("ORGAN", 48.4, 47.3, .885, 0), ("BATTERY", 64.4, 58.3, .56, 0), ("BANDAGE", 87.0, 38.9, 0, 0), ("MAGAZINE", 25.4, 37.6, 0, 0)]
if __name__ == "__main__": q = vault_spots(); print(len(props()), "pieces", len(lights()), "lights", len(doors()), "doors", len(q), "vaults", len(TREES), "trees", sorted(n for n, *_ in q)[-3:], [v for v in q if v[4]])
