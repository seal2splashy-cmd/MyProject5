"""farm_layout.py - what stands where in the farm, in the plan's metres (x east, y north; yaw anticlockwise). Read by build_farm_ue59.py and the offline preview.
"h:" the hospital's meshes, "q:" the quarters', "x:" models that aren't in the repo (Saved/dev/farm), with one of ours to stand in (STAND_IN)."""
import math, random
import farm_plan as P
R_ = P.ROOMS
F1, F2 = (.075, .066, .050), (.045, .038, .030)
VIOLET = (.80, .20, 1.0)                       # red and blue diodes, and next to no green: what they grow lettuces under
# slot: texture, metres it covers, tint, metal, rough, grime, runs, low dirt, rust, film colour, pits
LOOKS = dict(
    f_panel=("Panel", 1.2, (.62, .62, .60), 0, .42, .9, 1.0, .7, 0, F1, .15), f_resin=("Resin", 2.0, (.50, .52, .50), 0, .22, 1., 0, 0, 0, F2, .25), f_white=("White", 1.2, (.66, .67, .62), 0, .15, .9, .9, .8, 0, (.095, .055, .038), .1), f_grate=("Grate", .4, (.8, .8, .8), .8, .45, .9, 0, 0, 1, F2, .3),
    f_soil=("Soil", 1.0, (.75, .72, .70), 0, .72, .3, 0, 0, 0, F2, .9), f_skin=("Skin", .5, (.80, .70, .66), 0, .33, .35, .1, 0, 0, (.12, .040, .030), .25), f_flesh=("Flesh", .4, (.70, .60, .60), 0, .14, .1, 0, 0, 0, (.06, .012, .010), .3), f_muslin=("Muslin", .4, (.70, .66, .60), 0, .92, .7, .2, 0, 0, F1, .5), f_hazard=("Hazard", .4, (.62, .60, .56), 0, .45, 1., .6, .4, 0, F1, .3), f_burlap=("Burlap", .3, (.60, .58, .54), 0, .95, .8, .2, 0, 0, F2, .7),
    f_plastic=(None, 1, (.58, .58, .55), 0, .34, .9, .7, .3, 0, F1, .12), f_strip=(None, 1, (.42, .41, .36), 0, .26, 1., .9, .8, 0, F1, .1), f_dead=(None, 1, (.10, .09, .12), 0, .25, .9, 0, 0, 0, F1, .1), f_bone=(None, 1, (.56, .47, .32), 0, .45, .5, .1, 0, 0, (.12, .05, .03), .5), f_gut=(None, 1, (.42, .22, .15), 0, .35, .4, 0, 0, 0, F1, .2), f_frost=(None, 1, (.72, .78, .82), 0, .62, .2, 0, 0, 0, F1, .8),
    f_smoked=("Skin", .3, (.20, .085, .045), 0, .38, .8, .2, 0, 0, (.02, .012, .008), .5), f_hair=(None, 1, (.050, .034, .022), 0, .55, .5, 0, 0, 0, F2, .3), f_rot=("Skin", .5, (.26, .24, .17), 0, .55, 1., .3, .5, 0, F2, .8))
# texture, glow (nits), how much of it's paint, rough, tint
PICTURES = dict(f_sheet=("Sheet", 5., .7, .35, (1, .92, .90)), f_signs=("Signs", 0, .8, .45, (1, 1, 1)), f_chart=("Chart", 50., 0, .12, (1, 1, 1)), f_lamp=(None, 1500., .2, .3, VIOLET), f_ember=(None, 240., .1, .8, (1, .25, .04)))
NOT_NANITE = ("Tank", "Strips", "Jars")
STAND_IN = {"x:Meat": "Carcass_0", "x:Root": "Root_0"}
CENTRE = (60., 37.)

def wall(room, side, at, off=0.):
    x, y, w, d = R_[room][:4]; t = .062 + off
    return dict(s=(at, y + t, 0), n=(at, y + d - t, 180), w=(x + t, at, -90), e=(x + w - t, at, 90))[side]

# the halls: rows of racks (y, from x, to x, which 2 m to leave out)
ROWS = dict(A=[(y, 22., 44., 33.) for y in (48., 50.5, 53., 55.5, 58.)], B=[(y, 22., 44., 33.) for y in (17., 19.5, 22., 24.5, 27.)], D=[(y, 49., 71., 60.) for y in (12.6, 15.1, 17.6, 20.1, 22.6)])
KIND = dict(A="Hands", B="Hearts", D="Ears")
def racks():
    """hall, x, y, how well it's doing 0..1"""
    r = random.Random(4); o = []
    for h, rows in ROWS.items():
        for y, a, b, gap in rows:
            for k in range(int((b - a) / 2)):
                x = a + 1 + 2 * k
                if abs(x - gap) > .6: o.append((h, x, y, r.random()))
    return o
