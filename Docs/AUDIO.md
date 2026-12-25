# Sound

## What the code does
- **Room echo** (`AHAcousticsComponent`): measures the room around your head with rays and works out
  its echo with Sabine's formula. No reverb volumes needed; it takes over from any in the map.
  `AH.ShowRoom 1` in the console prints its answer.
- **Round corners** (`AHRealism::PlayAt`): if a wall is in the way but there's an open route, the sound
  comes from the doorway, as far off as the walk is. Shut doors cut the route, so it goes back to being
  a mumble through the wall. This applies to one-off sounds, not loops.
- **Your own sounds** (`PlayOwn`): footsteps, gun and voice stay centred and echo in the room.
- **Ears**: a gunshot, or a scream in your face, dulls everything quiet for a couple of seconds.
- **The hush** (`AHAmbienceComponent`): with something hunting inside about 16 m, the building stops
  making noise. Off during the breach.
- **Flesh** (`PlayFlesh`): grab, hit, break and tear are several sounds stacked with small delays.
- No sound plays twice running.

## Adding recordings
Import to `/Game/Recorded/Audio` as `SW_<Name>_01`, `_02` and so on. They replace the generated sound of
the same name, however many there are. Restart the editor afterwards (names are looked up once).
That folder is git-ignored, because sound packs may be used in a game but not passed on as sounds.

New names the code already looks for: `SW_Flesh_Hit`, `SW_Flesh_Tear`, `SW_Flesh_Squeeze`,
`SW_Flesh_Splat`, `SW_Bone_Snap`, `SW_Cloth_Grab`, `SW_Blood_Drip`. Until they exist the old melee
sound stands in.

## Not done
- Recordings: everything is still generated.
- Loops (hums, the Gaunt's breathing) are muffled by walls but don't come round corners.
- Breathing and heartbeat are still single loops.
- Separate volume sliders per kind of sound.
