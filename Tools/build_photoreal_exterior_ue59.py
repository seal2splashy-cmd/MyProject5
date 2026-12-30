"""
build_photoreal_exterior_ue59.py - run INSIDE the Unreal Editor 5.9 (Tools > Execute Python Script..., or
`py Tools/build_photoreal_exterior_ue59.py` in the Output Log), AFTER the interior scripts
(Tools/build_photoreal_a07_ue59.py + Tools/dress_photoreal_a07_ue59.py) have made /Game/Maps/AH_A07_Photoreal.

Everything OUTSIDE the walls of AH_A07_Photoreal, photoreal:
  1. opens /Game/Maps/AH_A07_Photoreal (aborts if the interior script hasn't made it; never opens the old map
     for writing)
  2. imports Assets/Exterior/SM_AH_ForestTerrain.glb (Tools/gen_forest_terrain.py) into /Game/AnomalyHunter/Exterior:
     30 Nanite tiles, complex-as-simple collision (the player walks on the triangles), full-precision UVs,
     full-detail Nanite fallback (Lumen HWRT + collision use it)                    ** these assets are SAVED **
  3. MI_AH_ForestGround: M_AH_ForestGround blends up to 3 (+ moss) Megascans surfaces by the terrain's vertex
     colours (R mud, G gravel, B moss), height-aware, with two-scale macro variation against tiling. Surfaces
     are found by keyword under /Game/Fab, /Game/Megascans (Forest+Floor/Ground/Needle, Mud, Gravel, Moss);
     without them it falls back to the Derelict kit's concrete scans tinted to soil + Nature decals, and
     says so. Also M_AH_ExtConcrete / M_AH_ExtPlaster / M_AH_ExtRoof: world-projected scans for the facade
     (no stretching on scaled kit modules)                                          ** these assets are SAVED **
  4. deletes the old outdoor BasicShapes in THIS map (bounds centre x < -50, or east of the tunnel wall x > 15330):
     the soil box, sphere/cylinder trees, rocks, fence, path posts, canopy, exit pad. The old path PointLights are
     switched off (not deleted); FR_EntranceWarmLight moves into the new bulkhead over the door.
     If no Megaplants trees are found, the old trees are KEPT.
  5. Norway Spruce (Quixel Megaplants, /Game/Megaplant_Library/...): the asset class decides how they're placed:
       SkeletalMesh (PVE export, Nanite skinning)  -> InstancedSkinnedMeshComponents with a DynamicWindData
                                                       Transform Provider (Epic's Dynamic Wind workflow), near band
                                                       (< 60 m from the play space) animates, far band freezes
                                                       sooner (AnimationMinScreenSize), trunk colliders (hidden
                                                       cylinders, near band only)
       StaticMesh (PVE "export static mesh")       -> HierarchicalInstancedStaticMeshComponents
     Seeded Poisson-disc scatter: clusters + clearings, dense on the path edges, 2.5 m walk corridor on the path
     and road, nothing within 4 m of the building, a far ring on the hills. Dead / hanging branches as ground
     debris and snags, twigs, rocks (Megascans rocks if you have them, else the kit's scanned rocks scaled up),
     gravel patches, mud / dirt decals, puddles in the terrain's dips.
  6. the building's outside: kit wall modules OUTSIDE the interior's wall line (30 cm out: past the 16/24 cm kit
     walls and 32 cm pillars, so nothing z-fights), pilasters, boarded windows on the admin block, openings with
     reveals at the entrance + tunnel exit, roof slabs + parapet + coping, roof clutter, downpipes, cable runs,
     electrical boxes, wall vents, leak / dirt decals, bulkhead lights (dead, one working over the entrance),
     a rusty steel entrance canopy, a broken chain-link fence (west + north), cargo / containers on the road
  7. the tunnel-exit clearing: a kit concrete pad (replaces A07_ExitPad), red road flares, debris
  8. ground mist (Local Fog Volumes in the hollows), a NavMeshBoundsVolume over the clearing, RebuildNavigation

Idempotent: a re-run deletes ONLY actors tagged AH_Photoreal_Exterior and rebuilds them (seeded: same result).
Labels PE_<Group>_<n>, Outliner folder Photoreal/Exterior/<Group>, tags AH_Photoreal + AH_Photoreal_Exterior.
The LEVEL is NOT saved: look around, then `py Tools/setup_realistic_lighting_ue59.py`, PIE, Ctrl+S.
Knobs: the CONFIG block. Docs/PHOTOREAL_EXTERIOR.md. Tools/plan_photoreal_exterior.py runs the same layout code
outside Unreal and draws Docs/Preview/photoreal_exterior_plan.png.
"""

import array
import json
import math
import os
import random
import sys

import unreal  # plan_photoreal_exterior.py puts a stand-in module here when it runs outside the editor

# ============================================================================ CONFIG
TAG = "[PhotoExt]"
DST_MAP = "/Game/Maps/AH_A07_Photoreal"
DST_NAME = "AH_A07_Photoreal"
PR_TAG = "AH_Photoreal"
EXT_TAG = "AH_Photoreal_Exterior"
OFF_TAG = "AH_Photoreal_Exterior_Off"          # old lights we switched off (re-runs leave them off)
ROOT_FOLDER = "Photoreal/Exterior"
EXT_DIR = "/Game/AnomalyHunter/Exterior"
KIT_ROOT = "/Game/DerelictCorridor"
TREE_ROOTS = ["/Game/Megaplant_Library"]
SURFACE_ROOTS = ["/Game/Fab", "/Game/Megascans", "/Game/Quixel"]
SEED = 7031
REIMPORT_TERRAIN = False       # True: re-import the .glb even if the tiles exist (after re-running the generator)
REIMPORT_TERRAIN = REIMPORT_TERRAIN or "--reimport-terrain" in getattr(__import__("sys"), "argv", [])
USE_TRACE = True               # snap scatter to the terrain by line trace (falls back to the height grid)

TREE_BUDGET_NEAR = 430         # trees within NEAR_BAND of the play space
TREE_BUDGET_FAR = 170          # trees on the hills (horizon)
NEAR_BAND = 6000.0             # cm: inside this the trees animate + have trunk collision
FAR_ANIM_MIN_SCREEN = 0.25     # far band stops animating at a quarter of the screen (default 0.1)
TREE_SCALE = (0.85, 1.15)
WALK_CLEAR = 125.0             # half of the 2.5 m clear corridor
BUILDING_CLEAR = 400.0         # no trunks within 4 m of the building (hard rule)
YARD_TREE_CLEAR = 900.0        # ... and the scatter keeps the 6 m gravel apron + 3 m open
ROCK_CLUSTERS = 46
TWIGS = 1800
DEAD_BRANCHES = 130
SNAGS = 24
FOG_PATCHES = 9

FACADE_OFF = 30.0              # facade centre this far outside the interior's wall line (kit 16/24 + pillars 32)
STOREY = 384.0
ORIGIN_Z = -16.0               # kit module origin (as the interior: floor top z 0)
OVERLAP = 1.5
PARAPET = 100.0                # parapet above the roof slab top
GROUND_Z = -2.0                # the pad (Tools/gen_forest_terrain.py PAD_Z)

# Rooms (same table as Tools/build_photoreal_a07_ue59.py): name, x0, x1, y0, y1, storeys
ZONES = [
    ("AdminHall", 0, 4000, -205, 205, 1), ("Reception", 0, 1300, 205, 1500, 1), ("Lab", 1300, 2700, 205, 1500, 1),
    ("Server", 2700, 4000, 205, 1500, 1), ("Storage", 0, 1300, -1500, -205, 1), ("Medical", 1300, 2700, -1500, -205, 1),
    ("Generator", 2700, 4000, -1500, -205, 1), ("Link", 4000, 4700, -230, 230, 1), ("Airlock", 4700, 6000, -550, 550, 1),
    ("Spine", 6000, 7400, -230, 230, 1), ("ControlAccess", 6500, 6900, 230, 550, 1),
    ("Observation", 6250, 7400, 550, 1850, 1), ("Chamber", 7400, 11200, -1900, 1900, 2),
    ("Maintenance", 11200, 13200, -1600, -250, 1), ("Tunnel", 13200, 15300, -1350, -450, 1),
]
# the A-07 expansion (Tools/a07_expansion_layout.py): the staff wing + the pump access room on the ground, the
# upper floor over Maintenance (two storeys there now), the loading yard's vehicle bay outside the tunnel exit
try:
    _HERE = os.path.dirname(os.path.abspath(__file__))
except NameError:
    _HERE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools")
if _HERE not in sys.path:
    sys.path.insert(0, _HERE)
try:
    import a07_expansion_layout as XL
except ImportError:
    XL = None
try:
    import a07_narrow as N      # the corridors moved in to ~2 m (same warp as the interior passes)
except ImportError:
    N = None
if N is not None:
    ZONES = [N.map_zone(z) for z in ZONES]
if XL is not None:
    ZONES = [z if z[0] != "Maintenance" else (z[0], z[1], z[2], z[3], z[4], 2) for z in ZONES]
    ZONES += [(z[0], z[1], z[2], z[3], z[4], z[5]) for z in XL.GROUND_ZONES]
# Outside doors: AHDoor label, wall line axis ("x" = wall runs along X), line coordinate, centre along the line,
# fallback half width / height (the live AHDoor bounds win when the door is in the level)
EXT_DOORS = [
    ("FR_Door_Entrance", "y", 0.0, 0.0, 152.0, 236.0),
    ("A07_Door_TunnelExit", "y", 15300.0, -900.0, 176.0, 280.0),
]
if N is not None:     # fallback half widths of the end doors in the narrowed corridors
    EXT_DOORS = [(d[0], d[1], d[2], d[3], round(abs(N.lateral(c, d[3] + d[4]) - N.lateral(c, d[3])), 1), d[5])
                 if c is not None else d
                 for d in EXT_DOORS for c in [next((c for c in N.CORRIDORS if c[5] and N._hits(c, (d[2], d[3]))), None)]]
ADMIN_X = (0.0, 4000.0)        # boarded windows on the admin block

KIT = {   # name -> (path, local bounds min, max)  (bounds from the 5.9 inventory; the editor re-reads the mesh)
    "SM_Wall_Center_01": ("/Custom/Modules/Walls/SM_Wall_Center_01", (-256.0, -8.0, 0.0), (256.0, 8.0, 384.0)),
    "SM_Wall_Half_01": ("/Custom/Modules/Walls/SM_Wall_Half_01", (-128.0, -12.0, 0.0), (128.0, 12.0, 384.0)),
    "SM_Wall_Quarter_01": ("/Custom/Modules/Walls/SM_Wall_Quarter_01", (-256.0, -12.0, 0.0), (-128.0, 12.0, 384.0)),
    "SM_Window_01": ("/Custom/Modules/Windows/Window_01/SM_Window_01", (-256.0, -8.0, 0.0), (256.0, 8.0, 384.0)),
    "SM_Pillar_01": ("/Custom/Modules/Pillars/SM_Pillar_01", (-16.0, -16.0, 0.0), (16.0, 16.0, 384.0)),
    "SM_Floor_01": ("/Custom/Modules/Floor/Floor_01/SM_Floor_01", (0.0, -256.0, -15.9), (512.0, 256.0, 15.9)),
    "SM_Cage_01": ("/Custom/Misc_Bits/SM_Cage_01", (-201.2, -6.0, -41.8), (201.2, 6.0, 41.8)),
    "SM_Vent_Straight_01": ("/Custom/Vents/SM_Vent_Straight_01", (-31.6, -63.0, -28.9), (0.0, 63.0, 28.9)),
    "SM_WallVent_01": ("/Custom/Vents/SM_WallVent_01", (-30.7, -15.4, 0.0), (30.7, 15.4, 4.0)),
    "SM_WallFan_01": ("/Custom/Fans/SM_WallFan_01", (-14.5, -18.5, 0.0), (14.5, 33.1, 13.2)),
    "SM_Water_M_01": ("/Custom/WaterPlane/SM_Water_M_01", (-50.0, -50.0, 0.0), (50.0, 50.0, 0.0)),
    "SM_Cables_01_Cables_Wall_Medium_01": ("/Custom/Cables/SM_Cables_01_Cables_Wall_Medium_01", (-512.3, -0.4, -10.5), (2.1, 4.9, 5.3)),
    "SM_Cables_01_Cables_Wall_Thin_01": ("/Custom/Cables/SM_Cables_01_Cables_Wall_Thin_01", (-512.2, -0.4, -12.7), (2.4, 4.1, 3.1)),
    "SM_Cables_01_Cables_Wall_Big": ("/Custom/Cables/SM_Cables_01_Cables_Wall_Big", (-511.6, -7.0, -41.2), (2.2, 8.5, 17.1)),
    "SM_Forest_Scatter_Branch_Debris_04": ("/Fab/Megascans/3D/Forest_Scatter_Branch_Debris_04/SM_Forest_Scatter_Branch_Debris_04", (-4.3, -0.8, -0.4), (4.3, 0.8, 0.4)),
    "SM_Forest_Scatter_Rock_Set_01_A": ("/Fab/Megascans/3D/Forest_Scatter_Rock_Set_01/SM_Forest_Scatter_Rock_Set_01_A", (-6.8, -4.5, -3.5), (6.8, 4.5, 3.5)),
    "SM_Forest_Scatter_Rock_Set_01_B": ("/Fab/Megascans/3D/Forest_Scatter_Rock_Set_01/SM_Forest_Scatter_Rock_Set_01_B", (-8.0, -6.7, -6.0), (8.0, 6.7, 6.0)),
    "SM_Forest_Scatter_Rock_Set_01_C": ("/Fab/Megascans/3D/Forest_Scatter_Rock_Set_01/SM_Forest_Scatter_Rock_Set_01_C", (-8.5, -5.0, -4.9), (8.5, 5.0, 4.9)),
    "SM_Forest_Scatter_Rock_Set_01_D": ("/Fab/Megascans/3D/Forest_Scatter_Rock_Set_01/SM_Forest_Scatter_Rock_Set_01_D", (-6.0, -3.7, -3.5), (6.0, 3.7, 3.5)),
    "SM_Forest_Scatter_Rock_Set_01_E": ("/Fab/Megascans/3D/Forest_Scatter_Rock_Set_01/SM_Forest_Scatter_Rock_Set_01_E", (-6.0, -3.3, -4.5), (6.0, 3.3, 4.5)),
    "SM_His_Med_Debris_Piece_Wood_Damaged_02": ("/Fab/Megascans/3D/His_Med_Debris_Piece_Wood_Damaged_02/SM_His_Med_Debris_Piece_Wood_Damaged_02", (-17.6, -1.6, -1.0), (17.6, 1.6, 1.0)),
    "SM_Ind_AbaFact_Tank_Gas_Metal_Worn_02": ("/Fab/Megascans/3D/Ind_AbaFact_Tank_Gas_Metal_Worn_02/SM_Ind_AbaFact_Tank_Gas_Metal_Worn_02", (-15.3, -15.3, -0.2), (15.3, 15.3, 44.7)),
    "SM_Ind_AbaFact_Tarp_Wrinkled_01": ("/Fab/Megascans/3D/Ind_AbaFact_Tarp_Wrinkled_01/SM_Ind_AbaFact_Tarp_Wrinkled_01", (-90.3, -60.2, -0.3), (90.3, 60.2, 6.0)),
    "SM_Ind_AbaFact_Tarp_Wrinkled_02": ("/Fab/Megascans/3D/Ind_AbaFact_Tarp_Wrinkled_02/SM_Ind_AbaFact_Tarp_Wrinkled_02", (-138.4, -75.5, -0.8), (138.4, 75.5, 9.5)),
    "SM_Ind_Con_Pile_Rubble_Gravel_Patch_01": ("/Fab/Megascans/3D/Ind_Con_Pile_Rubble_Gravel_Patch_01/SM_Ind_Con_Pile_Rubble_Gravel_Patch_01", (-133.4, -111.5, -0.9), (133.4, 111.4, 22.5)),
    "SM_Ind_Con_Set_Pipe_PVC_Mod_01_C": ("/Fab/Megascans/3D/Ind_Con_Set_Pipe_PVC_Mod_01/SM_Ind_Con_Set_Pipe_PVC_Mod_01_C", (-0.5, -4.1, -4.1), (100.0, 4.1, 4.1)),
    "SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A": ("/Fab/Megascans/3D/Ind_Con_Supplies_Beam_Metal_Rusty_02/SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A", (-153.3, -11.5, -12.2), (153.3, 11.6, 12.1)),
    "SM_Ind_Con_Supplies_Plank_Wood_Long_01": ("/Fab/Megascans/3D/Ind_Con_Supplies_Plank_Wood_Long_01/SM_Ind_Con_Supplies_Plank_Wood_Long_01", (-150.2, -11.5, -2.5), (150.2, 11.4, 2.4)),
    "SM_Ind_Con_Supplies_Plank_Wood_Long_02": ("/Fab/Megascans/3D/Ind_Con_Supplies_Plank_Wood_Long_02/SM_Ind_Con_Supplies_Plank_Wood_Long_02", (-10.2, -7.5, -140.7), (9.9, 7.6, 162.6)),
    "SM_Ind_Fact_Panel_ElectricalBox_Metal_Worn_01": ("/Fab/Megascans/3D/Ind_Fact_Panel_ElectricalBox_Metal_Worn_01/SM_Ind_Fact_Panel_ElectricalBox_Metal_Worn_01", (-25.0, 0.0, -23.6), (39.0, 40.7, 23.5)),
    "SM_Ind_Junk_Cover_Drain_Metal_Rusty_01": ("/Fab/Megascans/3D/Ind_Junk_Cover_Drain_Metal_Rusty_01/SM_Ind_Junk_Cover_Drain_Metal_Rusty_01", (-25.3, -8.8, -2.3), (25.3, 8.8, 1.9)),
    "SM_Ind_Mine_Beam_Square_Wood_Worn_01": ("/Fab/Megascans/3D/Ind_Mine_Beam_Square_Wood_Worn_01/SM_Ind_Mine_Beam_Square_Wood_Worn_01", (-61.6, -8.9, 0.0), (61.5, 9.0, 11.0)),
    "SM_Ind_Rubble_Debris_Concrete_Pack_01_A": ("/Fab/Megascans/3D/Ind_Rubble_Debris_Concrete_Pack_01/SM_Ind_Rubble_Debris_Concrete_Pack_01_A", (-18.5, -14.8, -4.5), (18.5, 14.8, 4.5)),
    "SM_Ind_Rubble_Debris_Concrete_Pack_01_B": ("/Fab/Megascans/3D/Ind_Rubble_Debris_Concrete_Pack_01/SM_Ind_Rubble_Debris_Concrete_Pack_01_B", (-27.4, -19.4, -4.9), (27.4, 19.3, 4.8)),
    "SM_Ind_Rubble_Debris_Concrete_Pack_01_C": ("/Fab/Megascans/3D/Ind_Rubble_Debris_Concrete_Pack_01/SM_Ind_Rubble_Debris_Concrete_Pack_01_C", (-18.6, -15.7, -3.1), (18.6, 15.7, 3.0)),
    "SM_Ind_Rubble_Debris_Pile_Gravel_M_01": ("/Fab/Megascans/3D/Ind_Rubble_Debris_Pile_Gravel_M_01/SM_Ind_Rubble_Debris_Pile_Gravel_M_01", (-70.7, -48.5, -1.8), (60.5, 45.1, 16.2)),
    "SM_Ind_Rubble_Debris_Plank_Wood_Broken_01": ("/Fab/Megascans/3D/Ind_Rubble_Debris_Plank_Wood_Broken_01/SM_Ind_Rubble_Debris_Plank_Wood_Broken_01", (-13.5, -1.7, -0.6), (13.5, 1.7, 0.6)),
    "SM_Ind_Rubble_Pile_Concrete_M_01": ("/Fab/Megascans/3D/Ind_Rubble_Pile_Concrete_M_01/SM_Ind_Rubble_Pile_Concrete_M_01", (-182.9, -202.9, -4.3), (182.5, 204.4, 99.0)),
    "SM_Ind_Rubble_Pile_Concrete_M_02": ("/Fab/Megascans/3D/Ind_Rubble_Pile_Concrete_M_02/SM_Ind_Rubble_Pile_Concrete_M_02", (-138.2, -162.7, -4.4), (138.7, 190.6, 67.9)),
    "SM_Ind_Rubble_Pile_Debris_Concrete_M_01": ("/Fab/Megascans/3D/Ind_Rubble_Pile_Debris_Concrete_M_01/SM_Ind_Rubble_Pile_Debris_Concrete_M_01", (-38.5, -24.4, -0.5), (40.5, 29.0, 14.3)),
    "SM_Ind_Rubble_Pile_Debris_Concrete_M_05": ("/Fab/Megascans/3D/Ind_Rubble_Pile_Debris_Concrete_M_05/SM_Ind_Rubble_Pile_Debris_Concrete_M_05", (-33.1, -58.3, -0.9), (33.8, 58.3, 16.3)),
    "SM_Ind_Set_Pipe_Metal_Mod_01_F": ("/Fab/Megascans/3D/Ind_Set_Pipe_Metal_Mod_01/SM_Ind_Set_Pipe_Metal_Mod_01_F", (-0.3, -8.0, -8.0), (99.8, 8.1, 8.0)),
    "SM_Ind_Set_Pipe_Metal_Mod_01_B": ("/Fab/Megascans/3D/Ind_Set_Pipe_Metal_Mod_01/SM_Ind_Set_Pipe_Metal_Mod_01_B", (0.0, -20.5, -8.0), (28.3, 7.9, 8.0)),
    "SM_Ind_Ware_Equipment_Cable_Rubber_Black_01": ("/Fab/Megascans/3D/Ind_Ware_Equipment_Cable_Rubber_Black_01/SM_Ind_Ware_Equipment_Cable_Rubber_Black_01", (-16.0, -14.2, -0.2), (16.1, 14.7, 4.4)),
    "SM_Ind_Ware_Equipment_Ladder_Metal_Worn_01": ("/Fab/Megascans/3D/Ind_Ware_Equipment_Ladder_Metal_Worn_01/SM_Ind_Ware_Equipment_Ladder_Metal_Worn_01", (-129.0, -18.4, -5.2), (129.0, 18.4, 6.5)),
    "SM_Ind_Ware_Light_Bulkhead_Metal_Caged_01_A": ("/Fab/Megascans/3D/Ind_Ware_Light_Bulkhead_Metal_Caged_01/SM_Ind_Ware_Light_Bulkhead_Metal_Caged_01_A", (-7.2, -0.3, -10.7), (7.3, 13.0, 10.7)),
    "SM_Ind_Ware_Light_Bulkhead_Metal_Caged_01_B": ("/Fab/Megascans/3D/Ind_Ware_Light_Bulkhead_Metal_Caged_01/SM_Ind_Ware_Light_Bulkhead_Metal_Caged_01_B", (-7.2, -0.3, -10.7), (7.3, 13.0, 10.7)),
    "SM_Ind_Ware_Storage_Crate_Plastic_White_01": ("/Fab/Megascans/3D/Ind_Ware_Storage_Crate_Plastic_White_01/SM_Ind_Ware_Storage_Crate_Plastic_White_01", (-20.2, -15.3, -0.1), (20.2, 15.3, 26.6)),
    "SM_Ind_Ware_Storage_Crate_Trap_Covered_03": ("/Fab/Megascans/3D/Ind_Ware_Storage_Crate_Trap_Covered_03/SM_Ind_Ware_Storage_Crate_Trap_Covered_03", (-41.6, -33.1, -4.1), (41.6, 33.1, 72.8)),
    "SM_Ind_Ware_Storage_Pallet_Wood_Worn_01": ("/Fab/Megascans/3D/Ind_Ware_Storage_Pallet_Wood_Worn_01/SM_Ind_Ware_Storage_Pallet_Wood_Worn_01", (-57.8, -39.2, -0.6), (57.8, 37.3, 12.1)),
    "SM_Urb_Road_Cabinet_Electric_Metal_01": ("/Fab/Megascans/3D/Urb_Road_Cabinet_Electric_Metal_01/SM_Urb_Road_Cabinet_Electric_Metal_01", (-50.9, -12.0, -0.2), (51.0, 12.0, 97.7)),
    "SM_Urb_Road_Sheet_Metal_Rusty_03": ("/Fab/Megascans/3D/Urb_Road_Sheet_Metal_Rusty_03/SM_Urb_Road_Sheet_Metal_Rusty_03", (-93.2, -153.8, -0.7), (93.3, 153.7, 4.3)),
    "SM_Urb_Street_ElectricalBox_Metal_Worn_01": ("/Fab/Megascans/3D/Urb_Street_ElectricalBox_Metal_Worn_01/SM_Urb_Street_ElectricalBox_Metal_Worn_01", (-10.0, -0.4, -32.7), (10.0, 16.0, 32.7)),
    "SM_Urb_Street_ElectricalBox_Metal_Worn_02": ("/Fab/Megascans/3D/Urb_Street_ElectricalBox_Metal_Worn_02/SM_Urb_Street_ElectricalBox_Metal_Worn_02", (-24.0, -4.0, -89.1), (24.2, 30.3, 89.3)),
    "SM_Urb_Street_Hatch_Metal_Worn_01": ("/Fab/Megascans/3D/Urb_Street_Hatch_Metal_Worn_01/SM_Urb_Street_Hatch_Metal_Worn_01", (-35.6, -1.1, -30.8), (35.6, 7.8, 30.8)),
    "SM_Metal_Cover_01": ("/Fab/Megascans/Decals/Ind_Road_Decal_Metal_Rusty_01/SM_Metal_Cover_01", (-86.4, -47.8, 0.0), (86.4, 47.8, 0.0)),
    "Cylinder": ("/Engine/BasicShapes/Cylinder", (-50.0, -50.0, -50.0), (50.0, 50.0, 50.0)),
}

