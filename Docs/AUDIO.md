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
- **The microphone** (`AHMicComponent`, bodycam look only, how much = the BODYCAM EFFECTS setting): you hear what the camera on his chest hears.
  - *Its gain rides itself*: a compressor over everything, then a limiter. A bang slams it shut and the room comes back up nearly as loud as the bang.
    A new shot takes the last one's echo down (`EchoUnder`). Recorded out of the game (`ah.GunTest 0`): shots sit at -13 dB RMS, nothing clips.
    The presets' `Settings` have to be set as well as `SetSettings`: an effect goes back to the preset's defaults when it starts.
  - *Gunshots are a dry bang plus a space*: closet, room, corridor, hall, outside, four of each, blended by what the acoustics component finds
    round your head (size, how long and narrow, how open, how soft the walls are). `ah.ShowShot 1` prints the recipe for every shot.
  - *Steps come up through him*: a low knock into the strap with every heel, a hard one when he runs or lands.
  - *Air*: whip round and it blows across the side that's leading. More when running, most outdoors.
  - *A hand on the camera*: everything goes dull behind it and you hear fingers on the case.
  - `ah.Mic 0` takes it off to compare.
- **Reloads** (`AGun::Noises`): catch, magazine out, cloth, magazine in, the slap, the slide, each when the hand does it. Fumbles are quieter and later by themselves.
- **Floors**: concrete, metal, wood, dirt, grass, plus tile, carpet, wet (standing on an `AAHDrip`'s puddle) and debris, by material name.
  Change direction sharply or stop from a run and the foot skids (`SW_Foot_Scuff_*`).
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

## The bodycam set
`python Tools/bodycam_sound.py <raw recordings> <out> [<extra recordings>]` makes 155 sounds: the bangs, the five spaces, mic knocks, rubs and wind,
scuffs, new floors, and the gun's small noises. The bangs are a calculated blast wave with real shots layered in; each space is worked out from a
room of that size, then shaped to how loud a real camera's recording stays in each band. The levels were measured off footage; nothing was taken from it.
They're made from Sonniss recordings, so the WAVs stay out of git too: put them in `Assets/ThirdParty/Recorded` and run `Tools/import_recorded_audio.py`.

## Adding recordings
Import to `/Game/Recorded/Audio` as `SW_<Name>_01`, `_02` and so on. They replace the generated sound of
the same name, however many there are. Restart the editor afterwards (names are looked up once).
That folder is git-ignored, because sound packs may be used in a game but not passed on as sounds.

New names the code already looks for: `SW_Flesh_Hit`, `SW_Flesh_Tear`, `SW_Flesh_Squeeze`,
`SW_Flesh_Splat`, `SW_Bone_Snap`, `SW_Cloth_Grab`, `SW_Blood_Drip`. Until they exist the old melee
sound stands in.

## Not done
- Still generated: heartbeat, alarm, terminals, pickups, power on, decon hiss, ricochet,
  bodycam crackle, the Gaunt's breathing and clicks.
- Loops (hums, the Gaunt's breathing) are muffled by walls but don't come round corners.
- Breathing and heartbeat are still single loops.
- Separate volume sliders per kind of sound.
