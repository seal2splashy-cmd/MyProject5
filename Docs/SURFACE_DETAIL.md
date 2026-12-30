# Surface detail

How the five floors under the surface get their wear, dirt and fittings. Everything is worked out by scripts from the
floor plans, so rebuilding a floor puts it all back.

| What | Script | Notes |
|---|---|---|
| Relief and dirt pictures | `Tools/surfaces/bake_surfaces.py`, `Tools/surfaces/relief.py` | `T_S_Grime` (4096): red tide rings, green grit, blue drips, alpha mould. `T_R_*`: height per pattern |
| Arms | `Tools/skin_bake/lived_in.py`, `Tools/arm_hair_ue59.py` | pores, creases, dirt, dried blood and real hair on his arms; sweat comes and goes with effort and fear |
| Dead lamps | `Tools/gloom_ue59.py` | about a quarter of the ceiling lights are out and a few more are dying (not the hospital: its lamps are placed one by one); ripples over the baths |
| Air, water light | `Tools/air_ue59.py` | dust in the torch beam, and the light function that makes the ripples |
| Paint and wallpaper coming off | `Tools/peel.py`, `peel_ue59.py`, `build_peel_blender.py` | real curled shapes wearing the wall's own look; every one's checked against the wall behind it |
| Drips, cold air | `Tools/damp.py`, `damp_ue59.py`, `AHDamp.h` | drips with their own rhythm, puddles that ring, and boxes of cold where you can see your breath |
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

Order for a floor: build it, dress it, then open its map, wait ten seconds, and run `peel_ue59.py` and `damp_ue59.py` (straight after a map opens there are no walls to feel for).

After changing clutter or a plan, run `python3 Tools/reach.py`: it says if anything can't be reached. The one it lists on
the archive (the caged Hush) is meant to be out of reach.

The scans come from Epic's Derelict Corridor sample and Megascans. They live in the project's Content folder on the PC
and aren't in this repository; anything missing is skipped.

## Things that made it look computer-made, and what they were
| What it looked like | What it was |
|---|---|
| leopard skin on panels and doors | half of all the dirt came from one mask whose spots are all 30 cm: `MASKS` mixes sizes now, and `Far` makes one end of a building worse than the other |
| soft grey clouds on tiles and enamel | hollows were measured against each picture's own range, so a flat glaze got the shading of a brick joint: `low()` in `bake_surfaces.py` works in millimetres and close by |
| flat brown where tiles were missing | nothing was behind them: `tile_wall()` beds each one in ridged mortar |
| plaster heaps with a wavy outline | `debris()` runs its dust down through the floor, so the edge is ragged |
| tiles shimmering far off | pictures that weren't powers of two get no mips: `glaze.sized()` |

`tour:hospital.lab` (Saved/dev/tour.py) shoots one wall with one part of the lighting off at a time. It's how the clouds were traced to the material and not Lumen.

## Memory
Run the floors one at a time (`dressing_ue59.py quarters`, then `farm`...). All five in one go took Unreal to 21 GB and Windows ran out.

## Light
`film_ue59.py [floor ...]` puts the torch's beam (`Assets/IES`) and the film settings (`camera_ue59.py`) into the maps there are, without building them again.
Too dark or too bright everywhere: `film_toe` and `color_contrast_shadows` in `camera_ue59.py`. Only the edges of the torch: the 32 cd part of the IES profile.