_SURF = KIT_ROOT + "/Assets/Fab/Megascans/Surfaces/"
_DEC = KIT_ROOT + "/Assets/Fab/Megascans/Decals/"
MATS = {   # key -> material path (None = generated by this script)
    "ext_concrete": EXT_DIR + "/M_AH_ExtConcrete", "ext_plaster": EXT_DIR + "/M_AH_ExtPlaster",
    "ext_roof": EXT_DIR + "/M_AH_ExtRoof", "ground": EXT_DIR + "/MI_AH_ForestGround",
    "pad_concrete": _SURF + "Ind_Unf_Floor_Concrete_Dirty_02/MI_Ind_Unf_Floor_Concrete_Dirty_02",
    "rust_sheet": _SURF + "Ind_Sheet_Metal_Corroded_27/MI_Ind_Sheet_Metal_Corroded_27_A",
    "rust_sheet_b": _SURF + "Ind_Sheet_Metal_Corroded_27/MI_Ind_Sheet_Metal_Corroded_27_B",
}
DECALS = {
    "mud_a": _DEC + "Nature_Decal_Stain_Mud_02/MI_Nature_Decal_Stain_Mud_02",
    "mud_b": _DEC + "Nature_Decal_Stain_Mud_09/MI_Nature_Decal_Stain_Mud_09",
    "dirt_a": _DEC + "Nature_Decal_Debris_Dirt_02/MI_Nature_Decal_Debris_Dirt_02_A",
    "dirt_b": _DEC + "Nature_Decal_Debris_Dirt_02/MI_Nature_Decal_Debris_Dirt_02_B",
    "pile": _DEC + "Nature_Decal_Pile_02/MI_Nature_Decal_Pile_02",
    "pile_rubble": _DEC + "Nature_Decal_Pile_Rubble_02/MI_Nature_Decal_Pile_Rubble_02",
    "asphalt": _DEC + "Urb_Decal_Patch_Asphalt_03/MI_Urb_Decal_Patch_Asphalt_03_A",
    "asphalt_b": _DEC + "Urb_Decal_Patch_Asphalt_03/MI_Urb_Decal_Patch_Asphalt_03_B",
    "oil": _DEC + "Urb_Decal_Stain_Oil_04/MI_Urb_Decal_Stain_Oil_04",
    "rock_patch": _DEC + "Urb_Decal_Patch_Rock_01/MI_Urb_Decal_Patch_Rock_01",
    "leak_a": _DEC + "Ind_Decal_Leak_10/MI_Ind_Decal_Leak_10_A", "leak_b": _DEC + "Ind_Decal_Leak_10/MI_Ind_Decal_Leak_10_D",
    "leak_c": _DEC + "Ind_Decal_Leak_18/MI_Ind_Decal_Leak_18_B", "leak_d": _DEC + "Ind_Decal_Leak_Concrete_03/MI_Ind_Decal_Leak_Concrete_03_A",
    "leak_e": _DEC + "Ind_Decal_Leak_Concrete_01/MI_Ind_Decal_Leak_Concrete_01_A",
    "leak_rust": _DEC + "Ind_Decal_Leak_Rust_02/MI_Ind_Decal_Leak_Rust_02_A",
    "leak_rust_b": _DEC + "Ind_Decal_Leak_Rust_02/MI_Ind_Decal_Leak_Rust_02_C",
    "dirt_wall": _DEC + "Ind_Aba_Decal_Dirt_Tiled_01/MI_Ind_Aba_Decal_Dirt_Tiled_01_A",
    "dirt_wall_b": _DEC + "Ind_Aba_Decal_Dirt_Tiled_01/MI_Ind_Aba_Decal_Dirt_Tiled_01_B",
    "patch_plaster": _DEC + "Ind_Decal_Patch_Concrete_Plaster_01/MI_Ind_Decal_Patch_Concrete_Plaster_01_B",
    "graffiti_tag": _DEC + "Urb_Decal_Graffiti_Tag_19/MI_Urb_Decal_Graffiti_Tag_19_A",
    "graffiti_tag_b": _DEC + "Urb_Decal_Graffiti_Tag_19/MI_Urb_Decal_Graffiti_Tag_19_C",
    "rust_panel": _DEC + "Urb_Decal_Panel_Metal_Rusty_01/MI_Urb_Decal_Panel_Metal_Rusty_01",
}


def log(msg):
    unreal.log("%s %s" % (TAG, msg))


def warn(msg):
    unreal.log_warning("%s %s" % (TAG, msg))


def kit_path(name):
    p = KIT[name][0]
    if not p.startswith("/Engine"):
        p = KIT_ROOT + "/Assets" + p
    return p + "." + p.split("/")[-1]


# ============================================================================ pure maths (no unreal calls)
def rot_matrix(roll, pitch, yaw):
    """UE FRotationMatrix rows: where local X, Y, Z go in world space."""
    sr, cr = math.sin(math.radians(roll)), math.cos(math.radians(roll))
    sp, cp = math.sin(math.radians(pitch)), math.cos(math.radians(pitch))
    sy, cy = math.sin(math.radians(yaw)), math.cos(math.radians(yaw))
    return ((cp * cy, cp * sy, sp),
            (sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp),
            (-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp))


def rotate3(v, roll, pitch, yaw):
    m = rot_matrix(roll, pitch, yaw)
    return (v[0] * m[0][0] + v[1] * m[1][0] + v[2] * m[2][0],
            v[0] * m[0][1] + v[1] * m[1][1] + v[2] * m[2][1],
            v[0] * m[0][2] + v[1] * m[1][2] + v[2] * m[2][2])


def world_box(bounds, loc, rot, scale):
    """World AABB of a mesh with local bounds (lo, hi) placed at loc / rot (roll, pitch, yaw) / scale."""
    lo, hi = bounds
    pts = []
    for cx in (lo[0], hi[0]):
        for cy in (lo[1], hi[1]):
            for cz in (lo[2], hi[2]):
                p = rotate3((cx * scale[0], cy * scale[1], cz * scale[2]), *rot)
                pts.append((p[0] + loc[0], p[1] + loc[1], p[2] + loc[2]))
    return (tuple(min(p[i] for p in pts) for i in range(3)), tuple(max(p[i] for p in pts) for i in range(3)))


def loc_for(bounds, target, rot, scale, anchor=(0.5, 0.5, 0.5)):
    """Actor location that puts the point `anchor` (0..1 in each local bounds axis) of the mesh at `target`."""
    lo, hi = bounds
    a = tuple((lo[i] + (hi[i] - lo[i]) * anchor[i]) * scale[i] for i in range(3))
    off = rotate3(a, *rot)
    return (target[0] - off[0], target[1] - off[1], target[2] - off[2])


def yaw_facing(nx, ny):
    """Yaw that turns local +Y to the world direction (nx, ny) (wall-mounted props: back at y=min, front +Y)."""
    return math.degrees(math.atan2(ny, nx)) - 90.0


def tilt_to_normal(n, yaw):
    """(roll, pitch) so that local Z points along the unit normal n, for the given yaw."""
    c, s = math.cos(math.radians(-yaw)), math.sin(math.radians(-yaw))
    a = n[0] * c - n[1] * s
    b = n[0] * s + n[1] * c
    roll = math.degrees(math.asin(max(-1.0, min(1.0, b))))
    pitch = math.degrees(math.atan2(-a, n[2]))
    return roll, pitch


def dist_seg(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    L2 = dx * dx + dy * dy
    t = 0.0 if L2 <= 0 else max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / L2))
    qx, qy = ax + t * dx, ay + t * dy
    return math.hypot(px - qx, py - qy)


def dist_poly(px, py, pts):
    return min(dist_seg(px, py, a[0], a[1], b[0], b[1]) for a, b in zip(pts[:-1], pts[1:]))


def dist_rect(px, py, rect, grow=0.0):
    x0, x1, y0, y1 = rect
    dx = max(x0 - grow - px, 0.0, px - (x1 + grow))
    dy = max(y0 - grow - py, 0.0, py - (y1 + grow))
    return math.hypot(dx, dy)


def walk_poly(pts, step):
    """Points every `step` cm along a polyline: (x, y, tx, ty) with the unit tangent."""
    out = []
    carry = 0.0
    for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
        L = math.hypot(bx - ax, by - ay)
        if L <= 0:
            continue
        tx, ty = (bx - ax) / L, (by - ay) / L
        d = carry
        while d < L:
            out.append((ax + tx * d, ay + ty * d, tx, ty))
            d += step
        carry = d - L
    return out


def vnoise(x, y, seed):
    """Cheap deterministic value noise in 0..1 (pure Python; layout only)."""
    def h(ix, iy):
        n = (ix * 374761393 + iy * 668265263 + seed * 1442695041) & 0xffffffff
        n = ((n ^ (n >> 13)) * 1274126177) & 0xffffffff
        return ((n ^ (n >> 16)) & 0xffff) / 65535.0
    ix, iy = math.floor(x), math.floor(y)
    fx, fy = x - ix, y - iy
    u, v = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    a = h(ix, iy) + (h(ix + 1, iy) - h(ix, iy)) * u
    b = h(ix, iy + 1) + (h(ix + 1, iy + 1) - h(ix, iy + 1)) * u
    return a + (b - a) * v


def fbm01(x, y, seed, wl):
    return (vnoise(x / wl, y / wl, seed) * 0.6 + vnoise(x / (wl * 0.43), y / (wl * 0.43), seed + 7) * 0.4)


# ============================================================================ the site + height grid
class Site(object):
    def __init__(self, site_json, heights_bin):
        with open(site_json) as f:
            self.d = json.load(f)
        self.xs = self.d["xs"]
        self.ys = self.d["ys"]
        h = array.array("f")
        with open(heights_bin, "rb") as f:
            h.frombytes(f.read())
        if len(h) != len(self.xs) * len(self.ys):
            raise ValueError("height grid size %d != %d x %d" % (len(h), len(self.xs), len(self.ys)))
        self.h = h
        self.nx = len(self.xs)
        d = self.d
        self.building = tuple(d["building"])
        self.path = [tuple(p) for p in d["path"]]
        self.road = [tuple(p) for p in d["road"]]
        self.spur = [tuple(p) for p in d["road_spur"]]
        self.clearing = tuple(d["clearing"])
        self.yard = tuple(d["yard"])
        self.player_start = tuple(d["player_start"])
        self.puddles = [tuple(p) for p in d.get("puddles", [])]

    @staticmethod
    def _find(axis, v):
        lo, hi = 0, len(axis) - 2
        if v <= axis[0]:
            return 0
        if v >= axis[-1]:
            return len(axis) - 2
        while lo < hi:
            mid = (lo + hi + 1) // 2
            if axis[mid] <= v:
                lo = mid
            else:
                hi = mid - 1
        return lo

    def z(self, x, y):
        i, j = self._find(self.xs, x), self._find(self.ys, y)
        x0, x1, y0, y1 = self.xs[i], self.xs[i + 1], self.ys[j], self.ys[j + 1]
        tx = min(1.0, max(0.0, (x - x0) / (x1 - x0)))
        ty = min(1.0, max(0.0, (y - y0) / (y1 - y0)))
        n = self.nx
        h00, h10 = self.h[j * n + i], self.h[j * n + i + 1]
        h01, h11 = self.h[(j + 1) * n + i], self.h[(j + 1) * n + i + 1]
        a = h00 + (h10 - h00) * tx
        b = h01 + (h11 - h01) * tx
        return a + (b - a) * ty

    def normal(self, x, y, e=40.0):
        gx = (self.z(x + e, y) - self.z(x - e, y)) / (2 * e)
        gy = (self.z(x, y + e) - self.z(x, y - e)) / (2 * e)
        L = math.sqrt(gx * gx + gy * gy + 1.0)
        return (-gx / L, -gy / L, 1.0 / L)

    def in_terrain(self, x, y, margin=0.0):
        return self.xs[0] + margin <= x <= self.xs[-1] - margin and self.ys[0] + margin <= y <= self.ys[-1] - margin

    def d_path(self, x, y):
        return dist_poly(x, y, self.path)

    def d_road(self, x, y):
        return min(dist_poly(x, y, self.road), dist_poly(x, y, self.spur))

    def d_building(self, x, y):
        return dist_rect(x, y, self.building)

    def d_clearing(self, x, y):
        return max(0.0, math.hypot(x - self.clearing[0], y - self.clearing[1]) - self.clearing[2])

    def d_core(self, x, y):
        return min(self.d_path(x, y), self.d_road(x, y), self.d_building(x, y), self.d_clearing(x, y))

    def in_yard(self, x, y):
        x0, x1, y0, y1 = self.yard
        return x0 <= x <= x1 and y0 <= y <= y1


