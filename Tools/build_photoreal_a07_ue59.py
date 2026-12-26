"""
build_photoreal_a07_ue59.py - run INSIDE the Unreal Editor 5.9 (Tools > Execute Python Script...).

Builds /Game/Maps/AH_A07_Photoreal: the playable A-07 map (/Game/Maps/AH_ForestResearch_A07_Expanded) with
its blockout shell (Engine BasicShapes walls/floors/roofs, the old Meshy wall panels / catwalks / damaged
walls) replaced by the scanned Derelict Corridor kit (/Game/DerelictCorridor). Gameplay is untouched:
every door, pickup, mission device, the director, the Gaunt, the player start, nav + audio volumes, the
A07_Story bodies and decals, the security slab and every invisible gameplay collision box stay where they
are, with the same labels and tags.

What it does
  1. Makes the map: duplicates AH_ForestResearch_A07_Expanded -> AH_A07_Photoreal if it doesn't exist
     (this writes the COPY to disk - the old map is never opened for writing), then opens the copy.
     REFUSES to touch any level that isn't AH_A07_Photoreal.
  2. Reads every blockout wall / floor / roof box (their world bounds) and caches them in
     Saved/PhotorealA07/blockout_cache.json, so a re-run (when the blockout is already gone) builds the same.
  3. In the COPY only: deletes the blockout (BasicShapes inside the building, the A07Kit wall panels and
     catwalk sections, the Meshy catwalk / damaged-wall / containment-entrance modules, the Meshy signs).
     Blockout pieces that carry a gameplay tag (AH_MachineHum generator frames) are hidden, not deleted.
     The forest outside (x < 0, trees, fence, path lights) is left alone.
  4. Builds the shell from kit modules fitted to the old bounds (Docs/PHOTOREAL_MAP.md):
       walls along every blockout wall run (Wall_Center 512 / Half 256 / Quarter 128, scaled <= ~10 % to
       close the run exactly, 1.5 cm overlap), pillars at every joint, corner and door jamb, doorways that
       leave the old hole (>= every AHDoor) with a header + rusty steel lintel above, the observation window
       (Window_Wide_01 + frames + glass + an invisible blocker), floors (SM_Floor_01) and concrete ceilings
       (SM_Ceiling_01) in every room - ceilings at the kit height (352 cm clear, the chamber 736),
       the chamber's walls stacked two storeys, and the two chamber catwalks re-clad in scanned steel
       (rusty sheet decks, I-beam stringers and posts, pipe handrails) over the existing invisible
       deck / rail / stair collision.
     Spawned actors: label PR_<Area>_<Piece>_<n>, folder Photoreal/<Area>/Shell, tags AH_Photoreal +
     AH_Photoreal_Shell. A re-run deletes only actors tagged AH_Photoreal_Shell and rebuilds.
  5. Rebuilds navigation.

Module origin: every kit module is placed at z = -16 (the kit's floor surface is 16 cm above its origin),
so the floor top is z = 0, where the gameplay actors stand.

NOT saved (apart from creating the map copy in step 1): look around, run Tools/dress_photoreal_a07_ue59.py,
then Tools/setup_realistic_lighting_ue59.py, press P (NavMesh), PIE, Ctrl+S.
Tools/plan_photoreal_a07.py runs this same placement code outside Unreal and draws Docs/Preview/photoreal_a07_plan.png.
"""

import json
import math
import os

import sys

import unreal  # plan_photoreal_a07.py puts a stand-in module here when it runs outside the editor

try:
    _HERE = os.path.dirname(os.path.abspath(__file__))
except NameError:
    _HERE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools")
if _HERE not in sys.path:
    sys.path.insert(0, _HERE)
import a07_expansion_layout as XL  # noqa: E402  (the A-07 expansion: staff wing, upper floor, sub-level, yard)
import a07_narrow as N  # noqa: E402  (the corridors moved in to ~2 m: walls, zones, doors, live actors)

# ============================================================================ CONFIG
TAG = "[PhotoA07]"
SRC_MAP = "/Game/Maps/AH_ForestResearch_A07_Expanded"
DST_MAP = "/Game/Maps/AH_A07_Photoreal"
DST_NAME = "AH_A07_Photoreal"
PR_TAG = "AH_Photoreal"
SHELL_TAG = "AH_Photoreal_Shell"
ROOT_FOLDER = "Photoreal"
KIT_ROOT = "/Game/DerelictCorridor"

ORIGIN_Z = -16.0        # kit module origin (floor surface = origin + 16 = 0)
STOREY = 384.0          # kit wall height
LAYER_TOP = ORIGIN_Z + STOREY          # 368: top of a one-storey wall
OVERLAP = 1.5           # cm every wall / floor piece overlaps its neighbour (never a gap)
MAX_PIECES = 6000

# Rooms: name, x0, x1, y0, y1, storeys, style. Floors/ceilings are laid per room; walls come from the
# blockout. The table matches build_forest_research_ue58.py / build_a07_expanded_ue58.py; the plan script
# proves every blockout floor is covered by a room.
ZONES = [
    ("AdminHall", 0, 4000, -205, 205, 1, "admin_hall"),
    ("Reception", 0, 1300, 205, 1500, 1, "office"),
    ("Lab", 1300, 2700, 205, 1500, 1, "lab"),
    ("Server", 2700, 4000, 205, 1500, 1, "server"),
    ("Storage", 0, 1300, -1500, -205, 1, "storage"),
    ("Medical", 1300, 2700, -1500, -205, 1, "medical"),
    ("Generator", 2700, 4000, -1500, -205, 1, "plant"),
    ("Link", 4000, 4700, -230, 230, 1, "a07_corridor"),
    ("Airlock", 4700, 6000, -550, 550, 1, "airlock"),
    ("Spine", 6000, 7400, -230, 230, 1, "a07_corridor"),
    ("ControlAccess", 6500, 6900, 230, 550, 1, "a07_corridor"),
    ("Observation", 6250, 7400, 550, 1850, 1, "observation"),
    ("Chamber", 7400, 11200, -1900, 1900, 2, "chamber"),
    ("Maintenance", 11200, 13200, -1600, -250, 1, "plant"),
    ("Tunnel", 13200, 15300, -1350, -450, 1, "tunnel"),
]
NARROW = True               # a07_narrow.py: corridors ~2 m wide, the rooms either side grow
if NARROW:
    ZONES = [N.map_zone(z) for z in ZONES]
# the expansion's ground-floor rooms (staff wing, pump access) are built and dressed like the rest; their
# walls are blockout-style records made in apply_expansion()
EXPANSION = True
if EXPANSION:
    ZONES += [tuple(z) for z in XL.GROUND_ZONES]

# Paint per room style: the sample's three hallways are MI_Walls_03 (blue), _01 (green), _02 (yellow).
WALL_PAINT = {
    "admin_hall": "MI_Walls_03", "office": "MI_Walls_03", "server": "MI_Walls_03", "storage": "MI_Walls_02",
    "lab": "MI_Walls_01", "medical": "MI_Walls_01", "observation": "MI_Walls_01",
    "plant": "MI_Walls_02", "a07_corridor": "MI_Walls_02", "airlock": "MI_Walls_01",
    "chamber": "MI_Walls_02", "tunnel": "MI_Walls_02",
}
PILLAR_PAINT = {"MI_Walls_03": "MI_Walls_03_Pillars"}

MAT = {
    "MI_Walls_01": KIT_ROOT + "/Materials/MaterialInstances/Walls/MI_Walls_01.MI_Walls_01",
    "MI_Walls_02": KIT_ROOT + "/Materials/MaterialInstances/Walls/MI_Walls_02.MI_Walls_02",
    "MI_Walls_03": KIT_ROOT + "/Materials/MaterialInstances/Walls/MI_Walls_03.MI_Walls_03",
    "MI_Walls_03_Pillars": KIT_ROOT + "/Materials/MaterialInstances/Walls/MI_Walls_03_Pillars.MI_Walls_03_Pillars",
    "floor_a": KIT_ROOT + "/Assets/Fab/Megascans/Surfaces/Ind_Floor_Concrete_16/MI_Ind_Floor_Concrete_16_A.MI_Ind_Floor_Concrete_16_A",
    "floor_b": KIT_ROOT + "/Assets/Fab/Megascans/Surfaces/Ind_Floor_Concrete_16/MI_Ind_Floor_Concrete_16_B.MI_Ind_Floor_Concrete_16_B",
    "ceiling_concrete": KIT_ROOT + "/Assets/Fab/Megascans/Surfaces/Ind_Unf_Wall_Concrete_Fresh_01/MI_Ind_Unf_Wall_Concrete_Fresh_01_D.MI_Ind_Unf_Wall_Concrete_Fresh_01_D",
    "beam_rust": KIT_ROOT + "/Assets/Fab/Megascans/3D/Ind_Con_Supplies_Beam_Metal_Rusty_02/MI_Ind_Con_Supplies_Beam_Metal_Rusty_02_D.MI_Ind_Con_Supplies_Beam_Metal_Rusty_02_D",
    "plastic_blue": KIT_ROOT + "/Assets/Fab/Megascans/Surfaces/Ind_Plastic_Blue_01/MI_Ind_Plastic_Blue_01_A.MI_Ind_Plastic_Blue_01_A",
    "glass": KIT_ROOT + "/Materials/MaterialInstances/Glass/MI_Glass_05.MI_Glass_05",
    "pipe_b": KIT_ROOT + "/Assets/Fab/Megascans/3D/Ind_Set_Pipe_Metal_Mod_01/MI_Ind_Set_Pipe_Metal_Mod_01_B.MI_Ind_Set_Pipe_Metal_Mod_01_B",
}
CUBE = "/Engine/BasicShapes/Cube.Cube"