SKINS = []
def _skins():
    r = random.Random(12)
    for j, y in enumerate((50.9, 52.9, 54.9, 56.9, 58.9, 60.9)):
        for k in range(10):
            x = 49.7 + 2.3 * k + (.0 if j % 2 else .55)
            if r.random() < .22 or (abs(x - 60) < 1.5 and y < 52): continue
            SKINS.append((x, y, r.uniform(-9, 9), r.choice(("SkinFrame", "SkinFrame_B", "SkinFrame", "SkinFrame_B", "SkinFrame_Torn"))))
_skins()

def _in_the_way(n, x, y, z):
    """nothing stands in a doorway"""
    if z > 1.4 or n.startswith(("Room", "Sign", "h:ceil", "h:speak", "h:lift", "Lamp", "x:", "Rail", "Fan", "Strips", "Tree", "Skin", "Fence", "Rack", "Wash")): return False
    for jx, jy, yaw in NITRO:                                        # nor in front of a nozzle
        t = math.radians(yaw + 90); f = (x - jx) * math.cos(t) + (y - jy) * math.sin(t); s = abs((y - jy) * math.cos(t) - (x - jx) * math.sin(t))
        if -.6 < f < 3. and s < 1.1: return True
    if any(abs(x - bx) < 2.1 and abs(y - by) < 2. for bx, by, _ in BURNERS): return True
    for d in P.DOORS:
        x0, y0, x1, y1 = P.hole(d); cx, cy = (x0 + x1) / 2, (y0 + y1) / 2; hx, hy = ((x1 - x0) / 2 + .6, 1.4) if y0 == y1 else (1.4, (y1 - y0) / 2 + .6)
        if abs(x - cx) < hx and abs(y - cy) < hy: return True
    return False
