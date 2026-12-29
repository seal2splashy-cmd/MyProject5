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

## Who else is there
| Who | Where | What it does | What to do |
|---|---|---|---|
| The Lodger | any wardrobe. His is the one that isn't shut, but so are a few that are empty | moves to the one nearest you when nobody's looking. Comes out when you've looked and then turned away, or stared too long | shut it on him (F) and hit it while it holds, about nine seconds: it hurts him more in there |
| The Drowned | the baths | waits by whichever edge you're near; closer than a metre and a half and she has you in. Quick in the water | drain it. She climbs out at the shallow end but keeps falling down |
| Red or Blue | washrooms: step into either cubicle that's open | asks. Red cuts, blue chokes, and then he's done with you (and tells you something). No answer and he comes out | pull the chain while he's asking: half of him goes down it. Blades go through him |
| The Knockers | the two crawl ways | run from you with their candles. Three knocks: lights out in half a minute or so. Two: the Lodger's just moved in next to you | leave them alone. Hurt one and it goes out |
| The Hat Man | a doorway you can see, only in the dark | nearer each time you look at him. Ignore him for eight seconds and he's gone | the dance hall: turn a wheeled mirror (F) to face the wall of mirrors and have him step in between |
| The Table | the canteen, where a table's missing | gets up once you've eaten, or in the dark, or if you hang about. Slaps, and runs at you from across the room | step aside and let it hit the wall, then the heads. It comes in half, and then there are two |

## Upstairs on the street
Nobody lives over the shops: it's half a metre deep, and the windows are a picture with a light behind it (`windows()` in `generate_quarters_textures.py`). But some of the time there's
somebody in one of them, much too tall for it. It's never in the one you saw it in last, only ever where you aren't looking yet, and if you look for more than a couple of seconds its
light goes out. At lights out it's the only window lit. It doesn't do anything else. `AAHOnlooker`, `ah.Onlooker`. The same one that's in the background of every mural (Docs/FLOORS.md, the Tall Guest).

## The chapel
Four people signed the book by the door. Five are sitting there with blankets over their heads, so it can't learn their faces. Which one is him is different every time. **F** talks (twice), and after that it takes the blanket off.
- **They** breathe, cough, cry in the dark and turn away from a torch.
- **He** does none of that. He turns towards the light, what he tells you is something one of the others says, and in the dark he changes seats when you aren't looking.
- **Right:** he's caught with his blanket off and stands there for a moment. **Wrong, or you hurt one of them:** that was a person, and he gets up with a third more health.
- Every night you aren't there, if you know about them, he eats one. When there's nobody left he comes out.
- He's soft where the other face is, in his chest, and hard everywhere else. Afterwards everyone who's left gives you something.

`ah.Extra who|move|eat|right|wrong`. Code: `AHExtra.*`. Bodies: `Tools/quarters_people/drape.py`, `rig.py`, then `Tools/chapel_ue59.py`.

**Can you get to it?** `python Tools/reach.py /tmp quarters` floods the floor from the layout alone, without Unreal: which doorways, pickups and people are shut in. All floors: leave the name out.

Code: `AHTenants.*`, `AHTable.*`. Bodies: `Tools/quarters_people/`, `Tools/quarters_people_ue59.py` (`table` for just that one). Noises: `Tools/quarters_people/sounds.py`.

**Console:** `ah.Tenant lodger|hat|knock`, `ah.Table up|part|<damage>`, `ah.Night 1|0`, `ah.Punch` (a full card), `ah.Drain`, `ah.GoTo x y yaw z`.