# Old actors that are hidden in the source map (the JSON dump has no hidden flag; the editor reads it live)
HIDDEN_IN_SOURCE = {"FR_RearWall", "A07_MeshyCatwalkNorth", "A07_MeshyCatwalkSouth", "A07_MeshyContainmentEntrance",
                    "A07_MeshyDeconChamber", "A07_MeshyControlConsole", "A07_MeshyContainmentVessel",
                    "A07D_DamagedWall_North", "A07_CentralSimpleCollision"}

# Hero props with no scanned equivalent: kept (with their invisible collision). See the report / doc.
KEEP_LABELS = {"A07K_Vessel", "A07K_EmptyRing", "A07K_VaultDoor_B7", "A07K_VaultDoor_B8", "A07K_ObservationConsole",
               "A07K_ContainmentConsole", "A07K_DeconPod", "A07_MeshyMountingPlatform", "A07_CentralSimpleCollision",
               "A07_RestrictedVisualDoor"}
KEEP_TAGS = {"AH_RestrictedVisualDoor", "AH_Stinger", "AH_DeconLockedDoor", "AH_ExtractionDoor"}
HIDE_TAGS = {"AH_MachineHum"}          # blockout with a gameplay role: hidden (collision kept), not deleted
GAMEPLAY_CLASSES = {"AHDoor", "AHPickup", "FacilityInteractionPoint", "FacilityMissionDirector", "GauntAnomaly",
                    "PlayerStart", "NavMeshBoundsVolume", "AudioVolume", "RecastNavMesh"}
MODULE_MESHES = ("/A07Kit/SM_A07K_WallPanel", "/A07Kit/SM_A07K_Catwalk", "/MeshyExpansion/Modules/Catwalk/",
                 "/MeshyExpansion/Modules/DamagedWall/", "/MeshyExpansion/Modules/ContainmentEntrance/",
                 "/MeshyProps/SM_FR_BiohazardSign", "/MeshyProps/SM_FR_LabDoor", "/MeshyExpansion/DeconChamber/",
                 "/MeshyExpansion/ControlConsole/", "/MeshyExpansion/ContainmentVessel/")

# The mission route the player walks (through every door, to every objective). The dress pass keeps a
# 120 cm clear path along it; plan_photoreal_a07.py checks nothing with collision is on it.
ROUTE = [
    (-300, 0), (300, 0), (720, 0), (720, -420), (1000, -600),                  # entrance -> storage (card)
    (720, -420), (720, 0), (3360, 0), (3360, -420), (3250, -760),              # -> generator (breaker)
    (3360, -420), (3360, 0), (4400, 0), (5000, 0), (5600, 50), (6200, 0),      # rear -> link -> airlock -> spine
    (6700, 0), (6700, 700), (6950, 1150), (6700, 700), (6700, 0),              # observation + back
    (7700, 0), (8300, -720), (10100, -720), (10450, -250),                     # chamber, round the vessel
    (10500, -760), (11500, -900), (13500, -900), (14850, -900),                # console -> maintenance -> tunnel
]
if NARROW:
    ROUTE = [tuple(N.map_point(x, y)) for (x, y) in ROUTE]
ROUTE_HALF_WIDTH = 60.0
# side routes kept clear too (the staff wing, the pump access): not part of the mission
EXTRA_ROUTES = [list(r) for r in XL.EXTRA_ROUTES] if EXPANSION else []

# Catwalks: the deck / rail / stair collision from build_a07_kit_level_ue58.py stays; these match it
CW_DECK_W = 104.0
CW_RAIL_H = 109.0
CW_STAIR_RUN = 520.0
CW_STAIR_STEPS = 17


# ============================================================================ small helpers
def log(msg):
    unreal.log("%s %s" % (TAG, msg))


def warn(msg):
    unreal.log_warning("%s %s" % (TAG, msg))


def rot2(x, y, yaw_deg):
    r = math.radians(yaw_deg)
    c, s = math.cos(r), math.sin(r)
    return (x * c - y * s, x * s + y * c)


def rotate3(v, roll, pitch, yaw):
    """Unreal FRotator applied to a local vector (roll about X, then pitch about Y, then yaw about Z)."""
    x, y, z = v
    cr, sr = math.cos(math.radians(roll)), math.sin(math.radians(roll))
    cp, sp = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
    cy, sy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    # FRotationMatrix rows = world axes of local X, Y, Z
    ax = (cp * cy, cp * sy, sp)
    ay = (sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp)
    az = (-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp)
    return (x * ax[0] + y * ay[0] + z * az[0], x * ax[1] + y * ay[1] + z * az[1], x * ax[2] + y * ay[2] + z * az[2])


def zone_at(x, y, margin=0.0):
    for z in ZONES:
        if z[1] - margin <= x <= z[2] + margin and z[3] - margin <= y <= z[4] + margin:
            return z
    return None


def zone_named(name):
    for z in ZONES:
        if z[0] == name:
            return z
    return None


def inside_building(x, y, margin=40.0):
    return zone_at(x, y, margin) is not None


# ============================================================================ the kit (mesh bounds)
class Kit(object):
    """Mesh lookup by asset name + local bounds. In the editor the bounds come from the mesh itself."""

    def __init__(self):
        self.paths = {}
        self.bounds = {}
        self.missing = set()

    def index(self, root=KIT_ROOT, any_name=False):
        """any_name: every mesh in a StaticMeshes folder counts, whatever it's called (Fab Megascans name
        theirs by id, rjgse_tier_2)"""
        try:
            assets = unreal.EditorAssetLibrary.list_assets(root, recursive=True, include_folder=False)
        except Exception as exc:
            warn("couldn't list %s: %s" % (root, exc))
            assets = []
        for p in assets:
            p = str(p)
            name = p.split("/")[-1].split(".")[0]
            if not name.startswith("SM_") and not (any_name and "/StaticMeshes/" in p):
                continue
            if "." not in p.split("/")[-1]:
                p = p + "." + name
            prefer = ("/Floor/Floor_01/" in p) or ("/Modules/Windows/" in p and name.startswith("SM_Window_0"))
            if name not in self.paths or prefer:
                self.paths[name] = p
        self.paths["Cube"] = CUBE
        return len(self.paths)

    def path(self, name):
        return self.paths.get(name)

    def has(self, name):
        return name in self.paths and self.local_bounds(name) is not None

    def local_bounds(self, name):
        if name in self.bounds:
            return self.bounds[name]
        p = self.paths.get(name)
        b = None
        if p:
            try:
                if unreal.EditorAssetLibrary.does_asset_exist(p.split(".")[0]):
                    mesh = unreal.EditorAssetLibrary.load_asset(p)
                    box = mesh.get_bounding_box()
                    b = ((box.min.x, box.min.y, box.min.z), (box.max.x, box.max.y, box.max.z))
            except Exception as exc:
                warn("bounds of %s: %s" % (name, exc))
        if b is None:
            self.missing.add(name)
        self.bounds[name] = b
        return b


KIT = Kit()


def piece(kind, area, label, mesh, loc, rot=(0.0, 0.0, 0.0), scale=(1.0, 1.0, 1.0), mats=None, collide=True,
          sub="Shell", tags=None, hidden=False, cls=None, extra=None):
    """One actor to spawn. rot = (roll, pitch, yaw)."""
    return {"kind": kind, "area": area, "label": label, "mesh": mesh, "loc": tuple(float(v) for v in loc),
            "rot": tuple(float(v) for v in rot), "scale": tuple(float(v) for v in scale), "mats": mats or [],
            "collide": collide, "sub": sub, "tags": list(tags or []), "hidden": hidden, "cls": cls,
            "extra": extra or {}}


def place_centred(name, centre, yaw=0.0, scale=(1.0, 1.0, 1.0), z_origin=None, bottom_z=None, top_z=None,
                  roll=0.0, pitch=0.0):
    """Actor location that puts the mesh's local-bounds centre at `centre` (x, y[, z]) after scale + rotation.
    z: z_origin = put the actor origin there (kit modules keep their authored height); bottom_z / top_z =
    put the bounds' bottom / top there; otherwise centre[2]. Never assumes a pivot."""
    b = KIT.local_bounds(name)
    if b is None:
        return None
    lo, hi = b
    lc = ((lo[0] + hi[0]) * 0.5 * scale[0], (lo[1] + hi[1]) * 0.5 * scale[1], (lo[2] + hi[2]) * 0.5 * scale[2])
    off = rotate3(lc, roll, pitch, yaw)
    x = centre[0] - off[0]
    y = centre[1] - off[1]
    if z_origin is not None:
        z = z_origin
    elif bottom_z is not None or top_z is not None:
        # height of the rotated box (only exact for roll = pitch = 0, which is how floor/top alignment is used)
        half = (hi[2] - lo[2]) * 0.5 * abs(scale[2])
        cz = (bottom_z + half) if bottom_z is not None else (top_z - half)
        z = cz - off[2]
    else:
        z = centre[2] - off[2]
    return (x, y, z)