def dress(a, w, r):
    """second time round: what a place collects once people have worked in it for years"""
    def stack(x, y, yaw=0, n=2, top="Crate"): [a(top if k == n - 1 else "Crate", x + r.uniform(-.04, .04), y + r.uniform(-.04, .04), .64 * k, yaw + r.uniform(-9, 9)) for k in range(n)]
    def bales(x, y, yaw, n=3): a("Pallet", x, y, 0, yaw); a("Pallet", x + r.uniform(-.06, .06), y + r.uniform(-.06, .06), .30, yaw + r.uniform(-7, 7)); (n > 2) and a("Pallet", x, y, .60, yaw + 90)
    # goods in: it was full once
    stack(1., 36.0 - .8, 6, 3); stack(8.9, 34.4, 90, 2); bales(5., 33.3, 4); a("h:trolley_empty", 6.4, 40.7, 0, 20); w("q:Boxes", "arrival", "n", 4.6, 0, .4); a("h:chair", 9.2, 39.6, 0, 100); w("q:PunchClock", "arrival", "e", 39.2, 1.35)
    # sorting
    stack(18.8, 37.4 + 1.6, 90, 2, "Crate_Hands"); stack(29.2, 38.6, 80, 3); stack(29.1, 33.0, 0, 2); a("q:WorkTable", 24.6, 38.2, 0, 90); a("Crate_Hands", 24.6, 37.7, .90, 14, None, .8); a("h:trolley", 26.3, 38.6, 0, 65); bales(26.8, 40.9, 0, 2); a("q:Bin", 21.4, 41.3, 0, 30); a("Jars", 18.35, 35.0, 0, -90)
    # control: one row that watched the tree, one that watched the clock
    for x in (33., 35.4, 38.4, 40.8): a("q:Desk", x, 37.9 if x < 37 else 37.7, 0, 180 + r.uniform(-4, 4)); a("h:chair" if x != 38.4 else "h:chair_down", x + .1, 36.7, 0, r.uniform(-24, 24))
    w("Console", "control", "n", 40.8); a("h:chair", 40.6, 40.2, 0, 190); w("h:television", "control", "e", 34.4, 0, .5); w("q:Boxes", "control", "e", 33., 0, .5); a("q:Bin", 36.9, 38.6, 0, 0); a("q:PlasticPalm", 30.7, 41.4); a("q:PlasticPalm", 45.3, 41.3, 0, 120); a("h:low_table", 43.4, 34.2, 0, 90); a("q:Armchair", 44.6, 35.0 - .6, 0, 262); w("q:Numbers", "control", "w", 34.4, 1.7); a("x:Root", 45.7, 40.0, -.03, 172, None, .9)
    # rest, and the manager's: he slept here, at the end
    w("h:sink", "rest", "w", 8.8); a("q:CanteenTable", 26.6, 12.0, 0, 90) if False else a("q:WorkTable", 26.8, 12.0, 0, 88); a("h:chair", 27.9, 12.2, 0, 268); a("h:chair", 25.6, 11.6, 0, 96); w("h:television", "rest", "e", 8.6, 0, .5); a("q:Bin", 19., 12.9, 0, 0); a("q:PlasticPalm", 29.4, 13.4); w("q:HookBench", "rest", "s", 25.6); a("q:Boxes", 29.1, 10.2, 0, -90); a("h:low_table", 27.6, 6.4, 0, 88)
    a("h:bed_bare", 32.0, 12.4, 0, 90); a("q:Bedside", 30.6, 11.0, 0, 90); a("h:low_table", 37.9, 11.9, 0, 0); a("q:PlasticPalm", 45.3, 4.8); a("q:PlasticPalm", 35.2, 13.3); a("q:Wardrobe", 34.6, 4.5, 0, 0); w("q:Boxes", "office", "s", 32.6, 0, .5); w("q:Boxes", "office", "s", 33.2, .0, 1.1); [w("Jars", "office", "w", y) for y in (5.2, 10.6)]; a("q:Bin", 39.4, 9.1, 0, 0); w("q:PictureScreen", "office", "n", 33.6, 1.4) if False else None; a("x:Root", 45.6, 8.8, -.03, 176, None, .8)
    # nitrogen, feed
    [w("h:dewar", "nitro", "s", x, 0, .4) for x in (9.4, 10.1, 14.6, 15.3)]; stack(16.9, 44.0, 90, 2); a("CryoTank", 9.4, 48.6, 0, 40); a("h:trolley_empty", 13.6, 52.6, 0, 80); w("Console", "nitro", "e", 53.2); w("h:services", "nitro", "n", 11.2, 1.3) if False else None; bales(7.2, 43.2, 0, 2); a("h:dewar_open", 14.9, 47.9, 0, 77)
    [a("Tank", x, y, 0, yaw) for x, y, yaw in ((13.2, 28., 0), (9.9, 19.6, 180))]; stack(1.0, 24.6, 88, 2); [a("h:dewar", 16.9, y, 0, r.uniform(0, 360)) for y in (18.6, 19.4)]; a("Trough", 8.4, 23.6, 0, 90); a("q:Bin", 11.8, 25.6, 0, 0)
    # compost
    a("Heap", 14.4, 13.1, 0, 200, None, .6); [a("x:Root", *q) for q in ((7.6, 9.6, -.03, 40, None, .8), (12.6, 10.2, -.03, 210, None, .9))]; stack(17.0, 8.2, 90, 2, "Crate_Hands"); a("h:wheelchair", 9.2, 14.2, 0, 210)
    # cutting, cold, smoke, fire
    [w("h:sink", "butchery", "n", x) for x in (86.2, 87.4)]; a("Block", 87.0, 53.0, 0, 90); a("h:trolley", 82.4, 53.8, 0, 20); a("h:trolley", 85.0, 56.8, 0, -50); stack(75.0, 58.4, 90, 2, "Crate_Hands"); stack(89.0, 56.8, 88, 3, "Crate_Hands"); a("q:Bin", 80.2, 52.8, 0, 0); a("q:Bin", 84.8, 54.4, 0, 60); w("Jars", "butchery", "s", 88.6); a("h:table", 82.0, 58.6, 0, 90)
    [w("q:PantryShelves", "cold", "n", x) for x in (77.4, 85.6)]; stack(76.4, 61.0, 0, 3, "Crate_Hands"); stack(89.2, 64.0, 90, 3); bales(84., 62.2, 3, 3); w("Jars", "cold", "e", 65.6); a("x:Meat", 83.4, 64.9, MEAT_Z - .15, 40); a("x:Meat", 80.7, 64.8, MEAT_Z - .15, 210); a("x:Meat", 82.1, 64.95, MEAT_Z - .15, 130)
    a("SmokeRack", 92.2, 55.0, 0, 0); a("SmokeRack", 96.2, 53.0, 0, 90); stack(97.2, 58.8, 90, 2); stack(91.0, 64.2, 90, 2, "Crate_Hands"); stack(96.9, 61.0, 90, 1); a("Heap", 96.4, 65.0, 0, 40, None, .35); a("h:chair", 92.4, 63.0, 0, 200)
    # the way out: everything they were going to send up
    for k, x in enumerate((84.6, 86.4, 88.2)): bales(x, 41.1, r.uniform(-5, 5), 2 + k % 2)
    for k, x in enumerate((84.4, 85.7, 87.0, 90.6, 91.9)): stack(x, 32.8, r.uniform(-6, 6), 1 + (k * 2) % 3 + (k == 0), "Crate_Hands" if k % 2 else "Crate")
    stack(95.2, 33.2, 0, 3); a("q:Desk", 93.6, 38.9, 0, 90); a("h:chair", 92.5, 39.0, 0, 94); w("q:PunchClock", "depart", "e", 39.2, 1.35); a("Trough", 82.0, 37.0, 0, 90) if False else a("h:bed_bloody", 87.0, 38.4, 0, 82); a("h:bed_bare", 89.6, 35.2, 0, 97); a("h:wheelchair", 83.0, 35.2, 0, 60); a("x:Root", 80.4, 39.2, -.03, 8, None, 1.0); a("x:Root", 74.6, 34.2, -.03, 12, None, 1.2)
    # loading
    [stack(77.4 + 1.25 * k, 26.7, r.uniform(-8, 8), 1 + (k * 2 + 1) % 3) for k in range(4)]; a("h:trolley_empty", 84.4, 30.4, 0, 12); a("q:LaundryTrolley", 92.6, 30.8, 0, 80); a("q:LaundryTrolley", 94.4, 30.6, 0, 100); stack(95.3, 28.6, 90, 3, "Crate_Hands"); a("q:Bin", 86.0, 31.2, 0, 0)
    # hanging
    stack(74.9, 47.2, 90, 2); a("h:trolley", 85.6, 47.3, 0, 85); stack(95.2, 42.9, 90, 2, "Crate_Hands"); a("q:Bin", 80.4, 47.4, 0, 0)
    # the pens
    [a("Bedding", *q) for q in ((75.6, 11.6, 0, 40), (88.6, 24.6, 0, 80), (78.2, 25.0, 0, 200), (85.6, 11.2, 0, 300))]; stack(82.0, 11.0 - .3, 0, 2); a("q:LaundryTrolley", 81.0, 25.1, 0, 0); a("Pallet", 83.4, 25.2, 0, 4)
    # cuttings
    a("h:bench", 94.4, 17.7, 0, 90); [a("h:chair", x, y, 0, q) for x, y, q in ((93.2, 14.4, 90), (95.7, 17.4, 270), (93.3, 20.6, 84))]; [w("Jars", "seeds", "w", y) for y in (12.4, 14.4)]; w("h:sink", "seeds", "n", 92.0); w("h:sink", "seeds", "n", 93.2); w("h:specimens", "seeds", "w", 19.8); a("q:Bin", 99.2, 25.2, 0, 0); a("h:trolley", 96.9, 23.6, 0, 40)

