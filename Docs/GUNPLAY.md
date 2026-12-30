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

An impulse, not an animation. The gun turns up about the wrists (`FlipDeg`, 6.5 deg, highest about 45 ms after the shot), dips slightly
below where it was on the way back, and shoves the arms back 2-3 cm. The head only gets `RecoilToHead` of it. `RecoilClimb` of the
kick stays in the gun: it walks up the view, and the view follows when it's got far enough.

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
