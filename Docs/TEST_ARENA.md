# Test arena

`/Game/Maps/AH_TestArena` - bright, plain, and nothing in it can hurt you. Build or rebuild it from the editor's Cmd box:

    py "C:/UE5Projects/MyProject5/Tools/build_test_arena_ue59.py"

- **DUMMY / DUMMY 2 / ROGUE DUMMY** stand still (`bPassive`): grabbing, weak points, slams, weapons.
- **FIGHTS** comes at you. Its hits shove you and knock your aim but take no health (`bHarmless`).
- **SHE HEARS YOU**: far right corner, behind the drop door. The yellow box round the corner works it.
- They come back 4 s after they die (`AAHTestSpawner`). Any placed enemy has the same two ticks under Enemy > Testing.
- Left: a 2 m corridor (palm on the wall when you creep) and a doorway. Middle: pillar, wall and table to slam into.
  Right: steps, ramp, a beam to crouch under. Floor lines are 1 m apart.
- `ah.TestMove 1` walks you forward by itself, `2` sprints, `-1` backs up, `0` gives you your keys back.
