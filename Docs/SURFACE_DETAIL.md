# Surface detail

How the five floors under the surface get their wear, dirt and fittings. Everything is worked out by scripts from the
floor plans, so rebuilding a floor puts it all back.

| What | Script | Notes |
|---|---|---|
| Relief and dirt pictures | `Tools/surfaces/bake_surfaces.py`, `Tools/surfaces/relief.py` | `T_S_Grime` (4096): red tide rings, green grit, blue drips, alpha mould. `T_R_*`: height per pattern |
| Surface materials | `Tools/surfaces_ue59.py` | dirt breaks up at its edges; `Each` gives every tile its own colour and gloss |
| Fired tiles | `Tools/glaze.py` | used by the farm and archive pictures. `sized()` makes every picture a power of two, or the engine makes no mips for it |
| Brick, lino, carpet, wallpaper, wood | `Tools/generate_quarters_textures.py` | 2048 |
| Rubble and decals | `Tools/dressing.py`, `Tools/dressing_ue59.py` | also calls the three below |
| Pipes, fuse boxes, radiators, vents, lamps | `Tools/fittings.py` | every pipe end goes into a wall, ceiling or floor |
| Hung ceilings | `Tools/ceilings.py` | metal grid, missing panels, dark space above; the slabs land on the floor below |
| Shelving, barrels, cabinets, rubbish | `Tools/clutter.py` | along walls in the big rooms, clear of doors, pickups and patrols |
| Door colours | `Tools/door_paint_ue59.py` | one copy of the leaf per colour in `/Game/AnomalyHunter/Surfaces/Doors` |

## Order in the editor
1. `surfaces_ue59.py textures`, `build_quarters_ue59.py textures`, `build_hospital_ue59.py textures`
2. `build_<floor>_ue59.py looks` for all five (materials before meshes)
3. `build_<floor>_ue59.py meshes` for rooms that changed
4. `dressing_ue59.py prime`, then `dressing_ue59.py` (also paints the doors)
5. `navmesh_ue59.py <map>`

After changing clutter or a plan, run `python3 Tools/reach.py`: it says if anything can't be reached. The one it lists on
the archive (the caged Hush) is meant to be out of reach.

The scans come from Epic's Derelict Corridor sample and Megascans. They live in the project's Content folder on the PC
and aren't in this repository; anything missing is skipped.
