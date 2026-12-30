# Game design

**The floors above the hospital, who lives on them, and the ending: `Docs/FLOORS.md`.** Where the two disagree, that one's newer.

Working notes for what the game is. Anything marked *open* hasn't been decided.

## The world
An experiment went wrong and let things through: anomalies (urban legends, internet mysteries) and
creatures out of folklore. People fought back with human trials. One trial put stem-cell ability into
every cell of the body, which gives regeneration, strength and control over your own genes.

You are one of the participants. Something went wrong, the facility has been dead for a while, and you
wake up in it. The goal is to get out. Much later, outside, there is a lush forest that isn't right.

**Why it's dead:** you did it. The last tape shows you. The people outside sealed the building on
purpose, so getting out means breaking the seal.

## Opening
1. Dark, sounds of pain. You wake on an operating table in a hospital-like room with broken lights.
2. A mirror: bloodied, muscular, stitched up, mouth torn wide past the cheeks. When you scream the
   cheeks tear, then heal slightly wider.
3. Out of the door, and it's an experimental facility.

First floor: a hospital floor, filthy, abandoned and dark. You scavenge to stay alive.

What the first rooms tell you, if you look:
- All your straps but one wrist were already cut, cleanly. Bare footprints that aren't yours lead from
  the table, through the scrub room, to the far end of the ward.
- The swab board says subject 19. Eleven clamps went in and ten came out: "Leave it. It closes on its own."
  The chest X-ray next to it shows the eleventh, and a second heart.
- *Open:* who cut the straps.
- The other X-ray, "day 6", is a hand with a smaller hand growing out of the wrist.

## Fighting: your body is disposable
- Limbs come off and grow back, yours and theirs.
- A torn-off arm is a tool: thrown as bait, jammed in a door.
- Grow it back differently: bone spikes, longer reach, a club.
- The cost is hunger. Eat, or stop healing.
- Every blow leaves its mark where it landed: cuts, holes, bruises, blood that runs down from them. They close over, on everybody.
- Without its legs it turns over and drags itself after you, until they've grown back.
- Two hands on two mouse buttons, to grab, hold and tear.
- Ammunition is rare. Hands are the main weapon.

Not doing: a "held together by stitches" mechanic. The stitches are only how you look.

## Enemies
Our own designs. Folklore and legends are the starting point, never somebody else's character.

**Other participants.** They regenerate too, so the fight is stopping them growing back.

| | What it is | How it dies |
|---|---|---|
| The Choir | patients grown into one thing, singing. Three stages: **the Vestment** (a robe of skin, faces and hands in it), **the Bellows** (a ribcage with two lungs, five heads; swells, then screams), **the Listeners** (seven heads on seven arms, fast) | pull it apart with both hands: five pieces of skin (its hands get hold of you while you do it), then hide from the scream behind something solid and burst the lungs while they're full, then pull seven heads off something blind that hunts by ear. It stops singing to listen. A thrown head is a noise |
| Bloom | keeps growing teeth, eyes, hands | burn or freeze it |
| Leftovers | a severed arm that carried on growing | crush it |
| Patient Zero | copies parts of whoever it touches | feed it your own poisoned arm |

**Anomalies.** Each has one rule, and finding the rule is how you kill it.

| | What it does | How it dies |
|---|---|---|
| The smiling woman (slit-mouthed; recurring) | asks if she is beautiful; nod or shake your head; running or hurting her makes it worse; remembers what you said | hold X at her: your own torn mouth. She's never killed, she's pleased, and leaves |
| Teke Teke | a torso that hunts by sound | lure it under a blast door |
| Hat Man | only there in the corner of your eye | trap it between two mirrors |
| The Caller | replays sounds you made | lead it with its own recordings |

### Teke Teke (`AAHTeke`)
A woman torn off at the waist, long arms, hair to the floor, eyes healed shut. No stitches anywhere. She can't see, so light and hiding
don't matter; noise does.
- **Listening**: up on her arms, still, turning her head. Don't move. **Something faint**: she comes to see, slowly.
  **Something loud**: flat out on her hands, 5.6 m/s. She's half deaf from her own racket while she runs: that's when you move.
- Where the noise was she feels about with her hands. Within arm's reach she finds you however quiet you are.
- She jumps at the noise, not at you. Move off the spot and she goes past.
- Anything works as bait: a door, a bullet into a wall, a thrown arm (she stops to eat it).
- Weapons put her down for 17 s, no more. A drop door landing on her is the end of her.
- You hear her nails on the tiles long before you see her.

