"""
dress_photoreal_a07_ue59.py - run INSIDE the Unreal Editor 5.9 with /Game/Maps/AH_A07_Photoreal open, after
Tools/build_photoreal_a07_ue59.py. Then run Tools/setup_realistic_lighting_ue59.py (it sets the lumens).

Dresses the photoreal A-07 map the way Epic dressed the Derelict Corridor sample (recipes measured from its
3775 actors - Docs/PHOTOREAL_MAP.md):
  services  rusty pipe runs (ASY_RustedPipe_02 / WhitePipe / DarkPipe packed level blueprints) on brackets
            40 cm under the ceiling, wall cable runs 70 cm under it, hanging cable sags in the plant rooms and
            the server room, junction / electrical boxes and switches, wall + ceiling vents and fans
  furniture by what each room is (reception desk + chairs, store shelves / crates / pallets, server
            cabinets + cable spaghetti, generator + maintenance tanks / boxes / ladders / toolbox / handtruck,
            medical tables + chairs, observation desks, corridor chairs / cardboard, chamber rubble / tarps / beams)
            - tables are raised under the pickups that used to lie on the old blockout desks
  scatter   pebble clusters (ASY_Pebbles_0x) and concrete / wood debris along the wall bases, rubble piles
  decals    leaks, cracks, plaster patches, dirt, mud, oil, broken glass, ceiling water stains at about the
            sample's density; HELP / THIS WAY graffiti only at four story spots; puddles (water planes)
  lights    real fixtures (hanging fluorescents + tubes, pendant domes, caged bulkheads, wall lamps). About one
            in four works: Admin's working ones are on (some flicker, AH_FlickerLight), A-07's are
            AH_PoweredLight (on when you restore power, dead at the breach), red caged emergency lights in A-07
            (AH_EmergencyLight). Every light is tagged RENDER_Class_<type> for the render rig.
            The gameplay lights (A07_Red*, *PowerLamp, flicker lights) are KEPT and moved into a fixture;
            every other old point light inside the building is deleted (in this map only).
Everything new: label PR_<Area>_<Piece>_<n>, folder Photoreal/<Area>/Dressing, tags AH_Photoreal +
AH_Photoreal_Dressing. Seeded: a re-run deletes the AH_Photoreal_Dressing actors and places the same again.
A 120 cm path along the mission route, every door's swing, the mission devices and the pickups stay clear.

NOT saved: run the lighting rig, press P, PIE, Ctrl+S.
"""

import importlib
import math
import os
import random
import sys
import zlib

import unreal


def _tools_dir():
    try:
        return os.path.dirname(os.path.abspath(__file__))
    except NameError:
        return os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools")


if _tools_dir() not in sys.path:
    sys.path.insert(0, _tools_dir())
import build_photoreal_a07_ue59 as B  # noqa: E402  (the shell's placement code + kit lookup)
if "STUB" not in dir(unreal):
    B = importlib.reload(B)             # pick up edits to the shell script inside one editor session

TAG = "[PhotoA07 Dress]"
DRESS_TAG = "AH_Photoreal_Dressing"
SEED = 2612
WORKING_RATIO = 0.16          # room fixtures that still work (most of the facility is dark)
POOL_SPACING = 1250.0         # corridors: one working fixture every ~12 m, a hard pool of light between dark
POOL_FLICKER = 0.35           # of those, how many flicker
FLICKER_RATIO = 0.5           # of Admin's working lights, how many flicker (AH_FlickerLight)
DECAL_WALL_PER_M = 0.8        # wall decals per metre of wall face (the sample's hallways: ~0.6-1.0; grimier now)
DECAL_FLOOR_PER_M2 = 0.12     # floor cracks (Ind_Decal_Concrete_Crack_20), dirt, mud, oil
DECAL_CEIL_PER_M2 = 0.08
# Extra Fab / Megascans packs the user adds (anything under /Game/Fab): picked up by name, placed by style.
# category: (name keywords, styles it goes in, per metre of wall face, collide, offset from the wall cm)
FAB_ROOT = "/Game/Fab"
FAB_RULES = [
    ("restroom", ("toilet", "urinal", "sink", "basin", "washbasin", "bathtub", "bidet"),
     ("medical",), 0.22, True, None),
    ("trashbag", ("trash_bag", "trashbag", "garbage_bag", "bin_bag", "plastic_bag"),
     ("admin_hall", "a07_corridor", "tunnel", "plant", "storage", "office", "chamber"), 0.05, False, None),
    ("barrel", ("barrel", "drum", "oil_drum"), ("plant", "tunnel", "chamber"), 0.05, True, None),
    ("furniture", ("chair", "table", "mattress", "bed", "sofa", "couch", "nightstand", "drawer", "wardrobe",
                   "cabinet", "dresser", "stool"),
     ("storage", "office", "observation", "server"), 0.08, True, None),
    ("rubble", ("rubble", "debris", "chunk", "brick", "concrete_piece", "broken"),
     ("admin_hall", "a07_corridor", "tunnel", "plant", "chamber", "storage", "airlock"), 0.25, False, (8, 80)),
    ("trash", ("trash", "garbage", "can_", "bottle", "cup", "paper", "newspaper", "wrapper", "food", "crumpled",
               "litter", "carton", "box_food", "pizza", "soda", "plastic"),
     ("admin_hall", "a07_corridor", "tunnel", "plant", "storage", "office", "medical", "server", "chamber",
      "observation", "airlock", "lab"), 0.45, False, (6, 70)),
]
FAB_MAX_SIZE = 420.0          # cm: anything bigger isn't a prop (buildings, terrain, whole rooms)
FAB_NAMES = []                # filled in main() from the asset registry

SET_DOOR_LOOK = True          # AHDoor LeafMaterial / FrameMaterial -> kit materials (looks only)

DC = "/Game/DerelictCorridor"
MAT = dict(B.MAT)
MAT.update({
    "tube_on": DC + "/Materials/MaterialInstances/Emissive/MI_Emissive_05.MI_Emissive_05",
    "tube_off": DC + "/Materials/MaterialInstances/Detail/MI_Tubes_Off.MI_Tubes_Off",
    "lamp_on": DC + "/Materials/MaterialInstances/Emissive/MI_Emissive_01.MI_Emissive_01",
    "bulkhead": DC + "/Assets/Fab/Megascans/3D/Ind_Ware_Light_Bulkhead_Metal_Caged_01/MI_Ind_Ware_Light_Bulkhead_Metal_Caged_01.MI_Ind_Ware_Light_Bulkhead_Metal_Caged_01",
    "water": DC + "/Materials/MasterMaterials/M_Water.M_Water",
    "water2": DC + "/Materials/MaterialInstances/Water/MI_Water_02.MI_Water_02",
    "door_leaf": DC + "/Assets/Fab/Megascans/Surfaces/Urb_Wall_Plaster_Old_09/MI_Urb_Wall_Plaster_Old_09_A.MI_Urb_Wall_Plaster_Old_09_A",
    "rubble_b": DC + "/Assets/Fab/Megascans/3D/Ind_Rubble_Pile_Concrete_M_01/MI_Ind_Rubble_Pile_Concrete_M_01_B.MI_Ind_Rubble_Pile_Concrete_M_01_B",
    "gravel_b": DC + "/Assets/Fab/Megascans/3D/Ind_Con_Pile_Rubble_Gravel_Patch_01/MI_Ind_Con_Pile_Rubble_Gravel_Patch_01_B.MI_Ind_Con_Pile_Rubble_Gravel_Patch_01_B",
})
BP = DC + "/Assets/Blueprints/"
DECALS = DC + "/Assets/Fab/Megascans/Decals/"

# Packed level blueprints: local bounds measured from the sample map (pivot = actor origin)
ASY_BOUNDS = {
    "ASY_Pebbles_01": ((-19, -20, -16), (19, 20, 16)), "ASY_Pebbles_02": ((-53, -47, -16), (53, 47, 16)),
    "ASY_Pebbles_03": ((-56, -27, -16), (56, 27, 16)), "ASY_Pebbles_04": ((-34, -29, -16), (34, 29, 16)),
    "ASY_Pebbles_05": ((-86, -16, -16), (86, 16, 16)), "ASY_Pebbles_06": ((-156, -42, -16), (156, 42, 16)),
    "ASY_RubblePile_01": ((-126, -113, -16), (126, 113, 39)), "ASY_RubblePile_02": ((-123, -131, -16), (123, 131, 36)),
    "ASY_RubblePile_03": ((-173, -143, -16), (173, 143, 30)),
    "ASY_RustedPipe_02": ((-16, -16, -16), (513, 16, 21)), "ASY_RustedPipe_01": ((-16, -16, -16), (513, 16, 24)),
    "ASY_WhitePipe_02": ((-16, -16, -16), (513, 16, 25)), "ASY_PlasticPipe_01": ((-16, -16, -16), (513, 16, 16)),
    "ASY_Dolley_01": ((-40, -38, -16), (40, 38, 61)),
}
# Pebble / rubble clusters sit 16-18 cm above the module origin in the sample (on the floor top)
ASY_FLOOR_Z = 16.0

WALL_DECALS = ["Ind_Decal_Leak_10/MI_Ind_Decal_Leak_10_%s" % c for c in "ABDEGHI"] + \
              ["Ind_Decal_Leak_18/MI_Ind_Decal_Leak_18_%s" % c for c in "ADE"] + \
              ["Ind_Decal_Leak_02/MI_Ind_Decal_Leak_02_%s" % c for c in "CDE"] + \
              ["Ind_Decal_Leak_07/MI_Ind_Decal_Leak_07_A", "Ind_Decal_Leak_Concrete_01/MI_Ind_Decal_Leak_Concrete_01_A",
               "Ind_Decal_Leak_Concrete_03/MI_Ind_Decal_Leak_Concrete_03_A", "Ind_Decal_Leak_Rust_02/MI_Ind_Decal_Leak_Rust_02_A",
               "Ind_Decal_Leak_Tiled_01/MI_Ind_Decal_Leak_Tiled_01_B", "Ind_Decal_Patch_Concrete_01/MI_Ind_Decal_Patch_Concrete_01_D",
               "Ind_Decal_Patch_Concrete_Narrow_01/MI_Ind_Decal_Patch_Concrete_Narrow_01_B",
               "Ind_Decal_Patch_Concrete_Plaster_01/MI_Ind_Decal_Patch_Concrete_Plaster_01_D", "Ind_Decal_Leak_06/MI_Ind_Decal_Leak_06"]
FLOOR_DECALS = ["Nature_Decal_Debris_Dirt_02/MI_Nature_Decal_Debris_Dirt_02_B"] * 4 + \
               ["Nature_Decal_Debris_Dirt_02/MI_Nature_Decal_Debris_Dirt_02_A",
                "Ind_Decal_Concrete_Crack_20/MI_Ind_Deca_Sheet_Glass_01_I", "Ind_Decal_Concrete_Crack_20/MI_Ind_Deca_Sheet_Glass_01_H",
                "Ind_Decal_Concrete_Crack_20/MI_Ind_Deca_Sheet_Glass_01_F", "Ind_Aba_Decal_Dirt_Tiled_01/MI_Ind_Aba_Decal_Dirt_Tiled_01_A",
                "Nature_Decal_Stain_Mud_09/MI_Nature_Decal_Stain_Mud_09", "Ind_Decal_Leak_07/MI_Ind_Decal_Leak_07_B",
                "Misc_Decal_Mat_Running_01/MI_Misc_Decal_Mat_Running_01_B"]