# ============================================================================ old actors -> records
def record(label, cls, folder, tags, mesh, lo, hi, hidden=False, yaw=0.0, loc=None):
    return {"label": label, "cls": cls, "folder": folder or "", "tags": list(tags or []), "mesh": mesh or "",
            "lo": [float(v) for v in lo], "hi": [float(v) for v in hi], "hidden": bool(hidden), "yaw": float(yaw),
            "loc": [float(v) for v in (loc or [(lo[i] + hi[i]) * 0.5 for i in range(3)])]}


def records_from_dump(dump):
    """Records from a Tools/dump_level_ue59.py JSON (the plan script, or the editor's last-resort fallback)."""
    out = []
    for a in dump.get("actors", []):
        c, e = a["bounds_center"], a["bounds_extent"]
        lo = [c[i] - e[i] for i in range(3)]
        hi = [c[i] + e[i] for i in range(3)]
        mesh = a["meshes"][0]["mesh"] if a.get("meshes") else ""
        out.append(record(a["label"], a["class"], a.get("folder", ""), a.get("tags", []), mesh, lo, hi,
                          a["label"] in HIDDEN_IN_SOURCE, a.get("rot", {}).get("yaw", 0.0), a.get("loc")))
    return out


def old_actor_action(rec):
    """'keep' | 'delete' | 'hide' for an actor of the source map, in the COPY."""
    cls, label, folder, mesh = rec["cls"], rec["label"], rec["folder"], rec["mesh"]
    tags = set(rec["tags"])
    if PR_TAG in tags:
        return "keep"                       # ours; the shell / dress passes clear their own
    if cls in GAMEPLAY_CLASSES or cls not in ("StaticMeshActor",):
        return "keep"                       # lights are the dress pass's business
    if folder.startswith("AnomalyHunter/A07_Story"):
        return "keep"
    if label in KEEP_LABELS or tags & KEEP_TAGS:
        return "keep"
    cx = (rec["lo"][0] + rec["hi"][0]) * 0.5
    cy = (rec["lo"][1] + rec["hi"][1]) * 0.5
    if not inside_building(cx, cy) and not (NARROW and inside_building(*N.map_point(cx, cy))) \
            and not (NARROW and inside_building(*_box_centre(N.map_box(rec["lo"], rec["hi"])))):
        return "keep"                       # the forest / approach (another pass owns the exterior)
    if label.startswith("A07K_") and (label.endswith("_Steel") or label.endswith("_Collision")) \
            and "WallPanel" not in label:
        return "keep"                       # catwalk deck/rail/stair collision, prop blockers
    if label.endswith("_Collision") and "WallPanel" not in label:
        return "keep"
    if tags & HIDE_TAGS:
        return "hide"
    if mesh.startswith("/Engine/BasicShapes/"):
        return "delete"
    if any(m in mesh for m in MODULE_MESHES):
        return "delete"
    return "keep"


