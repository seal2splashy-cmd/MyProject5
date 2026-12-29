"""lockdown_layout.py - what stands where on the first floor, in the plan's metres (x east, y north; yaw anticlockwise). Read by build_lockdown_ue59.py and the offline preview.
"h:" the hospital's meshes, "q:" the quarters', "f:" the farm's, "a:" the archive's."""
import math, random
import lockdown_plan as P
R_ = P.ROOMS
F1, F2 = (.075, .066, .050), (.045, .038, .030)
# slot: texture, metres it covers, tint, metal, rough, grime, runs, low dirt, rust, film colour, pits
LOOKS = dict(
    l_slab=("Slab", 4., (.42, .42, .40), 0, .62, 1., 0, 0, 0, F2, .7), l_block=("Block", 1.2, (.62, .61, .53), 0, .55, 1., 1.0, .6, 0, F1, .4), l_olive=("Block", 1.2, (.115, .150, .085), 0, .42, 1., .8, .8, 0, F1, .4), l_slatsteel=("Slat", .6, (.46, .46, .42), .5, .42, 1., .9, .6, 1, F2, .4), l_lawn=("Lawn", 1., (.62, .86, .45), 0, .85, .3, 0, 0, 0, F2, .6), l_foam=("Foam", .5, (.50, .47, .48), 0, .98, .8, .2, .2, 0, F1, .8),
    l_ply=(None, 1, (.235, .160, .088), 0, .85, .9, .4, .3, 0, F2, .4), l_pine=(None, 1, (.36, .245, .13), 0, .8, .8, .3, .2, 0, F2, .3), l_night=(None, 1, (.010, .010, .012), 0, .9, .4, 0, 0, 0, F2, .3), l_girder=(None, 1, (.105, .040, .022), 0, .72, 1., .6, .4, 1, F2, .7), l_blade=(None, 1, (.060, .150, .030), 0, .45, .1, 0, 0, 0, F2, .1), l_leaf=(None, 1, (.050, .125, .028), 0, .55, .3, 0, 0, 0, F2, .1),
    l_yellow=(None, 1, (.46, .27, .022), 0, .45, 1., .7, .4, 1, F2, .3), l_yellowpaint=(None, 1, (.40, .25, .025), 0, .7, .8, 0, 0, 0, F2, .6), l_whitepaint=(None, 1, (.46, .45, .41), 0, .7, .8, 0, 0, 0, F2, .6), l_drab=(None, 1, (.062, .076, .040), 0, .48, 1., .7, .4, 1, F1, .3), l_turbine=(None, 1, (.085, .150, .122), 0, .36, 1., .8, .4, 1, F2, .25), l_doorsteel=(None, 1, (.125, .130, .122), .3, .52, 1., 1., .6, 1, F2, .6), l_black=(None, 1, (.012, .012, .013), 0, .22, .7, .1, 0, 0, F1, .1), l_slate=(None, 1, (.045, .048, .055), 0, .5, .7, .2, 0, 0, F1, .3),
    l_horn=(None, 1, (.24, .245, .225), 0, .45, 1., .5, 0, 1, F1, .3), l_cone=(None, 1, (.030, .026, .022), 0, .9, .9, 0, 0, 0, F1, .5), l_zip=(None, 1, (.022, .023, .026), 0, .30, .8, .2, .2, 0, F1, .2), l_check=(None, 1, (.32, .035, .030), 0, .95, .9, .1, 0, 0, F1, .5), l_cake=(None, 1, (.46, .36, .22), 0, .6, .8, .1, 0, 0, F1, .4), l_paint_sky=(None, 1, (.12, .32, .62), 0, .35, .4, 0, 0, 0, F1, .1), l_paint_grass=(None, 1, (.10, .26, .05), 0, .35, .4, 0, 0, 0, F1, .1), l_doorgreen=(None, 1, (.022, .072, .042), 0, .28, .8, .5, .5, 0, F1, .15))
# texture, glow (nits), how much of it's paint, rough, tint
PICTURES = dict(l_sky=("Sky", 0, .9, .85, (1, 1, 1)), l_man=("Man", 0, .9, .85, (1, 1, 1)), l_signs=("Signs", 0, .8, .4, (1, 1, 1)), l_plan=("Plan", 34., .1, .2, (1, 1, 1)), l_screens=("Screens", 46., 0, .12, (1, 1, 1)), l_chalk=("Chalk", 0, .85, .8, (1, 1, 1)), l_orders=("Orders", 0, .8, .85, (1, 1, 1)),
                l_tube=(None, 900., .5, .2, (1, .97, .88)), l_sun=(None, 1500., .4, .2, (1, .78, .36)), l_pilot=(None, 40., .3, .3, (1, .50, .12)), l_green=(None, 26., .3, .3, (.25, 1, .40)), l_beacon=(None, 130., .3, .2, (1, .07, .03)), l_beaconoff=(None, 0, .6, .2, (.20, .012, .008)), l_flood=(None, 1800., .3, .2, (.86, .93, 1)), l_valve=(None, 26., .3, .1, (1, .42, .10)), l_digit=(None, 210., 0, .3, (1, .16, .04)), l_visor=(None, 0, .6, .06, (.012, .010, .008)),
                l_shade=(None, 60., .5, .5, (1, .62, .30)), l_sky_dead=(None, 14., .3, .3, (.52, .66, .86)), l_sky_pale=(None, 130., .5, .6, (.86, .93, 1)), l_day=(None, 1500., 0, .6, (1, .93, .82)), l_frost=(None, 7., .4, .35, (.42, .56, .80)))
TWO_SIDED = ("l_blade", "l_leaf", "l_sky", "l_man")
NOT_NANITE = ("Sun", "Digit", "Man_", "SkyDoor")

def wall(room, side, at, off=0.):
    x, y, w, d = R_[room][:4]; t = .062 + off
    return dict(s=(at, y + t, 0), n=(at, y + d - t, 180), w=(x + t, at, -90), e=(x + w - t, at, 90))[side]
def middle(a, b, n=0):
    q = [P.hole(d) for d in P.DOORS if set(d[:2]) == {a, b}][n]; return (q[0] + q[2]) / 2, (q[1] + q[3]) / 2