PLANT_FLOOR_DECALS = ["Urb_Decal_Stain_Oil_04/MI_Urb_Decal_Stain_Oil_04", "Ind_Decal_Leak_Rust_02/MI_Ind_Decal_Leak_Rust_02_B"]
CEIL_DECALS = ["Ind_Decal_Leak_Concrete_03/MI_Ind_Decal_Leak_Concrete_03_C"] * 3 + \
              ["Misc_Decal_Mat_Running_01/MI_Misc_Decal_Mat_Running_01_D", "Misc_Decal_Mat_Running_01/MI_Misc_Decal_Mat_Running_01_C",
               "Ind_Decal_Patch_Concrete_01/MI_Ind_Decal_Patch_Concrete_01_C", "Nature_Decal_Stain_Mud_02/MI_Nature_Decal_Stain_Mud_02"]
PLANT_WALL_DECALS = ["Urb_Decal_Panel_Metal_Rusty_01/MI_Urb_Decal_Panel_Metal_Rusty_01"]
GRAFFITI = {"help": "Urb_Decal_Graffiti_Help_01/MI_Urb_Decal_Graffiti_Help_01_A",
            "help2": "Urb_Decal_Graffiti_Help_01/MI_Urb_Decal_Graffiti_Help_01_B",
            "thisway": "Urb_Decal_Graffiti_Thisway_01/MI_Urb_Decal_Graffiti_Thisway_01_B",
            "thisway2": "Urb_Decal_Graffiti_Thisway_01/MI_Urb_Decal_Graffiti_Thisway_01_A"}

# room styles that get services (pipes / cables) and how dense the scatter is
SERVICES = {"admin_hall": "cables", "a07_corridor": "both", "plant": "both", "chamber": "both", "tunnel": "both",
            "airlock": "pipes", "server": "cables", "storage": "cables"}
SCATTER = {"admin_hall": 0.95, "office": 0.6, "lab": 0.55, "server": 0.5, "storage": 0.9, "medical": 0.55,
           "plant": 1.1, "a07_corridor": 1.1, "airlock": 0.6, "observation": 0.6, "chamber": 1.2, "tunnel": 1.3}
# per style: wall-lined furniture (mesh, weight, collide, mount)  mount: floor | wall_z<cm>
FURNITURE = {
    "office": [("SM_Urb_Office_Heater_White_Old_01", 2, True, "floor"), ("SM_Ind_Ware_Storage_Cabinet_Metal_Rusty_01", 2, True, "floor"),
               ("SM_Res_Furn_Chair_Metal_Armless_01", 2, True, "floor"), ("SM_Ind_Ware_Storage_Sheet_Cardboard_Flat_06_A", 1, False, "floor")],
    "lab": [("SM_Ind_Ware_Storage_Cabinet_Metal_Rusty_01", 2, True, "floor"), ("SM_Res_Furn_Stool_Metal_Worn_01", 2, True, "floor"),
            ("SM_Ind_Ware_Storage_Shelf_Metal_Rusted_01", 1, True, "floor"), ("SM_Urb_Office_Heater_White_Old_01", 1, True, "floor")],
    "server": [("SM_Ind_Ware_Cabinet_Electric_Metal_Dirty_01", 3, True, "floor"), ("SM_Urb_Street_ElectricalBox_Metal_Worn_02", 3, True, "floor"),
               ("SM_Urb_Road_Cabinet_Electric_Metal_01", 2, True, "floor"), ("SM_Ind_Ware_Equipment_Cable_Rubber_Black_01", 2, False, "floor")],
    "storage": [("SM_Ind_Ware_Storage_Shelf_Metal_Rusted_01", 4, True, "floor"), ("SM_Ind_Ware_Storage_Crate_Trap_Covered_03", 2, True, "floor"),
                ("SM_Ind_Ware_Storage_Pallet_Wood_Worn_01", 2, False, "floor"), ("SM_Ind_Ware_Storage_Crate_Plastic_White_01", 2, True, "floor")],
    "medical": [("SM_Ind_Ware_Storage_Cabinet_Metal_Rusty_01", 3, True, "floor"), ("SM_Res_Furn_Chair_Metal_Armless_01", 2, True, "floor"),
                ("SM_Res_Furn_Stool_Metal_Worn_01", 1, True, "floor"), ("SM_Urb_Office_Heater_White_Old_01", 1, True, "floor")],
    "plant": [("SM_Ind_AbaFact_Tank_Gas_Metal_Worn_02", 3, True, "floor"), ("SM_Ind_Ware_Cabinet_Electric_Metal_Dirty_01", 2, True, "floor"),
              ("SM_Urb_Road_Cabinet_Electric_Metal_01", 2, True, "floor"), ("SM_Ind_Ware_Equipment_Ladder_Metal_01", 1, True, "floor"),
              ("SM_Ind_OW_Equipment_Toolbox_Metal_Green_01", 1, True, "floor"), ("SM_Ind_Ware_Storage_Shelf_Metal_Rusted_01", 1, True, "floor"),
              ("ASY_Dolley_01", 1, True, "floor")],
    "airlock": [("SM_Ind_Ware_Storage_Cabinet_Metal_Rusty_01", 4, True, "floor"), ("SM_Ind_Ware_Storage_Crate_Plastic_White_01", 1, True, "floor"),
                ("SM_Res_Furn_Stool_Metal_Worn_01", 1, True, "floor")],
    "observation": [("SM_Ind_Ware_Storage_Cabinet_Metal_Rusty_01", 2, True, "floor"), ("SM_Res_Furn_Chair_Metal_Armless_01", 1, True, "floor"),
                    ("SM_Urb_Office_Heater_White_Old_01", 1, True, "floor")],
    "admin_hall": [("SM_Res_Furn_Chair_Metal_Armless_01", 1, True, "floor"), ("SM_Ind_Ware_Storage_Sheet_Cardboard_Flat_06_A", 1, False, "floor"),
                   ("SM_Urb_Office_Heater_White_Old_01", 1, True, "floor")],
    "a07_corridor": [("SM_Urb_Road_Cabinet_Electric_Metal_01", 2, True, "floor"), ("SM_Ind_AbaFact_Tank_Gas_Metal_Worn_02", 1, True, "floor"),
                     ("SM_Ind_Ware_Storage_Sheet_Cardboard_Flat_06_A", 1, False, "floor"), ("ASY_Dolley_01", 1, True, "floor")],
    "chamber": [("SM_Ind_Ware_Storage_Crate_Trap_Covered_03", 2, True, "floor"), ("SM_Ind_Ware_Storage_Pallet_Wood_Worn_01", 1, False, "floor"),
                ("SM_Ind_AbaFact_Tank_Gas_Metal_Worn_02", 1, True, "floor"), ("SM_Ind_Ware_Cabinet_Electric_Metal_Dirty_01", 1, True, "floor")],
    "tunnel": [("SM_Ind_AbaFact_Tank_Gas_Metal_Worn_02", 1, True, "floor"), ("SM_Urb_Road_Cabinet_Electric_Metal_01", 1, True, "floor")],
}
FURNITURE_STEP = {"office": 260, "lab": 300, "server": 170, "storage": 230, "medical": 280, "plant": 220, "airlock": 200,
                  "observation": 330, "admin_hall": 700, "a07_corridor": 600, "chamber": 520, "tunnel": 650}
WALL_BOXES = [("SM_Urb_Street_ElectricalBox_Metal_Worn_01", 150.0, 0.0), ("SM_Ind_Fact_Panel_ElectricalBox_Metal_Worn_01", 135.0, 0.0),
              ("SM_Ind_Aba_Box_Electric_Metal_Worn_01", 210.0, 90.0), ("SM_Ind_Aba_Box_Electric_Metal_Worn_02", 190.0, 90.0),
              ("SM_Ind_Aba_Box_Electric_Metal_Pristine_01", 230.0, 90.0)]
DEBRIS = ["SM_Ind_Rubble_Debris_Concrete_Pack_01_%s" % c for c in "ABCDEF"] + \
         ["SM_Ind_Rubble_Debris_Plank_Wood_Broken_01", "SM_His_Med_Debris_Piece_Wood_Damaged_02",
          "SM_Ind_Rubble_Pile_Debris_Concrete_M_01", "SM_Ind_Rubble_Pile_Debris_Concrete_M_05"]
FALLEN_TILES = ["SM_Tile_04", "SM_Tile_05", "SM_Tile_06", "SM_Tile_01"]
TILE_GROUPS = ["SM_TileGroup_01_%s" % c for c in "ABCEGHIJKLMNO"] + ["SM_TileGroup_02_%s" % c for c in "BCDFHNO"]
TILED_STYLES = ("office", "lab", "medical", "server", "admin_hall", "observation")


def log(msg):
    unreal.log("%s %s" % (TAG, msg))


def warn(msg):
    unreal.log_warning("%s %s" % (TAG, msg))


# ============================================================================ geometry
def rect_poly(cx, cy, hx, hy, yaw=0.0):
    pts = []
    for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        dx, dy = B.rot2(sx * hx, sy * hy, yaw)
        pts.append((cx + dx, cy + dy))
    return pts


def point_in_poly(x, y, poly):
    inside = False
    j = len(poly) - 1
    for i in range(len(poly)):
        xi, yi = poly[i]
        xj, yj = poly[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi + 1e-9) + xi:
            inside = not inside
        j = i
    return inside


def _cross(p1, p2, p3, p4):
    def o(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    return (o(p3, p4, p1) > 0) != (o(p3, p4, p2) > 0) and (o(p1, p2, p3) > 0) != (o(p1, p2, p4) > 0)


def _seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    L2 = dx * dx + dy * dy
    t = 0.0 if L2 == 0 else max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / L2))
    return math.hypot(px - (ax + t * dx), py - (ay + t * dy))


def poly_seg_dist(poly, a, b):
    if point_in_poly(a[0], a[1], poly) or point_in_poly(b[0], b[1], poly):
        return 0.0
    for k in range(len(poly)):
        if _cross(a, b, poly[k], poly[(k + 1) % len(poly)]):
            return 0.0
    d = min(_seg_dist(p[0], p[1], a[0], a[1], b[0], b[1]) for p in poly)
    for k in range(len(poly)):          # a polygon edge passing close to the segment's ends
        c, e = poly[k], poly[(k + 1) % len(poly)]
        d = min(d, _seg_dist(a[0], a[1], c[0], c[1], e[0], e[1]), _seg_dist(b[0], b[1], c[0], c[1], e[0], e[1]))
    return d


def polys_overlap(p, q):
    ax0, ax1 = min(v[0] for v in p), max(v[0] for v in p)
    ay0, ay1 = min(v[1] for v in p), max(v[1] for v in p)
    bx0, bx1 = min(v[0] for v in q), max(v[0] for v in q)
    by0, by1 = min(v[1] for v in q), max(v[1] for v in q)
    if ax1 < bx0 or bx1 < ax0 or ay1 < by0 or by1 < ay0:
        return False
    if any(point_in_poly(v[0], v[1], q) for v in p) or any(point_in_poly(v[0], v[1], p) for v in q):
        return True
    for i in range(len(p)):
        for j in range(len(q)):
            if _cross(p[i], p[(i + 1) % len(p)], q[j], q[(j + 1) % len(q)]):
                return True
    return False


def local_bounds(name):
    if name in ASY_BOUNDS:
        return ASY_BOUNDS[name]
    return B.KIT.local_bounds(name)


def footprint(name, loc, rot, scale):
    b = local_bounds(name)
    if b is None:
        return None
    lo, hi = b
    pts = []
    for x, y in ((lo[0], lo[1]), (hi[0], lo[1]), (hi[0], hi[1]), (lo[0], hi[1])):
        v = B.rotate3((x * scale[0], y * scale[1], 0.0), *rot)
        pts.append((loc[0] + v[0], loc[1] + v[1]))
    return pts


