# Lockdown (first floor under the ground)
Map `/Game/Maps/AH_Lockdown`, up in the lift from the archive. Where they sealed it, from the inside. Plan: `Docs/Preview/lockdown_plan.jpg` (`Tools/lockdown_plan.py`): 17 rooms, 30 doorways, about 4,200 m2.

**To get out:** the big door in the lock wants three things. **Power** (turbine hall), **a code** (numbers room and the exchange), **an order** (two keys in Control, too far apart for one pair of hands). Any order.
Then it takes four minutes to open, and everything hears it.

## In the order most people will meet it
1. **The garden.** The lift opens on a field in the sun. Birds, a breeze, a gate. No music, no warning, no foes. The birds are a tape and it loops. The sky's painted, and there's a door in it.
2. **Backstage.** Two metres wide, behind the sky. Every room on this side has a door here: it's the way round.
3. **The main road.** Shutters every ten metres. Wardens patrol it.
4. **The exchange.** A phone rings as you pass. Answer: it's you, dying, and how. Do something else and you don't. Three calls. Each death is real if you ignore it.
5. **The turbine hall.** Power. The Omen's in the roof.
6. **The numbers room.** A voice reading digits. The code's in there, and so is your patient number: it knows where you are when it's read out.
7. **Control.** Shutters, floodlights, sprinklers and two guns, from one desk. Two keys: use the Announcer's cable, a wedge, or somebody else's hand.
8. **The lock.** Four minutes. Block the doors with what's in Stores. What you left behind comes up in the lift.

## Who
| Who | Where | Rule | In your favour |
|---|---|---|---|
| Wardens | barracks, main road | armoured, in pairs, and they learn (`ASmartEnemy`) | don't do the same thing twice. Lights out blinds the visors |
| The Omen | turbine hall roof, then anywhere | never attacks. Where it lands, something terrible happens within a minute | get out from under it. Or get *them* under it |
| The Announcer | the speaker shaft | hears through every speaker | cut a room's wire and it's deaf in there. Cut them all and it comes down |
| Patient Zero | quarantine | takes what touches it | your poisoned arm |
| The Lookers | the gallery | they don't move. They're all looking at one spot, and it moves | stand where they're looking and they look at you |
| The Visitors | the porch, then every door | can't come in unless they're let in. They ask very nicely, in voices from lower down | don't answer. The Wardens will open it if you ask *them* |
| What you left behind | the lock | as many arms as you've torn off yourself, all game | none torn: it's small. It wants putting back together |

Kept between levels (`UAHStory`): the arms you've torn off, and who you've eaten.

## The end of it
Open the door and go, or stay and hold it shut. *Open:* what each costs.

## How it's made
1. `Tools/lockdown_plan.py` rooms and doorways, `lockdown_rooms.py` shells, `lockdown_props.py` furniture, `lockdown_layout.py` where it all goes. `build_lockdown_blender.py <folder> [names]` writes the meshes, `generate_lockdown_textures.py` the paint.
2. In Unreal: `py Tools/build_lockdown_ue59.py looks`, `meshes [names]`, `map`, `join` (sends the archive's lift here).
3. People: `Tools/lockdown_people`, brought in by `lockdown_people_ue59.py`. Not in the repo.

## Testing it
`ah.SkipTitle 1`, `ah.GoTo x y` (metres, as on the plan), and `ah.Lockdown` with: `power`, `code`, `order`, `open`, `left <s>`, `call <0-2>`, `cut <room|all>`, `dark`, `rain`, `guns`, `shut <Bay_B>`, `planks`, `wedge`, `needle`, `down`, `doom`, `look`, `visit`, `boss`, `wave`, `arms <n>`, `who`.

*Ideas left out for now:* guards stuck in the walls, the Relief Shift, the Late Man, the long tunnel.