def _in_the_way(n, x, y, z):
    if z > 1.6 or n.startswith(("Room", "Sign", "Sky", "Lawn", "Grass", "Sun", "RoadPaint", "h:lift", "h:ceil", "h:speak", "Shutter", "Big", "Cargo", "Tunnel", "Rails", "HouseFront", "Man", "Sheeting", "Planks", "DoorMat")): return False
    for d in P.DOORS:
        x0, y0, x1, y1 = P.hole(d); cx, cy = (x0 + x1) / 2, (y0 + y1) / 2; hx, hy = ((x1 - x0) / 2 + .4, 1.2) if y0 == y1 else (1.2, (y1 - y0) / 2 + .4)
        if abs(x - cx) < hx and abs(y - cy) < hy: return True
    return False
SUN = lambda t: (23.5 - 21. * t, 29.5 + 9. * math.sin(math.pi * t), 7.92)              # where it is along its rail
MAN = (25.63, 33.4, 90)                                                               # on the sky, across from the lift. x, y, yaw; where his feet are is his size's business
MAN_Z = (1.62, 1.42, 1.05, .32)
# along the main road: who's lit, who's dying (Bad_), who's dead. The dark between them's what makes them lamps
ROAD_LAMPS = ((31.6, "Bad_Road1"), (37.6, "Always"), (45.4, None), (50.6, "Always"), (57.8, None), (64.6, "Bad_Road2"), (69.2, "Always"))
TUBE = (.80, 1., .86)
# what colour the bulbs are, room by room (kelvin, or a colour), and how strong next to the usual
BULBS = dict(exchange=(3700, 1.15), control=(4200, .85), quarantine=(5600, 1.1), barracks=(3500, 1.2), numbers=(3000, 1.), armoury=(4100, 1.2), stores=(3600, 1.2), porch=(3000, 1.5), back_s=((.80, 1., .86), 1.1))
PHONES = [(32.4, 1), (36.3, 1), (39.9, 0)]                                             # the three that ring: x along the island, on its south side? 

