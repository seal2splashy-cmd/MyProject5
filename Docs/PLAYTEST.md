# Playtesting

Open a map in `/Game/Maps`, press Play. Starting on the hospital and riding the lift is the real game; pressing Play on any other floor starts you there with every weapon.

| Floor | Map | To get out |
|---|---|---|
| Hospital (the tutorial) | `AH_Hospital_F1` | two fuses for the lift, then its switch |
| Quarters | `AH_Quarters` | your card, punched three times: bath, dinner, bed |
| Farm | `AH_Farm` | turn off the lamps in all four halls |
| Archive | `AH_Archive` | shut three things back in their vaults |
| Lockdown | `AH_Lockdown` | power, a code, two keys, then four minutes |

`TestArena` is the empty room: `ah.Fight AHWarden 1` puts one in front of you.

## Keys
| | |
|---|---|
| WASD, Shift, Ctrl, Space | walk, run, crouch (slide if you're running), jump / climb |
| F, T | use whatever you're looking at, torch |
| LMB | swing (hold it for a heavy one), fire, or jab while you're guarding |
| RMB | guard and steer with the mouse, or aim |
| V or middle mouse | hold to grab, let go to throw |
| 1, 2, R | gun, next weapon, reload |
| X (hold) | your own arm |
| Q / E, Z / C | tilt your head, lean |
| Esc or P | pause and settings |

## Things that changed and are worth an opinion
- **You die at the last thing you got done**, not the start of the floor. A heartbeat, top right, means it's been remembered. Whoever was dead stays dead.
- **What's on you goes up in the lift with you**, and there are weapons lying about to find: the pipe is in the hospital, the gun isn't until the quarters.
- **Every attack** pulls back first, picks where you are, and leaves an opening after. Guard at the last moment and it staggers.
- **An arm that's hit enough goes dead** for a while.
- **Dying** takes about nine seconds, and whoever did it comes over. Click, F or Space after a second and a half skips it.

## What I'd like to know
1. Where did you get stuck, or not know what to do next? (The floor and roughly which room is enough.)
2. Anywhere too dark to play, or too bright to be frightening?
3. Is anybody unfair? Is anybody boring?
4. Lockdown's four minutes: too hard, too long, or about right?
5. The phone in Lockdown: each call you don't answer still kills you the way it says. Fair?
6. The Table in the quarters: too hard?
7. Anything that stutters. Press ` and type `stat unit`, and tell me the biggest number.

## If you're stuck
Press ` for the console.

| | |
|---|---|
| `God` | nothing hurts (again to turn it off) |
| `ah.Mark` | remember it from here |
| `ah.GoTo x y` | go somewhere: the metres on the plan in `Docs/Preview` (`quarters_plan.jpg`, `farm_plan.jpg`, ...) |
| `ah.Night 1`, `ah.Punch`, `ah.Drain` | quarters: lights out, a full card, empty the baths |
| `ah.Farm all` | farm: every hall off |
| `ah.Archive home all` | archive: everybody back in |
| `ah.Lockdown power`, `code`, `order`, `open` | Lockdown: do that bit |

If the editor closes on you: `Saved/Logs/MyProject5.log` is what I need, and what you were doing.