def _box_centre(b):
    lo, hi = b
    return (lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5


# ============================================================================ blockout -> wall runs
def wall_segment(rec):
    """A blockout box that is part of a wall (ground wall, sill, or a header/lintel over an opening)."""
    if not rec["mesh"].endswith("/Cube.Cube") or rec["hidden"]:
        return None
    label = rec["label"]
    if label in KEEP_LABELS or set(rec["tags"]) & KEEP_TAGS:
        return None
    if label.startswith("A07K_") or label.startswith("A07S_") or label.endswith("_Collision") or "Glass" in label:
        return None                         # catwalk/stair steel, prop blockers, glass panes
    lo, hi = rec["lo"], rec["hi"]
    dx, dy, dz = hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]
    if rec.get("axis", "x" if dx >= dy else "y") == "x":
        axis, length, thick, line, a, b = "x", dx, dy, (lo[1] + hi[1]) * 0.5, lo[0], hi[0]
    else:
        axis, length, thick, line, a, b = "y", dy, dx, (lo[0] + hi[0]) * 0.5, lo[1], hi[1]
    short_ok = rec.get("narrowed") and length >= 20.0     # a narrow corridor's end-wall stub beside its door
    if thick > 60.0 or (not short_ok and (length < 100.0 or length < 3.0 * thick)):
        return None
    if not inside_building((lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, 60.0):
        return None
    z0, z1 = lo[2], hi[2]
    if z0 <= 10.0:
        if z1 < 90.0:
            return None                     # thresholds, floor strips
        kind = "ground"
    elif z0 >= 150.0 and dz >= 40.0:
        kind = "header"
    else:
        return None                         # door tracks, wall panels, glass
    return {"axis": axis, "line": line, "a": a, "b": b, "z0": z0, "z1": z1, "kind": kind, "label": rec["label"],
            "thick": thick}


def group_lines(segs, tol=12.0):
    lines = []
    for s in sorted(segs, key=lambda s: (s["axis"], s["line"])):
        for L in lines:
            if L["axis"] == s["axis"] and abs(L["line"] - s["line"]) <= tol:
                L["segs"].append(s)
                break
        else:
            lines.append({"axis": s["axis"], "line": s["line"], "segs": [s]})
    for L in lines:                           # the line of the ground walls wins (headers can be thicker)
        g = [s for s in L["segs"] if s["kind"] == "ground"]
        if g:
            L["line"] = sum(s["line"] * (s["b"] - s["a"]) for s in g) / sum(s["b"] - s["a"] for s in g)
    # a wall line needs real wall on it (lockers / rack doors / cabinet fronts are thin boxes too)
    # (a narrow corridor's end wall is mostly doorway: a header with ground on both sides counts too)
    def real(L):
        g = sum(s["b"] - s["a"] for s in L["segs"] if s["kind"] == "ground")
        h = [s for s in L["segs"] if s["kind"] == "header" and s["b"] - s["a"] >= 120.0]
        return g >= 300.0 or (NARROW and h and g >= 40.0)
    return [L for L in lines if real(L)]


def line_intervals(L, seam=6.0):
    """Split a wall line into intervals: solid / window (sill below) / opening (+ header bottom, top)."""
    ground = [s for s in L["segs"] if s["kind"] == "ground"]
    start = min(s["a"] for s in ground)
    end = max(s["b"] for s in ground)
    cuts = sorted(set([start, end] + [s["a"] for s in L["segs"]] + [s["b"] for s in L["segs"]]))
    cuts = [c for c in cuts if start <= c <= end]
    out = []
    for a, b in zip(cuts[:-1], cuts[1:]):
        if b - a < 0.5:
            continue
        mid = (a + b) * 0.5
        cover = [s for s in L["segs"] if s["a"] <= mid <= s["b"]]
        gnd = [s for s in cover if s["kind"] == "ground"]
        hdr = [s for s in cover if s["kind"] == "header"]
        top = max([s["z1"] for s in cover] or [0.0])
        if gnd and max(s["z1"] for s in gnd) >= 250.0:
            kind = "solid"
        elif gnd:
            kind = "window"
        else:
            kind = "opening"
        out.append({"a": a, "b": b, "kind": kind, "top": top,
                    "header": min([s["z0"] for s in hdr] or [None]) if hdr else None})
    # merge neighbours of the same kind; swallow hairline seams between solids
    merged = []
    for iv in out:
        if merged and merged[-1]["kind"] == iv["kind"] and abs(merged[-1]["b"] - iv["a"]) < 0.5 \
                and (iv["kind"] != "opening" or merged[-1]["header"] == iv["header"]) \
                and (merged[-1]["top"] > 500) == (iv["top"] > 500):
            merged[-1]["b"] = iv["b"]
            merged[-1]["top"] = max(merged[-1]["top"], iv["top"])
        else:
            merged.append(dict(iv))
    for i, iv in enumerate(merged):
        if iv["kind"] == "opening" and iv["b"] - iv["a"] < seam and 0 < i < len(merged) - 1:
            iv["kind"] = "solid"
    return merged


def split_length(L):
    """Kit wall pieces (512/256/128) whose total, scaled by s (close to 1), is exactly L."""
    best = None
    for m in (max(1, int(math.floor(L / 128.0))), max(1, int(math.ceil(L / 128.0)))):
        s = L / (128.0 * m)
        if best is None or abs(math.log(s)) < abs(math.log(best[1])):
            best = (m, s)
    m, s = best
    n512, rem = divmod(m, 4)
    parts = [512] * n512
    if rem >= 2:
        parts.append(256)
        rem -= 2
    if rem == 1:
        parts.append(128)
    return parts, s


WALL_BY_LEN = {512: ("SM_Wall_Center_01", "Wall"), 256: ("SM_Wall_Half_01", "WallHalf"),
               128: ("SM_Wall_Quarter_01", "WallQuarter")}


class Labeller(object):
    def __init__(self):
        self.n = {}

    def __call__(self, area, piece_name):
        k = (area, piece_name)
        self.n[k] = self.n.get(k, 0) + 1
        return "PR_%s_%s_%d" % (area, piece_name, self.n[k])


def line_point(L, t, off=0.0):
    """World xy of position t along a line, `off` to its +normal side (+Y for x-lines, +X for y-lines)."""
    if L["axis"] == "x":
        return (t, L["line"] + off)
    return (L["line"] + off, t)


def line_yaw(L):
    return 0.0 if L["axis"] == "x" else 90.0


def line_area(L, t):
    for off in (40.0, -40.0, 0.0):
        x, y = line_point(L, t, off)
        z = zone_at(x, y)
        if z:
            return z
    return ZONES[0]


def door_in(L, a, b, doors):
    best = None
    for d in doors:
        t = d["loc"][0] if L["axis"] == "x" else d["loc"][1]
        p = d["loc"][1] if L["axis"] == "x" else d["loc"][0]
        if a - 5 <= t <= b + 5 and abs(p - L["line"]) <= 60.0:
            best = d
    return best


class ShellPlan(object):
    def __init__(self, records):
        self.records = records
        self.pieces = []
        self.label = Labeller()
        self.lines = []
        self.openings = []      # for the dress pass + the plan: dict(axis, line, a, b, kind, door, header)
        self.notes = []
        self.pillar_spots = []
        self._pillar_piece = []

    # -------------------------------------------------------------- walls
    def wall_fill(self, L, a, b, layer, zone, kind="Wall", z_bottom=None, z_scale=1.0, pillars=True,
                  jamb_a=False, jamb_b=False):
        """Fill [a, b] of line L with wall pieces (+ pillars at the joints and ends)."""
        length = b - a
        paint = WALL_PAINT.get(zone[6], "MI_Walls_02")
        yaw = line_yaw(L)
        z_org = ORIGIN_Z + layer * STOREY if z_bottom is None else z_bottom
        if length < 8.0:
            return
        if length < 64.0:
            if pillars:
                self.pillar(L, (a + b) * 0.5, layer, zone, width=length + 2 * OVERLAP, merge=True)
            return
        parts, s = split_length(length)
        t = a
        joints = []
        for p in parts:
            mesh, pname = WALL_BY_LEN[p]
            seg = p * s
            c = t + seg * 0.5
            sx = (seg + 2 * OVERLAP) / float(p)
            loc = place_centred(mesh, line_point(L, c), yaw, (sx, 1.0, z_scale), z_origin=z_org)
            if loc is None:
                self.notes.append("missing mesh " + mesh)
                return
            self.pieces.append(piece("wall", zone[0], self.label(zone[0], pname if kind == "Wall" else kind), mesh,
                                     loc, (0.0, 0.0, yaw), (sx, 1.0, z_scale), [MAT[paint]] * 2,
                                     extra={"line": L["axis"], "t0": t, "t1": t + seg, "layer": layer}))
            t += seg
            joints.append(t)
        if not pillars:
            return
        for j in joints[:-1]:
            self.pillar(L, j, layer, zone)
        # ends: a jamb pillar sits inside the solid, flush with the opening; a run end sits on the corner
        self.pillar(L, a + 16.0 if jamb_a else a, layer, zone)
        self.pillar(L, b - 16.0 if jamb_b else b, layer, zone)

    def pillar(self, L, t, layer, zone, width=32.0, merge=False):
        x, y = line_point(L, t)
        z0 = ORIGIN_Z + layer * STOREY
        for k, (px, py, pl) in enumerate(self.pillar_spots):
            if pl == layer and abs(px - x) < 24.0 and abs(py - y) < 24.0:
                if merge:
                    self._merge_pillar(k, L, t, width)
                return
        self.pillar_spots.append((x, y, layer))
        self._pillar_piece.append(len(self.pieces))
        paint = WALL_PAINT.get(zone[6], "MI_Walls_02")
        sx = width / 32.0
        loc = place_centred("SM_Pillar_01", (x, y), line_yaw(L), (sx, 1.0, 1.0), z_origin=z0)
        if loc is None:
            return
        self.pieces.append(piece("pillar", zone[0], self.label(zone[0], "Pillar"), "SM_Pillar_01", loc,
                                 (0.0, 0.0, line_yaw(L)), (sx, 1.0, 1.0), [MAT[PILLAR_PAINT.get(paint, paint)]]))

    def _merge_pillar(self, k, L, t, width):
        """A short wall stub that lands on a corner pillar: that pillar grows along L to cover the stub too
        (a narrow corridor's end wall beside its door is shorter than a pillar is wide)."""
        idx = self._pillar_piece[k] if k < len(self._pillar_piece) else None
        if idx is None or idx >= len(self.pieces):
            return
        p = self.pieces[idx]
        if p["mesh"] != "SM_Pillar_01":
            return
        px, py = self.pillar_spots[k][0], self.pillar_spots[k][1]
        pt = px if L["axis"] == "x" else py
        same = abs(((p["rot"][2] - line_yaw(L)) % 180.0)) < 1.0
        half_old = 16.0 * p["scale"][0] if same else 16.0
        a, b = min(pt - half_old, t - width * 0.5), max(pt + half_old, t + width * 0.5)
        sx = (b - a) / 32.0
        c = (a + b) * 0.5
        line_c = L["line"]
        cx, cy = (c, line_c) if L["axis"] == "x" else (line_c, c)
        cx, cy = (cx, py) if L["axis"] == "x" else (px, cy)     # keep the pillar on its own line
        loc = place_centred("SM_Pillar_01", (cx, cy), line_yaw(L), (sx, 1.0, 1.0), z_origin=p["loc"][2])
        if loc is not None:
            p["loc"], p["rot"], p["scale"] = loc, (0.0, 0.0, line_yaw(L)), (sx, 1.0, 1.0)

    def header(self, L, a, b, hb, zone):
        """Wall over an opening, from hb up to the top of the first storey, with a rusty steel lintel."""
        if hb >= LAYER_TOP - 8.0:
            return
        zs = (LAYER_TOP - hb) / STOREY
        self.wall_fill(L, a - OVERLAP, b + OVERLAP, 0, zone, "Header", z_bottom=hb, z_scale=zs, pillars=False)
        w = b - a + 40.0
        sx = w / 307.0
        loc = place_centred("SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A", line_point(L, (a + b) * 0.5) + (hb + 12.0,),
                            line_yaw(L), (sx, 1.0, 1.0))
        if loc:
            self.pieces.append(piece("lintel", zone[0], self.label(zone[0], "Lintel"),
                                     "SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A", loc, (0.0, 0.0, line_yaw(L)),
                                     (sx, 1.0, 1.0), [MAT["beam_rust"]]))

    def window(self, L, c, zone):
        """Window_Wide_01 on the first storey, centred at c, with the sample's frame/glass recipe + a blocker."""
        yaw = line_yaw(L)
        paint = WALL_PAINT.get(zone[6], "MI_Walls_02")
        loc = place_centred("SM_Window_Wide_01", line_point(L, c), yaw, z_origin=ORIGIN_Z)
        if loc is None:
            return
        self.pieces.append(piece("window", zone[0], self.label(zone[0], "Window"), "SM_Window_Wide_01", loc,
                                 (0.0, 0.0, yaw), mats=[MAT[paint]]))
        # Derelict sample, Blue hallway: two frames at +-88 cm along the module, 178 cm above its origin
        zc = ORIGIN_Z + 178.0
        for k, dt in enumerate((-88.0, 88.0)):
            p = line_point(L, c + dt)
            fl = place_centred("SM_Window_Frame_01", p + (zc,), yaw)
            if fl:
                self.pieces.append(piece("window_frame", zone[0], self.label(zone[0], "WindowFrame"),
                                         "SM_Window_Frame_01", fl, (0.0, 0.0, yaw), mats=[MAT["plastic_blue"]],
                                         collide=False))
            gl = place_centred("SM_Window_Glass_01", p + (zc,), yaw, (0.8, 1.0, 1.3))
            if gl:
                self.pieces.append(piece("window_glass", zone[0], self.label(zone[0], "WindowGlass"),
                                         "SM_Window_Glass_01", gl, (0.0, 0.0, yaw), (0.8, 1.0, 1.3),
                                         mats=[MAT["glass"]], collide=False))
        # the glass has no reliable collision: an invisible wall the player (and the Gaunt) can't climb through
        self.blocker(zone, line_point(L, c) + (ORIGIN_Z + 178.0,), (380.0, 12.0, 240.0), yaw, "WindowBlocker",
                     profile="InvisibleWall")

    def blocker(self, zone, centre, size, yaw, name="Collision", profile=None, roll=0.0, pitch=0.0):
        sc = (size[0] / 100.0, size[1] / 100.0, size[2] / 100.0)
        loc = place_centred("Cube", centre, yaw, sc, roll=roll, pitch=pitch)
        if loc is None:
            loc = tuple(centre)
        self.pieces.append(piece("blocker", zone[0], self.label(zone[0], name), "Cube", loc, (roll, pitch, yaw), sc,
                                 hidden=True, extra={"profile": profile} if profile else None))

    def build_walls(self, doors):
        segs = [s for s in (wall_segment(r) for r in self.records) if s]
        self.lines = group_lines(segs)
        for L in self.lines:
            ivs = line_intervals(L)
            L["intervals"] = ivs
            # windows: reserve a 512 module at the window's centre, the rest of the sill span becomes wall
            reserved = []
            for iv in ivs:
                if iv["kind"] == "window":
                    c = (iv["a"] + iv["b"]) * 0.5
                    reserved.append((c - 256.0, c + 256.0, c))
            solid = []
            for iv in ivs:
                if iv["kind"] in ("solid", "window"):
                    solid.append([iv["a"], iv["b"], iv["top"]])
            # merge touching solids, then cut out the window modules
            solid.sort()
            ms = []
            for s in solid:
                if ms and s[0] <= ms[-1][1] + 0.5 and (s[2] > 500) == (ms[-1][2] > 500):
                    ms[-1][1] = max(ms[-1][1], s[1])
                    ms[-1][2] = max(ms[-1][2], s[2])
                else:
                    ms.append(list(s))
            pieces1 = []
            for a, b, top in ms:
                cuts = [(a, b)]
                for r0, r1, _ in reserved:
                    nxt = []
                    for (u, v) in cuts:
                        if r1 <= u or r0 >= v:
                            nxt.append((u, v))
                            continue
                        if r0 > u:
                            nxt.append((u, r0))
                        if r1 < v:
                            nxt.append((r1, v))
                    cuts = nxt
                for u, v in cuts:
                    pieces1.append((u, v, top))
            opening_edges = set()
            for iv in ivs:
                if iv["kind"] == "opening":
                    opening_edges.add(round(iv["a"], 1))
                    opening_edges.add(round(iv["b"], 1))
            for r0, r1, _ in reserved:
                opening_edges.add(round(r0, 1))
                opening_edges.add(round(r1, 1))
            # storey 1
            for u, v, top in pieces1:
                zone = line_area(L, (u + v) * 0.5)
                self.wall_fill(L, u, v, 0, zone, jamb_a=round(u, 1) in opening_edges,
                               jamb_b=round(v, 1) in opening_edges)
            for r0, r1, c in reserved:
                self.window(L, c, line_area(L, c))
            # openings: header over doors / passages that had one
            for iv in ivs:
                if iv["kind"] != "opening":
                    continue
                zone = line_area(L, (iv["a"] + iv["b"]) * 0.5)
                d = door_in(L, iv["a"], iv["b"], doors)
                hb = iv["header"]
                if d is not None:
                    door_top = d["hi"][2]
                    hb = max(hb if hb is not None else 0.0, door_top + 2.0)
                if hb is not None:
                    self.header(L, iv["a"], iv["b"], hb, zone)
                self.openings.append({"axis": L["axis"], "line": L["line"], "a": iv["a"], "b": iv["b"],
                                      "door": d["label"] if d else None, "header": hb, "area": zone[0]})
            # storey 2 where the blockout went above 500 cm (the chamber)
            high = []
            for iv in ivs:
                if iv["top"] > 500.0:
                    if high and abs(high[-1][1] - iv["a"]) < 0.5:
                        high[-1][1] = iv["b"]
                    else:
                        high.append([iv["a"], iv["b"]])
            for u, v in high:
                zone = line_area(L, (u + v) * 0.5)
                self.wall_fill(L, u, v, 1, zone)

    # -------------------------------------------------------------- floors + ceilings
    def build_floors_ceilings(self):
        for zone in ZONES:
            name, x0, x1, y0, y1, storeys, style = zone
            nx = max(1, int(round((x1 - x0) / 512.0)))
            ny = max(1, int(round((y1 - y0) / 512.0)))
            cw, ch = (x1 - x0) / float(nx), (y1 - y0) / float(ny)
            for i in range(nx):
                for j in range(ny):
                    cx, cy = x0 + (i + 0.5) * cw, y0 + (j + 0.5) * ch
                    sx, sy = (cw + 2 * OVERLAP) / 512.0, (ch + 2 * OVERLAP) / 512.0
                    dz = -0.15 * ((i % 2) + 2 * (j % 2))         # neighbours never share a top plane
                    loc = None if (EXPANSION and name in XL.NO_FLOOR_ZONES) else place_centred("SM_Floor_01", (cx, cy), 0.0, (sx, sy, 1.0), z_origin=ORIGIN_Z + dz)
                    if loc:
                        self.pieces.append(piece("floor", name, self.label(name, "Floor"), "SM_Floor_01", loc,
                                                 (0.0, 0.0, 0.0), (sx, sy, 1.0),
                                                 [MAT["floor_b"], MAT["floor_a"], MAT["floor_a"]]))
                    zc = ORIGIN_Z + (storeys - 1) * STOREY - dz
                    loc = place_centred("SM_Ceiling_01", (cx, cy), 0.0, (sx, sy, 1.0), z_origin=zc)
                    if loc:
                        self.pieces.append(piece("ceiling", name, self.label(name, "Ceiling"), "SM_Ceiling_01", loc,
                                                 (0.0, 0.0, 0.0), (sx, sy, 1.0), [MAT["ceiling_concrete"]]))

    # -------------------------------------------------------------- catwalks
    def build_catwalks(self):
        by = {r["label"]: r for r in self.records}
        for side in ("N", "S"):
            deck = by.get("A07K_Catwalk%s_Deck_Steel" % side)
            if deck is None:
                self.notes.append("no A07K_Catwalk%s_Deck_Steel collision in the map: catwalk %s not clad" % (side, side))
                continue
            self.catwalk(side, deck)

    def catwalk(self, side, deck):
        zone = zone_named("Chamber")
        area = zone[0]
        x0, x1 = deck["lo"][0], deck["hi"][0]
        y = (deck["lo"][1] + deck["hi"][1]) * 0.5
        top = deck["hi"][2]
        L = x1 - x0
        steel = [MAT["beam_rust"]]
        beam = "SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A"
        sheet = "SM_Urb_Road_Sheet_Metal_Rusty_03"
        pipe = "SM_Ind_Set_Pipe_Metal_Mod_01_F"

        def add(kind, name, mesh, centre, yaw=0.0, scale=(1.0, 1.0, 1.0), roll=0.0, pitch=0.0, mats=None, **kw):
            loc = place_centred(mesh, centre, yaw, scale, roll=roll, pitch=pitch, **kw)
            if loc:
                self.pieces.append(piece(kind, area, self.label(area, name), mesh, loc, (roll, pitch, yaw), scale,
                                         mats, collide=False))

        n = max(1, int(math.ceil(L / 300.0)))
        seg = L / n
        for i in range(n):
            cx = x0 + (i + 0.5) * seg
            # deck plate: the sheet's 308 cm side along the walkway (yaw 90), trimmed to the deck width
            add("catwalk", "CatwalkDeck", sheet, (cx, y), 90.0, (CW_DECK_W / 186.0, (seg + 2.0) / 308.0, 1.0),
                top_z=top + 0.2 * (i % 2))
            for s in (-1, 1):
                add("catwalk", "CatwalkStringer", beam, (cx, y + s * 46.0, top - 5.0 - 12.0), 0.0,
                    ((seg + 2.0) / 307.0, 1.0, 1.0), mats=steel)
            add("catwalk", "CatwalkCrossBeam", beam, (x0 + i * seg + 4.0, y, top - 5.0 - 12.0), 90.0,
                (110.0 / 307.0, 1.0, 1.0), mats=steel)
            # handrails: top + knee rail, at the invisible rail collision
            for s in (-1, 1):
                for h in (CW_RAIL_H - 6.0, CW_RAIL_H * 0.5):
                    add("catwalk", "CatwalkRail", pipe, (cx, y + s * (CW_DECK_W * 0.5 + 3.0), top + h), 0.0,
                        ((seg + 1.0) / 100.0, 1.0, 1.0), mats=[MAT["pipe_b"]])
        # posts to the floor every ~3 m, both sides
        post_h = top - 5.0 - 24.0
        npost = n + 1
        for k in range(npost):
            px = x0 + 6.0 + k * (L - 12.0) / max(1, npost - 1)
            for s in (-1, 1):
                add("catwalk", "CatwalkPost", beam, (px, y + s * 46.0, post_h * 0.5), 0.0,
                    (post_h / 307.0, 1.0, 1.0), pitch=90.0, mats=steel)
        # rail stanchions every ~1.5 m
        nst = int(L // 150.0) + 1
        for k in range(nst + 1):
            px = x0 + 4.0 + k * (L - 8.0) / max(1, nst)
            for s in (-1, 1):
                add("catwalk", "CatwalkStanchion", pipe, (px, y + s * (CW_DECK_W * 0.5 + 3.0), top + CW_RAIL_H * 0.5),
                    0.0, (CW_RAIL_H / 100.0, 1.0, 1.0), pitch=90.0, mats=[MAT["pipe_b"]])
        for h in (CW_RAIL_H - 6.0, CW_RAIL_H * 0.5):
            if EXPANSION and side == "S":
                break                       # the expansion carries this catwalk on east to the upper floor
            add("catwalk", "CatwalkRail", pipe, (x1 + 3.0, y, top + h), 90.0, ((CW_DECK_W + 10.0) / 100.0, 1.0, 1.0),
                mats=[MAT["pipe_b"]])
        # the stair: treads, two stringers, handrails (the walkable ramp + side rails are the kept collision)
        sx0, sx1 = x0 - CW_STAIR_RUN, x0
        rise, run = top / CW_STAIR_STEPS, CW_STAIR_RUN / CW_STAIR_STEPS
        for k in range(CW_STAIR_STEPS):
            add("catwalk", "CatwalkTread", sheet, (sx0 + (k + 0.5) * run, y), 90.0,
                ((CW_DECK_W - 10.0) / 186.0, (run + 4.0) / 308.0, 1.0), top_z=(k + 1) * rise)
        slope = math.degrees(math.atan2(top, CW_STAIR_RUN))
        length = math.hypot(top, CW_STAIR_RUN)
        for s in (-1, 1):
            for half in (0, 1):
                f0, f1 = half * 0.5, half * 0.5 + 0.5
                mx = sx0 + (f0 + f1) * 0.5 * CW_STAIR_RUN
                mz = (f0 + f1) * 0.5 * top - 14.0
                add("catwalk", "CatwalkStairStringer", beam, (mx, y + s * 50.0, mz), 0.0,
                    ((length * 0.5 + 2.0) / 307.0, 1.0, 1.0), pitch=slope, mats=steel)
            for k in range(6):
                f = (k + 0.5) / 6.0
                add("catwalk", "CatwalkStairRail", pipe,
                    (sx0 + f * CW_STAIR_RUN, y + s * (CW_DECK_W * 0.5 + 3.0), f * top + CW_RAIL_H - 6.0),
                    0.0, ((length / 6.0 + 1.0) / 100.0, 1.0, 1.0), pitch=slope, mats=[MAT["pipe_b"]])
            for k in range(4):
                f = (k + 0.5) / 4.0
                add("catwalk", "CatwalkStanchion", pipe,
                    (sx0 + f * CW_STAIR_RUN, y + s * (CW_DECK_W * 0.5 + 3.0), f * top + CW_RAIL_H * 0.5),
                    0.0, (CW_RAIL_H / 100.0, 1.0, 1.0), pitch=90.0, mats=[MAT["pipe_b"]])

    # -------------------------------------------------------------- everything
    def build(self):
        doors = [r for r in self.records if r["cls"] == "AHDoor"]
        self.build_walls(doors)
        self.build_floors_ceilings()
        self.build_catwalks()
        return self.pieces


# ============================================================================ the expansion's walls
def _seg_axis(rec):
    """(axis, line, a, b) of a wall-like box, or None."""
    lo, hi = rec["lo"], rec["hi"]
    dx, dy = hi[0] - lo[0], hi[1] - lo[1]
    if dx >= dy:
        return "x", (lo[1] + hi[1]) * 0.5, lo[0], hi[0], dy
    return "y", (lo[0] + hi[0]) * 0.5, lo[1], hi[1], dx


def _box(axis, line, a, b, z0, z1, t):
    if axis == "x":
        return [a, line - t * 0.5, z0], [b, line + t * 0.5, z1]
    return [line - t * 0.5, a, z0], [line + t * 0.5, b, z1]


def _is_wallish(rec):
    if not rec["mesh"].endswith("/Cube.Cube") or rec["hidden"]:
        return False
    label = rec["label"]
    if label.startswith("A07K_") or label.startswith("A07S_") or label.endswith("_Collision") or "Glass" in label:
        return False
    return True


def _split(rec, axis, a, b, keep_inside=None):
    """rec without [a, b] along its axis (+ the inside part with keep_inside(lo, hi) applied, if given)."""
    ax, line, ra, rb, t = _seg_axis(rec)
    out = []
    parts = [("s0", ra, min(rb, a)), ("s1", max(ra, b), rb)]
    for tag, u, v in parts:
        if v - u > 0.5:
            r = dict(rec)
            r["lo"], r["hi"] = _box(ax, line, u, v, rec["lo"][2], rec["hi"][2], t)
            r["label"] = "%s__%s" % (rec["label"], tag)
            r["loc"] = [(r["lo"][i] + r["hi"][i]) * 0.5 for i in range(3)]
            out.append(r)
    if keep_inside is not None:
        u, v = max(ra, a), min(rb, b)
        if v - u > 0.5:
            r = dict(rec)
            z1 = keep_inside(rec["lo"][2], rec["hi"][2])
            if z1 is not None and z1 > rec["lo"][2] + 1.0:
                r["lo"], r["hi"] = _box(ax, line, u, v, rec["lo"][2], z1, t)
                r["label"] = "%s__in" % rec["label"]
                r["loc"] = [(r["lo"][i] + r["hi"][i]) * 0.5 for i in range(3)]
                out.append(r)
    return out


def apply_expansion(records):
    """Blockout records + the expansion: its ground walls (blockout-style Cube records), the doorways it cuts
    into old and new walls, the old two-storey wall it keeps to one storey, and records for its doors (the
    header height over a doorway comes from the door). Idempotent: a second pass changes nothing."""
    if not EXPANSION:
        return list(records)
    recs = list(records)
    labels = set(r["label"] for r in recs)
    for i, (axis, line, a, b) in enumerate(XL.GROUND_WALLS):
        lbl = "EXPB_Wall_%02d" % i
        if lbl in labels or any(l.startswith(lbl + "__") for l in labels):
            continue
        lo, hi = _box(axis, line, a, b, 0.0, XL.WALL_H, XL.WALL_T)
        recs.append(record(lbl, "StaticMeshActor", "Expansion/Blockout", [], CUBE, lo, hi))
    # doorways
    for i, (axis, line, a, b, hb) in enumerate(XL.GROUND_CUTS):
        out, top = [], 0.0
        for r in recs:
            sa = _seg_axis(r) if _is_wallish(r) else None
            if sa and sa[0] == axis and abs(sa[1] - line) <= 40.0 and sa[4] <= 60.0 and sa[2] < b - 0.5 \
                    and sa[3] > a + 0.5 and r["lo"][2] <= 10.0:
                top = max(top, r["hi"][2])
                out += _split(r, axis, a, b)
            else:
                out.append(r)
        recs = out
        lbl = "EXPB_Cut_%02d_Header" % i
        if hb is not None and top > hb + 20.0 and lbl not in labels:
            lo, hi = _box(axis, line, a, b, hb, top, XL.WALL_T + 4.0)
            recs.append(record(lbl, "StaticMeshActor", "Expansion/Blockout", [], CUBE, lo, hi))
    # old two-storey walls kept to one storey where the expansion builds the upper storey itself
    for axis, line, a, b in XL.STOREY2_CAPS:
        out = []
        for r in recs:
            sa = _seg_axis(r) if _is_wallish(r) else None
            if sa and sa[0] == axis and abs(sa[1] - line) <= 40.0 and sa[4] <= 60.0 and r["hi"][2] > 500.0 \
                    and sa[2] < b - 0.5 and sa[3] > a + 0.5:
                out += _split(r, axis, a, b, keep_inside=lambda z0, z1: min(z1, 440.0) if z0 < 440.0 else None)
            else:
                out.append(r)
        recs = out
    # the expansion's ground doors (the live AHDoor, once the expansion has placed it, wins)
    labels = set(r["label"] for r in recs)
    for d in XL.DOORS:
        label, x, y, z, yaw, w, h = d[:7]
        if label in labels or z > 10.0:
            continue
        half_w, half_d = w * 0.5 + 14.0, 110.0
        if abs(yaw - 90.0) < 1.0:
            lo, hi = [x - half_w, y - half_d, z], [x + half_w, y + half_d, z + h + 8.0]
        else:
            lo, hi = [x - half_d, y - half_w, z], [x + half_d, y + half_w, z + h + 8.0]
        recs.append(record(label, "AHDoor", "Expansion", [], "", lo, hi, yaw=float(yaw), loc=(x, y, z)))
    return recs


def narrow_records(records):
    """Records in old coordinates -> the narrow corridors (a07_narrow.py). Blockout cubes stretch to the new
    wall lines; everything else moves rigidly with its location. Already-moved live actors (NARROW_TAG) and
    our own pass actors are left alone; the expansion's live doors are dropped (apply_expansion adds them from
    the layout, which is warped already)."""
    if not NARROW:
        return list(records)
    out = []
    for r in records:
        tags = set(r["tags"])
        if N.NARROW_TAG in tags:
            out.append(r)
            continue
        if PR_TAG in tags or any(t.startswith(PR_TAG + "_") for t in tags):
            if r["cls"] == "AHDoor" and any(r["label"] == d[0] for d in XL.DOORS):
                continue
            out.append(r)
            continue
        r = dict(r)
        if r["mesh"].endswith("/Cube.Cube"):
            lo, hi = N.map_box(r["lo"], r["hi"])
            if any(abs(lo[i] - r["lo"][i]) + abs(hi[i] - r["hi"][i]) > 0.01 for i in range(2)):
                r["narrowed"] = max(r["hi"][0] - r["lo"][0], r["hi"][1] - r["lo"][1]) >= 100.0   # was a wall
                # a stub can end up thicker than long: it keeps the axis it had
                r["axis"] = "x" if r["hi"][0] - r["lo"][0] >= r["hi"][1] - r["lo"][1] else "y"
            r["lo"], r["hi"] = [float(v) for v in lo], [float(v) for v in hi]
            r["loc"] = [(r["lo"][i] + r["hi"][i]) * 0.5 for i in range(3)]
        else:
            cx, cy = (r["lo"][0] + r["hi"][0]) * 0.5, (r["lo"][1] + r["hi"][1]) * 0.5
            half = ((r["hi"][0] - r["lo"][0]) * 0.5, (r["hi"][1] - r["lo"][1]) * 0.5)
            if r["cls"] in ("AHDoor", "DecalActor") or "Light" in r["cls"]:
                half = (0.0, 0.0)
            x, y = N.map_point(cx, cy, r["loc"][2], half)
            dx, dy = x - cx, y - cy
            if abs(dx) + abs(dy) > 0.01:
                r["loc"] = [x, y, r["loc"][2]]
                r["lo"] = [r["lo"][0] + dx, r["lo"][1] + dy, r["lo"][2]]
                r["hi"] = [r["hi"][0] + dx, r["hi"][1] + dy, r["hi"][2]]
        out.append(r)
    return out


NARROW_SKIP_CLASSES = {"NavMeshBoundsVolume", "RecastNavMesh", "DirectionalLight", "SkyLight", "ExponentialHeightFog",
                       "PostProcessVolume", "FacilityMissionDirector", "SkyAtmosphere", "VolumetricCloud",
                       "WorldSettings", "LightmassImportanceVolume", "PlayerStart", "Landscape", "Brush"}


def narrow_live(live, actors_sub=None):
    """Move the kept gameplay actors of the copy onto the narrow layout, once (they get NARROW_TAG): doors
    (end doors get narrower), pickups, mission devices, decals, bodies, lights, audio volumes, the security
    slab (scaled across the corridor)."""
    if not NARROW:
        return 0
    moved = 0
    for a, r in live:
        try:
            tags = set(r["tags"])
            if N.NARROW_TAG in tags or PR_TAG in tags or any(t.startswith(PR_TAG + "_") for t in tags):
                continue
            if r["cls"] in NARROW_SKIP_CLASSES or old_actor_action(r) == "delete":
                continue
            loc = a.get_actor_location()
            changed = False
            box_cls = r["cls"] in ("StaticMeshActor", "AudioVolume") and N.spans_corridor(r["lo"], r["hi"])
            if box_cls:
                lo, hi = N.map_box(r["lo"], r["hi"])
                oc = [(r["lo"][i] + r["hi"][i]) * 0.5 for i in range(2)]
                nc = [(lo[i] + hi[i]) * 0.5 for i in range(2)]
                f = [((hi[i] - lo[i]) / (r["hi"][i] - r["lo"][i])) if r["hi"][i] - r["lo"][i] > 1.0 else 1.0
                     for i in range(2)]
                if abs(f[0] - 1.0) > 0.02 or abs(f[1] - 1.0) > 0.02:
                    yaw = r["yaw"] % 180.0
                    sx_axis = 0 if (yaw < 45.0 or yaw > 135.0) else 1       # world axis of the local X
                    sc = a.get_actor_scale3d()
                    s = [sc.x, sc.y]
                    s[0] *= f[sx_axis]
                    s[1] *= f[1 - sx_axis]
                    a.set_actor_scale3d(unreal.Vector(s[0], s[1], sc.z))
                    piv = [nc[i] - f[i] * (oc[i] - (loc.x, loc.y)[i]) for i in range(2)]
                    changed = True
                else:
                    piv = [loc.x + nc[0] - oc[0], loc.y + nc[1] - oc[1]]
            else:
                half = ((r["hi"][0] - r["lo"][0]) * 0.5, (r["hi"][1] - r["lo"][1]) * 0.5)
                if r["cls"] in ("AHDoor", "DecalActor") or "Light" in r["cls"]:
                    half = (0.0, 0.0)                    # doors sit in walls, decals project onto them
                cx, cy = (r["lo"][0] + r["hi"][0]) * 0.5, (r["lo"][1] + r["hi"][1]) * 0.5
                nx, ny = N.map_point(cx, cy, loc.z, half)
                piv = [loc.x + nx - cx, loc.y + ny - cy]
            if abs(piv[0] - loc.x) + abs(piv[1] - loc.y) > 0.05:
                a.set_actor_location(unreal.Vector(piv[0], piv[1], loc.z), False, False)
                changed = True
            if r["cls"] == "AHDoor":
                try:
                    w = float(a.get_editor_property("width"))
                    nw = N.end_door_width(loc.x, loc.y, r["yaw"], w)
                    if nw is not None:
                        a.set_editor_property("width", nw)
                        changed = True
                        log("narrow: %s width %.0f -> %.0f" % (r["label"], w, nw))
                except Exception as e:  # noqa: BLE001
                    warn("narrow: %s width not set (%s)" % (r["label"], e))
            if changed:
                add_tag_list(a, [N.NARROW_TAG])
                moved += 1
        except Exception as e:  # noqa: BLE001
            warn("narrow: couldn't move %s (%s)" % (r.get("label"), e))
    return moved


def plan_shell(records):
    """Pure placement: blockout records in, pieces out (also used by plan_photoreal_a07.py and the dress pass)."""
    if not KIT.paths:
        KIT.index()
    records = apply_expansion(narrow_records(records))
    plan = ShellPlan(records)
    plan.build()
    return plan


# ============================================================================ editor side
def _subsystems():
    return (unreal.get_editor_subsystem(unreal.EditorActorSubsystem),
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem),
            unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem))