def props():
    """mesh, x, y, z, yaw, tag, scale"""
    o = []; r = random.Random(51)
    def a(n, x, y, z=0., yaw=0., tag=None, s=1.): o.append((n, x, y, z, yaw, tag, s))
    def w(n, room, side, at, z=0., off=0., turn=0., tag=None, s=1.): x, y, q = wall(room, side, at, off); a(n, x, y, z, q + turn, tag, s)
    def lamp(room, x, y, tag="Always", yaw=0): a("h:ceilinglight", x, y, R_[room][4] - .005 - (.21 if room in ("barracks", "armoury", "stores") else 0), yaw, tag)
    for q in P.BUILT: a("Room_" + q, *R_[q][:2])
    # ---- the garden
    [a(n, 0, 20) for n in ("Sky", "Lawn", "Grass_0", "Grass_1", "Grass_2", "SunRail")]; a("h:lift", .062, 35., 0, -90)
    for i in range(5):
        for j in range(6): k = (i * 7 + j * 5) % 13; a("Batten_Off" if k in (3, 9) else "Batten_One" if k == 6 else "Batten", 3.2 + 4.9 * i, 22.4 + 4.6 * j, 8.46, 0, "Bad_Sky" if k in (6, 11) else "Always" if k not in (3, 9) else None)
    [a("Tree", *q) for q in ((20.6, 41.6, .05, 20), (6.2, 25.2, .05, 140), (21.4, 24.0, .05, 250), (8.8, 45.0, .02, 80))]; a("Swing", 8.2, 40.6, .05, 24); a("Picnic", 13.0, 33.6, .10, 12); a("Bench", 18.8, 33.8, .06, 96); a("BirdBox", 10.6, 27.4, .04, 200); a("BirdBox", 22.8, 38.8, .04, 120)
    a("a:Gate", 23.6, 22.6, .02, 62); a("a:DryStone", 20.4, 21.2, 0, 4); a("a:DryStone", 24.6, 26.0, 0, 92); a("a:SignPost", 15.6, 26.6, .05, 30); a("h:chair", 15.6, 35.2, .10, 130); a("h:chair", 10.4, 35.0, .10, 244); a("h:chair_down", 11.6, 30.6, .09, 60); a("h:wheelchair", 4.8, 30.8, .06, 150); a("h:iv", 5.6, 30.2, .06)
    w("Sign_1", "garden", "w", 31.9, 2.0, .34); [a("a:Hedge_A" if k % 2 else "a:Hedge_B", 2.6 + 2.5 * k, 47.0, -.12, 0) for k in range(3)]
    # ---- behind it
    for k, y in enumerate((21.2, 23.3, 25.4, 30.3, 32.4, 34.5, 40.0, 42.1, 44.2, 46.3)): w("Flat_A", "backstage", "w", y, 0, .02)
    a("TapeDeck", 26.55, 31.4, 0, -90); a("PaintPots", 27.5, 24.4, 0, 30); a("a:Ladder", 27.88, 32.6, 0, 90); a("PaintPots", 26.6, 50.6, 0, 200); w("Sign_15", "backstage", "e", 26.0, 2.2); w("Sign_15", "backstage", "e", 47.6, 2.2); a("a:Case_Small", 26.6, 14.0, 0, 90); a("a:Case_Small", 26.7, 59.4, 0, 84); a("h:chair", 26.7, 33.2, 0, -80)
    [w("a:Bulkhead", "backstage", "e", y, 3.1, 0, 0, "Bad_Back" if k == 2 else "Always") for k, y in enumerate((16.0, 24.2, 32.4, 41.0, 50.4, 59.0))]; [w("Flat_B", "backstage", "w", y, 0, .02) for y in (17.2, 53.6)]
    # ---- the main road
    a("RoadPaint", 28, 30); [a("ShutterFrame", x, 34., 0, 90) for n, x in P.SHUTTERS[1:4]]; a("ShutterBox", 28.062, 34., 0, -90); a("ShutterBox", 71.938, 34., 0, 90); [a("StripLamp", x, 34., 5.99, 0, t) for x, t in ROAD_LAMPS]
    a("GuardBox", 30.4, 36.7, 0, 180); [a("Jersey", *q) for q in ((32.6, 31.6, 0, 84), (34.4, 35.4, 0, 96), (44.6, 32.2, 0, 90), (46.8, 35.6, 0, 80), (63.4, 32.0, 0, 92))]; a("SandNest", 69.4, 34.6, 0, 90); a("SandWall", 39.6, 32.2, 0, 90); a("Flood", 70.6, 31.2, 0, 74); a("Flood_Off", 40.6, 37.0, 0, 110); a("WireCoil", 34.0, 36.9, 0, 20); a("WireCoil", 34.9, 37.1, 0, -10); a("Ammo_Open", 70.6, 35.4, 0, 100); a("Ammo", 70.7, 34.4, 0, 86); a("h:chair", 30.4, 36.4, .06, 10)
    [w("Sign_%d" % k, "road", s, x, 2.62) for k, s, x in ((3, "n", 35.), (4, "n", 50.), (5, "n", 65.), (7, "s", 36.), (8, "s", 49.), (9, "s", 58.), (10, "s", 67.))]; w("Sign_0", "road", "w", 37.2, 2.4); w("Sign_2", "road", "w", 30.9, 2.4); w("Sign_12", "road", "e", 37.2, 2.4); [w("h:speaker", "road", s, x, 3.6) for s, x in (("n", 39.4), ("s", 53.0), ("n", 68.6))]; a("BodyBag", 47.6, 30.9, 0, 4); a("BodyBag", 45.2, 30.8, 0, -3); a("BodyBag_Open", 56.6, 37.1, 0, 176); a("h:trolley_empty", 43.4, 36.9, 0, 80); a("a:Case_Big", 60.2, 36.8, 0, 6); a("a:Case_Small", 58.8, 36.9, 0, -20); w("q:Boxes", "road", "s", 40.6, 0, .5); [w("Beacon", "road", s, x, 3.2, 0, 0, "Alarm") for s, x in (("n", 31.8), ("s", 47.0), ("n", 59.4), ("s", 70.0))]
    # ---- the exchange
    for k in range(4): x = 32.0 + 1.93 * k; a("Board_%s" % "ABCA"[k], x, 44.94, 0, 180); a("Board_%s" % "BCAB"[k], x, 45.06, 0, 0)
    [w("Board_%s" % "CBAC"[k], "exchange", "e", 40.6 + 1.93 * k) for k in range(5) if k < 4]; [(a("Phone", x, y, .997, q), a("Handset", x, y + (.035 if q == 0 else -.035), 1.142, q)) for x, y, q in ((31.5, 45.72, 0), (34.9, 45.72, 0), (37.6, 45.72, 0), (33.9, 44.28, 180), (37.9, 44.28, 180))]; [a("Stool", x, y, 0, 50 * x) for x, y in ((31.8, 43.4), (33.9, 43.5), (36.2, 43.3), (32.6, 46.6), (35.8, 46.7), (40.2, 42.2))]; a("h:chair_down", 38.4, 42.8, 0, 70)
    a("a:CardsFloor", 38.9, 47.8, .003, 0); a("a:CardsFloor", 31.0, 41.4, .003, 60); [w("a:Shelf_Gaps" if k % 2 else "a:Shelf", "exchange", "n", x) for k, x in enumerate((29.4, 31.6, 38.4, 40.4))]; [w("q:FilingCabinet", "exchange", "w", 39.2 + .5 * k) for k in range(5)]; w("Orders_2", "exchange", "s", 37.2, 1.6); w("WallPhone", "exchange", "w", 48.2); [lamp("exchange", *q) for q in ((32., 42., "Always"), (38., 42., "Bad_Exch"), (35., 49., "Always"))]; w("h:speaker", "exchange", "s", 31.6, 2.9)
    # ---- control
    a("Desk", 46.6, 45., 0, 90); w("PlanWall", "control", "w", 45.); [w("ScreenBank", "control", "e", y) for y in (42.6, 47.6)]; [w("AmpRack", "control", "s", x) for x in (43.0, 43.65, 44.3)]; w("KeyBox", "control", "s", 56.2); w("KeyBox", "control", "n", 44.2); [a("q:Desk", *q) for q in ((52.4, 42.6, 0, 90), (52.4, 47.4, 0, 90))]; [a("h:chair", *q) for q in ((48.2, 44.2, 0, -84), (48.0, 46.4, 0, -100), (53.5, 42.7, 0, 90))]; a("h:chair_down", 53.6, 47.8, 0, 30); [w("q:FilingCabinet", "control", "n", 53.4 + .5 * k) for k in range(6)]; w("Orders_0", "control", "s", 52.4, 1.6); w("Orders_1", "control", "s", 53.0, 1.6); w("Orders_3", "control", "n", 47.2, 1.6); w("Sign_4", "control", "s", 54.4, 2.6); [lamp("control", *q) for q in ((50., 45., "Always"), (55., 49., "Bad_Cont"))]; w("h:speaker", "control", "n", 57.0, 3.6); a("a:CardsFloor", 50.6, 49.0, .003, 90); a("q:Bin", 48.4, 42.4); w("q:PlasticPalm", "control", "e", 51.2, 0, .5); w("a:GunRack", "control", "s", 47.2)
    # ---- quarantine
    a("Sheeting", 65., 38.14); a("Isolation", 65., 47.6, 0, 180); a("h:table", 66.2, 47.8, 0, 90); a("h:strap_floor", 64.0, 45.0, .003, 40); [a("BodyBag" if k != 3 else "BodyBag_Open", 59.3, 41.2 + .92 * k, 0, r.uniform(-4, 4)) for k in range(9)]; [w("SuitRail", "quarantine", "s", x) for x in (60.4, 69.6)]; [a("h:bed_bare", 70.9, y, 0, 90) for y in (40.6, 43.0)]; a("h:bed_bloody", 70.9, 45.4, 0, 90); a("h:curtain_torn", 69.4, 42.0, 0, 90); [a("h:iv", x, y) for x, y in ((69.8, 44.2), (62.0, 50.6))]; [w("h:sink", "quarantine", "n", x) for x in (62.0, 63.2, 64.4)]; w("h:specimens", "quarantine", "n", 67.6); w("h:cabinet", "quarantine", "n", 69.8); a("h:trolley", 68.6, 50.4, 0, 30); a("h:trolley", 61.0, 52.6, 0, 100); a("h:dewar", 70.8, 54.8); a("h:dewar_open", 70.0, 55.0, 0, 50); w("h:lightbox", "quarantine", "e", 47.6, 1.3); w("Sign_5", "quarantine", "s", 62.2, 2.4)
    [lamp("quarantine", *q) for q in ((61., 41.6, "Always"), (69.4, 47.4, "Bad_Quar"), (61., 53., "Always"), (67., 53.4, "Bad_Quar2"))]; w("h:speaker", "quarantine", "w", 50.8, 2.9); a("h:wheelchair", 66.8, 51.8, 0, 200); a("h:trolley_empty", 61.8, 43.0, 0, 66)
    # ---- the shaft
    for z in (0., 6.): [w("HornWall_%s" % ("A" if (k + (z > 0)) % 2 else "B"), "shaft", "n", 30.2 + 3.95 * k, z) for k in range(3)]; w("HornWall_A", "shaft", "w", 55.0 if z else 59.8, z) if z else None; w("HornWall_B", "shaft", "w", 59.4, z) if z else None; w("HornWall_B", "shaft", "e", 55.0, z) if z else None; w("HornWall_A", "shaft", "e", 59.4, z)
    w("HornWall_A", "shaft", "s", 31.0, 6.); w("HornWall_B", "shaft", "s", 39.0, 6.); w("Cabs", "shaft", "w", 53.6); w("Cabs", "shaft", "s", 38.6); w("Cabs", "shaft", "s", 31.0); w("Cabs", "shaft", "w", 60.6); a("CableFall", 35.4, 57.6); w("Sign_6", "shaft", "s", 36.4, 2.5); [w("a:Bulkhead", "shaft", s, q, 3.4) for s, q in (("s", 33.4), ("w", 58.2), ("e", 56.4))]
    # ---- the loft
    [w("AmpRack", "loft", "n", 43.0 + .63 * k) for k in range(22)]; [w("AmpRack", "loft", "s", 43.0 + .63 * k) for k in range(9)]; [w("AmpRack", "loft", "s", 52.0 + .63 * k) for k in range(8)]; [(a("AmpRack", 45.2 + .63 * k, 56.0, 0, 0), a("AmpRack", 45.2 + .63 * k, 55.98, 0, 180)) for k in range(14) if k not in (6,)]; [a("CableTray", 43.6 + 3 * k, y, 2.0) for k in range(5) for y in (54.2, 57.8)]; [w("a:Bulkhead", "loft", "e", y, 2.4) for y in (53.0, 58.6)]; [w("a:Bulkhead", "loft", "w", y, 2.4) for y in (53.4, 58.0)]; a("Stool", 50.0, 54.4); a("a:Case_Small", 56.6, 58.0, 0, 20)
    # ---- the barracks
    [w("a:Bunk", "barracks", "w", y) for y in (15.6, 18.0, 25.6, 28.0)]; [a("a:Bunk", 31.8, y, 0, 90) for y in (16.4, 27.0)]; [w("ArmourStand", "barracks", "e", y, 0, .45) for y in (15.4, 16.8, 18.2, 19.6, 24.4, 25.8)]; w("HelmetShelf", "barracks", "e", 22.0); w("Chalkboard", "barracks", "n", 40.4); a("Dummy", 39.6, 24.6, 0, 200); a("Dummy", 37.4, 18.6, 0, 160); a("q:CanteenTable", 34.6, 21.8, 0, 88); [a("Ammo", *q) for q in ((42.8, 28.8, 0, 0), (42.8, 28.8, .33, 8), (42.1, 28.9, 0, -6))]; [w("q:Lockers", "barracks", "s", x) for x in (38.4, 39.65, 40.9)]; [w("a:GunRack", "barracks", "s", x) for x in (29.6, 32.4)]; w("Sign_7", "barracks", "s", 34.4, 2.3); w("Orders_3", "barracks", "n", 33.8, 1.6); w("Orders_0", "barracks", "n", 33.3, 1.6); a("h:chair_down", 37.0, 22.8, 0, 50)
    [lamp("barracks", *q) for q in ((32., 22., "Always"), (40., 22., "Always"), (36., 27.4, "Always"), (32., 16.4, "Bad_Barr"), (40.4, 16.4, "Always"), (41.4, 27.4, "Bad_Barr2"))]; w("h:speaker", "barracks", "n", 30.2, 2.7); a("q:Bin", 33.4, 24.0); w("h:television", "barracks", "w", 21.0 - 1.2, 0, .5); a("a:Block", 0, 0) if False else None
    # ---- numbers
    w("Organ", "numbers", "w", 22.); a("MicTable", 46.7, 22., 0, 90); a("h:chair", 47.8, 22.1, 0, 94); [w("Tapes", "numbers", "e", y) for y in (15.6, 17.45, 19.3, 21.15, 23.0, 24.85, 26.7)]; w("Tapes", "numbers", "s", 46.0); w("Tapes", "numbers", "s", 52.0); w("YourNumber", "numbers", "n", 46.4, 2.2); [a("TapeDeck", *q) for q in ((51.4, 28.8, 0, 180), (45.0, 17.6, 0, -90))]; a("Phone", 46.75, 21.5, .765, 90); a("Handset", 46.72, 21.5, .91, 90); [lamp("numbers", *q) for q in ((49., 18.4, "Always"), (49., 26.6, "Bad_Num"))]; a("q:Armchair", 51.4, 16.2, 0, 140); w("h:speaker", "numbers", "n", 52.4, 2.7); a("a:CardsFloor", 50.0, 23.6, .003, 20)
    # ---- the armoury, and stores
    [a("MeshWall", x, 22.4) for x in (55.06, 57.06, 61.0)]; [w("a:GunRack", "armoury", "w", y) for y in (15.6, 18.0, 20.4)]; [w("a:GunRack", "armoury", "e", y) for y in (15.6, 18.0)]; a("SentryBase", 60.4, 20.6, 0, 40); a("SentryGun", 60.4, 20.6, 1.03, 200); [a("Ammo" if k != 3 else "Ammo_Open", *q) for k, q in enumerate(((55.0, 24.0, 0, 90), (55.0, 24.7, 0, 84), (55.0, 24.35, .33, 90), (56.4, 26.6, 0, 10), (60.9, 28.6, 0, 92), (60.9, 27.9, 0, 88), (60.9, 28.2, .33, 80)))]; a("q:WorkTable", 60.7, 25.0, 0, 90); w("q:PantryShelves", "armoury", "w", 28.4); lamp("armoury", 58., 26.4, "Always"); lamp("armoury", 58., 17.6, "Bad_Arm"); w("Sign_9", "armoury", "s", 55.4, 2.2); a("ArmourStand", 55.2, 21.4, 0, -60)
    w("Timber", "stores", "w", 26.); a("WireCoil", 64.8, 23.6, 0, 90); a("WireCoil", 65.7, 23.5, 0, 80); [a("f:Crate", *q) for q in ((70.8, 28.8, 0, 90), (70.8, 28.8, .64, 84), (69.6, 29.0, 0, 4))]; w("a:Shelf_Gaps", "stores", "s", 70.4); w("a:Shelf", "stores", "n", 63.6); lamp("stores", 67., 26., "Always"); a("f:Pallet", 64.4, 28.6, 0, 6); a("a:Case_Small", 64.4, 28.6, .15, 20)
    # ---- the turbine hall
    a("Turbine", 74., 9.7); a("Turbine", 74., 15.9); w("SwitchGear", "turbine", "e", 12.8); [a("Truss_16", x, 14., 8.98, 90) for x in (64.4, 68.4, 72.4, 76.4, 80.4)]; a("Nest", 72.4, 13.0, 8.98 - .0 - 1.10, 0); [a("RoofLight", *q) for q in ((66.4, 10.4, 10.99), (74.4, 17.4, 10.99), (78.4, 10.4, 10.99))]; [a("a:BigLamp", x, y, 10.95, 0, t) for x, y, t in ((66.6, 19.2, "Bad_Turb"), (74.4, 12.8, "Power"), (81.8, 18.8, "Always"), (66.6, 8.4, "Power"), (81.8, 8.2, "Power"))]; w("Sign_11", "turbine", "w", 15.4, 2.4); w("Sign_11", "turbine", "n", 69.4, 2.6); [w("h:speaker", "turbine", "s", x, 4.2) for x in (74.,)]; [w("q:Lockers", "turbine", "w", y) for y in (17.4, 18.7)]; a("a:Case_Long", 70.8, 20.8, 0, 88); a("a:Bucket", 79.6, 12.8, 0, 0); a("a:Ladder", 62.12, 9.4, 0, -90); a("BodyBag_Open", 75.0, 12.7, 0, 20); a("q:WorkTable", 65.0, 7.0, 0, 2)
    # ---- the lock
    a("CodePad", 98.7, 29.6, 0, 90); a("BigFrame", 99.94, 34., 0, 90); a("Tunnel", 100.06, 34., 0, 90); a("CargoShaft", P.CARGO, 22.); [a("Rails", 73.4 + 4 * k, 34., 0, -90) for k in range(7) if 73.4 + 4 * k < 97]; [a("a:BigLamp", x, y, 11.15, 0, t) for x, y, t in ((78., 28., "Always"), (78., 40., "Bad_Lock"), (87., 34., "Always"), (94., 27.4, "Always"), (94., 40.6, "Always"))]
    [a("SandNest", *q) for q in ((93.8, 30.0, 0, 100), (93.8, 38.0, 0, 80))]; [a("SandWall", *q) for q in ((86.0, 30.2, 0, 92), (85.8, 38.2, 0, 86), (90.6, 41.6, 0, 6))]; [a("Jersey", *q) for q in ((80.0, 31.6, 0, 88), (80.4, 36.6, 0, 94), (83.0, 26.0, 0, 30), (76.6, 38.4, 0, 60))]; [a("a:Case_Big", *q) for q in ((97.4, 27.6, 0, 8), (97.6, 41.2, 0, 92), (83.6, 43.8, 0, 10))]; [a("a:Case_Small", *q) for q in ((95.8, 27.2, 0, 20), (96.0, 41.0, 0, -8), (96.0, 41.0, .75, 12), (85.4, 43.8, 0, 40))]; [a("a:Case_Long", *q) for q in ((74.0, 42.6, 0, 4), (87.8, 24.0, 0, 88))]
    [a("Flood", *q) for q in ((96.6, 30.2, 0, 60), (96.6, 37.8, 0, 120), (74.2, 24.0, 0, -50))]; [a("Ammo", *q) for q in ((95.0, 31.4, 0, 90), (95.0, 36.4, 0, 80), (88.4, 30.4, 0, 10))]; a("Ammo_Open", 95.1, 30.6, 0, 100); w("Sign_12", "lock", "w", 38.4, 2.8); w("Sign_12", "lock", "n", 87., 2.6); w("Sign_13", "lock", "n", 80., 2.62); w("Sign_14", "lock", "n", 94., 2.62); w("Sign_11", "lock", "s", 78., 2.62); w("Sign_0", "lock", "e", 27.2, 3.0); w("h:speaker", "lock", "w", 42.6, 4.4); [w("Beacon", "lock", s, q, z, 0, 0, "Alarm") for s, q, z in (("e", 29.0, 5.2), ("e", 39.0, 5.2), ("s", 87.8, 5.0), ("s", 96.2, 5.0), ("n", 76., 4.4), ("w", 30.6, 4.6))]; a("BodyBag", 82.2, 41.6, 0, 70); a("a:Crane", 0, 0, -50) if False else None; w("Orders_1", "lock", "s", 85.4, 1.6); a("WireCoil", 82.4, 33.0, 0, 90); a("WireCoil", 82.3, 34.9, 0, 88); a("WireCoil", 82.5, 31.2, 0, 96)
    # ---- the gallery
    [a("Skylight", 80., y, 5.70) for y in (49.6, 56.2)]; [w("Frame_%s" % k, "gallery", s, q) for k, s, q in (("A", "s", 75.0), ("B", "s", 77.4), ("A", "s", 84.8), ("A", "n", 75.), ("B", "n", 78.), ("A", "n", 81.), ("B", "n", 84.), ("A", "n", 86.2), ("B", "w", 48.0), ("A", "w", 55.4), ("A", "e", 48.6), ("B", "e", 57.6))]; [a("GalleryBench", *q) for q in ((76.4, 53., 0, 90), (84.4, 50.4, 0, 80))]; [a("Ropes", 80. + 3.2 * math.cos(q), 53. + 3.2 * math.sin(q), 0, math.degrees(q) + 90) for q in (.4, 1.5, 2.6, 4.2, 5.3)]; w("Sign_13", "gallery", "s", 82., 2.7); w("h:speaker", "gallery", "e", 55.0, 4.4); a("q:PlasticPalm", 73.0, 59.0); a("q:PlasticPalm", 87.0, 47.2)
    # ---- the porch
    a("HouseFront", 88.06, 46. + 9.4); a("DoorMat", 94., 54.9); w("CoatHooks", "porch", "w", 53.6); w("HallTable", "porch", "e", 52.6); w("Sign_14", "porch", "s", 91.2, 2.5) if False else None; a("q:Armchair", 90.0, 48.0, 0, -40); a("q:Armchair", 98.4, 48.4, 0, 60); a("h:low_table", 97.0, 49.6, 0, 20); w("a:Dresser", "porch", "e", 50.4); w("q:MirrorWall", "porch", "w", 50.0) if False else None; a("PorchLamp", 94.9, 55.64, 2.3, 0); [a("a:Hedge_A" if k % 2 else "a:Hedge_B", 89.6 + 2.4 * k, 59.1, 0, 0) for k in range(5)]; lamp("porch", 94., 51., "Always"); w("Frame_B", "porch", "w", 48.4); w("q:Boxes", "porch", "s", 97.4, 0, .5); a("a:Lantern", 98.6, 52.7, .78) if False else None
    # ---- second time round: what a place collects
    [a("q:Desk", *q) for q in ((40.2, 49.2, 0, 90), (31.2, 49.0, 0, 270))]; a("h:chair", 39.2, 49.3, 0, 90); a("q:Boxes", 41.2, 51.0, 0, 200); a("q:LaundryTrolley", 33.6, 48.4, 0, 30); a("h:chair", 30.0, 42.6, 0, 60); a("q:PlasticPalm", 41.2, 39.2); w("a:Shelf", "exchange", "s", 39.6); w("a:Shelf_Gaps", "exchange", "s", 29.6)
    [a("AmpRack", 50.0 + .63 * k, 50.4, 0, 180) for k in range(4)]; a("q:Desk", 45.2, 40.6, 0, 180); a("h:chair", 45.2, 41.5, 0, 176); a("ArmourStand", 57.2, 50.6, 0, 130); a("q:Boxes", 57.0, 39.2, 0, 100); a("a:CardsFloor", 55.4, 44.6, .003, 40); [a("Ammo", *q) for q in ((57.3, 45.0, 0, 90), (57.3, 45.7, 0, 84))]; a("q:Armchair", 49.4, 40.2, 0, 160); a("h:low_table", 48.4, 40.6, 0, 20)
    a("h:curtain", 62.6, 53.0, 0, 90); a("h:bed", 60.6, 54.6, 0, 0); a("h:chair_down", 64.6, 42.6, 0, 100); a("f:Bedding", 66.0, 44.2, 0, 30); a("h:anaesthesia", 68.8, 52.6, 0, 200)
    [a("a:Bunk", 35.4 + 0 * k, y, 0, 90) for k, y in enumerate((17.2,))]; a("q:WorkTable", 40.4, 21.2, 0, 90); [a("h:chair", x, 21.2, 0, q) for x, q in ((39.4, 88), (41.5, -92))]; a("Ammo_Open", 40.5, 21.6, .90, 20); a("a:Case_Long", 42.8, 27.0, 0, 90); a("q:LaundryTrolley", 33.2, 15.4, 0, 80); a("SandWall", 33.8, 18.4, 0, 8); w("a:Shelf_Gaps", "barracks", "n", 42.8) if False else None; a("BodyBag", 38.0, 25.6, 0, 100)
    a("h:chair_down", 48.4, 20.0, 0, 20); a("q:Desk", 46.0, 27.0, 0, 0); a("h:television", 45.4, 24.8, 0, -70); a("q:PlasticPalm", 53.2, 28.0)
    a("a:Case_Small", 64.0, 18.0, 0, 30); a("Ammo", 80.6, 17.8, 0, 40); a("a:Case_Big", 82.4, 20.6, 0, 6); a("h:chair", 81.8, 11.4, 0, -80); a("Flood_Off", 69.0, 19.6, 0, 200); [a("f:Pallet", *q) for q in ((63.5, 14.9, 0, 4), (63.5, 14.9, .15, 10))]
    # ---- the way round
    [a("h:ceilinglight", x, 13., 2.395, 0, "Always" if k in (0, 3) else "Bad_BS%d" % k) for k, x in enumerate((31., 39., 47., 55., 60.5))]; [w("Sign_15", "back_s", "s", x, 1.7) for x in (42., 53.)]; a("a:Case_Small", 33.4, 12.6, 0, 88); a("BodyBag", 51.0, 12.5, 0, 0)
    import furnish; o += [q + (1.,) for q in furnish.more("lockdown")]
    return [q for q in o if not _in_the_way(*q[:4])]

