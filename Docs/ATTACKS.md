# How things hit you

Code: `AEnemyBlows.cpp` (doing it), `AHMoves.cpp` (who does what, one line each), `AHOwnAttacks.cpp` (what only one of them does), `MyFPSPawnHurt.cpp` (your end of it),
`AHMetaHumanBodyComponent.cpp` (what it looks like), `AHMotion.cpp` + `Tools/mocap/make_moves.py` (the movements).

Every blow is four things:

| | what | how long |
|---|---|---|
| **The tell** | It makes a noise, turns with you, pulls back and hangs there. Sometimes it hangs on to it a bit longer | never under 0.5 s |
| **The hit** | It picks where you are at that moment and goes there. It only counts if the hand, head or foot really touches you | 0.11 to 0.45 s |
| **The opening** | Off balance. It can't turn, and everything does a third more | 0.45 to 1.4 s |
| **The rest** | It goes round you, looking for a way in | about a second |

What you can do about it: step back or aside, duck, hit it first (a solid blow stops it), guard (a sixth of it gets through, and it costs
stamina), guard at the last moment (nothing gets through, and it staggers), or catch the arm (V).

- Two at a time, never in step. The others circle.
- A guard doesn't cover your legs, your sides or your back. Some things go straight through one (`bThrough`).
- Get between it and another of them and it can hit the wrong one.
- `ah.DebugBlows 1` draws what's coming and says what became of it.

## What only one of them does

| who | what | what helps |
|---|---|---|
| **The Starved** | Goes down on its hands, sniffs, then leaps with everything it's got and hangs on by its teeth | Step aside while it's sniffing: it lands on its face |
| **The Redcap** | Your legs first, then the cleaver, because now it can reach | Don't be on the floor |
| **Rawhead** | A hook that pulls you in, and something waiting when you get there | If it misses, it takes him round with it. Go for his back |
| **The Bloom** | Comes down on you like a tree would. You hear the leaves go first | It's a long time getting back up |
| **The Lodger** | Your throat, and back to his with you | V, or hurt him before the wardrobe shuts |
| **The Caller** | Breathes in through that thing on the front of it, every time, just before | Listen |
| **Wardens** | One goes round the back and holds you, the other one hits you. By himself he only hits you | Keep them both in front |
| **Lookers** | Over your head, all of them, at the same nothing. They never look at you | They're as easy to walk round as they look |
| **Visitors** | A hand, held out | Don't take it |

## Your end of it

`MyFPSPawnHurt.cpp`. It goes through you in the order it does in life: your head first, your shoulders 45 ms later, your arms at 85, your legs at 150.
Then, for as long as it's coming, your hands are up in front of your face, on the side it came from (`UOperatorArmsComponent::HandsToFace`).

An arm that's been hit enough goes dead for a while and hangs there. The left: no reloading, no catching hold of anybody, one hand on the gun. The right: the
gun droops and wanders, and whatever you're swinging has half of what it had.

## The end of you

`AHDying.h`. Nothing's animated: it's a weight on two hinges. Your knees give (`Kneeling`), and then the rest of you goes over sideways like a pole, slowly and then not slowly, so your
head is the last thing down and the quickest. It looks round before it falls and picks whichever way there's room for, facing whatever did it if it can: you see its feet. With a wall in
the way you go down the wall and end up sat against it.

Whatever you were holding is let go of and lands where it lands (`AAHDropped`). Your hands are `UOperatorArmsComponent::HandsToFloor`: the one you're lying on stretched out with its palm up,
the other one down in front of it. They jump a few times. The lids shut once as you land and once slowly after that, your eyes go from whoever it was to your own hand, the colour and
the sound go, and then the lids shut and stay shut (`EyesShutAfter`). A click, F or Space after a second and a half gets on with it.

Whoever did it comes over (`AEnemy::StandOver`). It walks up to your face, gets down on its haunches (`GetBentOver`: hips down, back over, feet where they are) and puts a hand out to
see whether you'll do anything. Your eyes stay on it instead of going to your hand, and stay open a bit longer (`EyesShutAfterThem`). The Starved doesn't put a hand out. The others
stop where they are and watch. `bBends` is off for anything that couldn't get up again.

Then you're back at the last thing you got done, and your eyes open (`AHMemory.h`, Docs/FLOORS.md).

## Who moves how

`FAHManners` in `AHMoves.cpp`: how it waits, how it gets about (slow to fast), how it comes for you, and the blows it knows. `AEnemy::MovesLike`
says which. Husks come in four sorts, picked by who's standing next to whom, and half of them limp on the other leg.

A name with `*` in front is one of the old zombie clips. `=` holds the first moment of a move. Anything else comes from `Content/Moves/AH_Moves.bin`
(CMU motion capture, free to use; `make_moves.py` cuts it up). Moves keep how far each bone turned, so they fit anybody on that skeleton, and how fast
the floor was going by at each moment, so a bad leg really is slower than a good one and feet don't slide.

For a packaged build, add `+DirectoriesToAlwaysStageAsUFS=(Path="Moves")` to `Config/DefaultGame.ini`.

## Backs, weight and dying (30 December)

- **The back**: in the CMU files `LowerBack` sits exactly on `Hips` and `Neck` on `Spine1`, so working the back out from where the joints *are* gave everybody a
  rod for a spine. `make_moves.py` uses how the joints are *turned* now: spine, shoulders, wrists and toes. If somebody ever walks like a plank again, look there.
- **Weight** (`AEnemy::GetWeight`, `Sense` in `AHMetaHumanBodyComponent.cpp`): -1 is all of it drawn back, 1 is all of it thrown at you. Hips, shoulders and knees follow
  that on top of the clip, a bit differently every time (`FBlow::How`).
- **After a blow** it plays out at its own speed and then it's over (`IsSwingSpent`): they back off, give ground, go round or come on (`FBlow::After`; nobody stands there longer than 0.4 s, here or in `Hover`), still unable to
  hit you till `Open` is up. It used to be stretched over all of `Open`, which was a statue.
- **After you**, they lean into it (`Keen`), less if the clip's stooped already (`FAHMotion::Stoop`). Each of them stands a bit crooked in its own way.
- **Dying**: the clip has the knees going and the backside hitting the floor, and that's all that's used of it. The man they filmed rolled over backwards on a mat, feet in the
  air, so as soon as the hips are down or a foot comes up it's handed over to physics (`FallFrom`, in `AEnemy::Tick`). From there every drive on every joint is off (`SlackenJoints`),
  there's a drag that's gone in half a second (`SlackFor`), the shins don't push against the rest of him, and nothing dead goes up faster than 35 cm/s. `ah.DieTest <class path>` kills
  eight side by side with something different left out of each and writes it down; `ah.Joints` says what each joint is doing.
- **Holding you**: they bring their face down to yours and your head's pulled round to it (`HoldDown`).
- **Can see you, can't get to you** (`AEnemy::Barge`, `Scramble`): swings from there if it reaches, shoves straight at you, or goes over whatever's in the way (28-148 cm).
- **The one nearest you** has a cold edge of light on it (`UBodycamTorchComponent::TickEdge`), on lighting channel 2, so nothing else gets it.