def project_saved_dir():
    return unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())


def cache_path():
    return os.path.join(project_saved_dir(), "PhotorealA07", "blockout_cache.json")


def label_of(a):
    try:
        return a.get_actor_label()
    except Exception:
        return a.get_name()


def tags_of(a):
    try:
        return [str(t) for t in a.get_editor_property("tags")]
    except Exception:
        return []


def is_hidden(a):
    try:
        if a.get_editor_property("hidden"):
            return True
    except Exception:
        pass
    try:
        if a.is_temporarily_hidden_in_editor():
            return True
    except Exception:
        pass
    try:
        comp = a.get_component_by_class(unreal.StaticMeshComponent)
        if comp is not None and not comp.is_visible():
            return True
    except Exception:
        pass
    return False


def live_record(a):
    origin, extent = a.get_actor_bounds(False)
    lo = (origin.x - extent.x, origin.y - extent.y, origin.z - extent.z)
    hi = (origin.x + extent.x, origin.y + extent.y, origin.z + extent.z)
    mesh = ""
    try:
        comp = a.get_component_by_class(unreal.StaticMeshComponent)
        if comp is not None:
            m = comp.get_editor_property("static_mesh")
            mesh = m.get_path_name() if m else ""
    except Exception:
        pass
    loc = a.get_actor_location()
    try:
        yaw = a.get_actor_rotation().yaw
    except Exception:
        yaw = 0.0
    return record(label_of(a), a.get_class().get_name(), str(a.get_folder_path()), tags_of(a), mesh, lo, hi,
                  is_hidden(a), yaw, (loc.x, loc.y, loc.z))