def lights():
    """kind, x, y, z, lumens, kelvin or colour, reach m, tag, extra"""
    o = []
    for n, x, y, z, yaw, tag, s in props():
        c, q = math.cos(math.radians(yaw + 90)), math.sin(math.radians(yaw + 90))
        if n == "h:ceilinglight" and tag:
            big = z > 3.7; col, more = next((BULBS[r] for r, v in R_.items() if r in BULBS and v[0] < x < v[0] + v[2] and v[1] < y < v[1] + v[3]), (4300, 1.)); o.append(("rect", x, y, z - .08, (5200. if big else 3400.) * more, col, 14. if big else 9., tag, dict(w=1.1, h=.5)))
        elif n in ("Batten", "Batten_One"): o.append(("rect", x, y, z - .52, 9000. if n == "Batten" else 4200., 5200, 17., tag, dict(w=1.5, h=.2)))
        elif n == "StripLamp" and tag: o.append(("rect", x, y, z - 1.56, 9000. if tag == "Always" else 5600., TUBE, 14., tag, dict(w=1.9, h=.24)))
        elif n == "a:BigLamp" and tag: o.append(("spot", x, y, z - 2.9, 26000., 3500, 22., tag, dict(cone=62., aim=(x + .01, y, 0.))))
        elif n == "a:Bulkhead": o.append(("point", x + .42 * c, y + .42 * q, z - .12, 950., 2900, 11., tag or "Always", dict(r=5.)))
        elif n == "Beacon": o.append(("point", x + .34 * c, y + .34 * q, z, 900., (1., .06, .03), 11., "Alarm", dict(r=5.)))
        elif n == "Flood": o.append(("spot", x + .22 * c, y + .22 * q, 3.08, 15000., 5600, 20., "Always", dict(cone=38., aim=(x + 9 * c, y + 9 * q, .6))))
        elif n == "RoofLight": o.append(("spot", x, y, z - .12, 13000., (.60, .74, 1.), 22., "Always", dict(cone=40., aim=(x + 1.0, y + .6, 0.))))
        elif n == "Skylight": o.append(("rect", x, y, z - .18, 21000., (.86, .93, 1.), 16., "Always", dict(w=4.8, h=3.8)))
        elif n == "MicTable": o.append(("point", x - .16, y + .48, 1.12, 420., 2600, 7., "Always", dict(r=5.)))
        elif n == "Organ": o.append(("spot", x + 1.8, y, 3.1, 5200., 3200, 6., "Always", dict(cone=34., aim=(x, y, 1.4))))
        elif n == "PlanWall": o.append(("rect", x + .5, y, 2.6, 900., (.42, .85, .66), 8., "Always", dict(w=3.4, h=6., aim=(x + 5, y, 1.4))))
        elif n == "ScreenBank": o.append(("rect", x - .7, y, 1.5, 420., (.55, .95, .78), 5., "Always", dict(w=.9, h=2., aim=(x - 5, y, 1.2))))
        elif n == "Isolation": o += [("rect", x + d, y, 3.5, 2900., 5600, 8., "Always" if d < 0 else "Bad_Iso", dict(w=1.2, h=.2)) for d in (-1.2, 1.2)]
        elif n == "YourNumber": o.append(("point", x + .8, y - .3, z + .28, 26., (1., .06, .03), 3., "Always", dict(r=3.)))
        elif n == "Desk": o.append(("rect", x + .6, y, 1.75, 700., (.62, .98, .82), 5., "Always", dict(w=.6, h=4., aim=(x + 2, y, .7))))
    sx, sy, sz = SUN(.30); o += [("spot", sx, sy, sz - 1.0, 60000., 3000, 30., "Sun", dict(cone=66., aim=(13., 34., 0.)))]
    o += [("spot", 35.4, 57.4, 12.6, 30000., 3900, 18., "Always", dict(cone=30., aim=(35.4, 57.6, 0.))), *[("spot", x, 57.0, .25, 5200., (1., .55, .26), 15., "Always", dict(cone=52., aim=q)) for x, q in ((35.4, (35.4, 62., 5.)), (32.0, (28., 58., 6.)), (38.8, (42., 58., 6.)))], ("point", 35.4, 55.2, 2.2, 160., (1., .3, .12), 8., "Always", dict(r=6.))]                     # him, sitting in it
    o += [("point", 57.2, 54.6, 1.6, 90., (1., .5, .2), 6., "Always", dict(r=20.)), ("point", 48.4, 54.4, 1.5, 120., (1., .5, .2), 7., "Always", dict(r=20.)), ("point", 48.4, 57.8, 1.5, 120., (1., .5, .2), 7., "Always", dict(r=20.))]                       # valves
    o += [("rect", 106., 34., 5.4, 60000., 4600, 40., "Day", dict(w=7., h=8., aim=(90., 34., 2.))), ("rect", 111.6, 34., 6.4, 42000., 4600, 26., "Day", dict(w=7., h=8., aim=(96., 34., 1.)))]
    o += [("point", 94.9, 55.9, 2.0, 420., 2600, 7., "Always", dict(r=5.)), ("spot", 94., 59.6, 3.7, 5200., (.40, .56, .95), 12., "Always", dict(cone=70., aim=(94., 55.6, 1.2)))]                          # outside the front door
    o += [("point", 80., 34., 7., 2400., 4000, 18., "Always", dict(r=40.)), ("point", 71., 14., 5., 900., (.6, .74, 1.), 14., "Always", dict(r=40.))]
    return o