# ============================================================================ the plan (pure)
class Plan(object):
    def __init__(self, site, bounds_of):
        self.site = site
        self.bounds_of = bounds_of        # name -> ((lo), (hi)) or None
        self.pieces = []                  # single StaticMeshActors
        self.ism = {}                     # group -> {"collide": bool, "meshes": {name: [(loc, rot, scale)]}}
        self.trees = []                   # dict(variant, loc, yaw, scale, band)
        self.decals = []
        self.lights = []
        self.fogs = []
        self.navs = []
        self.facade_runs = []             # for the plan picture
        self.openings = []
        self.notes = []
        self.n = {}

    def label(self, group, what):
        k = (group, what)
        self.n[k] = self.n.get(k, 0) + 1
        return "PE_%s_%s_%d" % (group, what, self.n[k])

    def piece(self, group, what, mesh, loc, rot=(0.0, 0.0, 0.0), scale=(1.0, 1.0, 1.0), mats=None, collide=True,
              tags=None, kind=None):
        p = {"group": group, "label": self.label(group, what), "mesh": mesh, "loc": tuple(loc),
             "rot": tuple(rot), "scale": tuple(scale), "mats": mats or [], "collide": collide, "tags": tags or [],
             "kind": kind or what}
        self.pieces.append(p)
        return p

    def inst(self, group, mesh, loc, rot, scale, collide=False):
        g = self.ism.setdefault(group, {"collide": collide, "meshes": {}})
        g["meshes"].setdefault(mesh, []).append((tuple(loc), tuple(rot), tuple(scale)))

    def decal(self, group, mat, loc, rot, size):
        self.decals.append({"group": group, "label": self.label(group, "Decal"), "mat": mat, "loc": tuple(loc),
                            "rot": tuple(rot), "size": tuple(size)})

    def count(self):
        return (len(self.pieces) + len(self.decals) + len(self.lights) + len(self.fogs) + len(self.navs)
                + len(self.ism) + (1 if self.trees else 0))


# ---------------------------------------------------------------- the building outline (layered)
def outline_runs(zones):
    """Boundary runs per storey layer of the union of the zone rectangles.
    Returns [dict(layer, axis, line, a, b, s (outward sign), top, admin)] ; axis 'x' = the run goes along X."""
    xs = sorted(set([z[1] for z in zones] + [z[2] for z in zones]))
    ys = sorted(set([z[3] for z in zones] + [z[4] for z in zones]))

    def storeys_at(x, y):
        best = 0
        for z in zones:
            if z[1] <= x <= z[2] and z[3] <= y <= z[4]:
                best = max(best, z[5])
        return best

    nxc, nyc = len(xs) - 1, len(ys) - 1
    st = [[storeys_at((xs[i] + xs[i + 1]) * 0.5, (ys[j] + ys[j + 1]) * 0.5) for j in range(nyc)] for i in range(nxc)]

    def S(i, j):
        if 0 <= i < nxc and 0 <= j < nyc:
            return st[i][j]
        return 0

    runs = []
    max_layer = max(z[5] for z in zones)
    for k in range(max_layer):
        edges = []
        for i in range(nxc + 1):              # vertical edges x = xs[i]  (runs along Y)
            for j in range(nyc):
                l, r = S(i - 1, j) > k, S(i, j) > k
                if l != r:
                    inside = S(i - 1, j) if l else S(i, j)
                    edges.append(("y", xs[i], ys[j], ys[j + 1], 1 if l else -1, inside == k + 1))
        for j in range(nyc + 1):              # horizontal edges y = ys[j]  (runs along X)
            for i in range(nxc):
                d, u = S(i, j - 1) > k, S(i, j) > k
                if d != u:
                    inside = S(i, j - 1) if d else S(i, j)
                    edges.append(("x", ys[j], xs[i], xs[i + 1], 1 if d else -1, inside == k + 1))
        edges.sort(key=lambda e: (e[0], e[1], e[4], e[5], e[2]))
        for e in edges:
            if runs and runs[-1]["layer"] == k and runs[-1]["axis"] == e[0] and runs[-1]["line"] == e[1] \
                    and runs[-1]["s"] == e[4] and runs[-1]["top"] == e[5] and abs(runs[-1]["b"] - e[2]) < 0.01:
                runs[-1]["b"] = e[3]
            else:
                runs.append({"layer": k, "axis": e[0], "line": e[1], "a": e[2], "b": e[3], "s": e[4], "top": e[5]})

    def occupied(x, y, k):
        for z in zones:
            if z[1] < x < z[2] and z[3] < y < z[4] and z[5] > k:
                return True
        return False

    eps = 5.0
    for r in runs:
        for end in ("a", "b"):
            t = r[end]
            sgn = -1.0 if end == "a" else 1.0
            if r["axis"] == "x":
                q_out = (t + sgn * eps, r["line"] + r["s"] * eps)
            else:
                q_out = (r["line"] + r["s"] * eps, t + sgn * eps)
            r["concave_" + end] = occupied(q_out[0], q_out[1], r["layer"])
        r["admin"] = r["layer"] == 0 and r["axis"] == "x" and ADMIN_X[0] - 1 <= r["a"] and r["b"] <= ADMIN_X[1] + 1
    return runs, st, xs, ys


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


WALL_BY_LEN = {512: "SM_Wall_Center_01", 256: "SM_Wall_Half_01", 128: "SM_Wall_Quarter_01"}


def run_point(r, t, off):
    """World (x, y) at position t along run r, `off` cm outward."""
    if r["axis"] == "x":
        return (t, r["line"] + r["s"] * off)
    return (r["line"] + r["s"] * off, t)


def run_normal(r):
    return (0.0, float(r["s"])) if r["axis"] == "x" else (float(r["s"]), 0.0)


def run_yaw(r):
    return 0.0 if r["axis"] == "x" else 90.0


def plan_facade(plan, doors):
    """Kit walls outside the wall line, openings, pilasters, windows, roof, parapet, coping."""
    B = plan.bounds_of
    corners = set()
    runs, st, xs, ys = outline_runs(ZONES)
    rng = random.Random(SEED + 11)
    for r in runs:
        k = r["layer"]
        z_org = ORIGIN_Z + k * STOREY
        a, b = r["a"], r["b"]
        a += (FACADE_OFF - 8.0) if r["concave_a"] else -(FACADE_OFF + 8.0)
        b -= (FACADE_OFF - 8.0) if r["concave_b"] else -(FACADE_OFF + 8.0)
        r["fa"], r["fb"] = a, b
        plan.facade_runs.append(r)
        mat = "ext_plaster" if r["admin"] else "ext_concrete"
        # openings on this run
        holes = []
        if k == 0:
            for d in doors:
                if d["axis"] == r["axis"] and abs(d["line"] - r["line"]) < 6.0 and a < d["c"] < b:
                    holes.append((d["c"] - d["half"], d["c"] + d["half"], d))
                    plan.openings.append(dict(d, run=r))
        holes.sort()
        segs = []
        t = a
        for h0, h1, d in holes:
            segs.append((t, h0))
            t = h1
        segs.append((t, b))
        yaw = run_yaw(r)
        n = run_normal(r)
        joint_i = 0
        for s0, s1 in segs:
            L = s1 - s0
            if L < 8.0:
                continue
            if L < 64.0:
                c = (s0 + s1) * 0.5
                pt = run_point(r, c, FACADE_OFF)
                sc = ((L + 2 * OVERLAP) / 32.0, 1.0, 1.0)
                plan.piece("Facade", "Pillar", "SM_Pillar_01", loc_for(B("SM_Pillar_01"), (pt[0], pt[1], z_org), (0, 0, yaw), sc, (0.5, 0.5, 0.0)),
                           (0.0, 0.0, yaw), sc, [mat])
                continue
            parts, s = split_length(L)
            t = s0
            for p in parts:
                seg = p * s
                c = t + seg * 0.5
                mesh = WALL_BY_LEN[p]
                if p == 512 and r["admin"] and r["top"] and rng.random() < 0.55 and s0 + 300 < c < s1 - 300:
                    mesh = "SM_Window_01"
                sx = (seg + 2 * OVERLAP) / float(p)
                pt = run_point(r, c, FACADE_OFF)
                sc = (sx, 1.0, 1.0)
                plan.piece("Facade", "Window" if mesh == "SM_Window_01" else "Wall", mesh,
                           loc_for(B(mesh), (pt[0], pt[1], z_org), (0, 0, yaw), sc, (0.5, 0.5, 0.0)),
                           (0.0, 0.0, yaw), sc, [mat] if mesh == "SM_Window_01" else [mat, mat],
                           kind="window" if mesh == "SM_Window_01" else "wall")
                if mesh == "SM_Window_01":
                    board_window(plan, r, c, z_org, rng)
                t += seg
                joint_i += 1
                if t < s1 - 1.0 and joint_i % 2 == 0:       # pilasters every other joint
                    pp = run_point(r, t, FACADE_OFF + 8.0)
                    plan.piece("Facade", "Pilaster", "SM_Pillar_01",
                               loc_for(B("SM_Pillar_01"), (pp[0], pp[1], z_org), (0, 0, yaw), (0.75, 0.5, 1.0), (0.5, 0.5, 0.0)),
                               (0.0, 0.0, yaw), (0.75, 0.5, 1.0), [mat])
        # convex corners: a pillar on the corner
        for end in ("a", "b"):
            if not r["concave_" + end]:
                t = r[end] + (-1 if end == "a" else 1) * FACADE_OFF
                pt = run_point(r, t, FACADE_OFF)
                ck = (round(pt[0]), round(pt[1]), k)
                if ck in corners:
                    continue
                corners.add(ck)
                plan.piece("Facade", "Corner", "SM_Pillar_01",
                           loc_for(B("SM_Pillar_01"), (pt[0], pt[1], z_org), (0, 0, 0), (1.25, 1.25, 1.0), (0.5, 0.5, 0.0)),
                           (0.0, 0.0, 0.0), (1.25, 1.25, 1.0), [mat])
        # headers + reveals over the openings
        for h0, h1, d in holes:
            hb = d["top"]
            top = z_org + STOREY
            w = h1 - h0
            c = (h0 + h1) * 0.5
            pt = run_point(r, c, FACADE_OFF)
            sc = ((w + 2 * OVERLAP) / 512.0, 1.0, (top - hb) / STOREY)
            plan.piece("Facade", "Header", "SM_Wall_Center_01",
                       loc_for(B("SM_Wall_Center_01"), (pt[0], pt[1], hb), (0, 0, yaw), sc, (0.5, 0.5, 0.0)),
                       (0.0, 0.0, yaw), sc, [mat, mat], kind="header")
            depth = FACADE_OFF + 8.0 + 10.0                     # from inside the interior wall to the facade face
            for edge, sgn in ((h0, -1.0), (h1, 1.0)):
                jp = run_point(r, edge + sgn * 8.5, FACADE_OFF + 8.0 - depth * 0.5)
                jsc = (depth / 512.0, 1.0, (hb - ORIGIN_Z) / STOREY)
                plan.piece("Facade", "Jamb", "SM_Wall_Center_01",
                           loc_for(B("SM_Wall_Center_01"), (jp[0], jp[1], ORIGIN_Z), (0, 0, yaw + 90.0), jsc, (0.5, 0.5, 0.0)),
                           (0.0, 0.0, yaw + 90.0), jsc, [mat, mat], kind="jamb")
            sp = run_point(r, c, FACADE_OFF + 8.0 - depth * 0.5)
            ssc = ((w + 2.0) / 512.0, 1.0, depth / STOREY)
            # soffit: a wall piece rolled flat (roll 90: local Z -> world +Y in yaw 0, so rotate the yaw along the run)
            srot = (90.0, 0.0, yaw)
            plan.piece("Facade", "Soffit", "SM_Wall_Center_01",
                       loc_for(B("SM_Wall_Center_01"), (sp[0], sp[1], hb + 8.0), srot, ssc, (0.5, 0.5, 0.5)),
                       srot, ssc, [mat, mat], kind="soffit")
        # parapet + coping on the top layer
        if r["top"]:
            roof_top = (k + 1) * STOREY + 32.0
            ptop = roof_top + PARAPET
            pz0 = z_org + STOREY
            L = b - a
            parts, s = split_length(L)
            t = a
            for p in parts:
                seg = p * s
                c = t + seg * 0.5
                pt = run_point(r, c, FACADE_OFF)
                mesh = WALL_BY_LEN[p]
                sc = ((seg + 2 * OVERLAP) / float(p), 1.0, (ptop - pz0) / STOREY)
                plan.piece("Roof", "Parapet", mesh, loc_for(B(mesh), (pt[0], pt[1], pz0), (0, 0, yaw), sc, (0.5, 0.5, 0.0)),
                           (0.0, 0.0, yaw), sc, ["ext_concrete", "ext_concrete"], kind="parapet")
                cp = run_point(r, c, FACADE_OFF + 1.0)
                csc = ((seg + 2 * OVERLAP) / 512.0, 2.1, 7.0 / STOREY)
                plan.piece("Roof", "Coping", "SM_Wall_Center_01",
                           loc_for(B("SM_Wall_Center_01"), (cp[0], cp[1], ptop), (0, 0, yaw), csc, (0.5, 0.5, 0.0)),
                           (0.0, 0.0, yaw), csc, ["ext_roof", "ext_roof"], kind="coping")
                t += seg
    # roof slabs per outline cell, at its own height, reaching the facade on boundary sides
    nxc, nyc = len(xs) - 1, len(ys) - 1
    for i in range(nxc):
        for j in range(nyc):
            s_ = st[i][j]
            if s_ <= 0:
                continue
            x0, x1, y0, y1 = xs[i], xs[i + 1], ys[j], ys[j + 1]
            ext = FACADE_OFF + 6.0

            def lower(ii, jj):
                return not (0 <= ii < nxc and 0 <= jj < nyc) or st[ii][jj] < s_
            if lower(i - 1, j):
                x0 -= ext
            if lower(i + 1, j):
                x1 += ext
            if lower(i, j - 1):
                y0 -= ext
            if lower(i, j + 1):
                y1 += ext
            nx_, ny_ = max(1, int(math.ceil((x1 - x0) / 512.0))), max(1, int(math.ceil((y1 - y0) / 512.0)))
            tw, th = (x1 - x0) / nx_, (y1 - y0) / ny_
            zc = s_ * STOREY + 16.0
            for a_ in range(nx_):
                for b_ in range(ny_):
                    cx, cy = x0 + (a_ + 0.5) * tw, y0 + (b_ + 0.5) * th
                    sc = ((tw + 1.0) / 512.0, (th + 1.0) / 512.0, 1.0)
                    plan.piece("Roof", "Slab", "SM_Floor_01", loc_for(B("SM_Floor_01"), (cx, cy, zc), (0, 0, 0), sc),
                               (0.0, 0.0, 0.0), sc, ["ext_roof"], kind="roof")
            plan_roof_clutter(plan, (xs[i], xs[i + 1], ys[j], ys[j + 1]), s_ * STOREY + 32.0, rng)
    return runs


def board_window(plan, r, c, z_org, rng):
    """Boarded-up window: a rusty sheet (or planks) over the opening, on the outer face."""
    B = plan.bounds_of
    n = run_normal(r)
    face = FACADE_OFF + 8.0 + 1.5
    pt = run_point(r, c, face)
    nyaw = math.degrees(math.atan2(n[1], n[0]))
    if rng.random() < 0.6:
        # sheet: pitch 90 stands it up (local X vertical, Y horizontal, Z = -X world); yaw turns Z onto n
        rot = (0.0, 90.0, nyaw + 180.0)
        plan.piece("Facade", "WindowBoard", "SM_Urb_Road_Sheet_Metal_Rusty_03",
                   loc_for(B("SM_Urb_Road_Sheet_Metal_Rusty_03"), (pt[0], pt[1], z_org + 16.0 + 170.0), rot, (1.0, 1.0, 1.0), (0.5, 0.5, 0.0)),
                   rot, (1.0, 1.0, 1.0), collide=False)
    else:
        # planks: roll 90 turns the plank's width (Y) vertical and its face (Z) onto (-sin yaw, cos yaw)
        pyaw = yaw_facing(*n)
        for i in range(5):
            zz = z_org + 16.0 + 105.0 + i * 33.0 + rng.uniform(-3, 3)
            rot = (90.0, rng.uniform(-5, 5), pyaw)
            plan.piece("Facade", "WindowPlank", "SM_Ind_Con_Supplies_Plank_Wood_Long_01",
                       loc_for(B("SM_Ind_Con_Supplies_Plank_Wood_Long_01"), (pt[0], pt[1], zz), rot, (0.85, 1.0, 1.0), (0.5, 0.5, 0.0)),
                       rot, (0.85, 1.0, 1.0), collide=False)


def plan_roof_clutter(plan, rect, z_top, rng):
    x0, x1, y0, y1 = rect
    area = (x1 - x0) * (y1 - y0) / 1e4          # m2
    n = int(area / 60.0 * rng.uniform(0.6, 1.3))
    choices = ["SM_Ind_Rubble_Pile_Debris_Concrete_M_01", "SM_Ind_Rubble_Pile_Debris_Concrete_M_05", "SM_Vent_Straight_01",
               "SM_Ind_Fact_Panel_ElectricalBox_Metal_Worn_01", "SM_Ind_AbaFact_Tarp_Wrinkled_01", "SM_Ind_Ware_Storage_Pallet_Wood_Worn_01",
               "SM_Urb_Road_Sheet_Metal_Rusty_03", "SM_Ind_Mine_Beam_Square_Wood_Worn_01", "SM_Water_M_01", "SM_Water_M_01"]
    for _ in range(n):
        m = rng.choice(choices)
        cx, cy = rng.uniform(x0 + 120, x1 - 120), rng.uniform(y0 + 120, y1 - 120)
        if x1 - x0 < 300 or y1 - y0 < 300:
            return
        yaw = rng.uniform(0, 360)
        sc = (1.0, 1.0, 1.0)
        if m == "SM_Water_M_01":
            sc = (rng.uniform(1.2, 3.5), rng.uniform(1.0, 2.5), 1.0)
            plan.inst("RoofClutter", m, (cx, cy, z_top + 0.4), (0.0, 0.0, yaw), sc)
            continue
        bnd = plan.bounds_of(m)
        loc = loc_for(bnd, (cx, cy, z_top - 0.5), (0, 0, yaw), sc, (0.5, 0.5, 0.0))
        plan.inst("RoofClutter", m, loc, (0.0, 0.0, yaw), sc)