def props():
    """mesh, x, y, z, yaw, tag, scale"""
    o = []; r = random.Random(31)
    def a(n, x, y, z=0., yaw=0., tag=None, s=1.): o.append((n, x, y, z, yaw, tag, s))
    def w(n, room, side, at, z=0., off=0., turn=0., tag=None, s=1.): x, y, q = wall(room, side, at, off); a(n, x, y, z, q + turn, tag, s)
    for q, (x, y, *_) in R_.items(): a("Room_" + q, x, y)
    # ---- goods in, and the wash
    a("h:lift", .062, 38., 0, -90); w("Sign_8", "arrival", "n", 2.2, 2.1); w("Sign_9", "arrival", "s", 2.2, 2.1); [a("h:ceilinglight", x, 37., 3.195, 0, "Always") for x in (3., 7.4)]; a("Pallet", 1.4, 33.4, 0, 8); a("Pallet", 3.1, 33.3, 0, 95); a("Crate", 7.6, 33., 0, 4); a("Crate", 7.7, 33.1, .64, 20); a("Crate_Hands", 8.7, 33.1, 0, -6); w("q:Lockers", "arrival", "n", 7.6); w("q:Lockers", "arrival", "n", 8.85); a("q:Boxes", 1.2, 41., 0, 10); w("h:speaker", "arrival", "e", 40.4, 2.6)
    [a("WashArch", x, 37., 0, 90) for x in (12.4, 14., 15.6)]; a("Strips", 10., 37., 0, 90); a("Strips", 18., 37., 0, 90); a("h:ceilinglight", 14., 37., 2.995, 90, "Bad_Wash"); w("Sign_9", "wash", "n", 14., 2.1)
    # ---- sorting: two belts, and what fell off them
    for k in range(4): a("Conveyor", 21. + 2 * k, 34.2, 0, 0); 
    a("ConveyorEnd", 28., 34.2, 0, 0); a("ConveyorEnd", 20., 34.2, 0, 180); [a("Crate_Hands" if k % 3 == 0 else "Crate", 20.8 + 2.2 * k, 33.1 if k % 2 else 35.3, 0, r.uniform(-12, 12)) for k in range(4)]; a("Crate_Hands", 22.3, 34.2, .86, 6, None, .9); a("Crate", 25.4, 34.2, .86, -8, None, .9)
    [a("Pallet", 19.6, y, 0, 90 + r.uniform(-6, 6)) for y in (39.6, 41.)]; a("Pallet", 28.8, 40.8, 0, 4); w("Sign_0", "nave", "n", 20.6, 3.2); w("Sign_1", "nave", "s", 20.6, 3.2); a("h:ceilinglight", 22., 37., 5.995, 0, "Always"); a("h:ceilinglight", 27., 37., 5.995, 0, "Bad_Nave"); w("Fan", "nave", "e", 40., 4.4, tag="Fan"); w("h:speaker", "nave", "w", 40.6, 3.6)
    # ---- control
    w("Console", "control", "n", 34.); w("Console", "control", "n", 36.6); a("h:chair", 34., 40.3, 0, 174); a("h:chair_down", 37.4, 39.6, 0, 40); [w("q:FilingCabinet", "control", "s", 31.4 + .5 * k) for k in range(5)]; w("q:Desk", "control", "s", 40., 0, 1.1, 180); a("h:chair", 40., 32.9, 0, 6); w("Sign_7", "control", "e", 38.4, 1.9); w("Sign_4", "control", "s", 43.4, 1.9); [a("h:ceilinglight", x, 37., 3.395, 0, t) for x, t in ((34., "Always"), (42., "Bad_Control"))]; w("h:speaker", "control", "e", 40.6, 2.6)
    # ---- the halls
    for h, x, y, q in racks():
        a("Rack", x, y, 0, 180 if q > .5 else 0); dead = q < .10; a("LampBar_Dead" if dead else "LampBar", x, y, 5.99, 0, None if dead else "Grow_" + h)
    for h, rm in (("A", "hall_a"), ("B", "hall_b"), ("C", "hall_c"), ("D", "hall_d")):
        x, y, ww, d = R_[rm][:4]; w("Fan", rm, "s" if h in "BD" else "n", x + 7.5, 4.6, tag="Fan"); w("Fan", rm, "s" if h in "BD" else "n", x + 20.5, 4.6, tag="Fan"); w("Sign_%d" % "ABCD".index(h), rm, "n" if h in "BD" else "s", x + ww / 2 + 5.5, 3.2); w("Sign_9", rm, "w" if h in "CD" else "e", y + d / 2 + 1.4, 2.4)
    for x, y, yaw, n in SKINS: a(n, x, y, 0, yaw)
    for j in range(5):
        for k in range(10): a("LampBar" if (j * 7 + k * 3) % 11 else "LampBar_Dead", 49.8 + 2.3 * k, 51.9 + 2 * j, 5.99, 0, "Grow_C" if (j * 7 + k * 3) % 11 else None)
    [a("Crate_Hands", *q) for q in ((20.2, 46.4, 0, 80), (44.9, 57.6, 0, 10))]; [a("Crate", *q) for q in ((20.1, 47.6, 0, 94), (20.4, 18.3, 0, 85), (20.3, 19.6, 0, 100), (72.6, 24.4, 0, 5), (47.4, 49.4, 0, 12))]; a("Pallet", 20., 28.8, 0, 90); a("Pallet", 72.7, 13.2, 0, 86)
    # ---- the Orchard
    a("TreeBed", *CENTRE); a("LampRing", *CENTRE, 9.0, 0, "Grow_T")
    for k in range(9): t = 2 * math.pi * (k + .3) / 9; q = 5.4 + r.uniform(0, .8); a("x:Root", CENTRE[0] + q * math.cos(t), CENTRE[1] + q * math.sin(t), r.uniform(-.08, .0) + (.38 if k % 3 == 0 else 0), math.degrees(t) + r.uniform(-22, 22), None, r.uniform(1.1, 1.7))
    for x, y, yaw, s in ((47.4, 44.6, 160, 1.2), (72.6, 29.6, -10, 1.3), (60.6, 47.4, 95, 1.2), (59.4, 26.8, -86, 1.3), (75.2, 38.4, 5, 1.1), (60.8, 49.2, 80, .9), (44.6, 29.2, 176, 1.1), (47.0, 33.4, 170, 1.0)): a("x:Root", x, y, -.04, yaw, None, s)
    w("Sign_4", "atrium", "w", 44.8 - 3.4, 3.2); w("Sign_7", "atrium", "e", 40.6, 3.0); w("Sign_8", "atrium", "s", 52., 3.0); [w("h:speaker", "atrium", s, q, 4.2) for s, q in (("w", 38.), ("e", 34.))]
    [a("Crate", *q) for q in ((49.2, 28., 0, 20), (50.4, 27.6, 0, -12), (49.4, 27.9, .64, 44), (70.4, 46.2, 0, 10))]; a("Pallet", 71.6, 45.6, 0, 40); a("Pallet", 48.6, 46.4, 0, 12)
    # ---- nitrogen, feed, compost
    [a("CryoTank", x, y, 0, yaw) for x, y, yaw in ((3., 53.6, 180), (6., 53.6, 180), (9., 53.6, 180), (2.2, 48.4, -90), (2.2, 45.6, -90))]; w("h:dewar", "nitro", "n", 12.6, 0, .4); w("h:dewar_open", "nitro", "n", 13.8, 0, .4); w("Sign_10", "nitro", "e", 45.8, 2.0); w("Sign_12", "nitro", "n", 16.4, 2.6); [a("h:ceilinglight", x, y, 4.495, 0, t) for x, y, t in ((5., 49., "Always"), (13., 49., "Bad_Nitro"))]; a("Pallet", 12., 44., 0, 5)
    [a("Tank", x, y, 0, yaw) for x, y, yaw in ((3., 28., 0), (6.4, 28., 0), (9.8, 28., 0), (3., 19.6, 180), (6.4, 19.6, 180), (13.4, 19.6, 180))]; w("Console", "pump", "e", 28.6); [a("h:ceilinglight", x, 24., 4.495, 0, t) for x, t in ((5., "Always"), (13., "Bad_Pump"))]; a("Crate", 15.6, 30.6, 0, 6); w("Sign_1", "pump", "e", 25.4, 2.2)
    [a("Heap", *q) for q in ((4.4, 12.4, 0, 10), (11.4, 6.9, 0, 80), (4.2, 6.6, 0, 190))]; w("Sign_13", "compost", "n", 15.2, 2.5); [a("h:ceilinglight", x, 10., 3.995, 0, t) for x, t in ((5., "Bad_Compost"), (14.6, "Always"))]; a("Pallet", 15.6, 5.4, 0, 0)
    # ---- where they had their tea
    [w("q:Lockers", "rest", "s", 19.2 + 1.25 * k) for k in range(4)]; a("q:WorkTable", 23., 9.6, 0, 4); [a("h:chair", *q) for q in ((22.2, 8.7, 0, 0), (23.8, 8.6, 0, 14), (22.6, 10.6, 0, 176))]; a("h:chair_down", 25.2, 10.2, 0, 70); [a("q:Armchair", *q) for q in ((28.6, 5.4, 0, 60), (28.9, 7.4, 0, 100))]; w("h:sink", "rest", "w", 7.2); [a("h:ceilinglight", x, 9., 3.195, 0, "Always") for x in (24.,)]; w("Sign_9", "rest", "n", 27.8, 1.9)
    a("q:Desk", 38., 8.6, 0, 0); a("h:chair", 38., 7.4, 0, 6); [w("q:FilingCabinet", "office", "s", 40.6 + .5 * k) for k in range(8)]; [w("Jars", "office", "w", y) for y in (6.6, 12.4)]; w("Console", "office", "e", 11.6); [a("q:Armchair", *q) for q in ((36.6, 10.8, 0, 190), (39.2, 10.9, 0, 170))]; a("h:ceilinglight", 38., 9., 3.195, 0, "Bad_Office"); w("Sign_8", "office", "n", 43.6, 1.9)
    # ---- meat
    for x, y, yaw, n in RAILS: a(n, x, y, RAIL_Z, yaw)
    [a("Block", *q) for q in ((81.4, 52.4, 0, 4), (83.6, 55.2, 0, 92), (80.6, 57.6, 0, -4))]; [w("BandSaw", "butchery", "w", y, 0, .5) for y in (57.4,)]; w("BandSaw", "butchery", "e", 50.4, 0, .5); w("h:sink", "butchery", "n", 82.); w("h:sink", "butchery", "n", 80.8); w("Sign_5", "butchery", "s", 83.6, 2.4); [a("h:ceilinglight", x, 54., 4.195, 0, t) for x, t in ((80., "Always"), (87.4, "Bad_Meat"))]; a("Crate_Hands", 88.7, 58.4, 0, 14); a("Crate", 75.2, 49.2, 0, 30)
    [w("q:PantryShelves", "cold", "n", x) for x in (75.4, 81.6, 83.6, 88.6)]; [a("Pallet", *q) for q in ((82., 62., 0, 5), (75.4, 65.6, 0, 88))]; a("h:ceilinglight", 82., 64., 3.595, 0, "Bad_Cold"); a("Crate_Hands", 88.4, 61.4, 0, -20)
    [a("SmokeRack", *q) for q in ((92.2, 50.2, 0, 0), (92.2, 52.6, 0, 0), (96.2, 50.4, 0, 90), (96.2, 55.6, 0, 90))]; w("Sign_11", "smoke", "w", 56.6, 2.0); a("h:ceilinglight", 94., 54., 3.995, 90, "Bad_Smoke")
    w("Furnace", "furnace", "n", 94.); w("Sign_14", "furnace", "e", 62.2, 2.5); a("Crate", 91.2, 66.8, 0, 8); a("Pallet", 97., 66.2, 0, 90); a("h:ceilinglight", 94., 63., 3.995, 0, "Always")
    for x in range(76, 94, 2): a("Rail", x + .0, 45., RAIL_Z, 0)
    [a("x:Meat", 75.6 + 1.7 * k + r.uniform(-.15, .15), 45., MEAT_Z, r.uniform(0, 360)) for k in range(10)]; [a("h:ceilinglight", x, 43.3, 3.995, 0, t) for x, t in ((79., "Always"), (89., "Bad_Hang"))]; w("Sign_5", "hanging", "n", 82.4, 2.4)
    # ---- out
    a("h:lift", 95.938, 36., 0, 90); w("Sign_7", "depart", "e", 40.4, 2.1); w("Sign_7", "gallery", "n", 77., 3.0); [a("h:ceilinglight", x, 37., 3.995, 0, "Always") for x in (84., 91.)]; [a("Pallet", *q) for q in ((81.6, 40.6, 0, 4), (83.2, 40.7, 0, 92), (81.7, 33.4, 0, 8))]; [a("Crate", *q) for q in ((94.6, 40.8, 0, 6), (93.4, 40.9, 0, -6), (94., 40.8, .64, 20))]; w("h:speaker", "depart", "s", 88.6, 2.9)
    [a("Pallet", 76. + 2.1 * k, 30.9, 0, r.uniform(-8, 8)) for k in range(5) if k != 0]; [a("Crate", 86.6 + 1.2 * k, 27., 0, r.uniform(-9, 9)) for k in range(3)]; a("h:ceilinglight", 80., 29., 3.395, 0, "Bad_Load"); a("h:ceilinglight", 91., 29., 3.395, 0, "Always"); w("Sign_6", "loading", "s", 83.4, 2.2)
    # ---- the pens: four, and a way between
    for x in (75., 77., 85., 87., 89.): a("Fence", x, 16.4); a("Fence", x, 20.2)
    for y in (11., 13., 15.4, 21.2, 23.2, 25.): a("Fence", 79.8, y, 0, 90); a("Fence", 84.4, y, 0, 90)
    for x, y in ((76.8, 13.2), (87.2, 13.2), (76.8, 23.4), (87.2, 23.4)): a("Bedding", x, y, 0, r.uniform(0, 360)); a("Trough", x + (.9 if x < 80 else -.9), y + (2.5 if y < 18 else -2.5), 0, 0)
    [a("h:ceilinglight", 82., y, 4.495, 90, t) for y, t in ((14., "Bad_Pens"), (22., "Always"))]; w("Sign_6", "pens", "w", 21.4, 2.3)
    # ---- cuttings
    [w("Jars", "seeds", "e", y) for y in (11.4, 13.4, 15.4, 20.4, 22.4)]; [w("Jars", "seeds", "s", x) for x in (91.6, 93.6, 95.6)]; a("h:bench", 94.4, 14.6, 0, 90); a("h:bench", 94.4, 20.8, 0, 90); w("h:specimens", "seeds", "w", 21.6); w("h:dewar_open", "seeds", "w", 23.4, 0, .4); w("Sign_15", "seeds", "n", 97.4, 2.1); [a("h:ceilinglight", 95., y, 3.195, 90, t) for y, t in ((14., "Always"), (22., "Bad_Seeds"))]
    dress(a, w, r)
    for q in ("tunnel_n", "tunnel_s"): x, y = R_[q][:2]; [a("h:ceilinglight", x + k, y + 1, 2.395, 0, "Bad_T%d" % k if k != 5 else "Always") for k in (5, 14, 23)]
    import furnish; o += [q + (1.,) for q in furnish.more("farm")]
    return [q for q in o if not _in_the_way(*q[:4])]

