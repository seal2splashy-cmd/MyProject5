# Real motion: how the arms, hands, head and gun move

The player's movement is measured, not made up. Two sources:

## 1. Motion capture (walking and running)
`Tools/mocap/measure_gait.py` goes through the Carnegie Mellon Graphics Lab motion capture library (BVH conversion by
Bruce Hahne, free for all uses), finds every clean, straight, steady stride and lines them up by footfall.
`Tools/mocap/fit_gait.py` averages them by speed (each person counts once) into `Source/MyProject5/AHGaitData.h`:
409 walking and 46 running strides from 48 people, as a mean and three harmonics per signal.

    git clone --depth 1 https://github.com/una-dinosauria/cmu-mocap
    python3 Tools/mocap/measure_gait.py cmu-mocap strides.npz
    python3 Tools/mocap/fit_gait.py strides.npz Source/MyProject5/AHGaitData.h

| What it drives | Where | Main knobs |
|---|---|---|
| Camera path and turn | `AMyFPSPawn::UpdateGait`, Tick | `GaitHeadPath` (1.5 = above life size on purpose), `GaitHeadTurn`, `GaitChestTurn`, `GaitAimScale`; the player's own HEAD MOVEMENT setting scales all of it |
| Heels landing | `AMyFPSPawn::KnockHead` | `StepKnock`, `StepKnockRun`, `StepKnockHz` |
| Standing still | `AMyFPSPawn::Tick` | `IdleSway` |
| Gun carried by the chest | `AMyFPSPawn::UpdateGunSway` | `GunFollowsChest`, `GunSteadiness` |
| Shoulders behind the arms | `UOperatorArmsComponent::UpdateBody` | `GaitBodyScale` |
| Free arm: shoulder, elbow | `UOperatorArmsComponent::DriveFreeHand` | `bMeasuredSwing`, `SprintLiftDegrees` |
| No two steps the same | `UpdateFootsteps` | `StepTimingSpread` 3.2 %, `ArmSwingSpread` 13 % (both measured) |

The game is faster than people: its 3 m/s walk uses their brisk walk (1.95 m/s), its 6.5 m/s sprint their run (4.3 m/s,
the fastest there is enough data for). The extra hand lift in a full sprint (`SprintLiftDegrees`) is NOT measured.
`bRealGait` / `bMeasuredSwing` off = the old sine waves.

## 2. Published measurements (hands)
| Fact | Number | Source | Used for |
|---|---|---|---|
| Relaxed hand: joint bends per finger | index 29/29/10, middle 32/30/11, ring 25/34/9, little 32/37/13 deg | Lee & Jung 2014 | `Rest*Degrees` (ring knuckle 29 here, so it doesn't stick up) |
| Wrist back = fingers curl | about 0.28 deg of middle joint per deg of wrist | worked out from the same table | `TenodesisGain` |
| Fingers drag each other | e.g. little -> ring 64 %, index -> middle 21 % | van den Noort et al. 2016, PMC5167409 | `AHEnslaving` (re-grips, fidgets) |
| Hand widest at ~60 % of a reach | | Paulignan et al. 1991 | `UGrappleComponent::GetHand` |
| Pistol wobble: 1-4 Hz and 8-12 Hz, worse one-handed | | Kelleran et al. 2016 | `WanderDegrees`, `TremorDegrees`, `OneHandedWobble` |

Loose wrist (`WristFlopHz`), finger lag and fidget sizes are tuned by eye.

## Skin, muscle and smoothness (AHArmsSkin.h)

- **The drawn arms are a normal skeletal mesh.** The arms component works out the bones but a poseable mesh never runs
  the body's post-process blueprint, so the MetaHuman's muscle and skin correctives (ABP_Body_PostProcess, RigLogic)
  were off in first person. `UAHArmsSkinComponent` takes the pose, runs them, then adds the extra forearm girth.
  `bBodyCorrectives` off = the older hand-made helper joints.
- **Nothing jumps.** Four things used to: the finger springs were clamped to within 4 degrees of a new target (a finger
  told to open 20 degrees did 16 of them in one frame); the elbow was picked from 25 samples 7.5 degrees apart; muscle
  girth had an on/off threshold; and changing hold swapped wrist, knuckle and thumb angles at once. Now fingers are
  sprung against the hand (`PoseFinger`), the elbow glides (`GlideElbow`), flesh takes about a tenth of a second
  (`MuscleSpeed`), and a changed hold keeps the hand's place and speed and lets the difference die away (`EaseHand`).
- **Skin texture.** It is a 4K virtual texture; its tiles are asked for ten times a second so they stay loaded
  (`bKeepSkinTexturesLoaded`), and texture pools no longer grow by themselves (growing one reloads everything on screen).

