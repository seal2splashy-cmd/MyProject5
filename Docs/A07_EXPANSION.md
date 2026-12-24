# A-07 expansion: four new areas, sparse enemies, Mixamo zombie clips

The photoreal A-07 map (`/Game/Maps/AH_A07_Photoreal`) gets four new areas and four placed enemies.
The layout is pure data in `Tools/a07_expansion_layout.py`; every builder reads it.

| Area | Level | Where | Reached from |
|---|---|---|---|
| Staff wing: StaffLink corridor, StaffHall, Canteen, Security office, DormA, DormB, Showers | ground (z 0) | x 4000-6250, y 230-2600 | a double door in the Link's north wall (just past the admin hall) |
| Upper floor: UpperHall, ControlRoom (windows over the chamber), UpperOffice | z 385 | over Maintenance, x 11200-13200 | the chamber's south catwalk, carried east and up 5 steps to a landing at the east wall |
| Sub-level: SubLanding, PumpRoom, ServiceTunnel + Sump (flooded), Crawlway (150 cm: crouch), Cache | z -384 | x 7600-13100, y -2600 to -900 | PumpAccess room (door in Maintenance's south wall), stairs down along its east wall |
| Loading yard: vehicle bay, fence, floodlights | outside | the tunnel-exit clearing, x 15350-18600 | the tunnel exit door (opens when you signal extraction) |

Plan picture: `Docs/Preview/a07_expansion_plan.png` (upper floor + sub-level) and the main plan for the ground
floor. Both come from `python3 Tools/plan_photoreal_a07.py`, which checks:
- every room's floor and ceiling,
- the stairwell hole,
- side routes clear of walls and props,
- doors standing in openings.

## Mission

There is a new last step, **Evacuate** (`EFacilityAction::Evacuate`), 8 steps in all.
1. "Signal for extraction" at the tunnel beacon opens the tunnel exit door (`AH_ExtractionDoor`).
2. It also wakes the yard husk (`AEnemy::SendWakeEvent("Extraction")`) and sends you to the loading yard.
3. The yellow gate panel in the vehicle bay (`EXP_EvacuateGate`) finishes the mission.

Maps without a gate panel still end at the beacon, as before.
If you die after signalling, the checkpoint keeps the tunnel door open.

## Enemies: sparse and scary

| Label | Body | Where | Behaviour (`AEnemy` Ambush properties) |
|---|---|---|---|
| EXP_Husk_Showers | Husk | facing the showers' back wall, dead still | wakes when you're within 3.8 m **and** it can see you (or at a loud noise): the jolt, then a fast charge |
| EXP_Husk_Sump | Husk | lying face down in the flooded sump | `bLying`: wakes as you pass in the service tunnel (5.2 m, no sight needed) and gets up behind you |
| EXP_Rogue_ControlRoom | Rogue Operator (Q-learning) | at the control room window, watching the chamber | `bStareWhileDormant`: turns to follow you. Look straight at it for 0.45 s and it slips back to the upper hall (`RetreatPoint`), then hunts you |
| EXP_Husk_Yard | Husk | in the treeline NE of the yard | `WakeEvent = Extraction`: comes screaming out when you signal |

How the ambush properties work:
- Dormant enemies don't patrol.
- They wake on damage, a noise louder than `WakeNoiseLoudness`, `WakeRadius` (optionally only with sight), or their `WakeEvent`.
- When they wake they play the scream for `ScreamTime`, then charge at `ChargeSpeedScale` for `ChargeTime`.

## Mixamo zombie clips

The source is the user's "Not So Scary Zombie Pack" (Adobe licence). It lives in `Assets/ThirdParty/Mixamo/` and is git-ignored.

1. `python3 Tools/prepare_mixamo_zombies_blender.py` (pip bpy) makes `Assets/ThirdParty/Mixamo/Processed/`:
   - the Mixamo skeleton with a stand-in mesh (`SK_AH_ZombieRig.fbx`);
   - 15 clips, plus one file with every clip as a take (`SK_AH_ZombieRig_Anims.fbx`);
   - `zombie_clips.json`.

   On the clips:
   - Walk, run and the stumble-and-fall death are made in place (the hips' drift is removed).
   - "Lying" is frame 1 of the stand-up.
   - Each clip is re-imported and compared bone by bone.
2. `py Tools/import_mixamo_zombies_ue59.py` in the editor does four things:
   - imports them to `/Game/AnomalyHunter/Characters/Zombie`;
   - builds IK rigs and an IK Retargeter (Mixamo to MetaHuman);
   - batch-retargets the clips onto the Husk body as `A_Husk_*`;
   - fills the Husk and RogueOperator `anims` in `Config/AHMetaHumans.json`.

   It writes `Saved/dev/zombie_import_report.json`.

| Manifest key | Clip | Used for |
|---|---|---|
| idle / idle2 | zombie idle / scratch idle | standing about |
| walk, run (+ walk_cm_s, run_cm_s, run_above_cm_s) | walking (2), zombie running | locomotion, rate matched to the clip's ground speed |
| dormant / dormant_lying | zombie idle (4) / stand-up frame 1 | waiting in an ambush |
| wake / wake_lying | zombie transition / zombie stand up | the jolt / getting up, stretched to `ScreamTime` |
| attack, attack2, attack3 | zombie attack / punching / headbutt | a random swing per attack |
| hit | zombie reaction hit | flinch (0.6 s) when hurt |
| death | zombie stumbling | falls on its face, then the ragdoll |

## Build order in the editor

Run these with `AH_A07_Photoreal` open. Each step is idempotent and deletes only its own tag.
1. `py Tools/build_photoreal_a07_ue59.py`: the shell.
   - Includes the staff wing and pump access walls, and the doorways cut into the old walls.
   - The chamber's east wall stays one storey over Maintenance.
2. `py Tools/dress_photoreal_a07_ue59.py`: the ground floor, plus the staff wing's set pieces.
3. `py Tools/build_photoreal_expansion_ue59.py`: everything else.
   - The upper floor, the sub-level, the stairs, the catwalk extension and the water.
   - The doors, pickups, enemies, gate panel and NavMesh bounds.
4. `py Tools/build_photoreal_exterior_ue59.py --reimport-terrain` (once; plain runs after that):
   - the terrain has the stairwell hole and the flat yard;
   - Maintenance's facade is two storeys;
   - adds the staff wing facade, the vehicle bay, the fence and the floodlights.
5. `py Tools/setup_realistic_lighting_ue59.py`, then P (NavMesh), PIE, Ctrl+S.

## Narrow corridors + darkness (Dec 2026)

- `Tools/a07_narrow.py` warps every corridor across its width (old coordinates in, new out): admin hall, link,
  spine, staff link, staff hall ~2.2 m; utility tunnel 3 m. The upper hall (2.2 m) and the flooded service tunnel
  (2.4 m) are narrow in `a07_expansion_layout.py` itself. Rooms either side grow; end doors get narrower.
- The shell pass moves the level's gameplay actors once (tag `AH_NarrowV1`), so re-runs never move them twice.
- Lighting: one working fixture every ~12 m in corridors (35% flicker), 16% in rooms; exposure floor EV100 1.5
  in `setup_realistic_lighting_ue59.py` so the dark between lamps stays dark and the torch does the work.
- Extra Fab Megascans (Add to Project, Medium quality) land in `/Game/Fab/Megascans/3D/<Name>_<id>`; the dress
  pass classifies them by that folder name (`FAB_RULES`).
