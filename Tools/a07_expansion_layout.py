"""
a07_expansion_layout.py - the layout of the A-07 expansion (pure data, no unreal).

Four new areas added to /Game/Maps/AH_A07_Photoreal (Docs/A07_EXPANSION.md):

  STAFF WING (ground, z 0)   off the admin hall's east end: a corridor north from the Link, a staff hall,
                             a canteen, the security office, two dorms and the showers.
  UPPER FLOOR (z 385)        over Maintenance: the chamber's south catwalk is extended east and climbs to a
                             landing at the chamber's east wall; a door leads into the upper hall, the
                             control room (windows looking down into the chamber) and the upper office.
  SUB-LEVEL (z -384)         stairs down from a pump access room south of Maintenance into the flooded
                             service level: landing, pump room, service tunnel, sump, a crawlway and a
                             hidden cache under the chamber floor.
  OUTDOOR YARD (z ~0)        the tunnel-exit clearing becomes a fenced loading yard with a vehicle bay:
                             the extraction point (Tools/build_photoreal_exterior_ue59.py builds it).

Used by Tools/build_photoreal_a07_ue59.py (ground zones + blockout-style walls, doorways cut into the
old walls), Tools/build_photoreal_expansion_ue59.py (the upper floor, the sub-level, stairs, catwalk,
water, doors, lights, enemies, mission points), Tools/build_photoreal_exterior_ue59.py (facade, yard)
and Tools/gen_forest_terrain.py (stairwell hole, yard pad). Units: UE cm, +X east, +Y north.
"""

STOREY = 384.0
UPPER_Z = 385.0        # upper floor top (1 cm above the kit ceiling top under it, so nothing z-fights)
SUB_Z = -384.0         # sub-level floor top
WALL_H = 330.0         # blockout-style wall height (the shell treats >= 250 as a full storey)
WALL_T = 28.0

# ----------------------------------------------------------------------------- ground zones (go in B.ZONES)
# name, x0, x1, y0, y1, storeys, style
GROUND_ZONES = [
    ("StaffLink", 4000, 4400, 230, 1500, 1, "admin_hall"),
    ("StaffHall", 4000, 6250, 1500, 1900, 1, "admin_hall"),
    ("Canteen", 4400, 5500, 550, 1500, 1, "office"),
    ("Security", 5500, 6250, 550, 1500, 1, "server"),
    ("DormA", 4000, 4750, 1900, 2600, 1, "storage"),
    ("DormB", 4750, 5500, 1900, 2600, 1, "storage"),
    ("Showers", 5500, 6250, 1900, 2600, 1, "medical"),
    ("PumpAccess", 12300, 13100, -2600, -1600, 1, "plant"),
]
# ground zones whose floor the expansion lays itself (the stairwell is a hole in it)
NO_FLOOR_ZONES = {"PumpAccess"}

# New blockout-style ground walls: axis ("x" = runs along X at y = line, "y" = runs along Y at x = line),
# line, a, b. Openings in them are cut by GROUND_CUTS (same as the old walls).
GROUND_WALLS = [
    ("y", 4400, 230, 1500),            # StaffLink | void + Canteen
    ("x", 550, 4400, 4700),            # Canteen south over the void (the airlock's north wall does the rest)
    ("x", 550, 6000, 6250),            # Security south over the void
    ("y", 6250, 1850, 2600),           # hall end + Showers east (the Observation's west wall does 550-1850)
    ("x", 1500, 4400, 6250),           # hall south: Canteen + Security north
    ("y", 5500, 550, 1500),            # Canteen | Security
    ("x", 1900, 4000, 6250),           # hall north
    ("x", 2600, 4000, 6250),           # north outside wall
    ("y", 4000, 1500, 2600),           # west outside wall (hall end + DormA)
    ("y", 4750, 1900, 2600),           # DormA | DormB
    ("y", 5500, 1900, 2600),           # DormB | Showers
    ("y", 12300, -2600, -1600),        # PumpAccess west
    ("y", 13100, -2600, -1600),        # PumpAccess east
    ("x", -2600, 12300, 13100),        # PumpAccess south
]

# Doorways cut into ground walls (new or old): axis, line, a, b, header bottom (None = no header: open to
# the ceiling). The shell builds the jambs, the header and the lintel.
GROUND_CUTS = [
    ("x", 230, 4110, 4330, 250.0),     # Link -> StaffLink (keeps a 100 cm wall stub at the corner)
    ("y", 4400, 905, 1095, 246.0),     # StaffLink -> Canteen
    ("x", 1500, 4800, 5100, 262.0),    # hall -> Canteen (double door)
    ("x", 1500, 5780, 5970, 246.0),    # hall -> Security
    ("x", 1900, 4280, 4470, 246.0),    # hall -> DormA
    ("x", 1900, 5030, 5220, 246.0),    # hall -> DormB
    ("x", 1900, 5800, 5960, 250.0),    # hall -> Showers (open doorway, no door)
    ("x", -1600, 12590, 12810, 246.0), # Maintenance -> PumpAccess
]