def plan_wall_dressing(plan, runs, doors):
    """Pipes, cables, boxes, vents, bulkheads, decals along the ground-floor facade."""
    B = plan.bounds_of
    rng = random.Random(SEED + 23)
    face = FACADE_OFF + 8.0
    bulk_i = 0
    for r in runs:
        if r["layer"] != 0:
            continue
        a, b = r["fa"] + 60.0, r["fb"] - 60.0
        L = b - a
        if L < 200:
            continue
        n = run_normal(r)
        yaw = yaw_facing(*n)
        wall_top = STOREY + ORIGIN_Z
        stacked = not r["top"]                        # a taller part above: the wall continues up

        def blocked(t, half=90.0):
            for d in doors:
                if d["axis"] == r["axis"] and abs(d["line"] - r["line"]) < 6 and abs(t - d["c"]) < d["half"] + half:
                    return True
            return False

        def wall_prop(group, mesh, t, z, extra_out=0.0, kind="prop", collide=True, anchor_z=0.5):
            pt = run_point(r, t, face + extra_out)
            loc = loc_for(B(mesh), (pt[0], pt[1], z), (0, 0, yaw), (1, 1, 1), (0.5, 0.0, anchor_z))
            return plan.piece(group, kind.capitalize(), mesh, loc, (0.0, 0.0, yaw), (1, 1, 1), collide=collide, kind=kind)

        # downpipes from the roof edge, ~every 18 m, with a drain cover and a rust streak
        t = a + rng.uniform(300, 900)
        while t < b - 200:
            if not blocked(t, 150.0):
                top = wall_top + (PARAPET + 32.0 if r["top"] else 0.0) - 20.0
                z = 0.0
                pt = run_point(r, t, face + 9.0)
                while z < top - 1.0:
                    seg = min(100.0, top - z)
                    plan.inst("Downpipes", "SM_Ind_Set_Pipe_Metal_Mod_01_F", (pt[0], pt[1], z), (0.0, 90.0, 0.0), (seg / 100.0, 1.0, 1.0),
                              collide=True)
                    z += 100.0
                dp = run_point(r, t, face + 30.0)
                plan.inst("Downpipes", "SM_Ind_Junk_Cover_Drain_Metal_Rusty_01", (dp[0], dp[1], GROUND_Z + 0.5),
                          (0.0, 0.0, yaw), (1.0, 1.0, 1.0))
                dpos = run_point(r, t, face - 4.0)
                plan.decal("FacadeDecals", rng.choice(["leak_rust", "leak_rust_b"]), (dpos[0], dpos[1], 160.0),
                           (0.0, 0.0, math.degrees(math.atan2(-n[1], -n[0]))), (20.0, 70.0, 170.0))
            t += rng.uniform(1500, 2200)
        # cable runs high on the A-07 walls
        if not r["admin"]:
            t = a
            while t + 520 < b:
                if rng.random() < 0.45 and not blocked(t + 256, 260):
                    mesh = rng.choice(["SM_Cables_01_Cables_Wall_Medium_01", "SM_Cables_01_Cables_Wall_Thin_01",
                                       "SM_Cables_01_Cables_Wall_Big"])
                    wall_prop("FacadeProps", mesh, t + 256.0, wall_top - 55.0 - rng.uniform(0, 25), kind="cable", collide=False)
                t += 512.0
        # electrical boxes, vents, fans
        t = a + rng.uniform(200, 700)
        while t < b - 150:
            if not blocked(t, 120.0):
                roll = rng.random()
                if roll < 0.28:
                    wall_prop("FacadeProps", "SM_Urb_Street_ElectricalBox_Metal_Worn_02", t, GROUND_Z, kind="box", anchor_z=0.0)
                elif roll < 0.5:
                    wall_prop("FacadeProps", "SM_Ind_Fact_Panel_ElectricalBox_Metal_Worn_01", t, 150.0, kind="box")
                    dpos = run_point(r, t, face - 4.0)
                    plan.decal("FacadeDecals", "leak_rust", (dpos[0], dpos[1], 70.0),
                               (0.0, 0.0, math.degrees(math.atan2(-n[1], -n[0]))), (20.0, 60.0, 120.0))
                elif roll < 0.62:
                    wall_prop("FacadeProps", "SM_Urb_Street_ElectricalBox_Metal_Worn_01", t, 140.0, kind="box")
                elif roll < 0.74:
                    wall_prop("FacadeProps", "SM_Urb_Road_Cabinet_Electric_Metal_01", t, GROUND_Z, extra_out=12.5, kind="cabinet", anchor_z=0.0)
                elif roll < 0.86 and not r["admin"]:
                    # wall vents are flat (Z = the face): stand them up with roll -90 (local Z -> -Y), yaw onto n
                    pt = run_point(r, t, face + 0.5)
                    vrot = (-90.0, 0.0, yaw + 180.0)
                    plan.piece("FacadeProps", "Vent", "SM_WallVent_01",
                               loc_for(B("SM_WallVent_01"), (pt[0], pt[1], 290.0), vrot, (1.6, 1.6, 1.6), (0.5, 0.5, 0.0)),
                               vrot, (1.6, 1.6, 1.6), collide=False, kind="vent")
                else:
                    wall_prop("FacadeProps", "SM_Urb_Street_Hatch_Metal_Worn_01", t, 60.0, kind="hatch")
            t += rng.uniform(900, 1900)
        # bulkhead lights every ~14 m, all dead (the one over the entrance is placed with the canopy)
        t = a + rng.uniform(400, 900)
        while t < b - 200:
            if not blocked(t, 260.0) and not stacked:
                mesh = "SM_Ind_Ware_Light_Bulkhead_Metal_Caged_01_%s" % ("A" if bulk_i % 2 == 0 else "B")
                wall_prop("Lights", mesh, t, 305.0, kind="bulkhead", collide=False)
                bulk_i += 1
            t += rng.uniform(1200, 1700)
        # decals: rain streaks from the top, dirt band at the foot, plaster patches, two tags
        nyaw = math.degrees(math.atan2(-n[1], -n[0]))
        t = a
        while t < b:
            dpos = run_point(r, t + rng.uniform(-60, 60), face - 4.0)
            if rng.random() < 0.55:
                plan.decal("FacadeDecals", rng.choice(["leak_a", "leak_b", "leak_c", "leak_d", "leak_e"]),
                           (dpos[0], dpos[1], wall_top - rng.uniform(90, 140)), (0.0, 0.0, nyaw),
                           (30.0, rng.uniform(140, 300), rng.uniform(180, 300)))
            if rng.random() < 0.7:
                plan.decal("FacadeDecals", rng.choice(["dirt_wall", "dirt_wall_b"]), (dpos[0], dpos[1], 45.0),
                           (0.0, 0.0, nyaw), (30.0, rng.uniform(380, 560), rng.uniform(80, 130)))
            if r["admin"] and rng.random() < 0.25:
                plan.decal("FacadeDecals", "patch_plaster", (dpos[0], dpos[1], rng.uniform(80, 250)), (0.0, 0.0, nyaw),
                           (30.0, rng.uniform(80, 160), rng.uniform(60, 120)))
            t += 512.0
    for (x, y, nyaw, m) in ((-38.0, 700.0, 0.0, "graffiti_tag"), (15338.0, -1700.0, 180.0, "graffiti_tag_b")):
        plan.decal("FacadeDecals", m, (x, y, 150.0), (0.0, 0.0, nyaw), (30.0, 150.0, 90.0))


def plan_entrance(plan, doors):
    """Rusty steel canopy over the entrance + the one working bulkhead."""
    B = plan.bounds_of
    d = next((d for d in doors if d["label"] == "FR_Door_Entrance"), None)
    if d is None:
        return
    face_x = d["line"] - (FACADE_OFF + 8.0)        # the entrance wall faces -X
    depth = 300.0
    half_w = d["half"] + 160.0
    post_h = 300.0
    beam = "SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A"
    for sy in (-1.0, 1.0):
        px, py = face_x - depth + 15.0, sy * half_w
        sc = (post_h / 306.6, 1.0, 1.0)
        plan.piece("Entrance", "CanopyPost", beam, loc_for(B(beam), (px, py, GROUND_Z - 10.0), (0.0, 90.0, 0.0), sc, (0.0, 0.5, 0.5)),
                   (0.0, 90.0, 0.0), sc)
        sc2 = ((depth + 10.0) / 306.6, 1.0, 1.0)
        plan.piece("Entrance", "CanopyBeam", beam, loc_for(B(beam), (face_x - (depth + 10.0) * 0.5, py, post_h), (0, 0, 0), sc2),
                   (0.0, 0.0, 0.0), sc2)
    for xx in (face_x - 12.0, face_x - depth + 15.0):
        sc3 = ((2 * half_w + 30.0) / 306.6, 1.0, 1.0)
        plan.piece("Entrance", "CanopyBeam", beam, loc_for(B(beam), (xx, 0.0, post_h + 6.0), (0, 0, 90.0), sc3),
                   (0.0, 0.0, 90.0), sc3)
    sheet = "SM_Urb_Road_Sheet_Metal_Rusty_03"
    nsh = int(math.ceil((2 * half_w + 40.0) / 300.0))
    for i in range(nsh):
        cy = -half_w - 20.0 + (i + 0.5) * (2 * half_w + 40.0) / nsh
        rot = (0.0, -4.0, 0.0)                         # falls away from the wall
        sc = ((depth + 40.0) / 186.5, 1.03 * (2 * half_w + 40.0) / nsh / 307.5, 1.0)
        plan.piece("Entrance", "CanopyRoof", sheet, loc_for(B(sheet), (face_x - depth * 0.5, cy, post_h + 20.0), rot, sc),
                   rot, sc, collide=True)
    # the working bulkhead over the door + its light
    n = (-1.0, 0.0)
    yaw = yaw_facing(*n)
    mesh = "SM_Ind_Ware_Light_Bulkhead_Metal_Caged_01_A"
    z = d["top"] + 30.0
    plan.piece("Lights", "Bulkhead", mesh, loc_for(B(mesh), (face_x, 0.0, z), (0, 0, yaw), (1, 1, 1), (0.5, 0.0, 0.5)),
               (0.0, 0.0, yaw), (1, 1, 1), collide=False, kind="bulkhead")
    plan.lights.append({"label": "PE_Light_Entrance_Bulkhead", "adopt": "FR_EntranceWarmLight",
                        "loc": (face_x - 14.0, 0.0, z - 4.0), "kind": "incandescent", "lumens": 800.0,
                        "colour": (1.0, 0.72, 0.45), "radius": 1500.0, "tags": ["RENDER_Class_incandescent"]})
    # a doormat of gravel + mud decal, sandbags of rubble either side
    plan.decal("GroundDecals", "mud_a", (face_x - 150.0, 0.0, 0.0), (0.0, -90.0, 0.0), (60.0, 320.0, 260.0))
    plan.decal("GroundDecals", "dirt_a", (face_x - 420.0, 60.0, 0.0), (0.0, -90.0, 30.0), (60.0, 380.0, 300.0))


def plan_tunnel_exit(plan, doors, site):
    """The clearing outside the tunnel exit: kit concrete pad, a hood, flares, debris."""
    B = plan.bounds_of
    d = next((d for d in doors if d["label"] == "A07_Door_TunnelExit"), None)
    if d is None:
        return
    face_x = d["line"] + FACADE_OFF + 8.0
    rng = random.Random(SEED + 31)
    # pad: 2 x 3 floor modules, top at z +1 (the clearing is at -4..-2)
    for i in range(2):
        for j in range(3):
            cx, cy = face_x + 256.0 + i * 512.0, d["c"] - 512.0 + j * 512.0
            plan.piece("ExitClearing", "Pad", "SM_Floor_01", loc_for(B("SM_Floor_01"), (cx, cy, 1.0 - 15.9), (0, 0, 0), (1.002, 1.002, 1.0), (0.5, 0.5, 0.5)),
                       (0.0, 0.0, 0.0), (1.002, 1.002, 1.0), ["pad_concrete"], kind="pad")
    # hood over the exit (steel sheet on two beams)
    beam = "SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A"
    for sy in (-1.0, 1.0):
        py = d["c"] + sy * (d["half"] + 40.0)
        plan.piece("ExitClearing", "HoodBeam", beam, loc_for(B(beam), (face_x + 75.0, py, d["top"] + 30.0), (0, 0, 0), (0.55, 1.0, 1.0)),
                   (0.0, 0.0, 0.0), (0.55, 1.0, 1.0))
    sheet = "SM_Urb_Road_Sheet_Metal_Rusty_03"
    sc = (0.95, (2 * d["half"] + 120.0) / 307.5, 1.0)
    plan.piece("ExitClearing", "Hood", sheet, loc_for(B(sheet), (face_x + 85.0, d["c"], d["top"] + 44.0), (0.0, 5.0, 0.0), sc),
               (0.0, 5.0, 0.0), sc)
    yaw = yaw_facing(1.0, 0.0)
    m = "SM_Ind_Ware_Light_Bulkhead_Metal_Caged_01_B"
    plan.piece("Lights", "Bulkhead", m, loc_for(B(m), (face_x, d["c"] + d["half"] + 70.0, d["top"] + 10.0), (0, 0, yaw), (1, 1, 1), (0.5, 0.0, 0.5)),
               (0.0, 0.0, yaw), (1, 1, 1), collide=False, kind="bulkhead")
    # flares leading out to the clearing (red, flickering)
    cx, cy, cr = site.clearing
    for i, (fx, fy) in enumerate([(face_x + 450.0, d["c"] - 160.0), (face_x + 900.0, d["c"] + 140.0),
                                  (cx + 150.0, cy - 250.0), (cx + 520.0, cy + 380.0)]):
        z = max(site.z(fx, fy), 1.0 if fx < face_x + 1024.0 else -50.0) + 2.5
        yaw_f = rng.uniform(0, 360)
        plan.piece("ExitClearing", "Flare", "SM_Ind_Con_Set_Pipe_PVC_Mod_01_C", (fx, fy, z), (0.0, 0.0, yaw_f), (0.24, 0.55, 0.55),
                   collide=False, kind="flare")
        plan.lights.append({"label": "PE_Light_Flare_emergency_%d" % (i + 1), "loc": (fx, fy, z + 12.0), "kind": "emergency",
                            "lumens": 250.0, "colour": (1.0, 0.08, 0.03), "radius": 900.0,
                            "tags": ["RENDER_Class_emergency", "AH_FlickerLight"]})
    # debris + supplies on the clearing
    stuff = ["SM_Ind_Ware_Storage_Pallet_Wood_Worn_01", "SM_Ind_Ware_Storage_Crate_Trap_Covered_03", "SM_Ind_AbaFact_Tarp_Wrinkled_02",
             "SM_Ind_Rubble_Pile_Debris_Concrete_M_05", "SM_Ind_Con_Supplies_Plank_Wood_Long_01", "SM_Ind_AbaFact_Tank_Gas_Metal_Worn_02",
             "SM_Ind_Ware_Storage_Crate_Plastic_White_01", "SM_Ind_Rubble_Debris_Pile_Gravel_M_01"]
    for i in range(14):
        ang = rng.uniform(0, 2 * math.pi)
        rad = rng.uniform(cr * 0.55, cr * 1.05)
        x, y = cx + math.cos(ang) * rad, cy + math.sin(ang) * rad
        if abs(y - d["c"]) < 260 and x < cx:
            continue                                   # keep the walk line out of the door clear
        m = stuff[i % len(stuff)]
        yaw_s = rng.uniform(0, 360)
        z = site.z(x, y)
        plan.piece("ExitClearing", "Debris", m, loc_for(B(m), (x, y, z - 1.0), (0, 0, yaw_s), (1, 1, 1), (0.5, 0.5, 0.0)),
                   (0.0, 0.0, yaw_s), (1, 1, 1), kind="debris")
    for i in range(6):
        x, y = cx + rng.uniform(-cr, cr), cy + rng.uniform(-cr, cr)
        plan.decal("GroundDecals", rng.choice(["mud_a", "mud_b", "oil", "dirt_b"]), (x, y, site.z(x, y)),
                   (0.0, -90.0, rng.uniform(0, 360)), (60.0, rng.uniform(200, 420), rng.uniform(200, 420)))
    plan.navs.append({"label": "PE_NavBounds_ExitClearing", "centre": (cx, cy - 200.0, 150.0), "extent": (cr + 1600.0, cr + 1300.0, 450.0)})


def plan_road(plan, site, containers):
    """Containers or cargo on the road, asphalt remnants, a road cover, gravel heaps on the verges."""
    B = plan.bounds_of
    rng = random.Random(SEED + 41)
    pts = walk_poly(site.road, 150.0)
    spots = [(6200.0, 3330.0), (12600.0, 3300.0)]
    for i, (x, y) in enumerate(spots):
        yaw = rng.uniform(-8, 8) + (0 if i == 0 else 177.0)
        if containers:
            m = containers[i % len(containers)]
            bnd = B(m)
            loc = loc_for(bnd, (x, y + (60.0 if i == 0 else -40.0), site.z(x, y) - 2.0), (0, 0, yaw), (1, 1, 1), (0.5, 0.5, 0.0))
            plan.piece("Road", "Container", m, loc, (0.0, 0.0, yaw), (1, 1, 1), kind="container")
        else:
            cargo(plan, site, x, y, yaw, rng)
        plan.decal("GroundDecals", "oil", (x + 120, y - 40, site.z(x, y)), (0.0, -90.0, rng.uniform(0, 360)), (60.0, 300.0, 260.0))
    for k, (x, y, tx, ty) in enumerate(pts):
        if not site.in_terrain(x, y, 200):
            continue
        r = rng.random()
        if r < 0.05:
            plan.decal("GroundDecals", rng.choice(["asphalt", "asphalt_b"]), (x, y, site.z(x, y)),
                       (0.0, -90.0, math.degrees(math.atan2(ty, tx)) + rng.uniform(-20, 20)), (60.0, rng.uniform(250, 420), rng.uniform(180, 320)))
        elif r < 0.12:
            side = rng.choice((-1.0, 1.0))
            gx, gy = x - ty * side * rng.uniform(300, 420), y + tx * side * rng.uniform(300, 420)
            m = rng.choice(["SM_Ind_Con_Pile_Rubble_Gravel_Patch_01", "SM_Ind_Rubble_Debris_Pile_Gravel_M_01"])
            yaw = rng.uniform(0, 360)
            plan.inst("Gravel", m, loc_for(B(m), (gx, gy, site.z(gx, gy) - 3.0), (0, 0, yaw), (1, 1, 1), (0.5, 0.5, 0.0)),
                      (0.0, 0.0, yaw), (1.0, 1.0, rng.uniform(0.7, 1.1)))
        elif r < 0.16:
            plan.decal("GroundDecals", rng.choice(["mud_a", "mud_b"]), (x + rng.uniform(-150, 150), y + rng.uniform(-150, 150), site.z(x, y)),
                       (0.0, -90.0, rng.uniform(0, 360)), (60.0, rng.uniform(200, 380), rng.uniform(160, 300)))
    x, y = 2400.0, 3300.0
    plan.inst("Gravel", "SM_Metal_Cover_01", (x, y, site.z(x, y) + 0.6), (0.0, 0.0, 3.0), (1.0, 1.0, 1.0))


def cargo(plan, site, x, y, yaw, rng):
    """No shipping container in the project: a tarp-covered supply drop on pallets instead."""
    B = plan.bounds_of
    for i in range(3):
        for j in range(2):
            ox, oy = (i - 1) * 120.0, (j - 0.5) * 80.0
            p = rotate3((ox, oy, 0.0), 0, 0, yaw)
            px, py = x + p[0], y + p[1]
            z = site.z(px, py)
            plan.piece("Road", "CargoPallet", "SM_Ind_Ware_Storage_Pallet_Wood_Worn_01",
                       loc_for(B("SM_Ind_Ware_Storage_Pallet_Wood_Worn_01"), (px, py, z), (0, 0, yaw), (1, 1, 1), (0.5, 0.5, 0.0)),
                       (0.0, 0.0, yaw), (1, 1, 1), kind="cargo")
            if rng.random() < 0.85:
                cy_ = yaw + rng.uniform(-6, 6)
                plan.piece("Road", "CargoCrate", "SM_Ind_Ware_Storage_Crate_Trap_Covered_03",
                           loc_for(B("SM_Ind_Ware_Storage_Crate_Trap_Covered_03"), (px, py, z + 12.5), (0, 0, cy_), (1, 1, 1), (0.5, 0.5, 0.0)),
                           (0.0, 0.0, cy_), (1, 1, 1), kind="cargo")
    plan.piece("Road", "CargoTarp", "SM_Ind_AbaFact_Tarp_Wrinkled_02", (x + 10.0, y, site.z(x, y) + 88.0), (0.0, 0.0, yaw + 4.0),
               (1.35, 1.35, 1.0), collide=False, kind="cargo")