# the line: a loop through the cutting room and the cold store. Corners, and the pieces of rail
LINE = (78.02, 50.5, 85.98, 65.5); RAIL_Z = 3.55; LINE_Z = RAIL_Z - .56; MEAT_Z = LINE_Z - .16
def _rails():
    x0, y0, x1, y1 = LINE; o = []; c = .8
    for (px, py), yaw in (((x1, y0 + c), 0), ((x1 - c, y1), 90), ((x0, y1 - c), 180), ((x0 + c, y0), 270)):
        t = math.radians(yaw); dx, dy = -.0, -.8; o.append((px + math.cos(t) * 0 - math.sin(t) * dy, py + math.sin(t) * 0 + math.cos(t) * dy, yaw, "RailCorner"))
    for a, b, y, yaw in ((x0 + c, x1 - c, y0, 0), (x0 + c, x1 - c, y1, 0)):
        n = max(1, round((b - a) / 2)); o += [(a + (b - a) * (k + .5) / n, y, yaw, "Rail") for k in range(n)]
    for a, b, x in ((y0 + c, y1 - c, x0), (y0 + c, y1 - c, x1)): n = round((b - a) / 2); o += [(x, a + (b - a) * (k + .5) / n, 90, "Rail") for k in range(n)]
    return o
RAILS = _rails()

