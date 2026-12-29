# The third floor: the farm
People, a part at a time, under grow lamps. Plan: `Docs/Preview/farm_plan.jpg`. About 5,500 m2, 26 rooms, every one with at least two ways in.

## The rule
**Light makes everything here grow, and that includes your torch.**

| Hall | What's in it | Lit |
|---|---|---|
| A | hands | they take hold of you if you're close and standing up. Crouch, and you're under the lip of the tray |
| B | hearts | they beat louder and faster the nearer you are, and that gives you away |
| C | skin, on frames | nothing, but you can't see past it |
| D | ears | they pass on every noise you make: it carries 2.6 times as far |

In the dark they hang limp. Shine your torch on them and they wake up again.

## Getting out
The lift up is at the east end (Goods out). It gets what the lamps leave, so all four halls have to be off. The breakers:
**A** in the nitrogen store, **B** in compost, **C** by the furnace, **D** in the cuttings room. You can throw them back on, too.

But the Starved can't stand the light. Every hall you turn off is one more place they can go.

## Who lives here
| | |
|---|---|
| **The Starved** (5) | Blind. They smell you: about 15 m, further if you're hurt. Stand next to the hanging meat or the compost and they can't. They won't go under a lamp that's on, and it burns them if they're caught there. They eat sheep, bodies and meat off the line, and each meal (up to three) makes them bigger |
| **The Bloom** (3) | Slow, heavy, heals under a lamp. Turn the hall off, or freeze it. Eating some gives you its club |
| **The Redcap** (1) | Quick. Its cap has to stay wet: it wets it on you or on the meat line. When it runs for the line, stop it. Fire dries it out |
| **The Flock** (7) | Harmless until something loud or painful happens near one of them. Then all of them run, and you may be in the way |
| **The Orchard** | Asleep. It wakes if you stand on its feet or hurt it. Boughs up close, roots out of the floor further away. The hearts are worth ten times the bark. You don't have to fight it |

## Things to use
- **Nitrogen valves (F):** seven seconds of cold. About two thirds of a second of it (running the length of the jet, not across it) freezes anything solid for eight. A frozen thing takes 2.6 times the damage, and if that kills it, it breaks.
- **Gas burners (F):** the same, with fire. It's loud.
- **The meat line:** walks its loop for ever. Good cover, and it hides your smell.

## Getting about
You step over anything up to 55 cm (sacks, straw, troughs), walk up onto anything up to 72 cm (crates, beds, armchairs), and Space gets you onto or over anything up to 136 cm (racks, fences, tables, two crates). Chairs, bins, trolleys and wheelchairs aren't fixed down: walk into them (`Tools/loose_ue59.py`). Pushing them about makes a noise.
`ah.WalkTest` checks all of it by walking it (`slomo 4` first), and writes what it couldn't get past in the log as `[walk]`. The nav mesh has 5 cm squares (`Tools/navmesh_ue59.py`), or nobody gets through a single door.

## For testing
`ah.Farm A` (B, C, D, all, jets) throws a breaker. `ah.Farmer tree`, `ah.Farmer tree 200`, `ah.Farmer panic`, `ah.Farmer grow`. `ah.GoTo x y yaw z` (cm; the plan's metres are x100, y x-100).

## Building it
`Tools/farm_plan.py` (rooms) -> `farm_rooms.py`, `farm_props.py`, `farm_growths.py` -> `build_farm_blender.py` -> `Assets/Farm`. `generate_farm_textures.py` -> `Assets/Textures/Farm`.
`farm_layout.py` says what stands where. In Unreal: `farm_people_ue59.py`, then `build_farm_ue59.py`.
Code: `AHFarm.h` (the floor), `AHFarmers.h` (who lives there), `AEnemy::Chill` (freezing).
