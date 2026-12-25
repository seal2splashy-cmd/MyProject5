# Melee

Pipe, crowbar, machete, fire axe and fists. `AMeleeWeapon` (physics, swings, hits), `MeleeWeaponTypes` (the numbers of
each one), `UMeleeCombatComponent` (input, impact effects), `UOperatorArmsComponent::FitMeleeHands` (hands on handles).

## Using them

| | |
|---|---|
| **LMB** | Swing. Forehand, then backhand, and so on; flick the mouse left, right or up/down as you click to choose |
| **Hold LMB** | Wind up overhead, let go for a heavy blow (1.6x damage, more stamina). RMB while wound up = feint |
| **Hold RMB** | Steer the weapon with the mouse as before; LMB jabs |
| **2** | Next weapon. **V / MMB** grab, see GRAPPLE.md (a two-handed weapon is then swung with one hand: slower, weaker) |

A click a little early follows straight on from the current swing. Tired arms (under a third of stamina) swing slower.

## How a swing works

`FMeleeMoves` holds camera-space key poses (main hand, blade direction, edge direction): carried, sprinting, and wind-up /
hit / follow-through for three swings, for two hands and for one. The weapon is **not** moved along them. They are what
the springs in `SimulateHand` are asked for: hand position and weapon rotation both have mass, so the head trails the
hands, whips through and settles by itself, turning the camera swings the head, a hit on flesh drags, and a hit on a wall
throws the weapon back and ends the swing. Speed at the tip comes out at 16-24 m/s; damage is still "speed into the
surface x mass". The view turns with the body, and you step into the blow.

The poses were tuned in `Tools/meleesim/swing.py`, which runs the same springs against the Operator's real arm lengths
and draws it from the eye: `python swing.py pipe 4` prints peak speed, reach and wrist angles and writes a film strip.

## Hands

A handle runs **diagonally** across the palm (`MeleePalmDiagonal`, 26-42 degrees), and each hand may turn round the handle
by the weapon's `GripSlip`, so the wrist lines up with the forearm. Axe and machete handles are oval
(`ModelGripDeepCm`). Both hands must be within reach: his arms are 56 cm shoulder to wrist and the chest leans at most
9 cm, so a pose that puts the lead hand more than about 50 cm ahead leaves the fingers closing on air.

A **fist** is posed joint by joint (`FistFingerDegrees`, `FistThumbRoot`, `FistThumbBend`): fingertips pressed into the palm,
thumb folded over the outside of the index and middle fingers' middle bones, below the knuckles that hit, the wrist
straight. That's how boxing and MMA coaches teach it (a thumb inside the fist, or sticking up, gets broken). It's held
closed but loose in the guard and squeezed as the hand speeds up. Each joint turns about its own hinge, read from the bent
rest pose of the skeleton (`DigitHinge`); the thumb's points across the palm, about 75 degrees away from the axis used
before. `Tools/meleesim/fist_solve_run.py` finds the angles on the hand's own skin, `handle_thumb.py` the same for handles.

## Models

`Tools/build_melee_weapons_blender.py` models, unwraps and bakes all four (2K colour, normal, occlusion/roughness/metal)
from measurements; nothing is downloaded. `Tools/import_melee_weapons_ue59.py` brings them into
`/Game/AnomalyHunter/Weapons/Melee`. Until that has been run the old engine-shape versions are shown.