BREAKERS = [("A", *wall("nitro", "n", 16.4)), ("B", *wall("compost", "n", 15.2)), ("C", *wall("furnace", "e", 62.2)), ("D", *wall("seeds", "n", 97.4))]
NITRO = [(19.2, 46.2, -90), (12.8, 47.4, -40), (57.2, 28.6, 60), (47.4, 41.8, -70), (76.4, 59.0, 200), (45.2, 24.0, 90)]              # x, y, which way it blows (yaw: 0 = north)
BURNERS = [(94.0, 57.6, 0), (60., 28.9, 0), (94., 45.8, 0), (24., 39.6, 0)]
LIFT_IN, LIFT_OUT, START = (.06, 37.), (95.94, 37.), (-1.0, 37.)

def lights():
    """kind, x, y, z, lumens, kelvin or colour, reach m, tag, extra (as quarters_layout.py)"""
    o = []
    for h, rows in ROWS.items():
        for y, a, b, gap in rows: o += [("rect", (p + q) / 2, y, 2.44, 4700., VIOLET, 10., "Grow_" + h, dict(w=q - p, h=.22)) for p, q in ((a, gap - 1), (gap + 1, b))]
    for j in range(5): o += [("rect", x, 51.9 + 2 * j, 2.44, 4700., VIOLET, 10., "Grow_C", dict(w=10., h=.22)) for x in (54.6, 65.8)]
    for k in range(6): t = 2 * math.pi * k / 6; o.append(("spot", CENTRE[0] + 4.4 * math.cos(t), CENTRE[1] + 4.4 * math.sin(t), 7.3, 7200., (.92, .50, 1.), 16., "Grow_T", dict(cone=60., aim=(CENTRE[0] + 1.2 * math.cos(t), CENTRE[1] + 1.2 * math.sin(t), 1.5))))
    o.append(("point", *CENTRE, 6.6, 3200., (.80, .28, 1.), 18., "Grow_T", dict(r=30.)))
    for n, x, y, z, yaw, tag, s in props():
        if n == "h:ceilinglight" and tag: big = z > 3.3; o.append(("rect", x, y, z - .08, 4300. if z > 5 else 3900. if big else 1900., 4600, 13. if big else 9., tag, dict(w=1.1, h=.5)))
        elif n == "Console": c, q = math.cos(math.radians(yaw + 90)), math.sin(math.radians(yaw + 90)); o.append(("rect", x + .30 * c, y + .30 * q, 1.42, 60., (.45, .5, 1.), 5., "Always", dict(w=2., h=.3, aim=(x + 3 * c, y + 3 * q, 1.2))))
    o += [("point", 94., 65.6, 1.25, 420., 1700, 9., "Always", dict(r=16., flicker=1))]
    red = (1., .05, .03); o += [("point", x, y, z, 34., red, 7., "Exit", dict(r=5.)) for x, y, z in ((24., 42.4, 4.0), (24., 31.6, 4.0), (60., 48.4, 4.0), (60., 25.6, 4.0), (45.6, 45., 3.9), (45.6, 29., 3.9), (73.6, 37., 3.9), (73.6, 45., 2.8), (18.4, 50.3, 2.8), (18.4, 22.6, 2.8), (73.6, 53., 2.8), (73.6, 18., 2.8), (80.4, 37., 2.8))]
    return o