def ensure_map():
    actors_sub, level_sub, editor_sub = _subsystems()
    world = editor_sub.get_editor_world()
    if world is not None and world.get_name() == DST_NAME:
        return world
    eal = unreal.EditorAssetLibrary
    if not eal.does_asset_exist(DST_MAP):
        if not eal.does_asset_exist(SRC_MAP):
            unreal.log_error("%s %s doesn't exist - nothing to copy" % (TAG, SRC_MAP))
            return None
        log("creating %s as a copy of %s (the original is not modified)" % (DST_MAP, SRC_MAP))
        ok = False
        try:
            ok = eal.duplicate_asset(SRC_MAP, DST_MAP) is not None
        except Exception as exc:
            warn("duplicate_asset failed (%s); trying load + save-as" % exc)
        if not ok:
            if not level_sub.load_level(SRC_MAP):
                unreal.log_error("%s couldn't open %s" % (TAG, SRC_MAP))
                return None
            src_world = editor_sub.get_editor_world()
            if not unreal.EditorLoadingAndSavingUtils.save_map(src_world, DST_MAP):
                unreal.log_error("%s couldn't save the copy %s" % (TAG, DST_MAP))
                return None
    # duplicate_asset leaves the copy unsaved in memory, and load_level refuses unsaved levels:
    # write the copy to disk first (only the new map is ever saved here).
    try:
        eal.save_asset(DST_MAP, only_if_is_dirty=True)
    except Exception as exc:
        warn("couldn't save the new map copy first (%s)" % exc)
    if not level_sub.load_level(DST_MAP):
        unreal.log_error("%s couldn't open %s" % (TAG, DST_MAP))
        return None
    world = editor_sub.get_editor_world()
    if world is None or world.get_name() != DST_NAME:
        unreal.log_error("%s expected %s to be open, got %s" % (TAG, DST_NAME, world.get_name() if world else None))
        return None
    return world


