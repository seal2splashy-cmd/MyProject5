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

## Where the sounds come from
Real recordings from the Sonniss GDC 2021-2023 bundle (free for games, no credit needed, not to be passed on or
used to train AI). `Tools/fetch_sonniss.py` downloads the 105 files listed in `Tools/recorded_audio_sources.txt`,
`Tools/cut_recorded_audio.py` cuts, layers and levels them into about 250 game sounds, and
`Tools/import_recorded_audio.py` imports those. Without them the game falls back to the generated sounds.

- The player is barefoot (he got off an operating table): footsteps are real skin slaps with a heel under them.
- The gun is a real Glock 17, recorded at 20 m and at 100 m, mixed together.
- The room tone is a real empty hotel corridor at night.
- Enemies have voices: idle, seeing you, attacking, hurt, dying. Each has its own pitch, and hunting ones are
  noisier. `bHasVoice`, `VoicePitch` and `VoiceInterval` on AEnemy.
- The player's pain is a stand-in actor (`SW_Player_Hurt`, `SW_Breath_Heavy_Loop`).

## Adding recordings
Import to `/Game/Recorded/Audio` as `SW_<Name>_01`, `_02` and so on. They replace the generated sound of
the same name, however many there are. Restart the editor afterwards (names are looked up once).
That folder is git-ignored, because sound packs may be used in a game but not passed on as sounds.

New names the code already looks for: `SW_Flesh_Hit`, `SW_Flesh_Tear`, `SW_Flesh_Squeeze`,
`SW_Flesh_Splat`, `SW_Bone_Snap`, `SW_Cloth_Grab`, `SW_Blood_Drip`. Until they exist the old melee
sound stands in.

## Not done
- Still generated: heartbeat, reload and dry fire, alarm, terminals, pickups, power on, decon hiss, ricochet,
  bodycam crackle, the Gaunt's breathing and clicks.
- Loops (hums, the Gaunt's breathing) are muffled by walls but don't come round corners.
- Breathing and heartbeat are still single loops.
- Separate volume sliders per kind of sound.
