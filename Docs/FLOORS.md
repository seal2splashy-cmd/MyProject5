# The floors

The whole way up. The hospital is the tutorial; every floor after it is about ten times the size. Everything here was agreed as an idea on
26 December 2026. *Open* = not decided.

**The turn:** the door was never there to keep you in. It was keeping them out. Outside has been lost for a while. So the higher you get,
the less you meet things people made and the more you meet things that got in.

## Clues that build, one step a floor
| | On the way up | On the surface |
|---|---|---|
| The Tall Guest | a very tall figure in the background of every mural, nearer on each floor. It never does anything | you meet it |
| The Hum | a drone in the walls, louder every floor, until it hurts | what makes it |
| The announcements | "lights out" over the speakers in the quarters | in Lockdown you find the wires, and they go up. Nobody in the building was ever talking |
| Your hunger | the game counts what you've eaten that was human (`AMyFPSPawn::Eat`) | the starved ones take you for family |
| What you tore off | the game counts your lost limbs | the last boss is made of them |

Our own designs, always. Siren Head and Slender Man belong to people; the Announcer and the Tall Guest are ours.

## 5. The hospital (built: the tutorial)
Teaches: tearing, growing back, being quiet (Teke), answering (the smiling woman), pulling something apart (the Choir), stamping (Leftovers).
Bloom, Hat Man, the Caller and Patient Zero have moved up the building. *Open:* what guards the tissue bank fuse now.

## 4. The quarters: where they kept you all
A holiday camp, underground. Plan: `Docs/Preview/quarters_plan.jpg` (`Tools/quarters_plan.py`).
- **Look:** a high street with a painted sky, sunset murals, orange carpet gone black, a birthday dinner still laid, a pool like ink.
- **Rule:** lights out. A cheerful voice, then ninety seconds of dark, every few minutes. Everybody who lives here gets up and does what they always did.
- **The way out:** the lift wants your card, punched three times: **bath** (the baths), **dinner** (the canteen), **bed** (a bedroom, at lights out). Any order.
- **New way to fight:** the room. Oven doors, laundry presses, hooks, a drained pool, a wardrobe slammed shut.

| | What it does | How it ends |
|---|---|---|
| Residents (common) | sit where they were left while the lights are on. In the dark they walk their old round, and they mind you being in the way | they grow back: use the room |
| The Lodger | folds itself flat and lives in furniture. It's always behind you, in the last thing you looked at | it needs somewhere to hide. Shut it in and crush what it's in |
| Hat Man | a hole in the dark the shape of a man. Stands in the doorway at lights out; look straight at him and he's nearer | two mirrors facing each other, him between (dance hall) |
| Red or Blue | a voice in the next cubicle: which paper? Red cuts, blue chokes | refuse both, kick the door in, pull the chain: it's made of wet paper |
| The Drowned | under the water, longer than she should be | drain the baths. Out of water she folds up |
| The Table (boss) | eight people who sat down to dinner and grew together. Runs like a centipede | get it in the kitchen doors, split it, and both halves keep coming |
| The Extra | four survivors in the chapel. You count five | work out who. Get it wrong and you've killed a person |
| The Knockers (not enemies) | miners as high as your knee, in the walls. They knock before something bad | feed them and they knock more. Steal from them and they lie |

## 3. The farm: where they grew the parts
Violet lamps, racks of hands on stalks, a meat line still moving. **Rule:** things grow in the light, so you want it dark. **Fight with:** fire, nitrogen, butcher's tools.
Bloom (heals under lamps; freeze, smash; gives the club arm) · the Flock (blind organ animals; harmless till one panics) · the Orchard (a tree of arms, hearts for
fruit; it feels every bite) · the Starved (turning; hunts by smell, stronger as it eats) · Redcap (his cap must stay wet).

## 2. The archive: where they kept the anomalies
A concrete hall with a hundred open vaults, and little worlds in them. **Rule:** every door has a card with what's in it and how it works. **Fight with:** each other.
Built: `Docs/ARCHIVE.md`. Four vaults stand open and empty, and the lift won't answer until three of their owners are shut back in.

## 1. Lockdown: where they sealed you in
Built: `Docs/LOCKDOWN.md`, `/Game/Maps/AH_Lockdown`. A painted meadow, barricades, a giant door with one crack of daylight. **Rule:** they've been waiting for you. **Fight with:** guns, against something that learns (`ASmartEnemy`).
Wardens · Patient Zero (feed it your poisoned arm) · the Lookers (their eyes all point at one thing in the sky, and it's moving) · the Visitors (have to be let in) · the Announcer
(in the lift shaft) · **What you left behind** (every limb you tore off, grown).
*Open:* a last choice, to open the door or stay and hold it shut.

## In the lift
1. Something lands on the roof. 2. It stops with a gap. 3. The smiling woman's already in it. 4. The cable goes: climb, with the Announcer. 5. Daylight.

**Secret:** the floor that isn't there (the right buttons in the right order; a woman gets in; don't speak, don't look), and the platform (a station on no map; getting on is an ending).
The last operator: one voice on the internal phone, and you start to wonder.

## Making floors this size run
The hospital is 436 m2 and held 87 - 90 fps, limited by the processor. The quarters are about 5,000 m2. So: rooms load as you come near and unload behind you, repeated walls and floors
are drawn as one (instanced), the nav mesh is only rebuilt where a door moves, and nothing thinks while it's two rooms away.

## Dying, and going up
- **Dying** brings you back to the last thing you got done, not to the start of the floor. A single heartbeat, top right, means it's been remembered.
  What counts: a fuse (found, or put in), your card, a hole in it, a hall gone dark, somebody shut back in, power, code and order for the lock, and any weapon you find.
  You're back where you stood with what you had then (at least 55 health). Whoever was dead stays dead, whatever you'd taken is gone, and doors you'd unlocked are unlocked.
  Everybody else is back where they started. If one of them starts right where you'd be, or can see it, you wake up a bit further back the way you came.
- **Going up** takes what's on you with you: health (at least 65 by the time you're there), hunger, the torch and its battery, the gun and what's in it, magazines, and everything you hit with.
- **What you find where:** the hospital gives you a torch and, past the drop door, a length of pipe. The quarters: a crowbar (plant room), a fire axe (kitchen), and the gun, with eight rounds in it (offices).
  The farm: a machete (butchery). The archive's guard room and Lockdown's armoury have another gun, if you missed the first.
- Pressing Play on a floor above the hospital starts you with everything, for testing. Only the lift (or dying) carries things over.
- Code: `UAHMemory` (`AHMemory.h`). Tests: `ah.Mark` remembers it from here, `ah.Kit` writes what's on you to the log.