def plan_fence(plan, site):
    """A chain-link fence (kit cage panels on wooden posts) on the yard's west + north sides, broken in places."""
    B = plan.bounds_of
    rng = random.Random(SEED + 53)
    x0, x1, y0, y1 = site.yard
    lines = [((x0, y0), (x0, y1)), ((x0, y1), (x1, y1))]
    gaps = []                 # (x, y, radius): the path + the road + the spur must pass
    for poly in (site.path, site.road):
        for a, b in zip(poly[:-1], poly[1:]):
            for (p, q) in lines:
                hit = seg_intersect(a, b, p, q)
                if hit:
                    gaps.append((hit[0], hit[1], 330.0 if poly is site.path else 520.0))
    post_mesh, panel = "SM_Ind_Con_Supplies_Plank_Wood_Long_02", "SM_Cage_01"
    pb = B(post_mesh)
    for (p, q) in lines:
        L = math.hypot(q[0] - p[0], q[1] - p[1])
        tx, ty = (q[0] - p[0]) / L, (q[1] - p[1]) / L
        yaw = math.degrees(math.atan2(ty, tx))
        n = int(L // 400.0)
        for i in range(n + 1):
            x, y = p[0] + tx * i * 400.0, p[1] + ty * i * 400.0
            if not site.in_terrain(x, y, 300) or any(math.hypot(x - g[0], y - g[1]) < g[2] for g in gaps):
                continue
            z = site.z(x, y)
            lean = rng.uniform(-4, 4) if rng.random() < 0.2 else 0.0
            plan.inst("Fence", post_mesh, loc_for(pb, (x, y, z - 35.0), (lean, 0, yaw), (1.0, 1.0, 0.78), (0.5, 0.5, 0.0)),
                      (lean, 0.0, yaw), (1.0, 1.0, 0.78), collide=True)
            if i == n:
                continue
            mx, my = x + tx * 200.0, y + ty * 200.0
            if any(math.hypot(mx - g[0], my - g[1]) < g[2] + 150.0 for g in gaps):
                continue
            state = rng.random()
            if state < 0.1:
                continue                                       # missing panel
            zm = site.z(mx, my)
            for row in range(2):
                if state < 0.16:                               # fallen flat
                    if row:
                        continue
                    off = rotate3((0.0, 0.0, 0.0), 0, 0, yaw)
                    plan.inst("Fence", panel, (mx + off[0] - ty * 60, my + off[1] + tx * 60, zm + 3.0),
                              (90.0, 0.0, yaw + rng.uniform(-10, 10)), (1.0, 1.0, 1.0), collide=False)
                    continue
                tilt = rng.uniform(8, 25) if state < 0.24 else 0.0
                zc = zm + 45.0 + row * 84.0
                plan.inst("Fence", panel, (mx, my, zc), (tilt, 0.0, yaw), (0.99, 1.0, 1.0), collide=True)


def plan_yard(plan, site):
    """The A-07 expansion's loading yard: a kit-built vehicle bay (open to the road on the north), the gate
    controller's beacon, cargo, floodlight poles (one still flickering) and a chain-link fence on the south + east."""
    B = plan.bounds_of
    rng = random.Random(SEED + 71)
    bx0, bx1, by0, by1 = XL.VEHICLE_BAY
    wall, pillar, beam = "SM_Wall_Center_01", "SM_Pillar_01", "SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A"
    # floor slab: the terrain is flat at -3 here, the kit floor top at 0
    nx_, ny_ = max(1, int(round((bx1 - bx0) / 512.0))), max(1, int(round((by1 - by0) / 512.0)))
    tw, th = (bx1 - bx0) / nx_, (by1 - by0) / ny_
    for i in range(nx_):
        for j in range(ny_):
            sc = ((tw + 2.0) / 512.0, (th + 2.0) / 512.0, 1.0)
            cx, cy = bx0 + (i + 0.5) * tw, by0 + (j + 0.5) * th
            plan.piece("Yard", "BayFloor", "SM_Floor_01", loc_for(B("SM_Floor_01"), (cx, cy, -15.9 - 0.15 * ((i + j) % 2)), (0, 0, 0), sc),
                       (0.0, 0.0, 0.0), sc, ["pad_concrete"], kind="pad")
    # three walls (south, west, east), kit modules both faces in the exterior concrete
    def run(p0, p1):
        L = math.hypot(p1[0] - p0[0], p1[1] - p0[1])
        tx, ty = (p1[0] - p0[0]) / L, (p1[1] - p0[1]) / L
        yaw = math.degrees(math.atan2(ty, tx))
        n = max(1, int(round(L / 512.0)))
        seg = L / n
        for k in range(n):
            c = ((k + 0.5) * seg)
            sc = ((seg + 3.0) / 512.0, 1.0, 1.0)
            plan.piece("Yard", "BayWall", wall, loc_for(B(wall), (p0[0] + tx * c, p0[1] + ty * c, -16.0), (0, 0, yaw), sc, (0.5, 0.5, 0.0)),
                       (0.0, 0.0, yaw), sc, ["ext_concrete", "ext_concrete"], kind="bay_wall")
        for k in range(n + 1):
            plan.piece("Yard", "BayPillar", pillar, loc_for(B(pillar), (p0[0] + tx * k * seg, p0[1] + ty * k * seg, -16.0), (0, 0, yaw), (1, 1, 1), (0.5, 0.5, 0.0)),
                       (0.0, 0.0, yaw), (1, 1, 1), ["ext_concrete"], kind="bay_wall")
    run((bx0, by0), (bx1, by0))
    run((bx0, by0), (bx0, by1))
    run((bx1, by0), (bx1, by1))
    # the open north side: a steel header beam on two posts
    hl = bx1 - bx0
    sc = ((hl + 30.0) / 307.0, 1.0, 1.0)
    plan.piece("Yard", "BayHeader", beam, loc_for(B(beam), ((bx0 + bx1) * 0.5, by1, 356.0), (0, 0, 0), sc), (0.0, 0.0, 0.0), sc, kind="bay_header")
    # roof slab
    for i in range(nx_):
        for j in range(ny_):
            sc = ((tw + 30.0) / 512.0, (th + 30.0) / 512.0, 1.0)
            cx, cy = bx0 + (i + 0.5) * tw, by0 + (j + 0.5) * th
            plan.piece("Yard", "BayRoof", "SM_Floor_01", loc_for(B("SM_Floor_01"), (cx, cy, 384.0), (0, 0, 0), sc),
                       (0.0, 0.0, 0.0), sc, ["ext_roof"], kind="roof")
    # inside: cargo on pallets along the back wall, gas bottles, an oil stain where the truck stood
    cargo(plan, site, bx0 + 260.0, by0 + 160.0, 0.0, rng)
    cargo(plan, site, bx1 - 220.0, by0 + 420.0, 90.0, rng)
    for k in range(3):
        m = "SM_Ind_AbaFact_Tank_Gas_Metal_Worn_02"
        x, y = bx1 - 70.0, by1 - 140.0 - 40.0 * k
        plan.piece("Yard", "GasTank", m, loc_for(B(m), (x, y, 0.0), (0, 0, 30.0 * k), (1, 1, 1), (0.5, 0.5, 0.0)), (0.0, 0.0, 30.0 * k),
                   (1, 1, 1), kind="debris")
    plan.decal("GroundDecals", "oil", ((bx0 + bx1) * 0.5, (by0 + by1) * 0.5 + 100.0, 0.0), (0.0, -90.0, 20.0), (60.0, 420.0, 300.0))
    # the gate controller's beacon (red, pulses with the alarm) + one working lamp in the bay
    ex, ey = XL.EVAC_POINT
    plan.lights.append({"label": "PE_Light_Yard_Beacon_emergency", "loc": (ex, ey + 40.0, 260.0), "kind": "emergency",
                        "lumens": 300.0, "colour": (1.0, 0.08, 0.03), "radius": 1100.0,
                        "tags": ["RENDER_Class_emergency", "AH_EmergencyLight"]})
    m = "SM_Ind_Ware_Light_Bulkhead_Metal_Caged_01_B"
    plan.piece("Lights", "Bulkhead", m, loc_for(B(m), (ex, by0 + 24.0, 300.0), (0, 0, 90.0), (1, 1, 1), (0.5, 0.0, 0.5)),
               (0.0, 0.0, 90.0), (1, 1, 1), collide=False, kind="bulkhead")
    # floodlight poles round the yard: steel posts with a lamp head; one flickers (sodium), the rest are dead
    poles = [(15900.0, -2350.0), (16900.0, 250.0), (18350.0, -700.0)]
    for i, (x, y) in enumerate(poles):
        z = site.z(x, y)
        sc = (620.0 / 307.0, 1.0, 1.0)
        plan.piece("Yard", "FloodPole", beam, loc_for(B(beam), (x, y, z + 300.0), (0, 90.0, 0), sc), (0.0, 90.0, 0.0), sc, kind="pole")
        plan.piece("Lights", "FloodHead", m, loc_for(B(m), (x, y + 14.0, z + 600.0), (0, 0, 0), (2.2, 2.2, 2.2), (0.5, 0.0, 0.5)),
                   (0.0, 0.0, 0.0), (2.2, 2.2, 2.2), collide=False, kind="bulkhead")
        if i == 1:
            plan.lights.append({"label": "PE_Light_Yard_Flood_sodium", "loc": (x, y + 30.0, z + 585.0), "kind": "sodium",
                                "lumens": 2500.0, "colour": (1.0, 0.62, 0.28), "radius": 2600.0,
                                "tags": ["RENDER_Class_sodium", "AH_FlickerLight"]})
    # fence (posts + cage panels) on the south and east of the yard
    post_mesh, panel = "SM_Ind_Con_Supplies_Plank_Wood_Long_02", "SM_Cage_01"
    pb = B(post_mesh)
    pts = XL.YARD_FENCE
    for p, q in zip(pts[:-1], pts[1:]):
        L = math.hypot(q[0] - p[0], q[1] - p[1])
        tx, ty = (q[0] - p[0]) / L, (q[1] - p[1]) / L
        yaw = math.degrees(math.atan2(ty, tx))
        n = int(L // 400.0)
        for i in range(n + 1):
            x, y = p[0] + tx * i * 400.0, p[1] + ty * i * 400.0
            z = site.z(x, y)
            plan.inst("Fence", post_mesh, loc_for(pb, (x, y, z - 35.0), (0, 0, yaw), (1.0, 1.0, 0.78), (0.5, 0.5, 0.0)),
                      (0.0, 0.0, yaw), (1.0, 1.0, 0.78), collide=True)
            if i == n:
                continue
            mx, my = x + tx * 200.0, y + ty * 200.0
            state = rng.random()
            if state < 0.08:
                continue
            zm = site.z(mx, my)
            for row in range(2):
                tilt = rng.uniform(8, 20) if state < 0.18 else 0.0
                plan.inst("Fence", panel, (mx, my, zm + 45.0 + row * 84.0), (tilt, 0.0, yaw), (0.99, 1.0, 1.0), collide=True)
    plan.navs.append({"label": "PE_NavBounds_Yard", "centre": (17000.0, -900.0, 150.0), "extent": (1800.0, 2000.0, 450.0)})


def seg_intersect(a, b, p, q):
    d1x, d1y = b[0] - a[0], b[1] - a[1]
    d2x, d2y = q[0] - p[0], q[1] - p[1]
    den = d1x * d2y - d1y * d2x
    if abs(den) < 1e-9:
        return None
    t = ((p[0] - a[0]) * d2y - (p[1] - a[1]) * d2x) / den
    u = ((p[0] - a[0]) * d1y - (p[1] - a[1]) * d1x) / den
    if 0 <= t <= 1 and 0 <= u <= 1:
        return (a[0] + t * d1x, a[1] + t * d1y)
    return None


# ---------------------------------------------------------------- the forest
def poisson_scatter(rng, site, count, radius_fn, accept_fn, bounds, tries=40000):
    """Dart throwing with a grid: points at least radius_fn(x, y) apart (the larger of the two radii)."""
    x0, x1, y0, y1 = bounds
    cell = 300.0
    grid = {}
    out = []
    for _ in range(tries):
        if len(out) >= count:
            break
        x, y = rng.uniform(x0, x1), rng.uniform(y0, y1)
        r = radius_fn(x, y)
        if r is None or not accept_fn(x, y):
            continue
        gx, gy = int(x // cell), int(y // cell)
        span = int(math.ceil(1200.0 / cell))
        ok = True
        for i in range(gx - span, gx + span + 1):
            if not ok:
                break
            for j in range(gy - span, gy + span + 1):
                for (px, py, pr) in grid.get((i, j), ()):
                    if math.hypot(px - x, py - y) < max(r, pr):
                        ok = False
                        break
                if not ok:
                    break
        if ok:
            grid.setdefault((gx, gy), []).append((x, y, r))
            out.append((x, y, r))
    return out


def plan_forest(plan, site, trees, rocks, debris):
    """trees: [dict(name, height, radius)], rocks: [mesh names, scale range], debris: dict(kind -> [names])"""
    rng = random.Random(SEED)
    B = plan.bounds_of
    tx0, tx1, ty0, ty1 = site.xs[0] + 300, site.xs[-1] - 300, site.ys[0] + 300, site.ys[-1] - 300
    bx = site.building
    big = [i for i, t in enumerate(trees) if t["height"] >= 1600] or list(range(len(trees)))
    small = [i for i, t in enumerate(trees) if t["height"] < 1600] or list(range(len(trees)))

    def density(x, y):
        return fbm01(x, y, SEED + 3, 2600.0)

    def clear_of_corridors(x, y, extra):
        if site.d_path(x, y) < WALK_CLEAR + extra:
            return False
        if site.d_road(x, y) < site.d["road_half"] + WALK_CLEAR + extra:
            return False
        if dist_rect(x, y, bx) < BUILDING_CLEAR + extra * 0.5:
            return False
        if site.d_clearing(x, y) < 250.0 + extra:
            return False
        if XL is not None and dist_rect(x, y, XL.YARD_PAD) < 150.0 + extra:
            return False                                    # the loading yard + its vehicle bay
        x0, x1, y0, y1 = site.yard
        if (abs(x - x0) < 120 and y0 - 100 < y < y1 + 100) or (abs(y - y1) < 120 and x0 - 100 < x < x1 + 100):
            return False                                    # the fence line
        return True

    placed = []
    if trees:
        def r_near(x, y):
            d = density(x, y)
            if d < 0.36:
                return None                                 # a clearing
            dc = site.d_core(x, y)
            if dc > NEAR_BAND:
                return None
            if dist_rect(x, y, bx) < YARD_TREE_CLEAR:
                return None                                 # the gravel apron round the building stays open
            edge = 1.0 if dc > 1200 else 0.72               # denser on the path / road edges
            r = (330.0 + 900.0 * (1.0 - d) ** 1.5) * edge   # tight clusters where the density is high
            if site.in_yard(x, y):
                r *= 2.2                                    # the yard was cleared once
            return r

        def ok_near(x, y):
            return clear_of_corridors(x, y, 150.0) and site.in_terrain(x, y, 400)

        near = poisson_scatter(rng, site, TREE_BUDGET_NEAR, r_near, ok_near, (tx0, tx1, ty0, ty1), tries=60000)

        def r_far(x, y):
            dc = site.d_core(x, y)
            if dc <= NEAR_BAND:
                return None
            d = density(x, y)
            if d < 0.22:
                return None
            return 700.0 + 600.0 * (1.0 - d) + dc * 0.03

        far = poisson_scatter(rng, site, TREE_BUDGET_FAR, r_far, lambda x, y: site.in_terrain(x, y, 600),
                              (tx0, tx1, ty0, ty1), tries=40000)
        for band, pts in (("near", near), ("far", far)):
            for (x, y, r) in pts:
                dc = site.d_core(x, y)
                edge_zone = dc < 900.0
                pool = small if (edge_zone and rng.random() < 0.6) or r < 500 else (big if rng.random() < 0.7 else small)
                v = rng.choice(pool)
                t = trees[v]
                # the bigger the crown, the further from the walk line
                if band == "near" and not clear_of_corridors(x, y, t["radius"] * 0.35):
                    v = rng.choice(small)
                    t = trees[v]
                    if not clear_of_corridors(x, y, t["radius"] * 0.3):
                        continue
                sc = rng.uniform(*TREE_SCALE)
                z = site.z(x, y) - 8.0                       # roots into the ground
                if t.get("lo_z", 0.0) < -200.0:
                    z -= t["lo_z"] * sc                      # pivot not at the trunk base
                plan.trees.append({"variant": v, "loc": (x, y, z), "yaw": rng.uniform(0, 360), "scale": sc, "band": band,
                                   "trunk": max(12.0, min(38.0, t["height"] * sc * 0.011))})
                placed.append((x, y))
    else:
        plan.notes.append("no Megaplants trees found: the old trees stay")

    # rocks: clusters off the walk lines
    centres = poisson_scatter(rng, site, ROCK_CLUSTERS, lambda x, y: 900.0 if site.d_core(x, y) < 9000 else None,
                              lambda x, y: clear_of_corridors(x, y, 80.0) and site.in_terrain(x, y, 500),
                              (tx0, tx1, ty0, ty1), tries=8000)
    for (cx, cy, _) in centres:
        for k in range(rng.randint(1, 5)):
            x, y = cx + rng.gauss(0, 160), cy + rng.gauss(0, 160)
            if not clear_of_corridors(x, y, 60.0):
                continue
            m, (s0, s1) = rng.choice(rocks)
            s = rng.uniform(s0, s1) * (1.0 if k == 0 else rng.uniform(0.35, 0.8))
            yaw = rng.uniform(0, 360)
            n = site.normal(x, y)
            roll, pitch = tilt_to_normal(n, yaw)
            roll += rng.uniform(-12, 12)
            pitch += rng.uniform(-12, 12)
            bnd = B(m)
            sc = (s, s * rng.uniform(0.85, 1.15), s * rng.uniform(0.75, 1.1))
            z = site.z(x, y)
            loc = loc_for(bnd, (x, y, z - (bnd[1][2] - bnd[0][2]) * sc[2] * 0.3), (roll, pitch, yaw), sc, (0.5, 0.5, 0.0))
            size = max(bnd[1][i] - bnd[0][i] for i in range(3)) * s
            plan.inst("Rocks" if size > 45.0 else "Pebbles", m, loc, (roll, pitch, yaw), sc, collide=size > 45.0)

    # pebbles + twigs + needle debris along the path edges and under the trees
    pts = walk_poly(site.path, 45.0)
    for (x, y, tx, ty) in pts:
        for _ in range(2):
            side = rng.choice((-1.0, 1.0))
            off = rng.uniform(WALK_CLEAR - 15.0, WALK_CLEAR + 280.0)
            px, py = x - ty * side * off + rng.uniform(-20, 20), y + tx * side * off + rng.uniform(-20, 20)
            if dist_rect(px, py, bx) < 300:
                continue
            kind = rng.random()
            yaw = rng.uniform(0, 360)
            if kind < 0.45:
                m = "SM_Forest_Scatter_Branch_Debris_04"
                s = rng.uniform(1.6, 3.2)
                plan.inst("Twigs", m, (px, py, site.z(px, py) + 0.2), (rng.uniform(-8, 8), rng.uniform(-6, 6), yaw), (s, s, s))
            elif kind < 0.7 and debris.get("twig"):
                m = rng.choice(debris["twig"])
                s = rng.uniform(0.8, 1.2)
                plan.inst("Twigs", m, lying(B(m), (px, py, site.z(px, py)), yaw, s, rng), lie_rot(B(m), yaw, rng), (s, s, s))
            else:
                m = "SM_Forest_Scatter_Rock_Set_01_%s" % rng.choice("ABCDE")
                s = rng.uniform(1.0, 3.0)
                plan.inst("Twigs", m, (px, py, site.z(px, py) + 0.5), (rng.uniform(0, 360), rng.uniform(-20, 20), yaw), (s, s, s))
    for _ in range(TWIGS - len(pts) * 2 if TWIGS > len(pts) * 2 else 0):
        if not placed:
            break
        tx_, ty_ = rng.choice(placed)
        ang, rr = rng.uniform(0, 2 * math.pi), rng.uniform(40, 420)
        px, py = tx_ + math.cos(ang) * rr, ty_ + math.sin(ang) * rr
        if site.d_path(px, py) < WALK_CLEAR - 20 or site.d_road(px, py) < site.d["road_half"]:
            continue
        yaw = rng.uniform(0, 360)
        if debris.get("twig") and rng.random() < 0.6:
            m = rng.choice(debris["twig"])
            s = rng.uniform(0.8, 1.3)
            plan.inst("Twigs", m, lying(B(m), (px, py, site.z(px, py)), yaw, s, rng), lie_rot(B(m), yaw, rng), (s, s, s))
        else:
            s = rng.uniform(2.0, 4.0)
            plan.inst("Twigs", "SM_Forest_Scatter_Branch_Debris_04", (px, py, site.z(px, py) + 0.3), (0.0, 0.0, yaw), (s, s, s))

    # fallen dead branches (ground debris) + snags stuck in the ground
    dead = debris.get("dead") or []
    for i in range(DEAD_BRANCHES + SNAGS if dead else 0):
        if not placed:
            break
        tx_, ty_ = rng.choice(placed)
        ang, rr = rng.uniform(0, 2 * math.pi), rng.uniform(80, 700)
        px, py = tx_ + math.cos(ang) * rr, ty_ + math.sin(ang) * rr
        if not clear_of_corridors(px, py, 40.0 if i < DEAD_BRANCHES else 150.0):
            continue
        m = rng.choice(dead)
        yaw = rng.uniform(0, 360)
        s = rng.uniform(0.8, 1.25)
        if i < DEAD_BRANCHES:
            plan.inst("DeadBranches", m, lying(B(m), (px, py, site.z(px, py)), yaw, s, rng, sink=4.0), lie_rot(B(m), yaw, rng), (s, s, s))
        else:
            rot = snag_rot(B(m), yaw, rng)
            plan.inst("DeadBranches", m, loc_for(B(m), (px, py, site.z(px, py) - 25.0), rot, (s, s, s), base_anchor(B(m))),
                      rot, (s, s, s))

    # ground decals + puddles
    for (x, y, rad, depth) in site.puddles:
        plan.inst("Puddles", "SM_Water_M_01", (x, y, site.z(x, y) + depth * 0.45), (0.0, 0.0, rng.uniform(0, 360)),
                  (rad * 2.45 / 100.0, rad * 2.45 / 100.0, 1.0))
        plan.decal("GroundDecals", rng.choice(["mud_a", "mud_b"]), (x, y, site.z(x, y)), (0.0, -90.0, rng.uniform(0, 360)),
                   (50.0, rad * 3.2, rad * 2.6))
    for (x, y, tx, ty) in walk_poly(site.path, 260.0):
        if rng.random() < 0.5:
            plan.decal("GroundDecals", rng.choice(["mud_a", "mud_b", "dirt_a", "dirt_b"]),
                       (x + rng.uniform(-40, 40), y + rng.uniform(-40, 40), site.z(x, y)),
                       (0.0, -90.0, math.degrees(math.atan2(ty, tx)) + rng.uniform(-30, 30)),
                       (50.0, rng.uniform(220, 380), rng.uniform(160, 260)))
    # rubble + dirt piles along the building's foot
    for k in range(60):
        side = rng.randrange(4)
        x0, x1, y0, y1 = bx
        if side == 0:
            x, y = rng.uniform(x0, x1), y1 + rng.uniform(40, 220)
        elif side == 1:
            x, y = rng.uniform(x0, x1), y0 - rng.uniform(40, 220)
        elif side == 2:
            x, y = x0 - rng.uniform(40, 220), rng.uniform(y0, y1)
        else:
            x, y = x1 + rng.uniform(40, 220), rng.uniform(y0, y1)
        if site.d_path(x, y) < 300 or abs(y - (-900)) < 400 and x > 15000:
            continue
        plan.decal("GroundDecals", rng.choice(["pile", "pile_rubble", "dirt_b", "rock_patch"]), (x, y, GROUND_Z),
                   (0.0, -90.0, rng.uniform(0, 360)), (50.0, rng.uniform(150, 330), rng.uniform(120, 260)))
        if rng.random() < 0.35:
            m = rng.choice(["SM_Ind_Rubble_Debris_Concrete_Pack_01_A", "SM_Ind_Rubble_Debris_Concrete_Pack_01_B",
                            "SM_Ind_Rubble_Debris_Concrete_Pack_01_C", "SM_His_Med_Debris_Piece_Wood_Damaged_02",
                            "SM_Ind_Rubble_Debris_Plank_Wood_Broken_01"])
            yaw = rng.uniform(0, 360)
            plan.inst("Rubble", m, (x, y, GROUND_Z + 1.0), (rng.uniform(-10, 10), rng.uniform(-10, 10), yaw), (1.0, 1.0, 1.0))
    # forest-floor decals under the trees near the play space (breaks the ground up)
    for (x, y) in placed[:220]:
        if rng.random() < 0.35 and site.d_core(x, y) < 3500:
            plan.decal("GroundDecals", rng.choice(["dirt_a", "dirt_b", "pile"]), (x + rng.uniform(-150, 150), y + rng.uniform(-150, 150), site.z(x, y)),
                       (0.0, -90.0, rng.uniform(0, 360)), (60.0, rng.uniform(250, 450), rng.uniform(250, 450)))


def longest_axis(bnd):
    lo, hi = bnd
    size = [hi[i] - lo[i] for i in range(3)]
    return size.index(max(size)), size


def lie_rot(bnd, yaw, rng):
    ax, _ = longest_axis(bnd)
    if ax == 2:
        return (rng.uniform(-15, 15), 90.0 + rng.uniform(-6, 6), yaw)   # pitch 90: local Z lies along -X
    return (rng.uniform(-15, 15), rng.uniform(-5, 5), yaw)


def lying(bnd, target, yaw, s, rng, sink=1.5):
    rot = lie_rot(bnd, yaw, rng)
    lo, hi = world_box(bnd, (0, 0, 0), rot, (s, s, s))
    cx, cy = (lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5
    return (target[0] - cx, target[1] - cy, target[2] - lo[2] - sink)


def snag_rot(bnd, yaw, rng):
    """A dead branch stuck in the ground at 30-60 degrees (pitch tilts X up / Z off vertical; roll tilts Y)."""
    ax, _ = longest_axis(bnd)
    lean = rng.uniform(30, 60)
    if ax == 1:
        return (-lean, 0.0, yaw)
    return (0.0, lean, yaw)


def base_anchor(bnd):
    ax, _ = longest_axis(bnd)
    return (0.0, 0.5, 0.5) if ax == 0 else ((0.5, 0.0, 0.5) if ax == 1 else (0.5, 0.5, 0.0))


def plan_fog(plan, site):
    rng = random.Random(SEED + 61)
    cands = []
    for _ in range(900):
        x, y = rng.uniform(site.xs[0] + 1500, site.xs[-1] - 1500), rng.uniform(-6000, 6500)
        dc = site.d_core(x, y)
        if 600 < dc < 4500:
            around = sum(site.z(x + dx, y + dy) for dx, dy in ((800, 0), (-800, 0), (0, 800), (0, -800))) / 4.0
            cands.append((site.z(x, y) - around, x, y))
    cands.sort()
    chosen = []
    for _, x, y in cands:
        if all(math.hypot(x - a, y - b) > 2500 for a, b in chosen):
            chosen.append((x, y))
        if len(chosen) >= FOG_PATCHES:
            break
    for i, (x, y) in enumerate(chosen):
        plan.fogs.append({"label": "PE_GroundMist_%d" % (i + 1), "loc": (x, y, site.z(x, y) + 60.0),
                          "scale": (rng.uniform(9, 15), rng.uniform(9, 15), 2.5)})


def doors_from(live=None):
    """Exterior openings: the live AHDoor bounds when given (label -> (lo, hi)), else EXT_DOORS."""
    out = []
    for label, axis, line, c, half, top in EXT_DOORS:
        b = (live or {}).get(label)
        if b:
            lo, hi = b
            span = (hi[1] - lo[1]) if axis == "y" else (hi[0] - lo[0])
            half = max(half, min(span * 0.5 + 3.0, half + 40.0))     # the live frame, never a swing arc
            top = max(top, min(hi[2] + 6.0, top + 40.0))
        out.append({"label": label, "axis": axis, "line": line, "c": c, "half": half, "top": top})
    return out


def plan_all(site, bounds_of, trees, rocks, debris, containers, live_doors=None):
    plan = Plan(site, bounds_of)
    doors = doors_from(live_doors)
    runs = plan_facade(plan, doors)
    plan_wall_dressing(plan, runs, doors)
    plan_entrance(plan, doors)
    plan_tunnel_exit(plan, doors, site)
    plan_road(plan, site, containers)
    plan_fence(plan, site)
    if XL is not None:
        plan_yard(plan, site)
    plan_forest(plan, site, trees, rocks, debris)
    plan_fog(plan, site)
    # the forest path west of the old NavMeshBounds_Auto (x > -2750): enemies can follow you back into the trees
    plan.navs.append({"label": "PE_NavBounds_ForestPath", "centre": (-4700.0, -300.0, 150.0), "extent": (2150.0, 1300.0, 450.0)})
    plan.doors = doors
    return plan


# ============================================================================ editor side
def project_dir():
    try:
        return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    except NameError:
        return unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())


def try_set(obj, names, value, quiet=False):
    for name in ([names] if isinstance(names, str) else names):
        try:
            obj.set_editor_property(name, value)
            return True
        except Exception:
            continue
    if not quiet:
        warn("couldn't set %s on %s" % (names, obj.get_name() if hasattr(obj, "get_name") else obj))
    return False


def enum_value(enum_name, *members):
    enum = getattr(unreal, enum_name, None)
    if enum is None:
        return None
    for m in members:
        if hasattr(enum, m):
            return getattr(enum, m)
    return None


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


def set_tags(a, tags):
    cur = list(a.get_editor_property("tags"))
    have = set(str(t) for t in cur)
    for t in tags:
        if t not in have:
            cur.append(unreal.Name(t))
    a.set_editor_property("tags", cur)


def ensure_dir(path):
    eal = unreal.EditorAssetLibrary
    if not eal.does_directory_exist(path):
        eal.make_directory(path)


def asset_exists(path):
    return unreal.EditorAssetLibrary.does_asset_exist(path.split(".")[0])


_LOADED = {}


def load(path):
    if path in _LOADED:
        return _LOADED[path]
    obj = None
    if path and asset_exists(path):
        obj = unreal.EditorAssetLibrary.load_asset(path.split(".")[0])
    _LOADED[path] = obj
    return obj


class EditorKit(object):
    """Mesh lookup: KIT names -> loaded meshes + their real bounds; plus runtime-discovered meshes by path."""

    def __init__(self):
        self.extra = {}       # name -> path (trees, branches, rocks, containers found at runtime)
        self.bounds = {}
        self.missing = set()

    def path(self, name):
        if name in self.extra:
            return self.extra[name]
        if name in KIT:
            return kit_path(name)
        return None

    def mesh(self, name):
        p = self.path(name)
        m = load(p) if p else None
        if m is None:
            self.missing.add(name)
        return m

    def bounds_of(self, name):
        if name in self.bounds:
            return self.bounds[name]
        b = None
        m = self.mesh(name)
        if m is not None:
            try:
                if isinstance(m, unreal.StaticMesh):
                    box = m.get_bounding_box()
                    b = ((box.min.x, box.min.y, box.min.z), (box.max.x, box.max.y, box.max.z))
                else:
                    bb = m.get_bounds()
                    o, e = bb.origin, bb.box_extent
                    b = ((o.x - e.x, o.y - e.y, o.z - e.z), (o.x + e.x, o.y + e.y, o.z + e.z))
            except Exception as exc:
                warn("bounds of %s: %s" % (name, exc))
        if b is None and name in KIT:
            b = (KIT[name][1], KIT[name][2])
        if b is None:
            b = ((-50.0, -50.0, 0.0), (50.0, 50.0, 100.0))
        self.bounds[name] = b
        return b


def ensure_map():
    eal = unreal.EditorAssetLibrary
    editor_sub = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    world = editor_sub.get_editor_world()
    if world is not None and world.get_name() == DST_NAME:
        return world
    if not eal.does_asset_exist(DST_MAP):
        unreal.log_error("%s %s doesn't exist yet - run Tools/build_photoreal_a07_ue59.py (the interior pass) first. "
                         "Nothing was changed." % (TAG, DST_MAP))
        return None
    if not level_sub.load_level(DST_MAP):
        unreal.log_error("%s couldn't open %s" % (TAG, DST_MAP))
        return None
    world = editor_sub.get_editor_world()
    if world is None or world.get_name() != DST_NAME:
        unreal.log_error("%s expected %s to be open" % (TAG, DST_NAME))
        return None
    return world


# ---------------------------------------------------------------- terrain import
def terrain_meshes():
    eal = unreal.EditorAssetLibrary
    if not eal.does_directory_exist(EXT_DIR):
        return []
    out = []
    for p in eal.list_assets(EXT_DIR, recursive=True, include_folder=False):
        p = str(p)
        name = p.split("/")[-1].split(".")[0]
        if "ForestTerrain" in name:
            a = eal.load_asset(p.split(".")[0])
            if isinstance(a, unreal.StaticMesh):
                out.append(a)
    return out


def import_terrain():
    glb = os.path.join(project_dir(), "Assets", "Exterior", "SM_AH_ForestTerrain.glb")
    meshes = terrain_meshes()
    if meshes and not REIMPORT_TERRAIN:
        log("terrain: %d tiles already imported (REIMPORT_TERRAIN = True to re-import)" % len(meshes))
        return meshes
    if not os.path.isfile(glb):
        unreal.log_error("%s %s is missing - run python3 Tools/gen_forest_terrain.py" % (TAG, glb))
        return meshes
    ensure_dir(EXT_DIR)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", glb)
    task.set_editor_property("destination_path", EXT_DIR + "/Terrain")
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    meshes = terrain_meshes()
    log("terrain: imported %d tiles from %s" % (len(meshes), glb))
    sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for m in meshes:
        try:
            ns = m.get_editor_property("nanite_settings")
            try_set(ns, "enabled", True, quiet=True)
            fb = enum_value("NaniteFallbackTarget", "PERCENT_TRIANGLES")
            if fb is not None:
                try_set(ns, "fallback_target", fb, quiet=True)
            try_set(ns, "fallback_percent_triangles", 1.0, quiet=True)
            try_set(ns, ["keep_percent_triangles"], 1.0, quiet=True)
            m.set_editor_property("nanite_settings", ns)
        except Exception as exc:
            warn("nanite on %s: %s" % (m.get_name(), exc))
        try:
            bs = sm_sub.get_lod_build_settings(m, 0)
            try_set(bs, "use_full_precision_u_vs", True)
            try_set(bs, "recompute_normals", False, quiet=True)
            try_set(bs, "recompute_tangents", True, quiet=True)
            sm_sub.set_lod_build_settings(m, 0, bs)
        except Exception as exc:
            warn("build settings on %s: %s" % (m.get_name(), exc))
        try:
            body = m.get_editor_property("body_setup")
            body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            try:
                sm_sub.remove_collisions(m)
            except Exception:
                pass
        except Exception as exc:
            warn("collision on %s: %s" % (m.get_name(), exc))
        unreal.EditorAssetLibrary.save_loaded_asset(m)
    return meshes


# ---------------------------------------------------------------- materials
SUFFIX = {
    "b": "base", "basecolor": "base", "albedo": "base", "diffuse": "base", "d": "base", "color": "base", "c": "base",
    "n": "normal", "normal": "normal", "nrm": "normal",
    "orm": "orm", "ord": "orm", "ordp": "orm", "ard": "orm", "arm": "orm", "r": "rough", "roughness": "rough",
    "h": "height", "height": "height", "displacement": "height", "disp": "height",
}


def texture_set_in(folder):
    """{base, normal, orm, rough, height} textures in a folder, by their suffix."""
    eal = unreal.EditorAssetLibrary
    out = {}
    if not eal.does_directory_exist(folder):
        return None
    for p in eal.list_assets(folder, recursive=False, include_folder=False):
        p = str(p)
        name = p.split("/")[-1].split(".")[0]
        key = SUFFIX.get(name.split("_")[-1].lower())
        if key and key not in out:
            t = eal.load_asset(p.split(".")[0])
            if isinstance(t, unreal.Texture2D):
                out[key] = t
    return out if ("base" in out and "normal" in out) else None


def find_surfaces():
    """Megascans ground surfaces by keyword: {forest, mud, gravel, moss} -> texture set (with its folder)."""
    eal = unreal.EditorAssetLibrary
    folders = set()
    for root in SURFACE_ROOTS:
        if not eal.does_directory_exist(root):
            continue
        for p in eal.list_assets(root, recursive=True, include_folder=False):
            p = str(p).split(".")[0]
            folders.add(p.rsplit("/", 1)[0])
    rules = [
        ("forest", lambda s: ("forest" in s and any(k in s for k in ("floor", "ground", "needle", "litter", "soil"))) or "needle" in s
         or "spruce" in s or "forest_floor" in s),
        ("mud", lambda s: "mud" in s),
        ("gravel", lambda s: "gravel" in s),
        ("moss", lambda s: "moss" in s),
        ("forest_alt", lambda s: any(k in s for k in ("soil", "dirt", "ground", "leaves", "forest"))),
    ]
    found = {}
    for f in sorted(folders):
        s = f.lower()
        if "decal" in s or "imper" in s or "/3d/" in s or "plant" in s or KIT_ROOT.lower() in s:
            continue
        for key, rule in rules:
            if key in found or not rule(s.split("/")[-1] + " " + s):
                continue
            ts = texture_set_in(f)
            if ts:
                ts["folder"] = f
                found[key] = ts
                break
    if "forest" not in found and "forest_alt" in found:
        found["forest"] = found.pop("forest_alt")
    return found


def sampler_for(tex):
    vt = False
    try:
        vt = bool(tex.get_editor_property("virtual_texture_streaming"))
    except Exception:
        pass
    comp = str(tex.get_editor_property("compression_settings")).upper()
    srgb = bool(tex.get_editor_property("srgb"))
    if "NORMAL" in comp:
        kind = "NORMAL"
    elif "MASKS" in comp:
        kind = "MASKS"
    elif "GRAYSCALE" in comp:
        kind = "GRAYSCALE" if srgb else "LINEAR_GRAYSCALE"
    elif "ALPHA" in comp:
        kind = "ALPHA"
    else:
        kind = "COLOR" if srgb else "LINEAR_COLOR"
    name = ("SAMPLERTYPE_VIRTUAL_" if vt else "SAMPLERTYPE_") + kind
    return getattr(unreal.MaterialSamplerType, name, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)


class Graph(object):
    """Small helper over MaterialEditingLibrary."""

    def __init__(self, mat):
        self.mat = mat
        self.mel = unreal.MaterialEditingLibrary
        self.y = 0

    def node(self, cls, x, y, **props):
        e = self.mel.create_material_expression(self.mat, cls, x, y)
        for k, v in props.items():
            try:
                e.set_editor_property(k, v)
            except Exception as exc:
                warn("%s.%s: %s" % (cls.__name__, k, exc))
        return e

    def link(self, a, out, b, inp):
        if not self.mel.connect_material_expressions(a, out, b, inp):
            warn("couldn't connect %s.%s -> %s.%s" % (a.get_name(), out, b.get_name(), inp))

    def scalar(self, name, value, x, y, group="Exterior"):
        return self.node(unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value, group=group)

    def vec(self, name, rgb, x, y, group="Exterior"):
        return self.node(unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name,
                         default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0), group=group)

    def const(self, v, x, y):
        return self.node(unreal.MaterialExpressionConstant, x, y, r=v)

    def op(self, cls, a, b, x, y, a_out="", b_out="", **props):
        e = self.node(cls, x, y, **props)
        self.link(a, a_out, e, "A")
        if b is not None:
            self.link(b, b_out, e, "B")
        return e

    def mul(self, a, b, x, y, a_out="", b_out=""):
        return self.op(unreal.MaterialExpressionMultiply, a, b, x, y, a_out, b_out)

    def add(self, a, b, x, y, a_out="", b_out=""):
        return self.op(unreal.MaterialExpressionAdd, a, b, x, y, a_out, b_out)

    def lerp(self, a, b, alpha, x, y, a_out="", b_out="", alpha_out=""):
        e = self.node(unreal.MaterialExpressionLinearInterpolate, x, y)
        self.link(a, a_out, e, "A")
        self.link(b, b_out, e, "B")
        self.link(alpha, alpha_out, e, "Alpha")
        return e

    def sat(self, a, x, y, a_out=""):
        e = self.node(unreal.MaterialExpressionSaturate, x, y)
        self.link(a, a_out, e, "")
        return e

    def mask(self, a, out, ch, x, y):
        e = self.node(unreal.MaterialExpressionComponentMask, x, y, r=(ch == "r"), g=(ch == "g"), b=(ch == "b"), a=(ch == "a"))
        self.link(a, out, e, "")
        return e

    def tex(self, pname, texture, uvs, x, y):
        s = self.node(unreal.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=pname, texture=texture)
        try_set(s, "sampler_type", sampler_for(texture))
        mode = enum_value("SamplerSourceMode", "SSM_WRAP_WORLD_GROUP_SETTINGS")
        if mode is not None:
            try_set(s, "sampler_source", mode, quiet=True)
        self.link(uvs, "", s, "UVs")
        return s


def new_material(name):
    eal = unreal.EditorAssetLibrary
    path = EXT_DIR + "/" + name
    mat = eal.load_asset(path) if eal.does_asset_exist(path) else None
    if isinstance(mat, unreal.Material):
        unreal.MaterialEditingLibrary.delete_all_material_expressions(mat)
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, EXT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    return mat


def build_ground_material(surf, fallback):
    """M_AH_ForestGround: base / moss (B) / mud (R) / gravel (G) by vertex colour, height-aware, macro variation."""
    mat = new_material("M_AH_ForestGround")
    g = Graph(mat)
    uv0 = g.node(unreal.MaterialExpressionTextureCoordinate, -3200, 0, coordinate_index=0)
    vc = g.node(unreal.MaterialExpressionVertexColor, -3200, 900)
    layers = {}
    defaults = {"Base": (0.5, (1, 1, 1)), "Moss": (0.5, (1, 1, 1)), "Mud": (0.5, (1, 1, 1)), "Gravel": (0.5, (1, 1, 1))}
    if fallback:
        defaults = {"Base": (0.35, (0.52, 0.40, 0.27)), "Moss": (0.35, (0.36, 0.42, 0.22)),
                    "Mud": (0.4, (0.34, 0.27, 0.2)), "Gravel": (0.45, (0.95, 0.93, 0.9))}
    order = [("Base", "forest"), ("Moss", "moss"), ("Mud", "mud"), ("Gravel", "gravel")]
    y = -1600
    for lname, key in order:
        ts = surf.get(key)
        if ts is None:
            continue
        tiling, tint = defaults[lname]
        uv = g.mul(uv0, g.scalar(lname + "Tiling", tiling, -3000, y + 80, lname), -2800, y)
        b = g.tex(lname + "_BaseColor", ts["base"], uv, -2500, y)
        n = g.tex(lname + "_Normal", ts["normal"], uv, -2500, y + 220)
        col = g.mul(b, g.vec(lname + "Tint", tint, -2300, y + 120, lname), -2100, y, a_out="RGB")
        if "orm" in ts:
            orm = g.tex(lname + "_ORM", ts["orm"], uv, -2500, y + 440)
            rough = g.mask(orm, "", "g", -2200, y + 440)
            ao = g.mask(orm, "", "r", -2200, y + 520)
        elif "rough" in ts:
            rt = g.tex(lname + "_Roughness", ts["rough"], uv, -2500, y + 440)
            rough = g.mask(rt, "", "r", -2200, y + 440)
            ao = g.const(1.0, -2200, y + 520)
        else:
            rough = g.scalar(lname + "Roughness", 0.85, -2200, y + 440, lname)
            ao = g.const(1.0, -2200, y + 520)
        if "height" in ts:
            ht = g.tex(lname + "_Height", ts["height"], uv, -2500, y + 600)
            h = g.mask(ht, "", "r", -2200, y + 600)
        else:
            h = g.const(0.5, -2200, y + 600)
        layers[lname] = {"col": col, "n": n, "n_raw": True, "rough": rough, "ao": ao, "h": h, "base_tex": ts["base"], "uv": uv}
        y += 800

    def hblend(base, top, alpha_src, alpha_out, x, y):
        hb = g.scalar("HeightBlend", 0.6, x - 400, y + 100)
        contrast = g.scalar("BlendContrast", 4.0, x - 400, y + 200)
        dh = g.op(unreal.MaterialExpressionSubtract, top["h"], base["h"], x - 300, y)
        t = g.add(alpha_src, g.mul(dh, hb, x - 200, y + 50), x - 100, y, a_out=alpha_out)
        t = g.op(unreal.MaterialExpressionSubtract, t, None, x, y, const_b=0.5)
        t = g.op(unreal.MaterialExpressionMultiply, t, contrast, x + 100, y)
        t = g.op(unreal.MaterialExpressionAdd, t, None, x + 200, y, const_b=0.5)
        t = g.sat(t, x + 300, y)
        # zero mask stays zero (the base never pokes through a fully painted road)
        t = g.mul(t, g.sat(g.op(unreal.MaterialExpressionMultiply, alpha_src, None, x + 300, y + 150, a_out=alpha_out, const_b=4.0),
                           x + 400, y + 150), x + 500, y)
        out = {}
        for k in ("col", "n", "rough", "ao", "h"):
            a_out = "RGB" if (k == "n" and base.get("n_raw")) else ""
            b_out = "RGB" if (k == "n" and top.get("n_raw")) else ""
            out[k] = g.lerp(base[k], top[k], t, x + 700, y + 60 * len(out), a_out=a_out, b_out=b_out)
        out["n_raw"] = False
        return out, t

    cur = layers["Base"]
    x = -1500
    mud_alpha = None
    if "Moss" in layers:
        cur, _ = hblend(cur, layers["Moss"], vc, "B", x, -1200)
    else:
        moss_col = g.mul(cur["col"], g.vec("MossTint", (0.55, 0.75, 0.35), x - 200, -1300), x, -1300)
        cur = dict(cur)
        cur["col"] = g.lerp(cur["col"], moss_col, g.mul(vc, g.scalar("MossAmount", 0.8, x - 200, -1200), x, -1200, a_out="B"),
                            x + 200, -1250)
    x += 1100
    if "Mud" in layers:
        cur, mud_alpha = hblend(cur, layers["Mud"], vc, "R", x, -300)
    else:
        mud_alpha = g.mask(vc, "", "r", x, -300)
    x += 1100
    if "Gravel" in layers:
        cur, _ = hblend(cur, layers["Gravel"], vc, "G", x, 500)

    # wet mud: darker + glossy where R is painted
    wet = g.mul(mud_alpha, g.scalar("Wetness", 0.8, x, 1100), x + 200, 1100)
    col = g.lerp(cur["col"], g.mul(cur["col"], g.scalar("WetDarken", 0.6, x + 200, 1200), x + 400, 1200), wet, x + 600, 1100)
    rough = g.lerp(cur["rough"], g.mul(cur["rough"], g.scalar("WetRoughness", 0.35, x + 200, 1350), x + 400, 1350), wet, x + 600, 1300)

    # macro variation: the base albedo at two much larger scales, as a brightness multiplier
    base = layers["Base"]
    muv1 = g.mul(base["uv"], g.scalar("MacroScaleA", 0.11, x - 300, 1600), x, 1600)
    muv2 = g.mul(base["uv"], g.scalar("MacroScaleB", 0.027, x - 300, 1750), x, 1750)
    m1 = g.tex("Base_BaseColor", base["base_tex"], muv1, x + 200, 1600)
    m2 = g.tex("Base_BaseColor", base["base_tex"], muv2, x + 200, 1800)
    mm = g.mul(g.add(m1, m2, x + 400, 1700, a_out="G", b_out="G"), g.scalar("MacroGain", 2.2, x + 400, 1850), x + 550, 1700)
    one = g.const(1.0, x + 550, 1550)
    macro = g.lerp(one, mm, g.scalar("MacroAmount", 0.4, x + 550, 1900), x + 700, 1700)
    clamp = g.node(unreal.MaterialExpressionClamp, x + 850, 1700, min_default=0.55, max_default=1.45)
    g.link(macro, "", clamp, "")
    macro = clamp
    col = g.mul(col, macro, x + 1000, 1100)
    mel = unreal.MaterialEditingLibrary
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(cur["ao"], "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    flat = g.node(unreal.MaterialExpressionConstant3Vector, x + 600, 600, constant=unreal.LinearColor(0, 0, 1, 1))
    n_out = "RGB" if cur.get("n_raw") else ""
    nrm = g.lerp(flat, cur["n"], g.scalar("NormalStrength", 1.0, x + 600, 700), x + 900, 600, b_out=n_out)
    mel.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)
    set_usages(mat)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def set_usages(mat):
    """Nanite + instancing usage flags up front (else the editor sets them on first use and dirties the asset)."""
    fn = getattr(unreal.MaterialEditingLibrary, "set_material_usage", None)
    if fn is None:
        return
    for name in ("MATUSAGE_NANITE", "MATUSAGE_INSTANCED_STATIC_MESHES", "MATUSAGE_STATIC_LIGHTING"):
        u = enum_value("MaterialUsage", name)
        if u is not None:
            try:
                fn(mat, u)
            except Exception:
                pass


def build_world_material(name, ts, tile, tint=(1, 1, 1), grime=0.6, normal_strength=0.7, rough_scale=1.0):
    """World-projected (3 planes) scanned surface for the facade / roof: no stretching on scaled kit modules."""
    mat = new_material(name)
    g = Graph(mat)
    wp = g.node(unreal.MaterialExpressionWorldPosition, -2400, 0)
    p = g.op(unreal.MaterialExpressionDivide, wp, g.scalar("TileSize", tile, -2400, 150), -2200, 0)
    px, py, pz = g.mask(p, "", "r", -2000, -100), g.mask(p, "", "g", -2000, 0), g.mask(p, "", "b", -2000, 100)
    npz = g.op(unreal.MaterialExpressionMultiply, pz, None, -1850, 100, const_b=-1.0)
    uv_x = g.op(unreal.MaterialExpressionAppendVector, py, npz, -1650, -150)
    uv_y = g.op(unreal.MaterialExpressionAppendVector, px, npz, -1650, 0)
    uv_z = g.op(unreal.MaterialExpressionAppendVector, px, py, -1650, 150)
    nrm_ws = g.node(unreal.MaterialExpressionVertexNormalWS, -2400, 400)
    an = g.node(unreal.MaterialExpressionAbs, -2200, 400)
    g.link(nrm_ws, "", an, "")
    ax = g.node(unreal.MaterialExpressionRound, -1850, 350)
    g.link(g.mask(an, "", "r", -2000, 350), "", ax, "")
    az = g.node(unreal.MaterialExpressionRound, -1850, 450)
    g.link(g.mask(an, "", "b", -2000, 450), "", az, "")
    uv = g.lerp(g.lerp(uv_y, uv_x, ax, -1450, 0), uv_z, az, -1250, 0)
    b = g.tex("BaseColor", ts["base"], uv, -1000, -300)
    n = g.tex("Normal", ts["normal"], uv, -1000, 100)
    macro_uv = g.mul(uv, g.scalar("MacroScale", 0.13, -1250, -500), -1100, -500)
    bm = g.tex("BaseColor", ts["base"], macro_uv, -900, -650)
    mm = g.mul(bm, g.scalar("MacroGain", 3.5, -900, -450), -700, -600, a_out="G")
    macro = g.lerp(g.const(1.0, -700, -700), mm, g.scalar("MacroAmount", 0.4, -700, -450), -550, -600)
    col = g.mul(b, macro, -400, -350, a_out="RGB")
    wz = g.mask(wp, "", "b", -1000, 800)
    gz = g.sat(g.op(unreal.MaterialExpressionDivide, wz, g.scalar("GrimeHeight", 90.0, -1000, 900), -800, 800), -650, 800)
    galpha = g.op(unreal.MaterialExpressionMax, gz, az, -500, 800)
    dark = g.mul(col, g.scalar("GrimeDarken", grime, -500, 650), -350, 650)
    col = g.lerp(dark, col, galpha, -250, -100)
    col = g.mul(col, g.vec("Tint", tint, -250, -300), -100, -200)
    mel = unreal.MaterialEditingLibrary
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    if "orm" in ts:
        orm = g.tex("ORM", ts["orm"], uv, -1000, 450)
        rough = g.mul(orm, g.scalar("RoughnessScale", rough_scale, -700, 550), -400, 450, a_out="G")
        mel.connect_material_property(orm, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    else:
        rough = g.scalar("Roughness", 0.85, -400, 450)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    flat = g.node(unreal.MaterialExpressionConstant3Vector, -700, 200, constant=unreal.LinearColor(0, 0, 1, 1))
    nmix = g.lerp(flat, n, g.scalar("NormalStrength", normal_strength, -700, 300), -400, 150, b_out="RGB")
    mel.connect_material_property(nmix, "", unreal.MaterialProperty.MP_NORMAL)
    set_usages(mat)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def build_materials():
    ensure_dir(EXT_DIR)
    surf = find_surfaces()
    fallback = "forest" not in surf
    kit_dirty = texture_set_in(_SURF + "Ind_Unf_Floor_Concrete_Dirty_02")
    kit_conc16 = texture_set_in(_SURF + "Ind_Floor_Concrete_16")
    if fallback:
        warn("NO Megascans forest-floor surface found under %s - the ground uses the Derelict kit's concrete scans "
             "tinted to soil, plus Nature decals. Add Megascans surfaces (forest floor / mud / gravel) through Fab and "
             "re-run this script: it picks them up by name." % ", ".join(SURFACE_ROOTS))
        if kit_dirty:
            surf["forest"] = kit_dirty
            surf.setdefault("mud", kit_dirty)
        if kit_conc16:
            surf.setdefault("gravel", kit_conc16)
    for k in ("forest", "mud", "gravel", "moss"):
        if k in surf:
            log("ground layer %-6s <- %s" % (k, surf[k].get("folder", "the kit")))
    ground = None
    if "forest" in surf:
        try:
            m = build_ground_material(surf, fallback)
            ground = make_instance("MI_AH_ForestGround", m)
        except Exception as exc:
            unreal.log_error("%s ground material failed: %s" % (TAG, exc))
    if ground is None:
        ground = load("/Game/ForestResearch/Materials/M_FR_ForestSoil")
        warn("ground material: using the old M_FR_ForestSoil")
    _LOADED[MATS["ground"]] = ground
    sets = {
        "ext_concrete": (texture_set_in(_SURF + "Ind_Unf_Wall_Concrete_Fresh_01"), "M_AH_ExtConcrete", 300.0, (0.82, 0.8, 0.76)),
        "ext_plaster": (texture_set_in(_SURF + "Urb_Wall_Plaster_Old_09") or texture_set_in(_SURF + "Urb_Wall_Plaster_Old_13"),
                        "M_AH_ExtPlaster", 260.0, (0.78, 0.77, 0.72)),
        "ext_roof": (kit_dirty, "M_AH_ExtRoof", 400.0, (0.7, 0.7, 0.7)),
    }
    for key, (ts, name, tile, tint) in sets.items():
        m = None
        if ts:
            try:
                m = build_world_material(name, ts, tile, tint)
            except Exception as exc:
                warn("%s failed: %s" % (name, exc))
        if m is None:
            m = load("/Game/ForestResearch/Rugged/MI_AH_RuggedWall")
            warn("%s: textures missing, using MI_AH_RuggedWall" % name)
        _LOADED[MATS[key]] = m
    return surf, fallback


def make_instance(name, parent):
    eal = unreal.EditorAssetLibrary
    path = EXT_DIR + "/" + name
    mi = eal.load_asset(path) if eal.does_asset_exist(path) else None
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, EXT_DIR, unreal.MaterialInstanceConstant,
                                                                     unreal.MaterialInstanceConstantFactoryNew())
    unreal.MaterialEditingLibrary.set_material_instance_parent(mi, parent)
    unreal.MaterialEditingLibrary.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


# ---------------------------------------------------------------- asset discovery
def list_under(roots, recursive=True):
    eal = unreal.EditorAssetLibrary
    out = []
    for r in roots:
        if eal.does_directory_exist(r):
            out += [str(p).split(".")[0] for p in eal.list_assets(r, recursive=recursive, include_folder=False)]
    return out


def find_trees(kit):
    """Megaplants trees: Tree_<Species>_NN_<Letter> assets (Skeletal or Static mesh)."""
    import re
    pat = re.compile(r"^Tree_.+_\d\d_[A-Z]$")
    trees = []
    for p in list_under(TREE_ROOTS):
        name = p.split("/")[-1]
        if not pat.match(name):
            continue
        a = unreal.EditorAssetLibrary.load_asset(p)
        if isinstance(a, unreal.SkeletalMesh):
            cls = "skeletal"
        elif isinstance(a, unreal.StaticMesh):
            cls = "static"
        else:
            continue
        kit.extra[name] = p + "." + name
        lo, hi = kit.bounds_of(name)
        h = hi[2] - lo[2]
        r = max(hi[0] - lo[0], hi[1] - lo[1]) * 0.5
        trees.append({"name": name, "path": p, "cls": cls, "height": h, "radius": r, "asset": a, "lo_z": lo[2]})
        log("tree %s: %s, %.1f m tall, crown radius %.1f m" % (name, a.get_class().get_name(), h / 100.0, r / 100.0))
    trees.sort(key=lambda t: t["name"])
    return trees


def find_debris(kit):
    """Megaplants static branch / twig meshes for ground debris (skeletal SKM_ parts are skipped)."""
    out = {"dead": [], "twig": []}
    for p in list_under(TREE_ROOTS):
        name = p.split("/")[-1]
        low = name.lower()
        if name.startswith(("SK_", "SKM_")) or "/instances/" not in p.lower():
            continue
        kind = None
        if low.startswith("branch_") and "dead" in low:
            kind = "dead"
        elif low.startswith("twig_") and "dead" in low:
            kind = "twig"
        if kind is None:
            continue
        a = unreal.EditorAssetLibrary.load_asset(p)
        if not isinstance(a, unreal.StaticMesh):
            continue
        kit.extra[name] = p + "." + name
        out[kind].append(name)
    log("debris: %d dead branches, %d dead twigs from Megaplants" % (len(out["dead"]), len(out["twig"])))
    return out


def find_megascans_meshes(kit, words, min_size, max_n=6):
    found = []
    for p in list_under(SURFACE_ROOTS):
        name = p.split("/")[-1]
        low = p.lower()
        if not name.startswith(("SM_", "S_")) and "/3d/" not in low:
            continue
        if not any(w in name.lower() for w in words) or "decal" in low:
            continue
        a = unreal.EditorAssetLibrary.load_asset(p)
        if not isinstance(a, unreal.StaticMesh):
            continue
        kit.extra[name] = p + "." + name
        lo, hi = kit.bounds_of(name)
        if max(hi[i] - lo[i] for i in range(3)) >= min_size:
            found.append(name)
        if len(found) >= max_n:
            break
    return found


def find_wind_provider():
    """An existing DynamicWindData asset, else a new one in /Game/AnomalyHunter/Exterior."""
    cls = getattr(unreal, "DynamicWindData", None)
    if cls is None:
        warn("the Dynamic Wind plugin isn't loaded (no unreal.DynamicWindData): trees will stand still")
        return None
    try:
        reg = unreal.AssetRegistryHelpers.get_asset_registry()
        assets = reg.get_assets_by_class(unreal.TopLevelAssetPath("/Script/DynamicWind", "DynamicWindData"), True)
        for ad in assets:
            a = ad.get_asset()
            if a is not None:
                log("wind: using %s" % a.get_path_name())
                return a
    except Exception as exc:
        warn("asset registry lookup for DynamicWindData: %s" % exc)
    path = EXT_DIR + "/DW_AH_ForestWind"
    if asset_exists(path):
        return load(path)
    factory = getattr(unreal, "DynamicWindDataFactory", None)
    try:
        a = unreal.AssetToolsHelpers.get_asset_tools().create_asset("DW_AH_ForestWind", EXT_DIR, cls,
                                                                    factory() if factory else None)
        if a is not None:
            unreal.EditorAssetLibrary.save_loaded_asset(a)
            log("wind: created %s (DynamicWindData transform provider)" % path)
        return a
    except Exception as exc:
        warn("couldn't create a DynamicWindData asset: %s" % exc)
        return None


# ---------------------------------------------------------------- spawning
def folder_of(group):
    return unreal.Name("%s/%s" % (ROOT_FOLDER, group))


def spawn_mesh_actor(actors_sub, kit, p):
    mesh = kit.mesh(p["mesh"])
    if mesh is None:
        return None
    rot = unreal.Rotator(roll=p["rot"][0], pitch=p["rot"][1], yaw=p["rot"][2])
    a = actors_sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*p["loc"]), rot)
    if a is None:
        return None
    comp = a.static_mesh_component
    comp.set_static_mesh(mesh)
    for i, key in enumerate(p["mats"]):
        m = load(MATS.get(key, key))
        if m is not None:
            try:
                n = comp.get_num_materials()
            except Exception:
                n = len(p["mats"])
            if i < n:
                comp.set_material(i, m)
    if not p["collide"]:
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        try_set(comp, "can_ever_affect_navigation", False, quiet=True)
    a.set_actor_scale3d(unreal.Vector(*p["scale"]))
    a.set_actor_label(p["label"])
    a.set_folder_path(folder_of(p["group"]))
    set_tags(a, [PR_TAG, EXT_TAG, "PE_" + p["group"]] + p["tags"])
    return a


