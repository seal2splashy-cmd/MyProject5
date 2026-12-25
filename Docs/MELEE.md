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

The poses are solved, not drawn: `Tools/meleesim/tunepath.py` moves each swing's key poses until no wrist, forearm or
elbow is asked for more than a person's can do anywhere along it, with the blow still passing through the crosshair.
`motion.py` plays them through the same springs and counts the frames over the limits (0 for every weapon); `swing.py`
draws them from the eye.

## Hands

A handle runs **diagonally** across the palm (`MeleePalmDiagonal`, 26-42 degrees), and each frame `AHErgo` picks how each hand sits round
the handle (as far as the weapon's `GripSlip` lets it) and where the elbow goes, whichever pair asks least of the wrist
and the forearm's roll together. Fingers keep the shape of the hold through a swing. Axe and machete handles are oval
(`ModelGripDeepCm`). Both hands must be within reach: his arms are 56 cm shoulder to wrist and the chest leans at most
9 cm, so a pose that puts the lead hand more than about 50 cm ahead leaves the fingers closing on air.

A **fist** is posed joint by joint (`FistFingerDegrees`, `FistThumbRoot`, `FistThumbBend`): fingertips pressed into the palm,
thumb folded over the outside of the index and middle fingers' middle bones, below the knuckles that hit, the wrist
straight. That's how boxing and MMA coaches teach it (a thumb inside the fist, or sticking up, gets broken). It's held
closed but loose in the guard and squeezed as the hand speeds up. Each joint turns about its own hinge, read from the bent
rest pose of the skeleton (`DigitHinge`); the thumb's points across the palm, about 75 degrees away from the axis used
before. `Tools/meleesim/fist_solve_run.py` finds the angles on the hand's own skin, `handle_thumb.py` the same for handles.

**Punches** are driven the same way (`AMeleeFists::Drive`): the shoulder loads for 55 ms, the fist goes out in 85, turns
over as it lands, stays 30 ms and comes home to the chin. A click alternates jab and cross; flick across for a hook from the
other side, up or down for an uppercut; hold to load it up. Hips and shoulders turn the view, the
other hand pulls in to the cheek, and it can go as soon as the last one is on its way back.

## Models

`Tools/build_melee_weapons_blender.py` models, unwraps and bakes all four (2K colour, normal, occlusion/roughness/metal)
from measurements; nothing is downloaded. `Tools/import_melee_weapons_ue59.py` brings them into
`/Game/AnomalyHunter/Weapons/Melee`. Until that has been run the old engine-shape versions are shown.