**Drop door** (`AAHBlastDoor`, `AAHBlastPanel`): the button drops it in about half a second; raising it takes six, and the motor calls her.
First meeting: the corridor off the ward is a dead end until you raise the door yourself. She comes out under it as soon as there's room.
Press again while she's in the way.

## Skill tree
Real biology. Branches are the three layers an embryo is built from, and each is opened by the
real signal that tells a stem cell to become that layer.

| Ectoderm (syringe: Noggin) | Mesoderm (BMP4) | Endoderm (Activin A) |
|---|---|---|
| Myelin: brief slow motion | MSTN knockout: tear things faster | HGF: limbs regrow faster |
| Rhodopsin: see in the dark | LRP5: bones barely break | Trypsin: digest flesh to heal |
| PIEZO2: feel footsteps through walls | ACTN3: sprint and leap | CYP450: resist poison and gas |
| SCN9A block: no pain, no flinch | RUNX2: an arm can grow back as a bone spike | Surfactant: hold your breath |
| | FGF8: an arm that goes on growing | |
| | ACVR1: a fist of bone that never stopped healing | |

Yamanaka factors reset the tree. TERT is the last skill: an extra life, and more tumours each time.
Your hands look less human the deeper you go.

## Look of the UI
Made of flesh, lettered like an old anatomy book. Health is a strip of muscle, stamina a nerve,
hunger a stomach lining; what you lose goes black and dries out. Concepts:
`Docs/Preview/ui_concept_in_game.jpg`, `Docs/Preview/ui_concept_skill_tree.jpg`
(made by `Tools/ui`). Agreed. In the game: `AMyHUD`, `Tools/ui/game_assets.py`, `Tools/import_ui_ue59.py`. The bars and labels only
show while they have something to say. "Subject 19" on the title screen is a working title.

## Order of work
1. Sound (`Docs/AUDIO.md`). Test: you can tell what's near you with your eyes shut.
2. First playable slice: operating room, mirror, one ward. **Done.**
3. Tearing and regrowing. **Works**: limbs off (by hand; by blade exactly where it went through), growing back, eating, bait, wounds, crawling. Also works: an arm through the door handles
   (it holds until the bone goes; a leg lasts twice as long; one that isn't finished climbs out again), and food lying about.
4. Enemies, one at a time.
5. The whole hospital floor. Plan: `Docs/Preview/floor_one_plan.jpg` (agreed; the Hat Man roams the floor and is trapped in the washroom). The rooms are built and so is the lift: its two missing fuses are in the washroom (Slit) and the tissue bank (Bloom); once it has power it takes 38 s to come and the whole floor hears it. Most of who lives there is still to come.
6. Skill tree and story files.
7. Polish.

Steady 60 fps, checked at every step. Everything goes through the test arena first.

## The Leftovers (built)
An arm that didn't stop when the person did. There's no head on it, so shooting it is a way of buying time.

| | |
|---|---|
| Where from | some were already in the hospital; and arms you cut off can get up 28 - 75 s later (4 in 10 do), so what you leave behind matters |
| How it finds you | through the floor: standing still 1.3 m, creeping 3.3 m, walking 6.2 m, running 9.5 m |
| What it does | lies there until you've looked and turned away; runs on its fingers; leaps for the throat (one at a time) or takes an ankle, trips you and climbs; drops from ceilings (a drip is the warning) |
| Together | three or more tie themselves together by the nerves and run at you on their hands; one good blow scatters them |
| What doesn't work | blades and bullets: it lies there 6 - 10 s and gets up again |
| What does | your heel (F), your fist (V, hold LMB: about a second, longer when you're tired), a door you slam or a blast door, anything heavy |
| With no left arm | F, over and over: claw it off |

## What your arm grows back as (built)
The skill tree unlocks it, and the last thing you ate sets it off. It makes up its mind when it starts growing. Agreed.

| Eat | Unlock | You get | It costs you |
|---|---|---|---|
| ordinary meat | - | an arm | - |
| a crushed Leftover | FGF8 | an arm that keeps growing for nine seconds after it's back: reaches half as far again, for grabbing and pulling | - |
| Teke Teke, dead or while she's broken | RUNX2 | a bone spike with your finger bones down the back of it. V: stab | the hand: no grabbing, no carrying, one-handed gun |
| Bloom (not built yet) | ACVR1 | a fist of bone. V: swing. Breaks limbs, finishes Leftovers | the hand, and it's slow |

Hold X to snap it off and start again. Everything's unlocked in the test arena until there's a tree; anywhere else: `ah.UnlockArm`. Tests: `ah.Arm`, `ah.Eat`.