def doors():
    """a, b, x, y, turned, width, height, two leaves, which leaf"""
    o = []
    for d in P.DOORS:
        if d[2] > 1.85: continue
        x0, y0, x1, y1 = P.hole(d); o.append((d[0], d[1], (x0 + x1) / 2, (y0 + y1) / 2, 0 if y0 == y1 else 90, d[2], P.door_height(d), d[2] > 1, "sky" if d[0] == "garden" else None))
    return o + [("porch", "nowhere", 94., 55.5, 0, .98, 2.08, False, "house")]

# ---- what works. x, y, z, yaw
ROOM_BOXES = [r for r in R_ if R_[r][5]]
DIALS = [(98.7 - .135, 29.6 + .21 - .14 * k, 1.22) for k in range(4)]
KEYS = [(56.2, 38.062 + .10, 1.31, 0), (44.2, 51.938 - .10, 1.31, 180)]
POWER = (83.938 - .64, 12.8, 1.11, 90)                                                # the blades' hinge, on the switchgear's slate
CALLS = [(0, 36.3, 44.28, .997, 180, "Bay_C"), (1, 33.3, 45.72, .997, 0, "StripLamp"), (2, 32.4, 44.28, .997, 180, None)]      # which call, where the phone is, and what's going to do it
LAMP_TRAP = 50.6
WIRES = [("road", "s", 42.9), ("exchange", "s", 33.0), ("barracks", "n", 37.8), ("numbers", "s", 50.6), ("turbine", "w", 11.0), ("quarantine", "n", 65.9)]
# levers on the desk, along its own x; it's turned 90, so along the plan's y
DESK = (46.6, 45.)
SWITCHES = [("Shutter", "West", -1.8), ("Shutter", "Bay_B", -.9), ("Shutter", "Bay_C", 0.), ("Shutter", "Bay_D", .9), ("Shutter", "East", 1.8), ("Lights", None, -1.35), ("Rain", None, -.45), ("Guns", None, .45)]
SHUTTER_SAID = dict(West="the garden end", Bay_B="by Control", Bay_C="by the armoury", Bay_D="by quarantine", East="the lock")
BOARDS = [("gallery", "lock", "n"), ("porch", "lock", "n"), ("turbine", "lock", "s")]
TIMBER = (62.4, 26., 1.0, -90)
SENTRIES = [(94.0, 30.4, 180), (94.0, 37.6, 180)]
THINGS = [("WEDGE", 70.3, 22.3, 1.02, 40), ("WEDGE", 35.2, 21.6, .80, 10), ("SYRINGE", 68.4, 50.5, .93, 20), ("SYRINGE", 61.2, 52.8, .93, 80), ("BOLT", 94.40, 55.47, 1.18, 180), ("ORDERS", 98.6, 52.55, .82, 0), ("THE_LOCK", 53.0, 38.16, 1.6, 0), ("THE_LOCK", 85.4, 22.16, 1.6, 0), ("THE_LOCK", 46.75, 21.72, .80, 90), ("CALLS", 37.2, 38.16, 1.6, 0), ("ROTA", 33.8, 29.84, 1.6, 180), ("ORDERS", 33.3, 29.84, 1.6, 180), ("HOLD_SHUT", 98.5, 39.5, .95, 0)]
# who
WARDENS = [(36.0, 25.6, 90, [(36, 25), (36, 32.4), (47, 33.6), (59, 34.6), (67.2, 34.2), (59, 33.4), (45, 34.8), (31, 34)]), (38.2, 20.4, 90, [(38, 20.4), (36, 27), (36, 33.6), (30.5, 33), (36, 33), (49, 34.4)]), (66.0, 33.4, 180, [(66, 33.4), (58, 32.8), (58, 27), (58, 33), (67, 32.6), (67, 26)]), (52.6, 47.0, 200, [(52, 46), (50.5, 41), (50, 35), (43.6, 34.4), (50, 35), (54.6, 49)]), (86., 32., 180, [(86, 32), (76, 34), (79, 41), (90, 42), (96, 34), (89, 26)])]
PERCHES = [(68.4, 11.8, 7.93), (72.4, 17.6, 7.93), (76.4, 12.6, 7.93), (80.4, 18.0, 7.93), (72.4, 13.0, 7.98), (99.70, 34.0, 9.84), (80.0, 31.6, .82), (83.0, 26.0, .82), (76.6, 38.4, .82), (80.4, 36.6, .82), (34.4, 35.4, .82), (44.6, 32.2, .82), (46.8, 35.6, .82), (63.4, 32.0, .82)]            # the trusses; the frame of the big door; and on the blocks in the road, like anybody
ANNOUNCER, ZERO = (35.4, 58.2, -90), (64.2, 48.0, -90)
_L = random.Random(12)
LOOKERS = [(80. + 4.6 * math.cos(q) + _L.uniform(-.7, .7), 53. + 4.0 * math.sin(q) + _L.uniform(-.7, .7), k % 3) for k, q in enumerate((.2, 1.1, 1.9, 2.9, 3.7, 4.5, 5.4))]
GAZE = (74.6, 48.4, 85.4, 57.6)
VISITORS = [(93.55, 56.55, True), (94.65, 56.75, False)]
WAYS_IN = [(74.0, 34.), (70.0, 33.), (36., 24.), (50., 34.), (78., 20.)]
PICKUPS = [("GUN", 60.68, 25.02, .902, 120), ("MAGAZINE", 60.7, 25.4, .902, 20), ("MAGAZINE", 60.7, 24.6, .902, 80), ("MAGAZINE", 56.4, 26.6, .33, 0), ("MAGAZINE", 95.0, 36.4, .33, 10), ("MAGAZINE", 40.4, 21.8, .902, 40), ("MAGAZINE", 70.5, 34.4, .33, 0), ("BANDAGE", 69.0, 43.0, 0, 0), ("BANDAGE", 52.3, 42.4, .77, 30), ("BANDAGE", 34.6, 22.4, .77, 0), ("BANDAGE", 97.0, 49.7, .47, 0), ("BANDAGE", 65.0, 7.1, .902, 0), ("BATTERY", 40.2, 49.4, .77, 0), ("BATTERY", 46.0, 27.2, .77, 60), ("BLOOD_BAG", 61.2, 52.4, .93, 0), ("BLOOD_BAG", 70.4, 54.2, 0, 0), ("TIN", 13.2, 33.8, .20, 0), ("TIN", 12.6, 33.3, .20, 40), ("TIN", 34.4, 21.0, .77, 0), ("ORGAN", 68.6, 50.2, .93, 40), ("BLOOD_BAG", 88.2, 43.9, 0, 0), ("BANDAGE", 87.6, 26.4, 0, 0), ("MAGAZINE", 82.6, 42.6, 0, 0)]
START = (-1.0, 34.)
if __name__ == "__main__": q = props(); print(len(q), "pieces", len(lights()), "lights", len(doors()), "doors")
