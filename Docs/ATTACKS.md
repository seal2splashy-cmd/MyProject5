# How things hit you

Code: `AEnemyBlows.cpp` (doing it), `AHMoves.cpp` (who does what, one line each), `MyFPSPawnHurt.cpp` (your end of it),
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

## Who moves how

`FAHManners` in `AHMoves.cpp`: how it waits, how it gets about (slow to fast), how it comes for you, and the blows it knows. `AEnemy::MovesLike`
says which. Husks come in four sorts, picked by who's standing next to whom, and half of them limp on the other leg.

A name with `*` in front is one of the old zombie clips. `=` holds the first moment of a move. Anything else comes from `Content/Moves/AH_Moves.bin`
(CMU motion capture, free to use; `make_moves.py` cuts it up). Moves keep how far each bone turned, so they fit anybody on that skeleton, and how fast
the floor was going by at each moment, so a bad leg really is slower than a good one and feet don't slide.

For a packaged build, add `+DirectoriesToAlwaysStageAsUFS=(Path="Moves")` to `Config/DefaultGame.ini`.