def doors():
    o = []
    for d in P.DOORS:
        if d[2] > 1.85 or d[:2] in (("arrival", "wash"), ("wash", "nave")): continue
        x0, y0, x1, y1 = P.hole(d); o.append((d[0], d[1], (x0 + x1) / 2, (y0 + y1) / 2, 0 if y0 == y1 else 90, d[2], P.door_height(d), d[2] > 1))
    return o
# who, x, y, yaw
FOES = dict(Starved=[(40., 61., 0), (66., 9., 180), (84., 63.4, 90), (10., 24., 0), (80., 29., 0)], Bloom=[(40., 51.8, 90), (28., 23.2, 0), (66., 16.4, 180)], Flock=[(76.4, 12.6, 40), (77.6, 14., 200), (87., 12.8, 100), (76.6, 23.6, 300), (87.6, 24., 20), (86.4, 22.8, 150), (82., 18.6, 90)], Redcap=[(83.6, 53.6, 180)], Orchard=[(*CENTRE, -90)])
PICKUPS = [("MACHETE", 83.65, 54.92, .885, 8), ("MAGAZINE", 40.4, 32.9, .762, 20), ("BANDAGE", 23.3, 9.7, .902, 0), ("TIN", 22.7, 9.5, .902, 0), ("MAGAZINE", 38.3, 8.8, .762, 0), ("BATTERY", 6.9, 41.3, 0, 0), ("BLOOD_BAG", 15.4, 29.6, 0, 0), ("BLOOD_BAG", 4.8, 24.2, 0, 0), ("BANDAGE", 94.3, 15.4, .93, 0), ("ORGAN", 81.6, 52.5, .885, 30), ("ORGAN", 83.5, 55.5, .885, 0), ("MAGAZINE", 72.8, 49.4, 0, 0), ("TIN", 45.2, 61.2, 0, 0), ("BANDAGE", 47.2, 8.7, 0, 0), ("MAGAZINE", 88.8, 43., 0, 0), ("BATTERY", 91.2, 27.2, 0, 0), ("MAGAZINE", 14.2, 6.2, 0, 0), ("ORGAN", 6.8, 9.8, 0, 0), ("BANDAGE", 90.9, 61.2, 0, 0)]

def crops():
    """kind, x, y, z, hall: each one a rack's worth"""
    return [(KIND[h], x, y, .86, h, q) for h, x, y, q in racks()]
if __name__ == "__main__": print(len(props()), "pieces", len(lights()), "lights", len(crops()), "racks", len(SKINS), "skins", len(doors()), "doors")
