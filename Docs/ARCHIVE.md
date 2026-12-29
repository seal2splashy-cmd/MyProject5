# The archive (fourth floor)
Where they kept the anomalies: a hundred and nineteen vaults on three storeys, each with a bit of wherever its owner came from. `/Game/Maps/AH_Archive`, about 4,600 m2.

**To get out:** vaults 9, 31, 17 and 5 are standing open and empty. Shut three of them with the right owner inside and Dispatch's lift will answer.
**How:** every vault has a lever by its door and one in the passage behind. The door takes five seconds and can be heard everywhere. The little iron doors at the back are yours: none of them will touch iron.
In at the front, out of the back, pull the lever. Or send bait in and stay outside. If it's in the doorway it gets a shoulder in and the door opens again. Your being in there too doesn't count.
**What to believe:** each door has a card with its rule on it. One of the four is a lie, a different one each time. The true ones are signed. The lying one's real card is in a pulled-out drawer in the card index; the registrar's note on her desk tells you about both.

| Who | Vault | Rule | In your favour |
|---|---|---|---|
| Black Shuck | 9, a lane at night | finds only what's lit: your torch, a lantern in your hand, you under a lamp | put your light out and stand still. It lies down beside a lantern left on the floor. Don't walk into it |
| Rawhead | 31, a farmhouse | follows blood: a cut (40 s), being badly hurt, a bucket of it | busy with a bucket for about 40 s. A thrown one spills, which is just as good |
| The Caller | 17, a wood | blind. Comes to sounds and plays yours back from somewhere you aren't. Shouts | walk, crouch. A thrown bell |
| The Fetch | 5, where you woke | you, 8 s behind. Does what you did. 42 damage if it catches you up. Hurting it hurts you | keep moving. It walks into its own vault if you did |
| The Borrowed | - | a guard who'll walk round with you. Attacks once you've had your back to him too long, or when he's found out | he weighs two (weighing room). Can be killed |
| The Hush | 40, a cage | nothing within 7 m of it can be heard. Harmless | open the cage, move gently, and it follows you. Or eat it: your own noises carry a fifth as far, for good. Killing it is the loudest thing on the floor |

The first four can be put down (18 s) but not killed.
**Bait:** lanterns, buckets and bells are in Feeding, with one of each on the way. One at a time in your left hand. F puts it down, V throws it.

## Rooms
Accessions (in), the register (board with a lamp for every door), the stack (60 x 12 x 12 m, a gantry you can walk with two stairs and three bridges, another you can't), reading room (your file), card index, guardroom, feeding, weighing room, dispatch (out), six vaults, two passages.
Vault 0 (a platform, not on any map) is in the plan but isn't built: its door is one of the shut ones.

## Building it
1. `Tools/generate_archive_textures.py` -> `Assets/Textures/Archive`. `Tools/build_archive_blender.py Assets/Archive` (rooms: `archive_rooms.py`, props: `archive_props.py`).
2. Creatures: `Tools/archive_people` (models not in the repo) -> `Saved/dev/archive` -> `Tools/archive_people_ue59.py`. Without them Shuck and the Hush aren't there and the others are husks.
3. In the editor, once the hospital, quarters and farm have been built: `Tools/build_archive_ue59.py` (`looks`, `meshes`, `map`, `join`). Where everything goes: `archive_layout.py`. Sounds: `Tools/archive_people/sounds.py` -> `Assets/Audio/SW_A_*`.

## Testing
`ah.Archive who` | `home <shuck|rawhead|caller|fetch|all>` | `bring <who>` | `up` (the Fetch) | `found` (the Borrowed) | `lie <who>`. `ah.GoTo x y`. `ah.WalkTest`.