def add_component(actor, cls, name):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = sds.k2_gather_subobject_data_for_instance(actor)
    params = unreal.AddNewSubobjectParams(parent_handle=handles[0], new_class=cls)
    handle, fail = sds.add_new_subobject(params)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    if not lib.is_handle_valid(handle):
        warn("couldn't add %s to %s: %s" % (cls.__name__, label_of(actor), fail))
        return None
    try:
        sds.rename_subobject(handle, unreal.Text(name))
    except Exception:
        pass
    data = lib.get_data(handle)
    obj = None
    for getter in ("get_associated_object", "get_object"):
        fn = getattr(lib, getter, None)
        if fn is not None:
            try:
                obj = fn(data)
                if obj is not None:
                    break
            except Exception:
                continue
    return obj


def host_actor(actors_sub, label, group):
    a = actors_sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
    a.set_actor_label(label)
    a.set_folder_path(folder_of(group))
    set_tags(a, [PR_TAG, EXT_TAG, "PE_" + group])
    return a


def xform(loc, rot, scale):
    return unreal.Transform(location=unreal.Vector(*loc), rotation=unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]),
                            scale=unreal.Vector(*scale))


def spawn_ism_groups(actors_sub, kit, plan):
    total = 0
    for group, g in sorted(plan.ism.items()):
        host = host_actor(actors_sub, "PE_%s_Instances" % group, group)
        for i, (mesh_name, items) in enumerate(sorted(g["meshes"].items())):
            mesh = kit.mesh(mesh_name)
            if mesh is None:
                continue
            comp = add_component(host, unreal.InstancedStaticMeshComponent, "%s_%d" % (mesh_name[:40], i))
            if comp is None:
                continue
            comp.set_static_mesh(mesh)
            if not g["collide"]:
                comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                try_set(comp, "can_ever_affect_navigation", False, quiet=True)
            if mesh_name == "SM_Water_M_01" or "Twigs" in group or "Branch_Debris" in mesh_name:
                try_set(comp, "cast_shadow", mesh_name != "SM_Water_M_01", quiet=True)
            for (loc, rot, sc) in items:
                comp.add_instance(xform(loc, rot, sc), True)
            total += len(items)
    return total


