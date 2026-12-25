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

## Hitting somebody

The capsule round an enemy doesn't count: blows and bullets go for the shapes of its body (`AEnemy::SeePastCapsules`, `HasBodyShapes`), and parts
that are gone aren't there to hit (`IsFleshThere`). Anything without body shapes (Teke Teke) is still hit on its capsule.

- **Aim** (`TakeAim`, `SteerSwing`): as the strike starts, the arm, leg, head or chest under the crosshair (or nearest to it, up to 22 cm off) within
  `SwingReach` becomes what the swing is for. The hand's path moves by up to `SwingSteer` (30 cm; 21 forwards) so the edge passes through it, following it
  if it moves, and if it's too far away you step in. Set `SwingSteer` to 0 for no help at all.
- **The whole edge** is swept against bodies (`SweepFlesh`, a capsule along the blade, `FleshRadius` thick). It used to be four points 15 cm apart, and
  an arm fits between them.
- Damage comes from how fast the edge is moving, not only how straight it goes in: a blade drawn across somebody opens them (at least 72%), something blunt
  slides off (45%).

## Cutting

A blade is a plane: along the edge, and the way it's moving (`AEnemy::Slice`). Where that meets the skin a gash opens there and at that angle, `BladeDepth` cm
deep for each point of damage times the weapon's `Sever`, with fat, muscle and bone inside it. Another blow into the same cut (within 4.5 cm, much the
same angle) deepens it; cuts round the same place add up. Three quarters of the way through, the limb comes off along that plane (AHFlesh.h). A machete takes
an arm in one or two and a leg in two or three; the fire axe mostly in one. Cuts draw shut in about 45 seconds.

The neck works the same way, and that one kills (`AEnemy::LoseHead`, `AAHTornHead`). Bullets leave a small open hole instead of a cut.

What's inside a cut is hung on the same bones as the skin round it (`FAHFlesh::Pin`, `UAHFleshPiece::Bend`), so it stays put however the limb is bent.

For testing, on the nearest enemy: `ah.Cut <0-3 arm l, arm r, leg l, leg r, 4 neck> <along 0-2> <lean, degrees> <depth, cm>`.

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

## What's inside

An opened belly lets the guts out. Arteries squirt with the heart and fade over some seconds; pools keep growing meanwhile. A limb torn off by hand leaves a ragged end
with splintered bone, a blade leaves a flat one. A body can only grow back so much (0.9 to 2.3; an arm takes 1, a leg 1.4, a forearm 0.6, a shin 0.84): after that what comes off stays off.
