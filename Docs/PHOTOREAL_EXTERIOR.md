# Photoreal exterior (AH_A07_Photoreal: the forest, the ground, the building's outside)

Agent "exterior", Dec 2026. Everything outside the walls of `/Game/Maps/AH_A07_Photoreal`; the inside is the
interior pass (Docs/PHOTOREAL_MAP.md), the lights/sky/exposure are the render rig (Docs/RENDERING_PHOTOREAL.md).
Nothing here has run in Unreal yet: the layout has been dry-run outside the editor (picture below), the editor
script against a mock `unreal` module. Send screenshots + the Output Log (`[PhotoExt]` lines).

![plan](Preview/photoreal_exterior_plan.png)

## Run order

1. (once, here) `python3 Tools/gen_forest_terrain.py` - already done, the outputs are committed in `Assets/Exterior/`.
2. In the editor, after the interior scripts:
   1. `py Tools/build_photoreal_a07_ue59.py` (creates AH_A07_Photoreal) and `py Tools/dress_photoreal_a07_ue59.py`
   2. **`py Tools/build_photoreal_exterior_ue59.py`** - aborts, changing nothing, if AH_A07_Photoreal doesn't exist yet
   3. `py Tools/setup_realistic_lighting_ue59.py` (converts the new lights to lumens / colour temperature)
3. Look around, press **P** (green NavMesh on the path, the yard and the exit clearing), PIE, then
   **File > Save All** (the level is not saved by the script; the material usage flags may dirty the materials).

Re-run step 2.2 any time: it deletes only actors tagged `AH_Photoreal_Exterior` and rebuilds (same seed, same
result). Add Megascans surfaces / rocks / more Megaplants through Fab and re-run: they are picked up by name.
After re-running the generator, set `REIMPORT_TERRAIN = True` once.

## What it builds

| Group (Outliner `Photoreal/Exterior/...`) | What |
|---|---|
| Terrain | 30 `PE_Terrain_*` tiles of SM_AH_ForestTerrain (300 x 300 m, Nanite, complex-as-simple collision, full-precision UVs, full-detail fallback) with MI_AH_ForestGround |
| Facade | kit walls 30 cm outside the interior's wall line, pilasters every other joint, corner pillars, boarded windows (rusty sheet / planks) on the admin block, openings with jambs + soffit + header at the entrance and the tunnel exit |
| Roof | SM_Floor_01 slabs on every room at its own height (384 / 768), parapet to 1 m above the slab, coping, clutter (rubble, vents, tarps, pallets, puddles) |
| FacadeProps / Downpipes / FacadeDecals | downpipes + drain covers every ~18 m, cable runs (A-07), electrical boxes / cabinets / hatches / wall vents, leak streaks, dirt band at the foot, plaster patches, two tags |
| Lights | ~20 dead caged bulkheads; one working over the entrance (FR_EntranceWarmLight moved into it, else PE_Light_Entrance_Bulkhead, `RENDER_Class_incandescent`) |
| Entrance | rusty steel canopy (beam posts, sheet roof falling away from the wall) |
| ExitClearing | 2 x 3 kit concrete pad (replaces A07_ExitPad), sheet hood over the exit, 4 red flares (`RENDER_Class_emergency` + `AH_FlickerLight`), supplies + debris, NavMesh bounds |
| Road | tarp-covered supply drops on pallets (no shipping container exists in the project; a Megascans mesh named *container* / *shipping* > 4 m is used instead when there is one), asphalt remnants, gravel heaps, a road cover |
| Fence | chain-link (kit SM_Cage_01 panels, wooden posts) along the yard's west + north sides, 10 % missing / 6 % fallen / 8 % leaning panels, gaps for the path and the road |
| Forest | PE_Forest_Trees: Megaplants Norway Spruce A-D (below), hidden trunk colliders |
| Rocks / Pebbles / Twigs / DeadBranches / Rubble / Gravel / Puddles / GroundDecals | scatter (below) |
| Atmosphere | 9 Local Fog Volumes (ground mist) in the hollows 6-45 m from the play space |
| Navigation | NavMeshBoundsVolumes over the forest path west of x -2750 and over the exit clearing |

Deleted in THIS map only: every StaticMeshActor made only of `/Engine/BasicShapes` whose bounds centre is
x < -50 or x > 15330 (soil box, sphere trees, rocks, fence, path posts, canopy, walkway, exit pad). The three
`FR_ForestPathLight_*` point lights are switched off (tag `AH_Photoreal_Exterior_Off`), not deleted. If no
Megaplants trees are found the old FR_Tree_* / FR_Rock_* shapes are kept.

## The terrain (Tools/gen_forest_terrain.py)

- x -8100..21900, y -15000..15000 cm (+Y is north in this project). 50 cm vertices over the whole play band
  (y -8200..9600), 1 m then 2 m further out: 263k vertices, 524k triangles, 16 MB `.glb`.