def spawn_trees(actors_sub, kit, plan, trees, wind):
    if not plan.trees:
        return 0
    host = host_actor(actors_sub, "PE_Forest_Trees", "Forest")
    comps = {}
    n = 0
    for t in plan.trees:
        tv = trees[t["variant"]]
        key = (t["variant"], t["band"])
        comp = comps.get(key)
        if comp is None:
            if tv["cls"] == "skeletal":
                comp = add_component(host, unreal.InstancedSkinnedMeshComponent, "%s_%s" % (tv["name"], t["band"]))
                if comp is not None:
                    if hasattr(comp, "set_skinned_asset_and_update"):
                        comp.set_skinned_asset_and_update(tv["asset"], True)
                    else:
                        comp.set_editor_property("skinned_asset", tv["asset"])
                    if wind is not None:
                        comp.set_transform_provider(wind)
                    if t["band"] == "far":
                        comp.set_animation_min_screen_size(FAR_ANIM_MIN_SCREEN)
                    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            else:
                comp = add_component(host, unreal.HierarchicalInstancedStaticMeshComponent, "%s_%s" % (tv["name"], t["band"]))
                if comp is not None:
                    comp.set_static_mesh(tv["asset"])
                    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            comps[key] = comp
        if comp is None:
            continue
        s = t["scale"]
        tr = xform(t["loc"], (0.0, 0.0, t["yaw"]), (s, s, s))
        if tv["cls"] == "skeletal":
            comp.add_instance(tr, 0, True)
        else:
            comp.add_instance(tr, True)
        n += 1
    # trunk colliders (near band): hidden cylinders, block the player + carve the NavMesh
    cyl = kit.mesh("Cylinder")
    if cyl is not None:
        col = add_component(host, unreal.InstancedStaticMeshComponent, "TrunkColliders")
        if col is not None:
            col.set_static_mesh(cyl)
            col.set_visibility(False)
            try_set(col, "hidden_in_game", True, quiet=True)
            try_set(col, "cast_shadow", False, quiet=True)
            for t in plan.trees:
                if t["band"] != "near":
                    continue
                d = t["trunk"] * 2.0 / 100.0
                x, y, z = t["loc"]
                col.add_instance(xform((x, y, z + 210.0), (0, 0, 0), (d, d, 4.2)), True)
    return n


