# AH_A07_Photoreal: the facility rebuilt from the Derelict Corridor scan kit

`/Game/Maps/AH_A07_Photoreal` is the playable `AH_ForestResearch_A07_Expanded` (Admin + the A-07 wing) with
every blockout box replaced by scanned geometry from the **Derelict Corridor Megascans sample**
(`/Game/DerelictCorridor`). Same route, same objectives, same gameplay actors. The old map is never modified.

![plan](Preview/photoreal_a07_plan.png)

## Run order (editor, UE 5.9)

Needs `/Game/DerelictCorridor` from Fab (the sample's content folder) and the project's C++ built.

1. `py Tools/build_photoreal_a07_ue59.py`: creates the map (a copy of the A-07 map, the only thing written to
   disk), opens it, deletes the blockout **in the copy**, builds the shell. About 1,000 actors.
2. `py Tools/dress_photoreal_a07_ue59.py`: fixtures + lights, services, furniture, scatter, decals, puddles.
   About 2,000 actors.
3. `py Tools/setup_realistic_lighting_ue59.py`: the render rig (sky, fog, exposure, post process, lumens per
   fixture type). It reads the `RENDER_Class_<type>` tags the dress pass puts on every light.
4. Press **P** (the green NavMesh must run through every door and up both catwalk stairs), PIE, **Ctrl+S**.

Re-running any step is safe. Each script deletes only its own actors (`AH_Photoreal_Shell` /
`AH_Photoreal_Dressing`) and places the same thing again, because the placement is seeded. Run the dress
pass again after the shell.

Offline check (no Unreal): `python3 Tools/plan_photoreal_a07.py` runs both scripts against a stand-in
`unreal` module, using the level dump and asset inventory in `/home/claude/refs/inventory`. It checks the
result and redraws `Docs/Preview/photoreal_a07_plan.png`. `--crop=x0,x1,y0,y1,px_per_cm` writes a zoomed view.
The script exits with code 1 if a check fails: a wall gap, a door wider than its hole, a room missing its
floor or ceiling, something with collision on the 120 cm route, or more than 6,000 actors.

## Labels, folders, tags

| What | Label | Outliner folder | Tags |
|---|---|---|---|
| shell | `PR_<Area>_<Piece>_<n>` (Wall, WallHalf, WallQuarter, Pillar, Header, Lintel, Window, WindowFrame, WindowGlass, WindowBlocker, Floor, Ceiling, Catwalk*) | `Photoreal/<Area>/Shell` | `AH_Photoreal`, `AH_Photoreal_Shell` |
| dressing | `PR_<Area>_<Piece>_<n>` (LightFixture, LightTube, LightPendant, LightBulkhead, LightFluorescent, LightBulb, LightEmergency, PipeRun, CableRun, Bracket, JunctionBox, Shelf, Cabinet, Pebbles, Debris, WallDecal, FloorDecal, CeilingDecal, Graffiti, Puddle, Girder...) | `Photoreal/<Area>/Dressing` | `AH_Photoreal`, `AH_Photoreal_Dressing` |

Areas are AdminHall, Reception, Lab, Server, Storage, Medical, Generator, Link, Airlock, Spine, ControlAccess,
Observation, Chamber, Maintenance and Tunnel. The `ZONES` table in the build script sets them out.

## What stays from the old map (untouched, same label and tags)

- AHDoor, AHPickup, FacilityInteractionPoint, A07_MissionDirector, GauntAnomaly, PlayerStart,
  NavMeshBoundsVolumes, RecastNavMesh, all AudioVolumes (reverb), the moon, AH_DustFog.
- `AnomalyHunter/A07_Story`: the three bodies, their low collision and all 106 blood decals.
- `A07_RestrictedVisualDoor` (the security slab, `AH_RestrictedVisualDoor`).
- The invisible gameplay collision: catwalk decks, rails, stair ramps and stair rails (`A07K_*_Steel`), the
  vessel blocker `A07_CentralSimpleCollision`, and the prop blockers (`*_Collision`).
- Hero props the kit has no scan for: the vessel `A07K_Vessel` on `A07_MeshyMountingPlatform`, the empty ring,
  the two B-7/B-8 vault doors, both consoles and the decon pod.
- The generator frames `FR_GeneratorFrame_0/1` (tag `AH_MachineHum`, the generator rumble) are **hidden, not
  deleted**. Their collision still makes the generator solid, and a tarp-covered machine sits over each.
- Gameplay lights: the `A07_Red*` emergency lights, the `*PowerLamp` lights (`AH_PoweredLight`) and the flicker
  lights (`FR_MaintenanceLamp`, `A07_RedTunnelExit`). The dress pass moves each into a fixture: a caged
  bulkhead on the nearest wall for the reds, a hanging fluorescent or pendant for the rest. It adds a
  `RENDER_Class_` tag and keeps all the old tags.

## What is deleted (in the copy only)

- Every Engine BasicShapes actor inside the building footprint (walls, floors, roofs, lintels, the
  blockout furniture, girders and trims).
- The A07Kit wall panels and catwalk sections, the Meshy catwalk, damaged-wall and containment-entrance
  modules, and the Meshy signs and decorative lab door.
- Every other point light inside the building.
- The forest outside (x < 0: trees, rocks, fence, path lights, ground) is **left as it was**. The
  exterior pass owns it.

## How the shell is fitted

- **Module origin z = -16.** The kit's floor surface is 16 cm above a module's origin, so every wall,
  floor and ceiling is placed at z = -16. That puts the floor top at z = 0, where the gameplay actors
  stand. Walls are 384 tall, which makes the clear height 352 under the concrete ceiling slab
  (`SM_Ceiling_01`, 352-384). The chamber is two storeys: walls stacked at -16 and 368, ceiling at 736.
- **Walls** come from the blockout itself. Every thin, tall BasicShapes box is a wall segment. Collinear
  segments, within 12 cm of each other, make a wall line. Along each line the script reads, per interval:
  - solid wall;
  - window: a sill below with nothing at head height;
  - opening, with the header height if a lintel sat above it;
  - second storey, where the blockout went above 5 m.

  Solid runs are filled with Wall_Center (512), Wall_Half (256) and Wall_Quarter (128). The count is chosen
  so the scale stays close to 1 (within about ±10 % on runs longer than 6 m). Each piece overlaps its
  neighbour by 1.5 cm.
- **Pillars** (`SM_Pillar_01`) stand at every joint, every corner and every run end. At a door jamb the
  pillar sits flush inside the solid wall, so it never narrows the hole.
- **Doorways** keep the blockout's exact hole. Every AHDoor fits (the check proves it). The header above
  runs from max(old lintel, door top + 2 cm) to the top of the storey. It is a wall piece scaled in Z, with
  a rusty I-beam lintel (`SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A`) along its bottom edge. The kit's own
  door modules aren't used, because their hole sizes aren't in the inventory.
- **Window**: the observation/chamber sill span gets a `SM_Window_Wide_01`, with two blue frames and
  `MI_Glass_05` panes at the sample's exact offsets (±88 cm, 178 cm above the origin). Behind the glass is an
  invisible `InvisibleWall` blocker, so you can't jump through.
- **Floors / ceilings**: each room is tiled with `SM_Floor_01` (Concrete_16 materials) and `SM_Ceiling_01`
  (`MI_Ind_Unf_Wall_Concrete_Fresh_01_D`, as in the sample's Green hallway). A room is tiled with round(L/512)
  cells per axis. The cells overlap by 1.5 cm, and each neighbour is offset 1.5-4.5 mm in Z so no two cells
  share a plane.
- **Paint**: MI_Walls_03 (the Blue hallway) in the Admin corridor, offices and server room; MI_Walls_01
  (Green) in the lab, medical, airlock and observation; MI_Walls_02 (Yellow) in the store, plant rooms,
  A-07 corridors, chamber and tunnel. Change `WALL_PAINT` in the build script.
- **Collision**: the kit meshes carry their own. If a structural mesh reports no simple collision
  (`StaticMeshEditorSubsystem.get_simple_collision_count` = 0, and it isn't complex-as-simple), the
  script adds a hidden cube blocker matching that piece. A warning names the mesh.
- **Catwalks**: the existing invisible deck, rail and stair collision stays, and it is re-clad in scanned
  steel: rusty sheet decking, I-beam stringers, cross-beams and posts, pipe handrails and stanchions, and
  17 sheet treads with sloped stringers. None of the cladding has collision, so nothing snags.

## How it's dressed (recipes from the sample's 3,775 actors)

- **Fixtures**: there is a grid per room, plus one fixture every ~420 cm along each corridor.
  - Hanging fluorescents: `Ind_Ware_Light_Ceiling_Metal_Hanging_04` scaled ×1.6 in X, with a
    `SM_Lightbulbs_Fluerescent_01` tube 12 cm under it. A **RectLight** sits 4 cm under the tube, facing
    down, 180 × 12 cm source. This is the sample's pairing.
  - Pendant domes (`Hanging_02` / `_03`, PointLight 30 cm down) in the store, the plant rooms and the
    chamber.
  - Caged bulkheads (`Ind_Ware_Light_Bulkhead_Metal_Caged_01_B`) on the walls at 255 cm (420 in the chamber).
- **Working**: about 1 in 4 fixtures (`WORKING_RATIO`).
  - Admin: working lights are on; half of them flicker (`AH_FlickerLight`). The storage room is dark.
  - A-07: working lights are `AH_PoweredLight`, so they come on with the backup power and die at the breach.
    About 30 % of the A-07 bulkheads are red `AH_EmergencyLight`, which pulse in the breach.
  - Dead tubes wear `MI_Tubes_Off`; about 12 % of the dead fittings hang askew.
- **Services**: rusty pipe runs on wall brackets 45 cm under the ceiling. The packed level blueprints
  `ASY_RustedPipe_02` and `ASY_WhitePipe_02` are scaled to the run, with `SM_Bracket_01` every ~2.5 m.
  Cable runs go on the walls 70 and 92 cm under the ceiling, along with junction boxes, fans and switches
  at the sample's heights. There are ceiling vents in the corridors and offices, and cable sags plus floor
  coils in the server room.
- **Furniture by room**:
  - Reception: desk, chairs, lockers.
  - Lab: three benches with samples, stools.
  - Server: four tall electrical cabinets where the racks were, wall cabinets.
  - Storage: two shelf rows, covered crates, pallets with loads.
  - Medical: two raised tables, the bandage pickups' "beds"; cabinets, stools.
  - Generator: tarp-covered machines on the hidden frames, gas bottles, a toolbox, an A-frame ladder.
  - Maintenance: shelves, a lying ladder, a handtruck, a pallet.
  - Observation: two desks with chairs facing the window, papers.
  - Airlock: a locker row.
  - Chamber: concrete rubble piles in the corners, gravel patches, tarps, beams, sheet metal, roof girders.
  - Tunnel: beams and planks.

  Wall-lined pieces face the room (Megascans fronts are local +Y). Wherever a pickup lay on a blockout desk,
  a table scaled in Z puts its top exactly under the pickup.
- **Scatter**: `ASY_Pebbles_01..06` clusters, concrete and wood debris and `ASY_RubblePile_0x` along the wall
  bases (density by room, `SCATTER`). There are fallen ceiling tiles in the offices, and torn lino tile
  groups (`SM_TileGroup_01/02_*`, 6 mm above the slab) on 3 in 4 office floor cells.
- **Decals** (~1,000):
  - leaks, patches and rust panels on the walls (`DECAL_WALL_PER_M` 0.5 per metre, ×1.6 in industrial rooms);
  - cracks, dirt, mud and oil on the floors (0.07 per m²);
  - water stains on the ceilings (0.05 per m²).

  They use the sample's rotation conventions: walls roll -90 with X into the wall, floors pitch -90,
  ceilings pitch 90. **Graffiti** appears only at four story spots: HELP beside the storage body, THIS WAY
  towards the rear door and into the chamber, and HELP over the last body in the tunnel.
- **Puddles**: `SM_Water_M_01` / `SM_Water_Small` with `M_Water` / `MI_Water_02` in seven low spots, each
  under a ceiling leak.
- **Doors**: the AHDoors' `LeafMaterial` / `FrameMaterial` are set to `MI_Urb_Wall_Plaster_Old_09_A` /
  rusty beam (`SET_DOOR_LOOK`). This changes looks only.
- **Kept clear**:
  - a 120 cm path along the whole mission route (`ROUTE` in the build script, 217 m);
  - every door's swing, both sides;
  - every opening, plus 1.1 m either side;
  - 1.5 m round every mission device, 55 cm round every pickup;
  - the Gaunt, the breach release point, the bodies, the hero props and the catwalk stairs.

## Tweaks

| Want | Change |
|---|---|
| more / fewer working lights | `WORKING_RATIO`, `FLICKER_RATIO` (dress) |
| decal density | `DECAL_WALL_PER_M`, `DECAL_FLOOR_PER_M2`, `DECAL_CEIL_PER_M2` |
| rubble density | `SCATTER` per room style |
| furniture spacing / choice | `FURNITURE`, `FURNITURE_STEP` |
| paint | `WALL_PAINT` (build) |
| a different seed | `SEED` (dress) |
| lumens / colour | the render rig: `FIXTURES` in `setup_realistic_lighting_ue59.py` |

## Known limits / to check in the editor

- Nothing here has run in Unreal yet. The placement is verified offline against the real mesh bounds; the
  editor API calls are verified against the 5.5-5.9 Python docs.
- Headers over doorways are wall pieces scaled down in Z (0.3-0.35). If the squashed paint shows, swap in a
  different piece in `ShellPlan.header()`.
- The kit's packed-level-blueprint bounds (pipes, pebbles) were measured from the sample map, not the asset.
- Powered fixtures have a dark tube (`AH_PoweredEmissiveOff`) plus a hidden lit twin (`AH_PoweredEmissive`).
  They only swap if `AFacilityMissionDirector` is taught to toggle those tags. Until then the light comes on
  under a dark tube.
- Outside the tunnel exit there is still nothing to stand on (the old map has no `A07_ExitPad`).