# Old two-storey walls the shell keeps to one storey (the expansion builds their upper storey with the
# control room windows and the landing door): axis, line, a, b
STOREY2_CAPS = [
    ("y", 11200, -1600, -250),
]

# ----------------------------------------------------------------------------- doors (AAHDoor)
# label, x, y, floor z, yaw (90 = in a wall along X), width, height, double, locked, tags
DOORS = [
    ("EXP_Door_StaffLink", 4220, 230, 0.0, 90, 176.0, 230.0, True, False, []),
    ("EXP_Door_Canteen_Side", 4400, 1000, 0.0, 0, 140.0, 226.0, False, False, []),
    ("EXP_Door_Canteen", 4950, 1500, 0.0, 90, 236.0, 236.0, True, False, []),
    ("EXP_Door_Security", 5875, 1500, 0.0, 90, 140.0, 226.0, False, False, []),
    ("EXP_Door_DormA", 4375, 1900, 0.0, 90, 140.0, 226.0, False, False, []),
    ("EXP_Door_DormB", 5125, 1900, 0.0, 90, 140.0, 226.0, False, False, []),
    ("EXP_Door_PumpAccess", 12700, -1600, 0.0, 90, 170.0, 226.0, False, False, []),
    ("EXP_Door_UpperLanding", 11200, -1490, UPPER_Z, 0, 160.0, 226.0, False, False, []),
    ("EXP_Door_ControlRoom", 11750, -1380, UPPER_Z, 90, 140.0, 226.0, False, False, []),
    ("EXP_Door_UpperOffice", 12750, -1380, UPPER_Z, 90, 140.0, 226.0, False, False, []),
]

# ----------------------------------------------------------------------------- upper floor (z 385)
# name, x0, x1, y0, y1, style  (one storey, ceiling at the kit height)
UPPER_ZONES = [
    ("UpperHall", 11200, 13200, -1600, -1380, "a07_corridor"),      # 2.2 m (narrow, like the ground floor)
    ("ControlRoom", 11200, 12300, -1380, -250, "observation"),
    ("UpperOffice", 12300, 13200, -1380, -250, "office"),
]
# wall lines of the upper floor: axis, line, a, b, openings [(a, b, kind)]  kind: door | pass | window
UPPER_WALLS = [
    ("y", 11200, -1600, -250, [(-1578, -1402, "door"), (-1006, -494, "window")]),   # the chamber side
    ("x", -1600, 11200, 13200, []),
    ("x", -250, 11200, 13200, []),
    ("y", 13200, -1600, -250, []),
    ("x", -1380, 11200, 13200, [(11655, 11845, "door"), (12655, 12845, "door")]),
    ("y", 12300, -1380, -250, []),
]

# the south catwalk's extension in the chamber + the steps up to the landing at the east wall
CATWALK_EXT = {
    "x0": 9960.0, "x1": 10900.0, "y0": -1742.0, "y1": -1638.0, "deck_z": 300.0,
    "steps_x1": 11080.0,                       # 5 steps, 300 -> 385
    "landing": (11080.0, 11186.0, -1742.0, -1290.0),
}

# ----------------------------------------------------------------------------- sub-level (z -384)
# name, x0, x1, y0, y1, style, clear height (None = the kit storey), flooded
SUB_ZONES = [
    ("SubLanding", 12300, 13100, -2600, -1600, "plant", None, False),
    ("PumpRoom", 11000, 12300, -2600, -1600, "plant", None, True),
    ("ServiceTunnel", 8200, 11000, -2600, -2360, "tunnel", None, True),     # 2.4 m
    ("Sump", 7600, 8200, -2600, -1800, "tunnel", None, True),
    ("Crawlway", 9340, 9460, -2360, -1500, "tunnel", 130.0, False),
    ("Cache", 9000, 9800, -1500, -900, "storage", None, False),
]
SUB_WALLS = [
    ("y", 13100, -2600, -1600, []),
    ("x", -1600, 11000, 13100, []),
    ("x", -2600, 7600, 13100, []),
    ("y", 12300, -2600, -1600, [(-2200, -1900, "pass")]),
    ("y", 11000, -2360, -1600, []),
    ("x", -2360, 8200, 11000, [(9340, 9460, "low")]),
    ("y", 8200, -2360, -1800, []),
    ("y", 7600, -2600, -1800, []),
    ("x", -1800, 7600, 8200, []),
    ("y", 9340, -2360, -1500, []),          # crawlway sides (low walls, 130)
    ("y", 9460, -2360, -1500, []),
    ("x", -1500, 9000, 9800, [(9340, 9460, "low")]),
    ("x", -900, 9000, 9800, []),
    ("y", 9000, -1500, -900, []),
    ("y", 9800, -1500, -900, []),
]
SUB_WATER_Z = SUB_Z + 26.0

# the stairwell: PumpAccess (z 0) down to SubLanding (z -384), running south along the east wall
STAIR = {"x0": 12920.0, "x1": 13080.0, "y_top": -1960.0, "y_bottom": -2480.0}
STAIRWELL = (12900.0, 13100.0, -2490.0, -1960.0)     # open in the PumpAccess floor (+ a hole in the terrain)