def load_blockout_cache():
    for p in (cache_path(),
              os.path.join(project_saved_dir(), "AssetInventory", "AH_ForestResearch_A07_Expanded_actors.json")):
        if os.path.isfile(p):
            with open(p) as f:
                data = json.load(f)
            recs = data["records"] if "records" in data else records_from_dump(data)
            log("blockout bounds from %s (%d records)" % (p, len(recs)))
            return recs
    return None


def save_blockout_cache(recs):
    p = cache_path()
    if not os.path.isdir(os.path.dirname(p)):
        os.makedirs(os.path.dirname(p))
    with open(p, "w") as f:
        json.dump({"map": SRC_MAP, "records": recs}, f, indent=0)
    log("blockout bounds cached in %s" % p)


_MESH_CACHE = {}
_MAT_CACHE = {}


def load_mesh(name):
    if name in _MESH_CACHE:
        return _MESH_CACHE[name]
    p = KIT.path(name)
    m = None
    if p and unreal.EditorAssetLibrary.does_asset_exist(p.split(".")[0]):
        m = unreal.EditorAssetLibrary.load_asset(p)
    _MESH_CACHE[name] = m
    return m


def load_material(path):
    if path in _MAT_CACHE:
        return _MAT_CACHE[path]
    m = None
    if path and unreal.EditorAssetLibrary.does_asset_exist(path.split(".")[0]):
        m = unreal.EditorAssetLibrary.load_asset(path)
    _MAT_CACHE[path] = m
    return m