def yaw_facing(n):
    """Yaw that turns a Megascans prop's front (local +Y, back at -Y) to face direction n."""
    return math.degrees(math.atan2(-n[0], n[1]))


def yaw_of(n):
    """Yaw that points local +X along n."""
    return math.degrees(math.atan2(n[1], n[0]))


def h32(*parts):
    return zlib.crc32(("|".join(str(p) for p in parts)).encode("utf-8")) & 0xFFFFFFFF


# ============================================================================ the dressing plan
def _narrow(x, y):
    """A hand-placed spot written for the old wide corridors -> the narrow ones (a07_narrow.py)."""
    if getattr(B, "NARROW", False):
        return tuple(B.N.map_point(x, y))
    return (x, y)


class Dress(object):
    def __init__(self, records, shell):
        self.records = records
        self.shell = shell
        self.pieces = []
        self.label = B.Labeller()
        self.keepout = []            # polygons nothing may overlap
        self.caps = []               # (a, b, radius) capsules along the route
        self.occupied = []           # footprints of placed props
        self.moves = []              # (label of a kept gameplay light, (x, y, z), (roll, pitch, yaw))
        self.faces = []
        self.notes = []
        self.counts = {}

    # -------------------------------------------------------------- keep-outs
    def build_keepouts(self):
        r = B.ROUTE_HALF_WIDTH + 15.0
        for route in [B.ROUTE] + list(getattr(B, "EXTRA_ROUTES", [])):
            for i in range(len(route) - 1):
                self.caps.append((route[i], route[i + 1], r))
        for rec in self.records:
            cls, lo, hi = rec["cls"], rec["lo"], rec["hi"]
            cx, cy = (lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5
            if cls == "AHDoor":
                yaw = rec["yaw"]
                along = (hi[1] - lo[1]) * 0.5 if abs(math.sin(math.radians(yaw))) < 0.5 else (hi[0] - lo[0]) * 0.5
                leaf = max(60.0, along - 15.0)
                # both sides of the wall, as deep as a leaf is long (they swing away from you)
                self.keepout.append(rect_poly(rec["loc"][0], rec["loc"][1], leaf + 35.0, along + 20.0, yaw))
            elif cls == "FacilityInteractionPoint":
                self.keepout.append(rect_poly(rec["loc"][0], rec["loc"][1], 150.0, 150.0))
            elif cls == "AHPickup":
                self.keepout.append(rect_poly(cx, cy, 55.0, 55.0))
            elif cls == "GauntAnomaly":
                self.keepout.append(rect_poly(cx, cy, 130.0, 130.0))
            elif cls == "StaticMeshActor" and (rec["label"] in B.KEEP_LABELS or rec["label"].startswith("A07S_")
                                               or (rec["label"].startswith("A07K_") and ("_Steel" in rec["label"]
                                                                                        or "_Collision" in rec["label"]))):
                m = 45.0 if "Stair" in rec["label"] or "Deck" in rec["label"] else 30.0
                self.keepout.append([(lo[0] - m, lo[1] - m), (hi[0] + m, lo[1] - m), (hi[0] + m, hi[1] + m),
                                     (lo[0] - m, hi[1] + m)])
            elif cls == "StaticMeshActor" and set(rec["tags"]) & B.HIDE_TAGS:
                pass                              # the generator frames: dressed on purpose
        # the breach Gaunt's release point (FacilityMissionDirector default)
        self.keepout.append(rect_poly(7900.0, -1350.0, 140.0, 140.0))
        # every opening in a wall: keep the doorway and a metre either side clear
        for o in self.shell.openings:
            c = (o["a"] + o["b"]) * 0.5
            w = (o["b"] - o["a"]) * 0.5 + 15.0
            if o["axis"] == "x":
                self.keepout.append(rect_poly(c, o["line"], w, 110.0))
            else:
                self.keepout.append(rect_poly(o["line"], c, 110.0, w))

    def blocked(self, fp, route=True, occupied=True):
        for poly in self.keepout:
            if polys_overlap(fp, poly):
                return True
        if route:
            for a, b, r in self.caps:
                if poly_seg_dist(fp, a, b) < r:
                    return True
        if occupied:
            for q in self.occupied:
                if polys_overlap(fp, q):
                    return True
        return False

    # -------------------------------------------------------------- spawning
    def add(self, zone, pname, mesh, loc, rot=(0.0, 0.0, 0.0), scale=(1.0, 1.0, 1.0), mats=None, collide=True,
            tags=None, hidden=False, cls=None, extra=None):
        p = B.piece("dress", zone[0], self.label(zone[0], pname), mesh, loc, rot, scale, mats, collide, "Dressing",
                    tags, hidden, cls, extra)
        self.pieces.append(p)
        self.counts[pname] = self.counts.get(pname, 0) + 1
        return p

    def prop(self, zone, pname, mesh, xy, yaw=0.0, scale=(1.0, 1.0, 1.0), collide=True, bottom=0.0, mats=None,
             route=True, occupy=True, check=True, roll=0.0, pitch=0.0, z=None, tags=None):
        """A floor prop centred (by its bounds) at xy, standing on `bottom`. Returns the piece or None if it
        would block the route / a door / a device / another prop."""
        if mesh.startswith("ASY_"):
            loc = (xy[0], xy[1], (B.ORIGIN_Z + ASY_FLOOR_Z if z is None else z))
            fp = footprint(mesh, loc, (roll, pitch, yaw), scale)
            if fp is None or (check and self.blocked(fp, route, occupy)):
                return None
            p = self.add(zone, pname, mesh, loc, (roll, pitch, yaw), scale, None, collide,
                         cls="bp:" + BP + mesh + "." + mesh)
        else:
            if not B.KIT.has(mesh):
                self.notes.append("missing mesh " + mesh)
                return None
            if z is not None:
                loc = B.place_centred(mesh, (xy[0], xy[1], z), yaw, scale, roll=roll, pitch=pitch)
            else:
                loc = B.place_centred(mesh, xy, yaw, scale, bottom_z=bottom, roll=roll, pitch=pitch)
            fp = footprint(mesh, loc, (roll, pitch, yaw), scale)
            if fp is None or (check and self.blocked(fp, route, occupy)):
                return None
            p = self.add(zone, pname, mesh, loc, (roll, pitch, yaw), scale, mats, collide, tags)
        if occupy:
            self.occupied.append(fp)
        return p

    # -------------------------------------------------------------- wall faces
    def build_faces(self):
        for L in self.shell.lines:
            for iv in L["intervals"]:
                if iv["kind"] not in ("solid", "window"):
                    continue
                for side in (1.0, -1.0):
                    mid = (iv["a"] + iv["b"]) * 0.5
                    x, y = B.line_point(L, mid, side * 60.0)
                    zone = B.zone_at(x, y)
                    if zone is None:
                        continue
                    n = (0.0, side) if L["axis"] == "x" else (side, 0.0)
                    a, b = iv["a"] + 40.0, iv["b"] - 40.0
                    # keep to the part of the face inside this room
                    if L["axis"] == "x":
                        a, b = max(a, zone[1] + 30.0), min(b, zone[2] - 30.0)
                    else:
                        a, b = max(a, zone[3] + 30.0), min(b, zone[4] - 30.0)
                    if b - a < 60.0:
                        continue
                    self.faces.append({"L": L, "a": a, "b": b, "side": side, "n": n, "zone": zone,
                                       "window": iv["kind"] == "window", "high": iv["top"] > 500.0})

    def face_point(self, f, t, out):
        """World xy at position t along face f, `out` cm from the wall surface into the room."""
        return B.line_point(f["L"], t, f["side"] * (12.0 + out))

    def wall_prop(self, f, t, pname, mesh, collide=True, z=None, scale=(1.0, 1.0, 1.0), roll=0.0, gap=1.0,
                  route=True, occupy=True, mats=None, tags=None, check=True):
        b = local_bounds(mesh)
        if b is None:
            return None
        if roll:
            depth = (b[1][2] - b[0][2]) * scale[2]     # rolled 90: local Z sticks out of the wall
        else:
            depth = (b[1][1] - b[0][1]) * scale[1]
        xy = self.face_point(f, t, gap + depth * 0.5)
        yaw = yaw_facing(f["n"])
        if z is None:
            return self.prop(f["zone"], pname, mesh, xy, yaw, scale, collide, route=route, occupy=occupy,
                             mats=mats, tags=tags, check=check)
        return self.prop(f["zone"], pname, mesh, xy, yaw, scale, collide, z=z, roll=roll, route=route,
                         occupy=occupy, mats=mats, tags=tags, check=check)

    # -------------------------------------------------------------- furniture
    def furniture(self):
        for f in self.faces:
            style = f["zone"][6]
            items = FURNITURE.get(style)
            if not items or f["window"]:
                continue
            rng = random.Random(h32(SEED, "furn", f["zone"][0], round(f["L"]["line"]), round(f["a"]), f["side"]))
            step = FURNITURE_STEP.get(style, 400)
            t = f["a"] + rng.uniform(0.2, 1.0) * step * 0.6
            pool = [it for it in items for _ in range(it[1])]
            while t < f["b"] - 40.0:
                mesh, _, collide, _ = rng.choice(pool)
                p = self.wall_prop(f, t, prop_name(mesh), mesh, collide)
                if p is not None:
                    self.on_top(f, p, mesh, rng)
                t += step * rng.uniform(0.7, 1.4)

    def on_top(self, f, p, mesh, rng):
        """Small things on shelves / pallets / tables."""
        zone = f["zone"]
        if "Pallet" in mesh and rng.random() < 0.8:
            top = p["loc"][2] + 12.0
            m = rng.choice(["SM_Ind_Ware_Storage_Sheet_Cardboard_Flat_06_A", "SM_Ind_Ware_Storage_Crate_Plastic_White_01",
                            "SM_Ind_Ware_Storage_Crate_Trap_Covered_03"])
            loc = B.place_centred(m, self._piece_centre(p), p["rot"][2] + rng.uniform(-8, 8), bottom_z=top)
            if loc:
                self.add(zone, "PalletLoad", m, loc, (0.0, 0.0, p["rot"][2]), collide=False)
        elif "Shelf" in mesh:
            for lvl, zt in ((0, 180.0),):          # the shelf boards' heights aren't known: only on top
                if rng.random() < 0.45:
                    m = rng.choice(["SM_Ind_Ware_Storage_Crate_Plastic_White_01", "SM_Ind_Container_Oil_Plastic_Pack_01_B",
                                    "SM_Ind_Container_Metal_Set_01_D", "SM_Ind_Ware_Storage_Sheet_Cardboard_Flat_06_B"])
                    c = self._piece_centre(p)
                    dx, dy = B.rot2(rng.uniform(-60, 60), 0.0, p["rot"][2])
                    loc = B.place_centred(m, (c[0] + dx, c[1] + dy), p["rot"][2] + rng.uniform(-10, 10), bottom_z=zt)
                    if loc:
                        self.add(zone, "ShelfItem", m, loc, (0.0, 0.0, p["rot"][2]), collide=False)

    def _piece_centre(self, p):
        b = local_bounds(p["mesh"])
        lc = ((b[0][0] + b[1][0]) * 0.5 * p["scale"][0], (b[0][1] + b[1][1]) * 0.5 * p["scale"][1], 0.0)
        off = B.rotate3(lc, *p["rot"])
        return (p["loc"][0] + off[0], p["loc"][1] + off[1])

    def rooms(self):
        """The set pieces that make each room what it is."""
        Z = {z[0]: z for z in B.ZONES}
        table = "SM_Ind_Ware_Furn_Table_Wood_Worn_01_A"
        chair = "SM_Res_Furn_Chair_Metal_Armless_01"
        stool = "SM_Res_Furn_Stool_Metal_Worn_01"
        # tables wherever a pickup used to lie on a blockout desk / bench / bed: the pickup lies on the new top
        for rec in self.records:
            if rec["cls"] != "AHPickup" or rec["lo"][2] < 20.0 or rec["lo"][2] > 200.0:
                continue
            zone = B.zone_at(rec["loc"][0], rec["loc"][1])
            if zone is None or zone[0] == "Chamber":
                continue
            top = rec["lo"][2]
            sz = top / 77.0
            p = self.prop(zone, "Table", table, (rec["loc"][0] + 20.0, rec["loc"][1] + 10.0), 0.0, (1.0, 1.0, sz),
                          True, check=False)
            if p:
                self.prop(zone, "Chair", chair, (rec["loc"][0] + 25.0, rec["loc"][1] - 75.0), 170.0, route=True)
        # reception: the desk faces the entrance corridor; more chairs + a cabinet row
        rz = Z["Reception"]
        self.prop(rz, "Chair", chair, (560, 1000), 200.0)
        self.prop(rz, "Chair", chair, (300, 640), 75.0)
        for x in (155, 270, 385):
            self.prop(rz, "Locker", "SM_Ind_Ware_Storage_Cabinet_Metal_Rusty_01", (x, 1470), 180.0)
        # lab: three benches where the old ones stood, stools, samples on top
        lz = Z["Lab"]
        for x in (1550, 1910, 2300):
            p = self.prop(lz, "Bench", table, (x, 960), 0.0, (1.15, 1.0, 1.1))
            if p:
                for k in range(3):
                    rng = random.Random(h32("lab", x, k))
                    m = rng.choice(["SM_Ind_Container_Metal_Set_01_A", "SM_Ind_Container_Metal_Set_01_E",
                                    "SM_Ind_Container_Oil_Plastic_Pack_01_C", "SM_Ind_Container_Metal_Set_01_C"])
                    loc = B.place_centred(m, (x + rng.uniform(-60, 60), 960 + rng.uniform(-25, 25)), rng.uniform(0, 360),
                                          bottom_z=77.0 * 1.1)
                    if loc:
                        self.add(lz, "Sample", m, loc, (0.0, 0.0, rng.uniform(0, 360)), collide=False)
                self.prop(lz, "Stool", stool, (x - 40, 880), 0.0)
        # server: rows of cabinets where the racks stood, cable spaghetti overhead + on the floor
        sz_ = Z["Server"]
        for x in (2940, 3180, 3420, 3660):
            self.prop(sz_, "ServerCabinet", "SM_Urb_Street_ElectricalBox_Metal_Worn_02", (x, 1110), 180.0)
        for k in range(6):
            rng = random.Random(h32("spaghetti", k))
            m = rng.choice(["SM_Cables_01_Cables_Hanging_02", "SM_Cables_01_Cables_Hanging_03",
                            "SM_Cables_01_Cables_Hanging_05"])
            x, y = rng.uniform(2850, 3850), rng.uniform(450, 1300)
            loc = B.place_centred(m, (x, y), rng.uniform(0, 180), top_z=B.LAYER_TOP - 18.0)
            if loc:
                self.add(sz_, "CableSag", m, loc, (0.0, 0.0, rng.uniform(0, 180)), collide=False)
        for k in range(5):
            rng = random.Random(h32("coil", k))
            self.prop(sz_, "CableCoil", "SM_Ind_Ware_Equipment_Cable_Rubber_Black_01",
                      (rng.uniform(2800, 3900), rng.uniform(700, 1350)), rng.uniform(0, 360), collide=False)
        # storage: shelf rows where the old ones stood, crates, pallets
        st = Z["Storage"]
        for x in (300, 570):
            self.prop(st, "Shelf", "SM_Ind_Ware_Storage_Shelf_Metal_Rusted_01", (x, -950), 0.0)
        for (x, y, yaw) in ((280, -720, 10.0), (620, -780, -20.0), (850, -1200, 35.0)):
            self.prop(st, "Crate", "SM_Ind_Ware_Storage_Crate_Trap_Covered_03", (x, y), yaw)
        # medical: exam tables done above (bandages); chairs + a stool by each
        mz = Z["Medical"]
        for x in (1630, 2300):
            self.prop(mz, "Stool", stool, (x + 120, -1150), 30.0)
            self.prop(mz, "Cabinet", "SM_Ind_Ware_Storage_Cabinet_Metal_Rusty_01", (x, -1465), 0.0)
        # generator room: the two hidden blockout generator frames keep their collision + AH_MachineHum;
        # a tarp-covered machine on each, gas bottles, a toolbox, an A-frame ladder
        gz = Z["Generator"]
        for rec in self.records:
            if rec["cls"] == "StaticMeshActor" and set(rec["tags"]) & B.HIDE_TAGS:
                lo, hi = rec["lo"], rec["hi"]
                cx, cy = (lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5
                sx, sy, szz = (hi[0] - lo[0]) / 83.0, (hi[1] - lo[1]) / 66.0, (hi[2] - lo[2]) / 77.0
                self.prop(gz, "Generator", "SM_Ind_Ware_Storage_Crate_Trap_Covered_03", (cx, cy), 0.0,
                          (sx, sy, szz), collide=False, check=False)
                self.occupied.append(rect_poly(cx, cy, (hi[0] - lo[0]) * 0.5, (hi[1] - lo[1]) * 0.5))
                for k, (dx, dy) in enumerate(((-190, -60), (-170, 40), (190, -40))):
                    self.prop(gz, "GasTank", "SM_Ind_AbaFact_Tank_Gas_Metal_Worn_02", (cx + dx, cy + dy), k * 40.0)
        self.prop(gz, "Toolbox", "SM_Ind_OW_Equipment_Toolbox_Metal_Green_01", (3700, -720), 15.0)
        self.prop(gz, "Ladder", "SM_Ind_Ware_Equipment_Ladder_Metal_01", (3900, -1350), 90.0)
        # maintenance: shelving, tanks, a lying ladder, a handtruck, pallets
        mt = Z["Maintenance"]
        for (x, y, yaw) in ((11700, -1520, 0.0), (12300, -1520, 0.0)):
            self.prop(mt, "Shelf", "SM_Ind_Ware_Storage_Shelf_Metal_Rusted_01", (x, y), yaw)
        self.prop(mt, "LadderFlat", "SM_Ind_Ware_Equipment_Ladder_Metal_Worn_01", (12650, -1450), 8.0, collide=False)
        self.prop(mt, "Handtruck", "ASY_Dolley_01", (12900, -1300), 140.0)
        self.prop(mt, "Pallet", "SM_Ind_Ware_Storage_Pallet_Wood_Worn_01", (11550, -400), 0.0, collide=False)
        # observation: two desks facing the window with chairs; paper on the floor
        ob = Z["Observation"]
        for y in (800, 1600):
            self.prop(ob, "Desk", table, (7000, y), 90.0)
            self.prop(ob, "Chair", chair, (6890, y + 10), -80.0)
        for k in range(4):
            rng = random.Random(h32("paper", k))
            self.prop(ob, "Paper", "SM_Ind_Ware_Storage_Sheet_Cardboard_Flat_06_B",
                      (rng.uniform(6400, 7200), rng.uniform(700, 1700)), rng.uniform(0, 360), (0.4, 0.5, 1.0),
                      collide=False)
        # airlock: a locker row along the south wall (PPE), a bench
        al = Z["Airlock"]
        for x in (4850, 4930, 5010, 5090):
            self.prop(al, "Locker", "SM_Ind_Ware_Storage_Cabinet_Metal_Rusty_01", (x, -515), 0.0, (1.15, 1.0, 1.0))
        # chamber: heavy rubble in the corners and along the far walls, tarps, beams, sheet metal
        ch = Z["Chamber"]
        for (m, x, y, yaw, mat) in (("SM_Ind_Rubble_Pile_Concrete_M_01", 10850, -1600, 20.0, "rubble_b"),
                                    ("SM_Ind_Rubble_Pile_Concrete_M_02", 7700, 1550, -35.0, None),
                                    ("SM_Ind_Rubble_Pile_Concrete_M_02", 10950, 1650, 120.0, None),
                                    ("SM_Ind_Con_Pile_Rubble_Gravel_Patch_01", 9600, -1500, 70.0, "gravel_b"),
                                    ("SM_Ind_Con_Pile_Rubble_Gravel_Patch_01", 8600, 1350, 10.0, "gravel_b"),
                                    ("SM_Ind_Rubble_Debris_Pile_Gravel_M_01", 10300, 300, 45.0, None),
                                    ("SM_Ind_Rubble_Debris_Pile_Gravel_M_01", 8000, 600, 160.0, None)):
            self.prop(ch, "RubblePile", m, (x, y), yaw, collide=m.endswith("_M_01") or m.endswith("_M_02"),
                      mats=[MAT[mat]] if mat else None)
        for (m, x, y, yaw) in (("SM_Ind_AbaFact_Tarp_Wrinkled_02", 8300, 450, 25.0),
                               ("SM_Ind_AbaFact_Tarp_Wrinkled_01", 10200, 1450, -40.0),
                               ("SM_Ind_AbaFact_Tarp_Wrinkled_01", 9900, -1350, 80.0)):
            self.prop(ch, "Tarp", m, (x, y), yaw, collide=False)
        for (m, x, y, yaw, pitch) in (("SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A", 9850, -1150, 30.0, 0.0),
                                      ("SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_B", 7900, 950, -70.0, 0.0),
                                      ("SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A", 10700, -1250, 95.0, 0.0),
                                      ("SM_Urb_Road_Sheet_Metal_Rusty_03", 8450, 1100, 15.0, 0.0),
                                      ("SM_Ind_Con_Supplies_Plank_Wood_Long_01", 10050, 700, 60.0, 0.0)):
            self.prop(ch, "Beam", m, (x, y), yaw, collide=False, pitch=pitch, mats=[MAT["beam_rust"]] if "Beam" in m else None)
        # tunnel: beams and planks along the walls
        tn = Z["Tunnel"]
        for (m, x, y, yaw) in (("SM_Ind_Con_Supplies_Plank_Wood_Long_01", 13800, -1250, 4.0),
                               ("SM_Ind_Mine_Beam_Square_Wood_Worn_01", 14300, -1280, -6.0),
                               ("SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A", 14900, -530, 2.0)):
            self.prop(tn, "Beam", m, _narrow(x, y), yaw, collide=False, mats=[MAT["beam_rust"]] if "Beam_Metal" in m else None)
        # corridor odd chair, toppled
        self.prop(Z["AdminHall"], "ChairFallen", chair, _narrow(1600, -150), 30.0, roll=90.0, collide=False, z=19.0)
        self.prop(Z["Spine"], "ChairFallen", chair, _narrow(6300, 170), -60.0, roll=90.0, collide=False, z=19.0)
        self.expansion_rooms(Z)

    def expansion_rooms(self, Z):
        """Set pieces of the A-07 expansion's rooms (Tools/a07_expansion_layout.py) - whichever are in this
        level's zone table (the ground floor here; the upper floor / sub-level when the expansion dresses them).
        Positions in floor-local coordinates (z 0 = the level's floor)."""
        table = "SM_Ind_Ware_Furn_Table_Wood_Worn_01_A"
        chair = "SM_Res_Furn_Chair_Metal_Armless_01"
        locker = "SM_Ind_Ware_Storage_Cabinet_Metal_Rusty_01"
        shelf = "SM_Ind_Ware_Storage_Shelf_Metal_Rusted_01"
        pallet = "SM_Ind_Ware_Storage_Pallet_Wood_Worn_01"
        tarp = "SM_Ind_AbaFact_Tarp_Wrinkled_01"
        rng = random.Random(h32("expansion_rooms"))
        if "Canteen" in Z:                                   # long tables in rows, chairs pushed out, one tipped
            cz = Z["Canteen"]
            for y in (760, 1060):
                for x in (4650, 5050):
                    if self.prop(cz, "CanteenTable", table, (x, y), 0.0, (1.7, 1.15, 1.0)):
                        for dx in (-80, 0, 80):
                            for side in (-1, 1):
                                if rng.random() < 0.7:
                                    self.prop(cz, "Chair", chair, (x + dx + rng.uniform(-10, 10), y + side * (70 + rng.uniform(0, 25))),
                                              (90.0 if side < 0 else -90.0) + rng.uniform(-25, 25))
            self.prop(cz, "ChairFallen", chair, (4850, 1300), 120.0, roll=90.0, collide=False, z=19.0)
            for x in (5180, 5300, 5420):                     # serving counter: cabinets along the east wall
                self.prop(cz, "Counter", "SM_Ind_Ware_Cabinet_Electric_Metal_Dirty_01", (5465, 640 + (x - 5180) * 1.4), -90.0)
            self.prop(cz, "Shelf", shelf, (5420, 1420), 180.0)
        if "Security" in Z:                                  # desk under a wall of dead monitors, lockers, a gun rack
            sz_ = Z["Security"]
            self.prop(sz_, "Desk", table, (5880, 1350), 180.0, (1.3, 1.0, 1.0))
            self.prop(sz_, "Chair", chair, (5880, 1250), 10.0)
            for k, x in enumerate((5640, 5790, 5940, 6090)):
                self.prop(sz_, "MonitorBank", "SM_Urb_Street_ElectricalBox_Metal_Worn_01", (x, 1455), 180.0, check=False)
            for y in (650, 760, 870):
                self.prop(sz_, "Locker", locker, (6205, y), -90.0)
            self.prop(sz_, "Shelf", shelf, (5560, 900), 90.0)
        for name in ("DormA", "DormB"):                      # cots from pallets with a tarp, lockers by the door
            if name not in Z:
                continue
            dz = Z[name]
            x0, x1 = dz[1], dz[2]
            for k, x in enumerate((x0 + 140, x0 + 375, x1 - 140)):
                if self.prop(dz, "Cot", pallet, (x, 2440), 90.0, (1.0, 1.65, 2.6)):
                    self.prop(dz, "Blanket", tarp, (x + rng.uniform(-8, 8), 2430), 90.0 + rng.uniform(-6, 6),
                              (0.55, 0.85, 1.0), collide=False, z=33.0 + 6.0)
            for k in range(2):
                self.prop(dz, "Locker", locker, (x0 + 80 + 80 * k, 1960), 0.0)
            self.prop(dz, "Chair", chair, (x1 - 120, 2050), rng.uniform(0, 360))
        if "Showers" in Z:                                   # risers + elbows on the wall, puddles, a drain
            shz = Z["Showers"]
            pipe = "SM_Ind_Set_Pipe_Metal_Mod_01_F"
            for k, x in enumerate((5620, 5780, 5940, 6100)):
                loc = B.place_centred(pipe, (x, 2580, 120.0), 0.0, (2.0, 1.0, 1.0), pitch=90.0)
                if loc:
                    self.add(shz, "ShowerRiser", pipe, loc, (0.0, 90.0, 0.0), (2.0, 1.0, 1.0), [MAT["pipe_b"]], collide=False)
                loc = B.place_centred("SM_Ind_Set_Pipe_Metal_Mod_01_D", (x, 2560, 222.0), -90.0)
                if loc:
                    self.add(shz, "ShowerHead", "SM_Ind_Set_Pipe_Metal_Mod_01_D", loc, (0.0, 0.0, -90.0),
                             mats=[MAT["pipe_b"]], collide=False)
            for (x, y, sx, sy) in ((5800, 2350, 2.6, 1.6), (6050, 2150, 1.4, 1.2)):
                loc = B.place_centred("SM_Water_M_01", (x, y), 15.0, (sx, sy, 1.0), bottom_z=0.4)
                if loc:
                    self.add(shz, "Puddle", "SM_Water_M_01", loc, (0.0, 0.0, 15.0), (sx, sy, 1.0), [MAT["water"]], collide=False)
            self.prop(shz, "Drain", "SM_Urb_Street_Hatch_Metal_Worn_01", (5880, 2250), 0.0, (1.0, 1.0, 1.0), collide=False,
                      pitch=90.0, z=1.0, check=False)
        if "PumpAccess" in Z:
            pz = Z["PumpAccess"]
            self.prop(pz, "Shelf", shelf, (12450, -1680), 0.0)
            self.prop(pz, "ElectricCabinet", "SM_Urb_Road_Cabinet_Electric_Metal_01", (12340, -2200), 90.0)
        if "ControlRoom" in Z:                               # desks along the window, chairs facing it
            cr = Z["ControlRoom"]
            for y in (-1050, -750, -450):
                self.prop(cr, "ConsoleDesk", table, (11320, y), 90.0, (1.6, 1.0, 1.0), check=False)
                self.prop(cr, "Chair", chair, (11430, y + rng.uniform(-40, 40)), -90.0 + rng.uniform(-30, 30))
            for x in (11700, 11950, 12200):
                self.prop(cr, "ConsoleCabinet", "SM_Ind_Ware_Cabinet_Electric_Metal_Dirty_01", (x, -290), 180.0)
            for k in range(5):
                self.prop(cr, "Paper", "SM_Ind_Ware_Storage_Sheet_Cardboard_Flat_06_B",
                          (rng.uniform(11400, 12200), rng.uniform(-1150, -350)), rng.uniform(0, 360), (0.4, 0.5, 1.0),
                          collide=False)
        if "UpperOffice" in Z:
            uo = Z["UpperOffice"]
            self.prop(uo, "Desk", table, (12750, -650), 0.0, (1.3, 1.0, 1.0))
            self.prop(uo, "Chair", chair, (12750, -740), 0.0)
            for x in (12420, 12520):
                self.prop(uo, "Cabinet", locker, (x, -290), 180.0)
            self.prop(uo, "Shelf", shelf, (13140, -800), -90.0)
        if "PumpRoom" in Z:                                  # pump controllers + crates on pallets above the water
            pr = Z["PumpRoom"]
            for x in (11250, 11550, 11850):
                self.prop(pr, "PumpController", "SM_Urb_Road_Cabinet_Electric_Metal_01", (x, -1640), 180.0)
            for (x, y) in ((11400, -2450), (12050, -2400)):
                if self.prop(pr, "Pallet", pallet, (x, y), rng.uniform(0, 90)):
                    self.prop(pr, "Crate", "SM_Ind_Ware_Storage_Crate_Trap_Covered_03", (x, y), rng.uniform(0, 90), z=12.0)
        if "Cache" in Z:                                     # the stash: shelves, a table with the supplies
            cz2 = Z["Cache"]
            self.prop(cz2, "Shelf", shelf, (9100, -1300), 90.0)
            self.prop(cz2, "Shelf", shelf, (9700, -1300), -90.0)
            self.prop(cz2, "Table", table, (9400, -1000), 0.0, check=False)
            self.prop(cz2, "Crate", "SM_Ind_Ware_Storage_Crate_Trap_Covered_03", (9150, -1000), 20.0)

    # -------------------------------------------------------------- services: pipes, cables, boxes, vents
    def services(self):
        for f in self.faces:
            style = f["zone"][6]
            kind = SERVICES.get(style)
            if not kind or f["window"]:
                continue
            rng = random.Random(h32(SEED, "svc", f["zone"][0], round(f["L"]["line"]), round(f["a"]), f["side"]))
            # only one side of a corridor carries the main pipe run (the sample does the same)
            pipes_here = kind in ("pipes", "both") and (f["side"] > 0 or f["zone"][0] in ("Chamber", "Tunnel"))
            ceil = B.LAYER_TOP - 16.0 if not (f["zone"][5] == 2) else B.LAYER_TOP + B.STOREY - 16.0
            length = f["b"] - f["a"]
            dir_ = (1.0, 0.0) if f["L"]["axis"] == "x" else (0.0, 1.0)
            yaw_run = yaw_of(dir_)
            if pipes_here and length > 300:
                n = max(1, int(round(length / 512.0)))
                seg = length / n
                pz = ceil - 45.0
                for k in range(n):
                    t0 = f["a"] + k * seg
                    x, y = self.face_point(f, t0, 24.0)
                    sx = seg / 513.0
                    self.add(f["zone"], "PipeRun", "ASY_RustedPipe_02", (x, y, pz), (0.0, 0.0, yaw_run), (sx, 1.0, 1.0),
                             collide=False, cls="bp:" + BP + "ASY_RustedPipe_02.ASY_RustedPipe_02")
                    if f["zone"][0] in ("Chamber", "Tunnel", "Maintenance", "Generator") and rng.random() < 0.6:
                        x2, y2 = self.face_point(f, t0, 56.0)
                        self.add(f["zone"], "PipeRun", "ASY_WhitePipe_02", (x2, y2, pz - 6.0), (0.0, 0.0, yaw_run),
                                 (sx, 1.0, 1.0), collide=False, cls="bp:" + BP + "ASY_WhitePipe_02.ASY_WhitePipe_02")
                # brackets every ~2.5 m under the run
                nb = max(2, int(length // 250.0) + 1)
                for k in range(nb):
                    t = f["a"] + 10.0 + k * (length - 20.0) / (nb - 1)
                    # the bracket arm (29 cm, pivot at its wall end) sticks out under the pipe
                    x, y = self.face_point(f, t, 14.5)
                    byaw = yaw_of((-f["n"][0], -f["n"][1]))
                    loc = B.place_centred("SM_Bracket_01", (x, y, pz - 14.0), byaw)
                    if loc:
                        self.add(f["zone"], "Bracket", "SM_Bracket_01", loc, (0.0, 0.0, byaw), collide=False)
            if kind in ("cables", "both") and length > 250:
                n = max(1, int(round(length / 512.0)))
                seg = length / n
                for row, dz in enumerate((70.0, 92.0) if style in ("a07_corridor", "tunnel", "plant") else (70.0,)):
                    m = rng.choice(["SM_Cables_01_Cables_Wall_Medium_01", "SM_Cables_01_Cables_Wall_Thin_01",
                                    "SM_Cables_01_Cables_Wall_Medium_02", "SM_Cables_01_Cables_Wall_Thin_02"])
                    for k in range(n):
                        c = f["a"] + (k + 0.5) * seg
                        b = local_bounds(m)
                        depth = b[1][1] - b[0][1]
                        x, y = self.face_point(f, c, depth * 0.5)
                        sx = (seg + 2.0) / (b[1][0] - b[0][0])
                        loc = B.place_centred(m, (x, y, ceil - dz), yaw_facing(f["n"]), (sx, 1.0, 1.0))
                        if loc:
                            self.add(f["zone"], "CableRun", m, loc, (0.0, 0.0, yaw_facing(f["n"])), (sx, 1.0, 1.0),
                                     collide=False)
            # junction / electrical boxes + the odd vent and fan, at the sample's heights
            t = f["a"] + rng.uniform(40, 200)
            while t < f["b"] - 40:
                r = rng.random()
                if r < 0.45:
                    m, z, roll = rng.choice(WALL_BOXES)
                    self.wall_prop(f, t, "JunctionBox", m, collide=False, z=z, roll=roll, route=False, occupy=False)
                elif r < 0.6:
                    self.wall_prop(f, t, "WallVent", "SM_WallVent_01", collide=False, z=ceil - 60.0, roll=90.0,
                                   route=False, occupy=False)
                elif r < 0.67 and style in ("plant", "a07_corridor", "tunnel", "chamber"):
                    self.wall_prop(f, t, "WallFan", "SM_WallFan_01", collide=False, z=ceil - 75.0, roll=90.0,
                                   route=False, occupy=False)
                elif r < 0.75:
                    self.wall_prop(f, t, "Switch", "SM_Switch_01", collide=False, z=125.0, roll=90.0, scale=(0.7, 0.7, 0.7),
                                   route=False, occupy=False)
                t += rng.uniform(350, 900)
        # ceiling vents in the corridors
        for zone in B.ZONES:
            if zone[6] not in ("admin_hall", "a07_corridor", "tunnel", "office", "lab", "medical"):
                continue
            rng = random.Random(h32(SEED, "vent", zone[0]))
            ceil = B.LAYER_TOP - 16.0
            n = max(1, int((zone[2] - zone[1]) * (zone[4] - zone[3]) / 260000.0))
            for k in range(n):
                x = rng.uniform(zone[1] + 120, zone[2] - 120)
                y = rng.uniform(zone[3] + 120, zone[4] - 120)
                loc = B.place_centred("SM_CeilingVent_01", (x, y, ceil - 3.4), 0.0, (2.2, 2.2, 2.2), roll=180.0)
                if loc:
                    self.add(zone, "CeilingVent", "SM_CeilingVent_01", loc, (180.0, 0.0, 0.0), (2.2, 2.2, 2.2), collide=False)

    # -------------------------------------------------------------- scatter + floor bits
    def fab_extras(self):
        """Props from the user's extra Fab packs (FAB_NAMES, by name keyword) along the wall faces."""
        if not FAB_NAMES:
            return
        cats = {}
        for name in FAB_NAMES:
            # Fab Megascans meshes are named by id (SM_ukikdggbw_tier_2): the asset folder has the real name
            low = B.KIT.paths.get(name, name).lower()
            for cat, keys, styles, per_m, collide, off in FAB_RULES:
                if any(k in low for k in keys):
                    b = local_bounds(name)
                    if b is None:
                        break
                    size = [b[1][i] - b[0][i] for i in range(3)]
                    if max(size) > FAB_MAX_SIZE or min(size[0], size[1]) < 0.5:
                        break
                    cats.setdefault(cat, []).append(name)
                    break
        if not cats:
            return
        self.notes.append("fab extras: " + ", ".join("%s %d" % (c, len(v)) for c, v in sorted(cats.items())))
        for cat, keys, styles, per_m, collide, off in FAB_RULES:
            meshes = cats.get(cat)
            if not meshes:
                continue
            for f in self.faces:
                if f["zone"][6] not in styles or f["window"]:
                    continue
                rng = random.Random(h32(SEED, "fab", cat, f["zone"][0], round(f["L"]["line"]), round(f["a"]), f["side"]))
                length = f["b"] - f["a"]
                n = int(length / 100.0 * per_m + rng.random())
                for _ in range(n):
                    m = rng.choice(meshes)
                    b = local_bounds(m)
                    depth = (b[1][1] - b[0][1]) * 0.5
                    t = rng.uniform(f["a"], f["b"])
                    if off is None:          # furniture / fixtures: back against the wall, facing the room
                        xy = self.face_point(f, t, depth + 2.0)
                        yaw = yaw_facing(f["n"])
                    else:                    # litter: lying about near the wall, any angle
                        xy = self.face_point(f, t, depth + rng.uniform(*off))
                        yaw = rng.uniform(0, 360)
                    self.prop(f["zone"], "Fab" + cat.capitalize(), m, xy, yaw, collide=collide, occupy=collide)

    def scatter(self):
        for f in self.faces:
            style = f["zone"][6]
            dens = SCATTER.get(style, 0.4)
            rng = random.Random(h32(SEED, "scat", f["zone"][0], round(f["L"]["line"]), round(f["a"]), f["side"]))
            t = f["a"] + rng.uniform(0, 150)
            while t < f["b"]:
                r = rng.random()
                if r < 0.55 * dens:
                    m = rng.choice(["ASY_Pebbles_01", "ASY_Pebbles_02", "ASY_Pebbles_03", "ASY_Pebbles_04",
                                    "ASY_Pebbles_05", "ASY_Pebbles_06"])
                    b = ASY_BOUNDS[m]
                    xy = self.face_point(f, t, (b[1][1] - b[0][1]) * 0.5 + rng.uniform(2, 25))
                    self.prop(f["zone"], "Pebbles", m, xy, yaw_facing(f["n"]) + rng.uniform(-25, 25), collide=False,
                              occupy=False)
                elif r < 0.85 * dens:
                    m = rng.choice(DEBRIS)
                    xy = self.face_point(f, t, rng.uniform(15, 60))
                    self.prop(f["zone"], "Debris", m, xy, rng.uniform(0, 360), collide=False, occupy=False)
                elif r < 0.9 * dens and style in ("chamber", "tunnel", "plant", "a07_corridor", "storage"):
                    m = rng.choice(["ASY_RubblePile_01", "ASY_RubblePile_02", "ASY_RubblePile_03"])
                    xy = self.face_point(f, t, 115.0)
                    self.prop(f["zone"], "RubbleCluster", m, xy, rng.uniform(0, 360), collide=False, occupy=False)
                t += rng.uniform(80, 260) / max(0.3, dens)
        # fallen ceiling tiles in the offices + hall, torn lino tile groups on their floors
        for zone in B.ZONES:
            style = zone[6]
            rng = random.Random(h32(SEED, "tiles", zone[0]))
            if style in ("office", "lab", "medical", "admin_hall", "storage"):
                for k in range(3 if style != "admin_hall" else 5):
                    m = rng.choice(FALLEN_TILES)
                    xy = (rng.uniform(zone[1] + 80, zone[2] - 80), rng.uniform(zone[3] + 60, zone[4] - 60))
                    self.prop(zone, "FallenTile", m, xy, rng.uniform(0, 360), collide=False, occupy=False,
                              roll=rng.uniform(-6, 6), z=3.0)
            if style in TILED_STYLES:
                for cell in [p for p in self.shell.pieces if p["kind"] == "floor" and p["area"] == zone[0]]:
                    if rng.random() < 0.25:
                        continue                    # bare concrete where the lino is gone
                    m = rng.choice(TILE_GROUPS)
                    b = local_bounds(m)
                    if b is None:
                        continue
                    sc = (cell["scale"][0], cell["scale"][1], 1.0)
                    # the cell's centre (floor pivot is at a corner/edge, so work from the cell's own bounds)
                    fb = B.KIT.local_bounds("SM_Floor_01")
                    cc = (cell["loc"][0] + (fb[0][0] + fb[1][0]) * 0.5 * sc[0], cell["loc"][1] + (fb[0][1] + fb[1][1]) * 0.5 * sc[1])
                    yaw = 90.0 * rng.randint(0, 3)
                    # tile groups sit at 15..16 above the module origin: lift 6 mm clear of the slab top
                    loc = B.place_centred(m, cc, yaw, sc, z_origin=B.ORIGIN_Z + 0.6)
                    if loc:
                        self.add(zone, "LinoTiles", m, loc, (0.0, 0.0, yaw), sc, collide=False)

    # -------------------------------------------------------------- decals + puddles
    def decal(self, zone, pname, mat_rel, centre, rot, scale):
        path = DECALS + mat_rel + "." + mat_rel.split("/")[-1]
        return self.add(zone, pname, "", centre, rot, scale, collide=False, cls="DecalActor",
                        extra={"decal_material": path})

    def decals(self):
        for f in self.faces:
            style = f["zone"][6]
            rng = random.Random(h32(SEED, "dec", f["zone"][0], round(f["L"]["line"]), round(f["a"]), f["side"]))
            length = (f["b"] - f["a"]) / 100.0
            dens = DECAL_WALL_PER_M * (1.6 if style in ("tunnel", "chamber", "plant", "a07_corridor") else 1.0)
            n = int(length * dens + rng.random())
            top = 330.0 if not f["high"] else 700.0
            for k in range(n):
                t = rng.uniform(f["a"], f["b"])
                pool = WALL_DECALS + (PLANT_WALL_DECALS if style == "plant" else [])
                m = rng.choice(pool)
                z = rng.uniform(70.0, top - 60.0) if "Leak" not in m else rng.uniform(top - 140.0, top - 60.0)
                x, y = self.face_point(f, t, -3.0)           # 3 cm inside the surface, projecting into it
                yaw = yaw_of((-f["n"][0], -f["n"][1]))
                s = rng.uniform(0.35, 1.1)
                self.decal(f["zone"], "WallDecal", m, (x, y, z), (-90.0, 0.0, yaw),
                           (0.04, s, s * rng.choice((1.0, -1.0)) * rng.uniform(0.8, 1.3)))
        for zone in B.ZONES:
            style = zone[6]
            rng = random.Random(h32(SEED, "fdec", zone[0]))
            area = (zone[2] - zone[1]) * (zone[4] - zone[3]) / 10000.0
            ceil = B.LAYER_TOP - 16.0 if zone[5] == 1 else B.LAYER_TOP + B.STOREY - 16.0
            for k in range(int(area * DECAL_FLOOR_PER_M2 * (1.5 if style in ("tunnel", "chamber", "plant") else 1.0))):
                pool = FLOOR_DECALS + (PLANT_FLOOR_DECALS * 2 if style == "plant" else [])
                m = rng.choice(pool)
                x, y = rng.uniform(zone[1] + 40, zone[2] - 40), rng.uniform(zone[3] + 40, zone[4] - 40)
                s = rng.uniform(0.3, 1.0)
                self.decal(zone, "FloorDecal", m, (x, y, 0.0), (0.0, -90.0, rng.uniform(0, 360)), (0.03, s, s))
            for k in range(int(area * DECAL_CEIL_PER_M2 + 1)):
                m = rng.choice(CEIL_DECALS)
                x, y = rng.uniform(zone[1] + 40, zone[2] - 40), rng.uniform(zone[3] + 40, zone[4] - 40)
                s = rng.uniform(0.3, 0.8)
                self.decal(zone, "CeilingDecal", m, (x, y, ceil), (0.0, 90.0, rng.uniform(0, 360)), (0.04, s, s))

    def story_graffiti(self):
        """HELP / THIS WAY only at four story spots."""
        spots = [("Storage", "help", 1300, -900, -1.0, 165.0),       # beside the dead operator with the card
                 ("AdminHall", "thisway", 3700, 205, -1.0, 175.0),   # towards the rear door to A-07
                 ("Spine", "thisway2", 7150, -230, 1.0, 170.0),      # into the chamber
                 ("Tunnel", "help2", 14450, -1350, 1.0, 150.0)]      # over the last body
        for zone_name, key, x, y, side, z in spots:
            if getattr(B, "NARROW", False):
                x, y = B.N.map_point(x, y)               # the spots are on the old corridor walls
            zone = B.zone_named(zone_name)
            if zone is None:
                continue                          # another level (the expansion dresses its own levels)
            for L in self.shell.lines:
                along_x = abs(L["line"] - y) < 20 and L["axis"] == "x"
                along_y = abs(L["line"] - x) < 20 and L["axis"] == "y"
                if along_x or along_y:
                    t = x if along_x else y
                    n = (0.0, side) if along_x else (side, 0.0)
                    px, py = B.line_point(L, t, side * 9.0)
                    self.decal(zone, "Graffiti", GRAFFITI[key], (px, py, z), (-90.0, 0.0, yaw_of((-n[0], -n[1]))),
                               (0.05, 0.6, 0.6))
                    break

    def puddles(self):
        spots = [("Tunnel", 13750, -1180, 0.0, "SM_Water_Small", (0.8, 1.0, 1.0)),
                 ("Tunnel", 14700, -700, 70.0, "SM_Water_M_01", (2.2, 1.6, 1.0)),
                 ("Maintenance", 12400, -700, 20.0, "SM_Water_M_01", (2.8, 1.8, 1.0)),
                 ("Chamber", 8000, 1250, 40.0, "SM_Water_Small", (0.9, 1.4, 1.0)),
                 ("Chamber", 10700, -400, -10.0, "SM_Water_M_01", (2.0, 2.5, 1.0)),
                 ("Spine", 6450, -110, 0.0, "SM_Water_M_01", (1.8, 1.2, 1.0)),
                 ("Generator", 3500, -560, 15.0, "SM_Water_M_01", (1.5, 1.2, 1.0))]
        for zone_name, x, y, yaw, m, sc in spots:
            zone = B.zone_named(zone_name)
            if zone is None:
                continue
            x, y = _narrow(x, y)
            loc = B.place_centred(m, (x, y), yaw, sc, bottom_z=0.4)
            if loc:
                self.add(zone, "Puddle", m, loc, (0.0, 0.0, yaw), sc, [MAT["water2"] if "Small" in m else MAT["water"]],
                         collide=False)
                ceil = B.LAYER_TOP - 16.0 if zone[5] == 1 else B.LAYER_TOP + B.STOREY - 16.0
                self.decal(zone, "CeilingLeak", "Ind_Decal_Leak_Concrete_03/MI_Ind_Decal_Leak_Concrete_03_C",
                           (x, y, ceil), (0.0, 90.0, yaw), (0.05, 0.6, 0.6))

    # -------------------------------------------------------------- lights
    def light(self, zone, pname, cls, loc, rot, kind, role=None, width=None, height=None, radius=800.0):
        """A light. kind = the render rig's fixture class; role = powered / flicker / emergency / None."""
        tags = ["RENDER_Class_" + kind]
        if role == "powered":
            tags.append("AH_PoweredLight")
        elif role == "flicker":
            tags.append("AH_FlickerLight")
        elif role == "emergency":
            tags.append("AH_EmergencyLight")
        return self.add(zone, pname, "", loc, rot, collide=False, tags=tags, cls=cls,
                        extra={"light": {"kind": kind, "width": width, "height": height, "radius": radius,
                                         "role": role}})

    def fluorescent(self, zone, x, y, yaw, working, role, ceil, make_light=True):
        """Hanging fluorescent (Ind_Ware_Light_Ceiling_Metal_Hanging_04 x1.6 + tube), 2 cm under the ceiling."""
        top = ceil - 2.0
        loc = B.place_centred("SM_Ind_Ware_Light_Ceiling_Metal_Hanging_04", (x, y), yaw, (1.6, 1.0, 1.0), top_z=top)
        if loc is None:
            return None
        self.add(zone, "LightFixture", "SM_Ind_Ware_Light_Ceiling_Metal_Hanging_04", loc, (0.0, 0.0, yaw), (1.6, 1.0, 1.0),
                 collide=False)
        tz = top - 12.0
        tube = B.place_centred("SM_Lightbulbs_Fluerescent_01", (x, y, tz), yaw)
        lit = working and role != "powered"
        if tube:
            self.add(zone, "LightTube", "SM_Lightbulbs_Fluerescent_01", tube, (0.0, 0.0, yaw),
                     mats=[MAT["tube_on"] if lit else MAT["tube_off"]], collide=False,
                     tags=["AH_PoweredEmissiveOff"] if (working and role == "powered") else None)
            if working and role == "powered":       # the lit tube, shown by the director when power comes on
                self.add(zone, "LightTubeLit", "SM_Lightbulbs_Fluerescent_01", tube, (0.0, 0.0, yaw),
                         mats=[MAT["tube_on"]], collide=False, hidden=True, tags=["AH_PoweredEmissive"])
        if working and make_light:
            return self.light(zone, "LightFluorescent", "RectLight", (x, y, tz - 4.0), (0.0, -90.0, yaw - 90.0),
                              "fluorescent", role, 180.0, 12.0, 850.0)
        return None

    def pendant(self, zone, x, y, working, role, ceil, big=False, make_light=True):
        m = "SM_Ind_Ware_Light_Ceiling_Metal_Hanging_03" if big else "SM_Ind_Ware_Light_Ceiling_Metal_Hanging_02"
        loc = B.place_centred(m, (x, y), 0.0, top_z=ceil - 1.0)
        if loc is None:
            return None
        self.add(zone, "LightPendant", m, loc, collide=False)
        if working and make_light:
            return self.light(zone, "LightBulb", "PointLight", (x, y, ceil - 30.0), (0.0, 0.0, 0.0), "incandescent", role,
                              radius=1300.0 if big else 800.0)
        return None

    def bulkhead(self, f, t, z, working, role, kind="emergency"):
        p = self.wall_prop(f, t, "LightBulkhead", "SM_Ind_Ware_Light_Bulkhead_Metal_Caged_01_B", collide=False, z=z,
                           route=False, occupy=False)
        if p is None or not working:
            return None
        x, y = self.face_point(f, t, 22.0)
        return self.light(f["zone"], "LightEmergency" if kind == "emergency" else "LightBulkheadLamp", "PointLight",
                          (x, y, z), (0.0, 0.0, 0.0), kind, role, radius=650.0)

    def lights(self):
        kept = []
        for rec in self.records:
            if rec["cls"] not in ("PointLight", "SpotLight", "RectLight"):
                continue
            if not B.inside_building(rec["loc"][0], rec["loc"][1]):
                continue
            if gameplay_light(rec):
                kept.append(rec)
        for zone in B.ZONES:
            name, x0, x1, y0, y1, storeys, style = zone
            rng = random.Random(h32(SEED, "lights", name))
            ceil = (B.LAYER_TOP - 16.0) if storeys == 1 else (B.LAYER_TOP + B.STOREY - 16.0)
            a07 = x0 >= 4000
            spots = []
            if style in ("admin_hall", "a07_corridor", "tunnel"):
                horizontal = (x1 - x0) >= (y1 - y0)
                Lh = (x1 - x0) if horizontal else (y1 - y0)
                n = max(1, int(round(Lh / 420.0)))
                for k in range(n):
                    t = (k + 0.5) / n
                    spots.append(((x0 + t * (x1 - x0), (y0 + y1) * 0.5) if horizontal else ((x0 + x1) * 0.5, y0 + t * (y1 - y0)),
                                  0.0 if horizontal else 90.0))
            else:
                step = 900.0 if style == "chamber" else 460.0
                nx = max(1, int(round((x1 - x0) / step)))
                ny = max(1, int(round((y1 - y0) / step)))
                for i in range(nx):
                    for j in range(ny):
                        spots.append(((x0 + (i + 0.5) * (x1 - x0) / nx, y0 + (j + 0.5) * (y1 - y0) / ny), 0.0))
            # never in the security slab's slot (it lifts into the ceiling there)
            spots = [s for s in spots if not (4520 < s[0][0] < 4680 and -260 < s[0][1] < 260)]
            # the kept gameplay lights in this room take the nearest spot (or one of their own)
            mine = [r for r in kept if B.zone_at(r["loc"][0], r["loc"][1]) == zone]
            used = set()
            for r in mine:
                tags = set(r["tags"])
                emergency = r["label"].startswith("A07_Red") or "AH_EmergencyLight" in tags
                if emergency:
                    self.mount_emergency(zone, r)
                    continue
                best, bd = None, 1e9
                for i, (xy, yaw) in enumerate(spots):
                    d = math.hypot(xy[0] - r["loc"][0], xy[1] - r["loc"][1])
                    if d < bd and i not in used:
                        best, bd = i, d
                if best is not None and bd < 300.0:
                    used.add(best)
                    xy, yaw = spots[best]
                else:
                    xy, yaw = (r["loc"][0], r["loc"][1]), 0.0
                kind = "incandescent" if style in ("plant", "storage", "chamber") else "fluorescent"
                role = "powered" if "AH_PoweredLight" in tags else ("flicker" if "AH_FlickerLight" in tags else None)
                if kind == "fluorescent":
                    self.fluorescent(zone, xy[0], xy[1], yaw, True, role, ceil, make_light=False)
                    zl = ceil - 2.0 - 16.0
                else:
                    self.pendant(zone, xy[0], xy[1], True, role, ceil, big=(style == "chamber"), make_light=False)
                    zl = ceil - 30.0
                self.moves.append((r["label"], (xy[0], xy[1], zl), (0.0, 0.0, yaw), kind))
            free = [i for i in range(len(spots)) if i not in used]
            corridor = style in ("admin_hall", "a07_corridor", "tunnel")
            if corridor:
                # pools of light: one working fixture every POOL_SPACING along the corridor, never two in a row
                # (spots run along it in order), plus the kept gameplay lights already in `used`
                step = max(2, int(round(POOL_SPACING / 420.0)))
                k0 = rng.randrange(step)
                working = set(i for i in free if (i - k0) % step == 0)
            else:
                rng.shuffle(free)
                n_work = int(round(len(free) * WORKING_RATIO))
                if style in ("storage",) or (not a07 and n_work == 0 and len(free) > 2):
                    n_work = 0 if style == "storage" else 1          # the store with the body stays dark: torch
                working = set(free[:n_work])
            for i in free:
                xy, yaw = spots[i]
                w = i in working
                if corridor and w:
                    fl = rng.random() < POOL_FLICKER
                    role = "flicker" if fl else ("powered" if a07 else None)
                else:
                    role = ("powered" if a07 else ("flicker" if rng.random() < FLICKER_RATIO else None)) if w else None
                if style in ("plant", "storage", "chamber"):
                    self.pendant(zone, xy[0], xy[1], w, role, ceil, big=(style == "chamber"))
                else:
                    tilt = (not w) and rng.random() < 0.12
                    if tilt:                                     # a dead fitting hanging off one chain
                        loc = B.place_centred("SM_Ind_Ware_Light_Ceiling_Metal_Hanging_04", (xy[0], xy[1], ceil - 40.0),
                                              yaw, (1.6, 1.0, 1.0), pitch=-24.0)
                        if loc:
                            self.add(zone, "LightFixtureHanging", "SM_Ind_Ware_Light_Ceiling_Metal_Hanging_04", loc,
                                     (0.0, -24.0, yaw), (1.6, 1.0, 1.0), collide=False)
                    else:
                        self.fluorescent(zone, xy[0], xy[1], yaw, w, role, ceil)
        # wall bulkheads: emergency red in A-07 corridors / chamber (they pulse in the breach), dead ones elsewhere
        for f in self.faces:
            style = f["zone"][6]
            if style not in ("a07_corridor", "chamber", "tunnel", "plant", "airlock"):
                continue
            rng = random.Random(h32(SEED, "bulk", f["zone"][0], round(f["L"]["line"]), round(f["a"]), f["side"]))
            t = f["a"] + rng.uniform(100, 400)
            while t < f["b"] - 60:
                a07 = f["zone"][1] >= 4000
                w = a07 and rng.random() < 0.3
                self.bulkhead(f, t, 255.0 if not f["high"] else 420.0, w, "emergency" if w else None)
                t += rng.uniform(900, 1600)

    def mount_emergency(self, zone, r):
        """A kept red emergency light: a caged bulkhead on the nearest wall face, the light just in front."""
        best, bd = None, 1e9
        for f in self.faces:
            if f["zone"] != zone:
                continue
            L = f["L"]
            t = r["loc"][0] if L["axis"] == "x" else r["loc"][1]
            t = min(max(t, f["a"]), f["b"])
            px, py = self.face_point(f, t, 0.0)
            d = math.hypot(px - r["loc"][0], py - r["loc"][1])
            if d < bd:
                best, bd = (f, t), d
        if best is None:
            self.notes.append("no wall for %s (%d faces in %s)" % (r["label"], sum(1 for f in self.faces if f["zone"][0] == zone[0]), zone[0]))
            return
        f, t = best
        z = min(r["loc"][2], 420.0 if f["high"] else 290.0)
        self.wall_prop(f, t, "LightBulkhead", "SM_Ind_Ware_Light_Bulkhead_Metal_Caged_01_B", collide=False, z=z,
                       route=False, occupy=False, check=False)
        x, y = self.face_point(f, t, 22.0)
        self.moves.append((r["label"], (x, y, z), (0.0, 0.0, 0.0), "emergency"))

    def chamber_girders(self):
        """Rusty I-beam roof girders across the chamber where the blockout's steel girders were."""
        ch = B.zone_named("Chamber")
        if ch is None:
            return
        beam = "SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A"
        z = B.LAYER_TOP + B.STOREY - 16.0 - 13.0            # just under the slab
        xs = sorted(set(round((r["lo"][0] + r["hi"][0]) * 0.5) for r in self.records
                        if r["label"].startswith("A07_CeilingGirder")))
        if not xs:
            xs = [7700 + 550 * k for k in range(7)]
        span = (ch[4] - 20.0) - (ch[3] + 20.0)
        n = max(1, int(round(span / 300.0)))
        seg = span / n
        for x in xs:
            for k in range(n):
                y = ch[3] + 20.0 + (k + 0.5) * seg
                loc = B.place_centred(beam, (x, y, z), 90.0, ((seg + 1.0) / 307.0, 1.0, 1.0))
                if loc:
                    self.add(ch, "Girder", beam, loc, (0.0, 0.0, 90.0), ((seg + 1.0) / 307.0, 1.0, 1.0),
                             [MAT["beam_rust"]], collide=False)

    # -------------------------------------------------------------- all
    def build(self):
        self.build_keepouts()
        self.build_faces()
        self.lights()
        self.chamber_girders()
        self.rooms()
        self.furniture()
        self.services()
        self.scatter()
        self.fab_extras()
        self.decals()
        self.story_graffiti()
        self.puddles()
        well = getattr(getattr(B, "XL", None), "STAIRWELL", None) if getattr(B, "EXPANSION", False) else None
        if well:
            x0, x1, y0, y1 = well
            self.pieces = [p for p in self.pieces
                           if not (x0 - 20 <= p["loc"][0] <= x1 + 20 and y0 - 20 <= p["loc"][1] <= y1 + 20
                                   and p["loc"][2] < 250.0 and B.zone_at(p["loc"][0], p["loc"][1]) is not None
                                   and B.zone_at(p["loc"][0], p["loc"][1])[0] == "PumpAccess")]
        return self.pieces


PROP_NAMES = (("Heater", "Heater"), ("Storage_Cabinet", "Cabinet"), ("Chair", "Chair"), ("Stool", "Stool"),
              ("Cardboard", "Cardboard"), ("Shelf", "Shelf"), ("Cabinet_Electric", "ElectricCabinet"),
              ("ElectricalBox_Metal_Worn_02", "ElectricCabinet"), ("Cable_Rubber", "CableCoil"), ("Crate_Trap", "CoveredCrate"),
              ("Pallet", "Pallet"), ("Crate_Plastic", "Crate"), ("Tank_Gas", "GasTank"), ("Ladder", "Ladder"),
              ("Toolbox", "Toolbox"), ("Dolley", "Handtruck"))


def prop_name(mesh):
    for key, name in PROP_NAMES:
        if key in mesh:
            return name
    return "Prop"


def gameplay_light(rec):
    tags = set(rec["tags"])
    return bool(tags & {"AH_PoweredLight", "AH_EmergencyLight", "AH_FlickerLight"}) or rec["label"].startswith("A07_Red")


# ============================================================================ editor side
def configure(a, p):
    """Light / decal settings after spawn_piece."""
    ex = p.get("extra") or {}
    if "decal_material" in ex:
        mat = B.load_material(ex["decal_material"])
        if mat is not None:
            comp = a.get_component_by_class(unreal.DecalComponent)
            if comp is not None:
                comp.set_decal_material(mat)      # DecalActor.set_decal_material is deprecated in 5.x
            else:
                a.set_decal_material(mat)
        else:
            warn("missing decal material %s" % ex["decal_material"])
    L = ex.get("light")
    if L:
        comp = a.get_component_by_class(unreal.LocalLightComponent)
        if comp is None:
            return
        try:
            comp.set_mobility(unreal.ComponentMobility.MOVABLE)
        except Exception:
            pass
        lumens = {"fluorescent": 3000.0, "incandescent": 800.0, "emergency": 250.0}.get(L["kind"], 1000.0)
        if L.get("width"):
            lumens *= 0.5
        try:
            comp.set_intensity_units(unreal.LightUnits.LUMENS)
        except Exception:
            pass
        comp.set_intensity(lumens)
        comp.set_attenuation_radius(L["radius"])
        if L["kind"] == "emergency":
            comp.set_light_color(unreal.LinearColor(1.0, 0.06, 0.03, 1.0))
        else:
            comp.set_use_temperature(True)
            comp.set_temperature(4300.0 if L["kind"] == "fluorescent" else 2700.0)
        for prop, val in (("cast_shadows", True), ("allow_mega_lights", True)):
            try:
                comp.set_editor_property(prop, val)
            except Exception:
                pass
        if L.get("width"):
            comp.set_source_width(L["width"])
            comp.set_source_height(L["height"])
        if L["role"] == "powered":
            comp.set_visibility(False)        # off until power is restored (the director does this too)


def spawn(p, actors_sub):
    cls = p.get("cls")
    q = dict(p)
    if isinstance(cls, str):
        if cls.startswith("bp:"):
            c = unreal.EditorAssetLibrary.load_blueprint_class(cls[3:])
            if c is None:
                return None
            q["cls"] = c
        else:
            q["cls"] = getattr(unreal, cls)
    a = B.spawn_piece(q, actors_sub, "Dressing", [B.PR_TAG, DRESS_TAG])
    if a is not None:
        configure(a, p)
    return a


def set_door_look(actors_sub):
    leaf = B.load_material(MAT["door_leaf"])
    frame = B.load_material(MAT["beam_rust"])
    n = 0
    for a in actors_sub.get_all_level_actors():
        if a is None or a.get_class().get_name() != "AHDoor":
            continue
        for prop, m in (("leaf_material", leaf), ("frame_material", frame)):
            if m is None:
                continue
            try:
                a.set_editor_property(prop, m)
            except Exception as exc:
                warn("AHDoor %s: %s" % (prop, exc))
        n += 1
    return n


def main():
    actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if world is None or world.get_name() != B.DST_NAME:
        unreal.log_error("%s open %s first (run Tools/build_photoreal_a07_ue59.py) - you have %s"
                         % (TAG, B.DST_MAP, world.get_name() if world else "none"))
        return None
    B.KIT.index()
    del FAB_NAMES[:]
    try:
        if unreal.EditorAssetLibrary.does_directory_exist(FAB_ROOT):
            before = set(B.KIT.paths)
            B.KIT.index(FAB_ROOT, any_name=True)
            FAB_NAMES.extend(sorted(n for n, p in B.KIT.paths.items() if p.startswith(FAB_ROOT + "/")
                                    and (n not in before or B.KIT.paths[n].startswith(FAB_ROOT + "/"))))
            log("extra Fab packs: %d static meshes under %s" % (len(FAB_NAMES), FAB_ROOT))
    except Exception as exc:  # noqa: BLE001
        warn("couldn't index %s (%s)" % (FAB_ROOT, exc))
    removed = B.delete_tagged(actors_sub, DRESS_TAG)
    if removed:
        log("re-run: removed %d dressing actors from the last run" % removed)
    live = [(a, B.live_record(a)) for a in actors_sub.get_all_level_actors() if a is not None]
    recs = [r for _, r in live]
    if not any(B.wall_segment(r) for r in recs):
        cached = B.load_blockout_cache()
        if cached is None:
            unreal.log_error("%s no blockout cache - run Tools/build_photoreal_a07_ue59.py first" % TAG)
            return None
        names = set(r["label"] for r in recs)
        recs = recs + [r for r in cached if r["label"] not in names and r["cls"] == "StaticMeshActor"
                       and B.wall_segment(B.narrow_records([r])[0])]
    shell = B.plan_shell(recs)
    dress = Dress(shell.records, shell)      # + the expansion's walls and door records
    dress.build()
    for n in dress.notes:
        warn(n)

    # old point lights inside the building: keep (and move) the gameplay ones, delete the rest
    by_label = {}
    deleted = 0
    for a, r in live:
        if r["cls"] in ("PointLight", "SpotLight", "RectLight") and B.PR_TAG not in r["tags"] \
                and B.inside_building(r["loc"][0], r["loc"][1]):
            if gameplay_light(r):
                by_label[r["label"]] = a
            else:
                actors_sub.destroy_actor(a)
                deleted += 1
    moved = 0
    for label, loc, rot, kind in dress.moves:
        a = by_label.get(label)
        if a is None:
            continue
        a.set_actor_location(unreal.Vector(*loc), False, False)
        a.set_actor_rotation(unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]), False)
        B.add_tag_list(a, ["RENDER_Class_" + kind])
        comp = a.get_component_by_class(unreal.LightComponent)
        if comp is not None:
            try:
                comp.set_mobility(unreal.ComponentMobility.MOVABLE)
            except Exception:
                pass
        moved += 1

    spawned = 0
    with unreal.ScopedSlowTask(len(dress.pieces), "Photoreal A-07 dressing") as task:
        task.make_dialog(True)
        for p in dress.pieces:
            if task.should_cancel():
                warn("cancelled - run again")
                break
            task.enter_progress_frame(1)
            if spawn(p, actors_sub) is not None:
                spawned += 1
    doors = set_door_look(actors_sub) if SET_DOOR_LOOK else 0
    unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")
    lights = sum(1 for p in dress.pieces if (p.get("extra") or {}).get("light"))
    decals = sum(1 for p in dress.pieces if p.get("cls") == "DecalActor")
    log("dressing: %d actors (%d lights, %d decals); old lights: %d deleted, %d gameplay lights moved into fixtures; "
        "%d doors re-skinned" % (spawned, lights, decals, deleted, moved, doors))
    top = sorted(dress.counts.items(), key=lambda kv: -kv[1])[:14]
    log("most placed: " + ", ".join("%s %d" % kv for kv in top))
    log("next: py Tools/setup_realistic_lighting_ue59.py, then P (NavMesh), PIE, Ctrl+S")
    return dress


if __name__ == "__main__":
    main()
