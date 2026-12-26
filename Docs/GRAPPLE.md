# Grabbing, holding and slamming enemies; the free arm; real movement

## Controls
- **V or middle mouse (hold)**: reach out with the left hand and take hold of whatever you're looking at.
- While holding: **RMB + mouse** swings them, **LMB while swinging** = slam (the way you're swinging, else into the
  wall in front, else the floor), **LMB** alone = hit them with the weapon / fist / gun in the other hand.
- **Let go**: drops them, or throws them if they were moving.

## Weak points (melee; bullets keep their own multipliers in ABullet)
Head x2 (one blow >= 34 = knocked down), throat x1.6 (longest stagger), torso x1, limbs x0.65.
An arm that takes 30 breaks: it hangs loose (really simulates) and the enemy hits for 40% less per broken arm.
A leg that takes 30 breaks: it drops, and limps at 55% speed for good. A standing enemy is hit on its capsule, so
`AEnemy::ResolveZone` carries the blow on through and picks the limb nearest its line.

## Handholds
Throat (10 s to fight free, can't hurt you), head (7 s), arm (5.5 s), collar (5 s) - from an arm or the collar it still
claws you. x1.5 from behind, longer the more hurt it is, shorter the more tired you are. Slams and hits loosen its
fight. On the floor you can also take a leg and drag. Corpses can be held, dragged and thrown. Not the Gaunt.

## How it works
- `UGrappleComponent` (pawn): the hand is a mass on a spring whose force is capped at a real pull, carrying a share of
  the body's mass. The body hangs off it by a hard joint (`UPhysicsHandleComponent`, soft constraint OFF - a soft one
  sags with a whole ragdoll on it) at the exact spot you grabbed.
- `AEnemyBody.cpp`: Animated -> Held / Down -> GettingUp -> Animated. Held and Down are full ragdolls whose joints are
  driven towards the animation by `UPhysicalAnimationComponent`; the drive strength is how much fight is left in it.
- Slam damage comes from how fast the head / chest / hips were going into what they hit (physics hit events).
- Thrown bodies knock other enemies over.
- Getting up: the ragdoll's exact pose is handed to `UGauntAnimInstance::StartPoseBlend`, which eases into the clip.

## Real numbers used
| What | Real | Here |
|---|---|---|
| One-hand grip, men 20-25 | 541 N mean (Leyk 2007, n = 1,654) | `HumanGripNewtons` 541 x `ExperimentStrength` 1.8 |
| Head / trunk / arm / leg mass | 8.3 / 55 / 5.7 / 16.7 % of body (Plagenhoef) | the hand carries a 30-55 % share, not all 80 kg |
| Speeding up | exponential, tau ~1.2 s to ~8 m/s | `SprintTau` 0.8 s, `TopSpeedV0` 7.6 m/s |
| Backwards running | tested at 70 % of forward speed | `BackwardSpeedScale` 0.7 |
| Arm swing | mostly passive, opposite the leg, twice a stride below 0.8 m/s | the free arm's pendulum |
| Reaching | minimum-jerk path | the grab |

Set `ExperimentStrength` to 1 to feel what an ordinary person could do: hold on, just about, and not throw anyone.


## Changes after testing (25 Dec 2026)
- A held enemy keeps its feet under it (`TickBody`) and turns to face you unless you took it from behind.
- Slam damage comes from how suddenly head, chest or hips stop (`FeelForStops`), not from contact events; nothing counts
  for the first 0.25 s after it goes limp.
- Floor slams bend you at the waist (`SlamStoopCm`), your view follows them down (`WatchPitch`), and you let go at the bottom.
- A throat is wrapped like a handle: every finger closes until it touches (`Throat*` in UOperatorArmsComponent).
- An enemy standing up inside you eases you apart; falls hurt by the height you really fell.