- glTF, not OBJ/FBX: UE 5.9's Interchange OBJ translator drops vertex colours (InterchangeOBJTranslator.cpp,
  `SetCustomHasVertexColor(false)`); Interchange glTF keeps COLOR_0. glTF (x, y, z) m -> UE (x, z, y) * 100
  (GLTFCore ConversionUtilities.h), so the file stores UE (X, Y, Z) as (X, Z, Y) / 100. Validated with Khronos
  gltf-validator (0 errors).
- Shape: fractal noise +-1.5 m in the forest (+-0.5 m near the play space), ridged hills rising 15-32 m from
  ~45 m out (the horizon is forest on a ridge), the pad at **z -2** under x -100..15400, y -2100..2100 + 6 m
  (2 cm under the kit floor top: no z-fighting in the doorways), a path from x -6400 through the PlayerStart to
  the door sunk 12 cm into the ground, a crowned 4.5 m gravel road with ditches round the north side and the east
  end to the clearing, a spur to the entrance forecourt, the flat clearing at (16750, -900), 32 puddle dips
  (each checked: the water at bottom + 0.45 depth stays inside 1.25 x its radius, so no plane edge shows).
- Ground under the PlayerStart (-1650, 0, 102): z -2.0, the start is unchanged.
- **Vertex colour = blend mask: R mud** (hollows, the path, the ditches, the clearing, puddles), **G gravel** (road,
  apron round the building, clearing), **B moss** (forest-floor patches). UVs: u = (x - 6900) / 100, v = y / 100
  (1 UV = 1 m).
- `Assets/Exterior/SM_AH_ForestTerrain_heights.bin` + `forest_site.json` (grid axes, layout, puddles): the editor
  script and the plan script sample the same heights (bilinear), and the editor also line-traces the terrain
  when its collision is ready (`USE_TRACE`).

## Ground material (M_AH_ForestGround / MI_AH_ForestGround)

Layers found by folder name under `/Game/Fab`, `/Game/Megascans`, `/Game/Quixel`: Base = forest floor
(`forest` + floor/ground/needle/litter/soil, or needle/spruce), Moss, Mud, Gravel (each needs a `_B` + `_N`
texture; `_ORM`, `_H` used when present; virtual textures handled). Blend order base -> moss (B) -> mud (R) ->
gravel (G), each height-aware (`HeightBlend`, `BlendContrast`), mud wet (`Wetness`, `WetDarken`, `WetRoughness`),
two-scale macro variation from the base albedo (`MacroScaleA/B`, `MacroGain`, `MacroAmount`) against tiling.
Per layer: `<Layer>Tiling` (UVs are metres: 0.5 = a 2 m Megascans tile), `<Layer>Tint`. No moss surface: the
base is tinted by B (`MossTint`, `MossAmount`). Substrate off.

**Fallback** (no forest-floor surface found - the case today): the Derelict kit's Ind_Unf_Floor_Concrete_Dirty_02
scan tinted to soil for base + mud, Ind_Floor_Concrete_16 for gravel, plus the Nature decals; the log says so
loudly. Add Megascans surfaces through Fab (suggested: a spruce/forest-floor needle litter, a wet mud, a gravel
road, a moss) and re-run.

Facade / roof: M_AH_ExtConcrete (Ind_Unf_Wall_Concrete_Fresh_01), M_AH_ExtPlaster (Urb_Wall_Plaster_Old_09, the
admin block), M_AH_ExtRoof (Ind_Unf_Floor_Concrete_Dirty_02) - world-projected on three planes (no stretching
on the scaled kit modules), macro variation, a dark grime band at the foot (`GrimeHeight`, `GrimeDarken`), `Tint`.

## Megaplants findings (Norway Spruce, UE 5.9)

- The project has `/Game/Megaplant_Library/Tree_Norway_Spruce/`: Tree_Norway_Spruce_01_A..D, each with its own
  `_Skeleton`, PVE_Norway_Spruce_01 (the graph), Instances/ (static Branch_/Twig_/Decoration_ parts and their
  SK_/SKM_ skeletal versions), Materials/, Textures/.
- PVE output is a Nanite asset (Nanite Foliage: assemblies of instanced parts, skinned, voxels in the distance);
  the Export node can also write a plain static mesh. "Do not drop PVE graph output into the world - only exported
  assets" (Epic, Procedural Vegetation Editor docs).
- Wind = the **Dynamic Wind** plugin: trees are skeletal meshes with `DynamicWindSkeletalData` asset user data
  (PVE export writes it); they must be placed as **Instanced Skinned Mesh components whose Transform Provider is
  a `UDynamicWindData` asset** - only those register with the wind system (Epic, Dynamic Wind docs; 5.9 source
  `DynamicWindData.h`, factory `UDynamicWindDataFactory`). Needs SM6 + `r.Nanite.Foliage` (both on, render agent).
  The Foliage paint tool is static-mesh only; PCG has an Instanced Skinned Mesh Spawner (5.7+). Epic: hand-placed
  ISKM workflows won't be expanded; Dynamic Wind is "feature complete in 5.9".