def spawn_decals(actors_sub, plan):
    n = 0
    for d in plan.decals:
        mat = load(DECALS.get(d["mat"], d["mat"]))
        if mat is None:
            continue
        a = actors_sub.spawn_actor_from_class(unreal.DecalActor, unreal.Vector(*d["loc"]),
                                              unreal.Rotator(roll=d["rot"][0], pitch=d["rot"][1], yaw=d["rot"][2]))
        if a is None:
            continue
        comp = a.get_component_by_class(unreal.DecalComponent)
        comp.set_decal_material(mat)
        # DecalSize is the half extent of the projection box; the plan stores full sizes
        try_set(comp, "decal_size", unreal.Vector(d["size"][0] * 0.5, d["size"][1] * 0.5, d["size"][2] * 0.5))
        a.set_actor_label(d["label"])
        a.set_folder_path(folder_of(d["group"]))
        set_tags(a, [PR_TAG, EXT_TAG, "PE_" + d["group"]])
        n += 1
    return n


def spawn_lights(actors_sub, plan, level):
    n = 0
    for L in plan.lights:
        a = level.get(L.get("adopt", "")) if L.get("adopt") else None
        if a is not None:
            a.set_actor_location(unreal.Vector(*L["loc"]), False, False)
            set_tags(a, L["tags"])
            log("moved %s into the entrance bulkhead" % L["adopt"])
        else:
            a = actors_sub.spawn_actor_from_class(unreal.PointLight, unreal.Vector(*L["loc"]), unreal.Rotator(roll=0, pitch=0, yaw=0))
            if a is None:
                continue
            a.set_actor_label(L["label"])
            a.set_folder_path(folder_of("Lights"))
            set_tags(a, [PR_TAG, EXT_TAG, "PE_Lights"] + L["tags"])
        comp = a.get_component_by_class(unreal.PointLightComponent)
        if comp is not None:
            lumens = enum_value("LightUnits", "LUMENS")
            if lumens is not None:
                try_set(comp, "intensity_units", lumens, quiet=True)
            comp.set_intensity(L["lumens"])
            comp.set_light_color(unreal.LinearColor(L["colour"][0], L["colour"][1], L["colour"][2], 1.0))
            comp.set_attenuation_radius(L["radius"])
            try_set(comp, "source_radius", 3.0, quiet=True)
            try:
                comp.set_mobility(unreal.ComponentMobility.MOVABLE)
            except Exception:
                pass
        n += 1
    return n


def spawn_fog(actors_sub, plan):
    cls = getattr(unreal, "LocalFogVolume", None)
    if cls is None:
        warn("no LocalFogVolume class: skipping ground mist")
        return 0
    n = 0
    for f in plan.fogs:
        a = actors_sub.spawn_actor_from_class(cls, unreal.Vector(*f["loc"]), unreal.Rotator(roll=0, pitch=0, yaw=0))
        if a is None:
            continue
        a.set_actor_scale3d(unreal.Vector(*f["scale"]))
        comp = a.get_component_by_class(getattr(unreal, "LocalFogVolumeComponent", unreal.ActorComponent))
        if comp is not None:
            try_set(comp, "radial_fog_extinction", 0.25, quiet=True)
            try_set(comp, "height_fog_extinction", 1.2, quiet=True)
            try_set(comp, "height_fog_falloff", 1200.0, quiet=True)
            try_set(comp, "height_fog_offset", -40.0, quiet=True)
            try_set(comp, "fog_albedo", unreal.LinearColor(0.75, 0.78, 0.8, 1.0), quiet=True)
            try_set(comp, "fog_phase_g", 0.6, quiet=True)
        a.set_actor_label(f["label"])
        a.set_folder_path(folder_of("Atmosphere"))
        set_tags(a, [PR_TAG, EXT_TAG, "PE_Atmosphere"])
        n += 1
    return n


def spawn_navs(actors_sub, plan):
    for nv in plan.navs:
        a = actors_sub.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector(*nv["centre"]),
                                              unreal.Rotator(roll=0, pitch=0, yaw=0))
        if a is None:
            continue
        e = nv["extent"]
        a.set_actor_scale3d(unreal.Vector(e[0] / 100.0, e[1] / 100.0, e[2] / 100.0))
        a.set_actor_label(nv["label"])
        a.set_folder_path(folder_of("Navigation"))
        set_tags(a, [PR_TAG, EXT_TAG])


def ground_refiner(world, terrain_actors, site):
    """z(x, y) by a line trace against the terrain (only), checked against the height grid."""
    if not USE_TRACE or not terrain_actors:
        return None
    channel = enum_value("TraceTypeQuery", "TRACE_TYPE_QUERY1")
    terrain_set = set(terrain_actors)

    def hit_z(x, y):
        try:
            hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 6000.0), unreal.Vector(x, y, -3000.0),
                                                         channel, True, [], unreal.DrawDebugTrace.NONE, True)
        except Exception:
            return None
        if hit is None:
            return None
        try:
            t = hit.to_tuple()
        except Exception:
            return None
        vecs = [v for v in t if isinstance(v, unreal.Vector)]
        actors = [v for v in t if isinstance(v, unreal.Actor)]
        if len(vecs) < 2 or (actors and actors[0] not in terrain_set):
            return None
        return vecs[1].z
    probe = hit_z(*site.player_start[:2])
    if probe is None:
        warn("terrain trace failed (collision not cooked yet?): using the height grid")
        return None
    return hit_z


def delete_ours(actors_sub):
    gone = 0
    for a in list(actors_sub.get_all_level_actors()):
        if EXT_TAG in tags_of(a):
            actors_sub.destroy_actor(a)
            gone += 1
    return gone


def is_basic_shape_actor(a):
    if a.get_class().get_name() != "StaticMeshActor":
        return False
    try:
        comps = a.get_components_by_class(unreal.StaticMeshComponent)
    except Exception:
        comps = [a.static_mesh_component]
    paths = []
    for c in comps:
        m = c.get_editor_property("static_mesh")
        paths.append(m.get_path_name() if m else "")
    return bool(paths) and all(p.startswith("/Engine/BasicShapes/") for p in paths)


def clear_old_outdoors(actors_sub, keep_trees):
    deleted, switched = 0, 0
    for a in list(actors_sub.get_all_level_actors()):
        tags = tags_of(a)
        if PR_TAG in tags:
            continue
        label = label_of(a)
        origin, extent = a.get_actor_bounds(False)
        outdoor = origin.x < -50.0 or origin.x > 15330.0
        if not outdoor:
            continue
        if is_basic_shape_actor(a):
            if keep_trees and (label.startswith("FR_Tree_") or label.startswith("FR_Rock_")):
                continue
            actors_sub.destroy_actor(a)
            deleted += 1
        elif label.startswith("FR_ForestPathLight_"):
            comp = a.get_component_by_class(unreal.LightComponent)
            if comp is not None:
                comp.set_visibility(False)
            set_tags(a, [OFF_TAG])
            switched += 1
    return deleted, switched


def live_door_bounds(level):
    out = {}
    for label, *_ in EXT_DOORS:
        a = level.get(label)
        if a is None:
            continue
        o, e = a.get_actor_bounds(False)
        out[label] = ((o.x - e.x, o.y - e.y, o.z - e.z), (o.x + e.x, o.y + e.y, o.z + e.z))
    return out


def main():
    world = ensure_map()
    if world is None:
        return None
    root = project_dir()
    site_json = os.path.join(root, "Assets", "Exterior", "forest_site.json")
    heights = os.path.join(root, "Assets", "Exterior", "SM_AH_ForestTerrain_heights.bin")
    if not (os.path.isfile(site_json) and os.path.isfile(heights)):
        unreal.log_error("%s Assets/Exterior/forest_site.json + heights are missing - run python3 Tools/gen_forest_terrain.py" % TAG)
        return None
    site = Site(site_json, heights)
    actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    kit = EditorKit()

    with unreal.ScopedSlowTask(10, "Photoreal exterior") as task:
        task.make_dialog(True)
        task.enter_progress_frame(1, "terrain")
        tiles = import_terrain()
        if not tiles:
            unreal.log_error("%s no terrain tiles - stopping before anything in the level changes" % TAG)
            return None
        task.enter_progress_frame(1, "materials")
        surf, fallback = build_materials()

        task.enter_progress_frame(1, "assets")
        trees = find_trees(kit)
        debris = find_debris(kit)
        rock_meshes = find_megascans_meshes(kit, ("rock", "boulder", "stone", "cliff"), 40.0)
        rocks = [(m, (0.6, 1.4)) for m in rock_meshes] or [("SM_Forest_Scatter_Rock_Set_01_%s" % c, (4.0, 11.0)) for c in "ABCDE"]
        if not rock_meshes:
            log("rocks: no Megascans rocks found, using the kit's scanned forest rocks scaled up")
        containers = [m for m in find_megascans_meshes(kit, ("container", "shipping"), 400.0, 3)]
        if not containers:
            log("no shipping container mesh in the project: the road gets tarp-covered supply drops instead")
        wind = find_wind_provider() if any(t["cls"] == "skeletal" for t in trees) else None
        for t in trees:
            if t["cls"] == "skeletal":
                try:
                    if t["asset"].get_asset_user_data_of_class(unreal.DynamicWindSkeletalData) is None:
                        warn("%s has no DynamicWindSkeletalData: it won't move in the wind" % t["name"])
                except Exception:
                    pass

        task.enter_progress_frame(1, "clearing the old outdoors")
        gone = delete_ours(actors_sub)
        level = dict((label_of(a), a) for a in actors_sub.get_all_level_actors())
        deleted, switched = clear_old_outdoors(actors_sub, keep_trees=not trees)
        log("removed %d of our old actors, %d old outdoor BasicShapes; %d old path lights switched off" % (gone, deleted, switched))

        task.enter_progress_frame(1, "terrain actors")
        ground_mat = load(MATS["ground"])
        terrain_actors = []
        for m in tiles:
            a = actors_sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
            a.static_mesh_component.set_static_mesh(m)
            if ground_mat is not None:
                a.static_mesh_component.set_material(0, ground_mat)
            a.set_actor_label("PE_Terrain_" + m.get_name().replace("SM_AH_ForestTerrain_", ""))
            a.set_folder_path(folder_of("Terrain"))
            set_tags(a, [PR_TAG, EXT_TAG, "PE_Terrain"])
            terrain_actors.append(a)

        task.enter_progress_frame(1, "layout")
        refine = ground_refiner(world, terrain_actors, site)
        if refine is not None:
            grid_z = site.z

            def traced_z(x, y):
                zg = grid_z(x, y)
                zt = refine(x, y)
                return zt if zt is not None and abs(zt - zg) < 40.0 else zg
            site.z = traced_z
            log("scatter snaps to the terrain by line trace")
        plan = plan_all(site, kit.bounds_of, trees, rocks, debris, containers, live_door_bounds(level))

        task.enter_progress_frame(1, "building + props")
        spawned = 0
        for p in plan.pieces:
            if task.should_cancel():
                warn("cancelled - run again to rebuild")
                return plan
            if spawn_mesh_actor(actors_sub, kit, p) is not None:
                spawned += 1
        task.enter_progress_frame(1, "instances + forest")
        inst = spawn_ism_groups(actors_sub, kit, plan)
        ntrees = spawn_trees(actors_sub, kit, plan, trees, wind)
        task.enter_progress_frame(1, "decals, lights, mist")
        ndec = spawn_decals(actors_sub, plan)
        nl = spawn_lights(actors_sub, plan, level)
        nf = spawn_fog(actors_sub, plan)
        spawn_navs(actors_sub, plan)
        task.enter_progress_frame(1, "navigation")
        unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")

    if kit.missing:
        warn("missing meshes (skipped): %s" % ", ".join(sorted(kit.missing)))
    for note in plan.notes:
        warn(note)
    log("done: %d terrain tiles, %d building/prop actors, %d instances, %d trees (%d near, %d far), %d decals, %d lights, "
        "%d mist volumes. Ground: %s." % (len(tiles), spawned, inst, ntrees,
                                          sum(1 for t in plan.trees if t["band"] == "near"),
                                          sum(1 for t in plan.trees if t["band"] == "far"), ndec, nl, nf,
                                          "Megascans" if not fallback else "kit FALLBACK (add Megascans surfaces, re-run)"))
    log("not saved: run py Tools/setup_realistic_lighting_ue59.py, press P (NavMesh), PIE, then Ctrl+S")
    return plan


if __name__ == "__main__":
    main()