# ----------------------------------------------------------------------------- outdoor yard
YARD_PAD = (15350.0, 18600.0, -2700.0, 500.0)        # flat ground (terrain z -2)
VEHICLE_BAY = (17100.0, 18100.0, -2300.0, -1200.0)   # open on the north side (the road turns in)
YARD_FENCE = [(15330.0, -2600.0), (18500.0, -2600.0), (18500.0, -1000.0)]   # south + east (road side stays open)
EVAC_POINT = (17600.0, -1750.0)                      # the bay's gate controller

# ----------------------------------------------------------------------------- side routes the dress pass keeps
# clear (+ the plan checks): the main ROUTE stays the mission route
EXTRA_ROUTES = [
    [(4220, 0), (4220, 1000), (4220, 1700), (4950, 1700), (4950, 1200), (4950, 1700), (5875, 1700),
     (5875, 1100), (5875, 1700), (4375, 1700), (4375, 2250), (4375, 1700), (5125, 1700), (5125, 2250),
     (5125, 1700), (5880, 1700), (5880, 2250)],
    [(4220, 1000), (4700, 1000)],
    [(12700, -900), (12700, -1800), (13000, -1800)],
]

# ----------------------------------------------------------------------------- enemies (sparse and scary)
# kind: husk | rogue, x, y, z, yaw, role
#   ambush  - stands still in the dark until you're close or loud, screams, charges
#   crawler - lies in the water and comes after you (crawls) when you pass
#   stalker - watches from the control room window, keeps out of sight, hunts you on the upper floor
#   yard    - in the treeline at the yard; comes out when you signal extraction
ENEMIES = [
    ("EXP_Husk_Showers", "husk", 6080, 2480, 0.0, 40.0, "ambush"),      # facing the corner
    ("EXP_Husk_Sump", "husk", 7800, -2000, SUB_Z, 0.0, "crawler"),
    ("EXP_Rogue_ControlRoom", "rogue", 11330, -760, UPPER_Z, 180.0, "stalker"),
    ("EXP_Husk_Yard", "husk", 18300, 300, 0.0, 200.0, "yard"),
]

# ----------------------------------------------------------------------------- pickups (reward the detours)
# label, kind (Mag | Bandage | Battery), x, y, z
PICKUPS = [
    ("EXP_Pickup_Mag_Security", "Mag", 6050, 1300, 80.0),
    ("EXP_Pickup_Bandage_Canteen", "Bandage", 4600, 750, 80.0),
    ("EXP_Pickup_Battery_DormB", "Battery", 5350, 2450, 2.0),
    ("EXP_Pickup_Mag_ControlRoom", "Mag", 12150, -400, UPPER_Z + 80.0),
    ("EXP_Pickup_Battery_UpperOffice", "Battery", 13050, -1100, UPPER_Z + 2.0),
    ("EXP_Pickup_Mag_Cache", "Mag", 9650, -1050, SUB_Z + 2.0),
    ("EXP_Pickup_Bandage_Cache", "Bandage", 9150, -1050, SUB_Z + 2.0),
    ("EXP_Pickup_Mag_Sump", "Mag", 7700, -1900, SUB_Z + 2.0),
]


# ----------------------------------------------------------------------------- narrow corridors
# Everything above is in the OLD (wide-corridor) coordinates on the ground storey; a07_narrow.py moves the
# corridor walls in (and the staff link / staff hall too), so the ground data is warped here, once, for every
# consumer. The upper floor and the sub-level are written narrow already.
try:
    import a07_narrow as _N
except ImportError:          # run from another folder: the editor scripts put Tools/ on sys.path first
    _N = None
if _N is not None:
    GROUND_ZONES = [_N.map_zone(z) for z in GROUND_ZONES]
    GROUND_WALLS = [_N.map_wall(*w) for w in GROUND_WALLS]
    GROUND_CUTS = [_N.map_cut(*c) for c in GROUND_CUTS]
    DOORS = [((d[0],) + _N.map_point(d[1], d[2], d[3]) + tuple(d[3:])) if d[3] < 10.0 else d for d in DOORS]
    EXTRA_ROUTES = [[_N.map_point(x, y) for (x, y) in r] for r in EXTRA_ROUTES]
    ENEMIES = [((e[0], e[1]) + _N.map_point(e[2], e[3], e[4]) + tuple(e[4:])) for e in ENEMIES]
    PICKUPS = [((p[0], p[1]) + _N.map_point(p[2], p[3], p[4]) + tuple(p[4:])) for p in PICKUPS]
    # the corner where the staff link's west wall (the server room's east wall, moved east) meets the hall
    GROUND_ZONES.append(("StaffNook", 4000, 4110, 1500, 1590, 1, "admin_hall"))


def all_zone_rects():
    """Every zone of every level: (name, level, x0, x1, y0, y1)."""
    out = [(z[0], "ground", z[1], z[2], z[3], z[4]) for z in GROUND_ZONES]
    out += [(z[0], "upper", z[1], z[2], z[3], z[4]) for z in UPPER_ZONES]
    out += [(z[0], "sub", z[1], z[2], z[3], z[4]) for z in SUB_ZONES]
    return out