_SIMPLE = {}


def has_simple_collision(name, mesh):
    """True if the mesh blocks a moving player: simple shapes, or complex-as-simple."""
    if name in _SIMPLE:
        return _SIMPLE[name]
    ok = None
    try:
        flag = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).get_collision_complexity(mesh)
        if "COMPLEX_AS_SIMPLE" in str(flag).upper():
            ok = True
    except Exception:
        pass
    try:
        body = mesh.get_editor_property("body_setup")
        if body is not None and "COMPLEX_AS_SIMPLE" in str(body.get_editor_property("collision_trace_flag")).upper():
            ok = True
    except Exception:
        pass
    if ok is None:
        count = None
        for getter in (lambda: unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).get_simple_collision_count(mesh),
                       lambda: unreal.EditorStaticMeshLibrary.get_simple_collision_count(mesh)):
            try:
                count = getter()
                break
            except Exception:
                continue
        ok = True if count is None else count > 0
        if count == 0:
            warn("%s has no simple collision: adding invisible blockers under/along it" % name)
    _SIMPLE[name] = ok
    return ok


def add_tag_list(actor, tags):
    cur = list(actor.get_editor_property("tags"))
    have = set(str(t) for t in cur)
    for t in tags:
        if t not in have:
            cur.append(unreal.Name(t))
    actor.set_editor_property("tags", cur)


def spawn_piece(p, actors_sub, folder_suffix, base_tags):
    """Spawn one planned piece (static mesh, blocker cube, packed level blueprint, light, decal)."""
    loc = unreal.Vector(*p["loc"])
    rot = unreal.Rotator(roll=p["rot"][0], pitch=p["rot"][1], yaw=p["rot"][2])
    cls = p.get("cls")
    if cls:
        a = actors_sub.spawn_actor_from_class(cls, loc, rot)
    else:
        mesh = load_mesh(p["mesh"])
        if mesh is None:
            return None
        a = actors_sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
        if a is None:
            return None
        comp = a.static_mesh_component
        comp.set_static_mesh(mesh)
        for i, mp in enumerate(p["mats"]):
            m = load_material(mp)
            if m is not None:
                comp.set_material(i, m)
        if p["hidden"]:
            comp.set_visibility(False)
            a.set_actor_hidden_in_game(True)
            prof = (p.get("extra") or {}).get("profile")
            if prof:
                try:
                    comp.set_collision_profile_name(prof)
                except Exception as exc:
                    warn("collision profile %s: %s" % (prof, exc))
        elif not p["collide"]:
            comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            try:
                comp.set_editor_property("can_ever_affect_navigation", False)
            except Exception:
                pass
    if a is None:
        return None
    a.set_actor_scale3d(unreal.Vector(*p["scale"]))
    a.set_actor_label(p["label"])
    a.set_folder_path(unreal.Name("%s/%s/%s" % (ROOT_FOLDER, p["area"], folder_suffix)))
    add_tag_list(a, base_tags + p["tags"])
    return a


def collision_blocker_for(p, plan):
    """An invisible cube matching a structural piece whose mesh has no simple collision."""
    b = KIT.local_bounds(p["mesh"])
    if b is None:
        return None
    lo, hi = b
    sc = p["scale"]
    size = ((hi[0] - lo[0]) * sc[0], (hi[1] - lo[1]) * sc[1], (hi[2] - lo[2]) * sc[2])
    lc = ((lo[0] + hi[0]) * 0.5 * sc[0], (lo[1] + hi[1]) * 0.5 * sc[1], (lo[2] + hi[2]) * 0.5 * sc[2])
    off = rotate3(lc, *p["rot"])
    centre = (p["loc"][0] + off[0], p["loc"][1] + off[1], p["loc"][2] + off[2])
    zone = zone_named(p["area"]) or ZONES[0]
    before = len(plan.pieces)
    plan.blocker(zone, centre, size, p["rot"][2], "Collision", roll=p["rot"][0], pitch=p["rot"][1])
    return plan.pieces[before:]


def delete_tagged(actors_sub, tag):
    n = 0
    for a in list(actors_sub.get_all_level_actors()):
        if a is not None and tag in tags_of(a):
            actors_sub.destroy_actor(a)
            n += 1
    return n


def main():
    world = ensure_map()
    if world is None:
        return None
    actors_sub, _, _ = _subsystems()
    n_kit = KIT.index()
    if not KIT.has("SM_Wall_Center_01") or not KIT.has("SM_Floor_01"):
        unreal.log_error("%s the Derelict Corridor kit isn't in %s (add it from Fab first)" % (TAG, KIT_ROOT))
        return None
    log("kit: %d static meshes indexed under %s" % (n_kit, KIT_ROOT))

    removed = delete_tagged(actors_sub, SHELL_TAG)
    if removed:
        log("re-run: removed %d shell actors from the last run" % removed)

    live = [(a, live_record(a)) for a in actors_sub.get_all_level_actors() if a is not None]
    recs = [r for _, r in live]
    if any(wall_segment(r) for r in recs):
        save_blockout_cache(recs)
    else:
        cached = load_blockout_cache()
        if cached is None:
            unreal.log_error("%s no blockout in the level and no cache: delete %s and run again" % (TAG, DST_MAP))
            return None
        # the gameplay actors are the live ones; the walls come from the cache
        live_labels = set(r["label"] for r in recs)
        recs = recs + [r for r in cached if r["label"] not in live_labels]

    # delete / hide the blockout in THIS map (the copy)
    deleted, hidden = 0, 0
    for a, r in live:
        act = old_actor_action(r)
        if act == "delete":
            actors_sub.destroy_actor(a)
            deleted += 1
        elif act == "hide":
            comp = a.get_component_by_class(unreal.StaticMeshComponent)
            if comp is not None:
                comp.set_visibility(False)
            a.set_actor_hidden_in_game(True)
            hidden += 1
    log("blockout: %d actors deleted, %d hidden (gameplay-tagged, collision kept) in %s" % (deleted, hidden, DST_NAME))
    n_narrow = narrow_live([(a, r) for a, r in live if old_actor_action(r) != "delete"], actors_sub)
    if n_narrow:
        log("narrow corridors: %d gameplay actors moved onto the new wall lines (tagged %s)" % (n_narrow, N.NARROW_TAG))

    plan = plan_shell(recs)
    for n in plan.notes:
        warn(n)
    # structural pieces whose mesh has no simple collision get an invisible blocker
    extra = []
    for p in list(plan.pieces):
        if p["kind"] in ("wall", "floor", "ceiling", "pillar") and p["collide"]:
            mesh = load_mesh(p["mesh"])
            if mesh is not None and not has_simple_collision(p["mesh"], mesh):
                extra += collision_blocker_for(p, plan) or []
    if len(plan.pieces) > MAX_PIECES:
        warn("%d pieces is more than the %d budget" % (len(plan.pieces), MAX_PIECES))

    spawned = 0
    with unreal.ScopedSlowTask(len(plan.pieces), "Photoreal A-07 shell") as task:
        task.make_dialog(True)
        for p in plan.pieces:
            if task.should_cancel():
                warn("cancelled - run again to rebuild")
                break
            task.enter_progress_frame(1)
            if spawn_piece(p, actors_sub, "Shell", [PR_TAG, SHELL_TAG]) is not None:
                spawned += 1
    if KIT.missing:
        warn("missing kit meshes (skipped): %s" % ", ".join(sorted(KIT.missing)))
    unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")
    by_kind = {}
    for p in plan.pieces:
        by_kind[p["kind"]] = by_kind.get(p["kind"], 0) + 1
    log("shell: %d actors (%s), %d wall lines, %d openings. Next: Tools/dress_photoreal_a07_ue59.py"
        % (spawned, ", ".join("%d %s" % (v, k) for k, v in sorted(by_kind.items())), len(plan.lines),
           len(plan.openings)))
    log("not saved: look around, press P (NavMesh through every door), then Ctrl+S")
    return plan


if __name__ == "__main__":
    main()
