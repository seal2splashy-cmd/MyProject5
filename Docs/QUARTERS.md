# The quarters: how the level is made

The plan is in `Docs/FLOORS.md`; the drawing is `Docs/Preview/quarters_plan.jpg`. Everything is in the plan's metres, x to the east, y to the north.

| File | What it does |
|---|---|
| `Tools/quarters_plan.py` | rooms and doors, and checks them |
| `Tools/quarters_layout.py` | what stands where, the lights, the looks, the pickups, who lives there. **Change this to move things** |
| `Tools/quarters_rooms.py`, `quarters_props.py` | the shapes. `build_quarters_blender.py Assets/Quarters` makes the FBX files |
| `Tools/generate_quarters_textures.py` | carpets, papers, the sky, signs, stand-in murals |
| `Tools/build_quarters_ue59.py` | in Unreal: imports it all and lays out `/Game/Maps/AH_Quarters`. `map`, `looks` or `meshes` to do only that |
| `Source/MyProject5/AHQuarters.*` | lights out, the card, the clocks, dinner, the baths and their valve |

**Your own murals:** save them over `Assets/Textures/Quarters/Mural_A.png`, `_B`, `_C` (3:1) and run the script with `looks`.

**How it plays now.** You arrive in the lift. The card's on the desk. Five minutes until the first lights out, then four minutes of light and ninety seconds without. In the light the people who live there are asleep on their feet; in the dark they aren't. The card wants three holes:
- *bath*: turn the wheel in the plant room (three goes), wait for the baths to empty, and walk down to the clock on the end wall
- *dinner*: eat what's on the plate in the canteen, then the clock by the kitchen door
- *bed*: bedroom 19, and only while it's dark

Then the lift in departures. Putting the card in turns the lights out for good.

**Console:** `ah.Night 1|0`, `ah.Punch` (a full card), `ah.Drain`, `ah.GoTo x y yaw z`.
