# The gun

Modelled on how Reissad's BODYCAM handles its weapons: the mouse moves the gun, and the view comes after it.

## The order of things, every frame

| Step | Where | What it does |
|---|---|---|
| 1. Mouse → gun | `AMyFPSPawn::ConsumeFreeAim` | Every degree of mouse goes to the gun (`FreeAim`, degrees off the middle of the view), out to an ellipse of `FreeAimEdgeDeg` (16 x 9.5). Only what won't fit turns the view directly. |
| 2. View → gun | `AMyFPSPawn::FollowGun` | Inside `FreeAimYawDeg` x `FreeAimPitchDeg` (6 x 3.8) nothing else happens. Past that the head turns after the gun at `ViewChase` deg/s per degree, easing in and out (`ViewChaseEase`). What the gun gives up the view takes, so the gun goes on pointing at the same thing. |
| 3. Camera | `Tick` | Its own smoothing (`GunViewSmoothing`) on top. The gun is told how far behind the camera is (`UpdateFreeAim`), so the lag is only in the picture, not in the aim. |
| 4. Arms | `AGun::ApplyFirstPersonOffset` | The gun is a weight on a spring (`FreeAimHz`, `FreeAimDamping`): it's late off the mark and swings slightly past. |
| 5. Shot | `AGun::GetBarrelDirection` | Bullets leave along the barrel as it is that instant: breathing, tremor, footsteps, a turn it hasn't recovered from. The random cone is only what a pistol really does (0.15 deg aimed, 0.5 hip). |

## Pose

- **Hip**: out at arm's length (42 cm), near the middle, not tucked in the corner. Elbows out (`PistolElbowPole`), so the forearms make a wide triangle; closer in with the sights up (`PistolElbowPoleAimed`), or the wrists can't bring the palms round.
- **Walking**: 1.5 s after it was last wanted it sinks to the bottom of the picture (`LowOffset`, `LowAfter`), and comes up when you aim or fire.
- **Grip**: every shot works it loose (`Strain`). When it goes quiet his support hand comes off and takes hold again (`TakeGripAgain`). Tired, hurt or frightened hands shake more.
- **Aimed**: sights 32 cm from the eye, on the eye line, hardly any zoom (`AimFOVAdd` 8). It swings about the *eye* when aimed, so the
  sights stay lined up wherever on the screen they're pointed; from the hip it swings about the chest (`FreeAimPivot`).
- **Sight picture**: the back sight's 3 mm taller than the front one, so the gun's tipped up 1.15 degrees to level them (`SightTiltDeg`) and
  sighted in to match. Breathing swings gun and sights together about the eye; it doesn't pull them out of line.
- **On the way up** it comes in, cants, and goes a touch high before it settles (`AimSeconds`).
- **Never the same twice** (`UpdateHold`): after every aim, reload, string of shots, or 5-13 s, it settles somewhere slightly different.
- **Running**: in to the chest, muzzle down and across (`CarryOffset`, `CarryRotation`).
- **Reloading**: each one is held at its own angle, and he looks down at it.

## How many are left

There's no counter. Tap R to reload; **hold R** and he turns the gun over and feels the weight of it (`AGun::Feel`): full, nearly full,
about half, a few left, one in the chamber, empty. With the crosshair switched on in the settings the number comes back as well.

## Recoil

Sums, not an animation (`AGun::KickBack`, numbers per gun in `AHGunSpec.cpp`): momentum, weight, how far the bore sits above the hands, how much of it goes into
a shoulder. An automatic kicks three times (the bullet, the slide stopping, the slide going home and dipping the nose); the others once, all of it.
Every shot varies a little in size, speed, damping and twist (`ThisKick`). It goes gun, wrists, arms (`ArmTip`, late), view. A gun with a stock is pushed
further and comes back slower.

## The six of them

| Kind | Gun | How it's fed (`AHGunWork.cpp`) | Where it is |
|---|---|---|---|
| 0 | Pistol | magazine | from the start |
| 1 | Revolver | cylinder out, empties knocked out, six in, shut | quarters |
| 2 | Pump shotgun | one shell at a time, stop whenever | archive |
| 3 | Submachine gun | magazine, foregrip | lockdown |
| 4 | Sawn-off | broken open, two at once | farm |
| 5 | Guard carbine | magazine, handle | lockdown |

Models: `Tools/build_guns_blender.py`, imported by `Tools/import_guns_ue59.py`, put on the floors by `Tools/place_guns_ue59.py` (run it again after rebuilding a floor).
Sounds: `Tools/gun_shots.py`. Our own designs, no real makes.

**Hands** follow what the gun tells them (`FHandWork`): where the thing is, which way round, how thick. `Easy` lets a hand turn about something small to
save the wrist: with it off, loading a shell bent the wrist 54 degrees past what one does. `Tools/handsim` works the poses out offline and agrees with the game.
The arm hair's hidden while there's a flash: it needs a few frames to add up to hair, and in one frame it's black crumbs.

## Looking at it

`ah.GunTest` in the console moves the mouse, aims, shoots, walks, runs and reloads by itself, the same every time, and films it to
`Saved/dev/shots/gun` (`ah.GunTest 0`: just the numbers). `track.csv` has where the mouse, gun, view and camera pointed each frame.

## If it feels wrong

| It's | Change |
|---|---|
| too loose, hard to hit anything | `FreeAimEdgeDeg` down (12 x 7), `FreeAimHz` up |
| too heavy | `FreeAimHz` up (4.5, 6), `ViewChase` up |
| making you seasick | `ViewChase` up (10), `GunViewSmoothing` up (18), `FreeAimYawDeg` down (4) |
| not loose enough | `FreeAimEdgeDeg` up (20 x 12), `ViewChase` down (5) |

## Shooting and loading, 30 December

- **The shotgun's loaded off its own side** (`SideLeft`, `AHGuns::SideShell`). Six in loops, front one first, brass down, because that way round the hand that pulls one has it lying the way
  the gate wants it. When they're gone it's his pocket. They're filled up again while the gun's away.
- **The sawn-off's loaded at arm's length**, tipped back. Close to, his arm was across the whole picture.
- **Ring sights** on the three long guns (`SM_AH_<Gun>_Rear`): 1.1 cm to look through. The front dot's brighter than anything behind it.
- **The flame lasts 0.042 s** and dims half way. At a sixtieth of a second half of them were never seen. An automatic's flash glows from shot to shot (`MuzzleFlashLasts`): hard on and off
  thirteen times a second and the picture never finishes drawing one before the next.
- **Fingertips dig in** (`GunTipPress`). Lying along the grip measured fine and looked like pegs.
- **The mic** (`UAHMicComponent`) takes 11 ms to shut, so the crack gets by, and the echo sinks to 0.42 in half a second (`EchoSinks`). A second shot stands 7 to 11 dB out of the first
  one's echo; it was 4 to 9.
- **TSR's anti-flicker is off** (`AAHPlayerController::ApplySettings`): it held on to pictures of the last flash and the floor came apart in flakes.
- **Bars** only when he's hurt, hungry or out of breath.