- Wind poses are shared per 45-degree yaw slice (`GetSkinningDataOffset` rounds the instance yaw), plants only
  simulate individually when a force touches them; `Max Active Instances` (default 256) per mesh.
- So the script: SkeletalMesh -> one `PE_Forest_Trees` actor with an InstancedSkinnedMeshComponent per variant and
  band, Transform Provider = the first DynamicWindData asset in the project, else a new
  `/Game/AnomalyHunter/Exterior/DW_AH_ForestWind`. StaticMesh (if you re-export the trees static from PVE) ->
  HierarchicalInstancedStaticMeshComponents, no wind. The asset class is read at run time.
- Distance cost: the far band (> 60 m from the play space, the hills) gets `AnimationMinScreenSize 0.25` (stops
  skinning sooner; default 0.1, `r.Skinning.DefaultAnimationMinScreenSize`) and no trunk collider. Nanite voxels
  handle the distance; no LODs.
- ISKM has no usable collision for the player, so the near band gets hidden cylinders (radius ~1.1 % of the
  tree height, 4.2 m tall) in one InstancedStaticMeshComponent: they block the player and carve the NavMesh.
- The wind itself runs at the plugin defaults (5 m/s). Night breeze / gusts need `UDynamicWindSubsystem::
  UpdateWindParameters(FDynamicWindParameters)` at BeginPlay (C++, see the report).

## Scatter (seeded, `SEED = 7031`)

- Trees: Poisson-disc dart throwing, spacing 3.3-12 m from a 26 m density noise (clusters and clearings, density
  < 0.36 = clearing), x 0.72 within 12 m of the path/road (dense edges), x 2.2 inside the fenced yard, none on the
  gravel apron (9 m from the building; the hard rule is 4 m), the 2.5 m walk corridor + 35 % of the crown radius
  clear of the path and road, 1.2 m clear of the fence line. Near band 430 trees, far band 170 on the hills.
  Small variants (C/D) near the walk lines, big ones (A/B) inside. Scale 0.85-1.15, random yaw, roots 8 cm deep.
- Rocks: 46 clusters of 1-5 (Megascans rocks if any, else the kit's scanned forest rocks at 4-11x), tilted to the
  terrain normal, 30 % buried, collision above 45 cm. Pebbles, Branch_Debris_04 and dead twigs along both path
  edges, more twigs under the trees; 130 dead branches lying (longest axis horizontal) and 24 snags stuck in at
  30-60 degrees, from the Megaplants `Branch_*_Dead_*` / `Twig_*_Dead_*` static meshes.
- Decals: mud / dirt on the path every ~2.6 m (half of them), round every puddle, asphalt patches + mud on the road,
  rubble piles along the building's foot, dirt under trees near the play space. Water planes (kit SM_Water_M_01) in
  every puddle dip.

## Knobs (CONFIG block of the editor script)

`TREE_BUDGET_NEAR/FAR`, `NEAR_BAND`, `FAR_ANIM_MIN_SCREEN`, `TREE_SCALE`, `WALK_CLEAR`, `BUILDING_CLEAR`,
`YARD_TREE_CLEAR`, `ROCK_CLUSTERS`, `TWIGS`, `DEAD_BRANCHES`, `SNAGS`, `FOG_PATCHES`, `FACADE_OFF` (if the
interior ever moves its outer walls), `PARAPET`, `USE_TRACE`, `REIMPORT_TERRAIN`, `SEED`. The terrain shape knobs
are at the top of Tools/gen_forest_terrain.py (path / road polylines, pad, clearing, noise).

## Performance (RTX 5080 target)

~1300 actors (930 facade/roof/props, 340 decals), ~2400 static instances, ~600 skinned trees. Everything is Nanite.
If the forest costs too much: `stat gpu` / `stat SkelMesh`, lower `TREE_BUDGET_FAR`, raise `FAR_ANIM_MIN_SCREEN`,
`r.Skinning.DefaultAnimationMinScreenSize 0.2`, `DynamicWind.Mode 0` (parametric wind, cheaper); the 9 mist volumes
can go (`FOG_PATCHES = 0`). Debug: `DynamicWind.Debug.*`, the Wind Mass Viewer in the Skeletal Mesh editor.

## Preview

`python3 Tools/plan_photoreal_exterior.py` re-runs the layout outside Unreal and redraws
Docs/Preview/photoreal_exterior_plan.png (tree sizes there are guesses; the editor reads the real bounds). It
fails if a trunk stands in a walk corridor or within 4 m of the building, a fence piece blocks the path/road, a
colliding rock sits in a corridor, or the PlayerStart ground moved.
