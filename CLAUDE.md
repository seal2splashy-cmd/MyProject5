# MyProject5 - Bodycam FPS Horror Game
## Unreal Engine 5.9 | C++

## Project Overview
- Bodycam-style FPS horror/action game - a personal project (it started out as OCR A Level CS coursework)
- All gameplay logic is in C++, no Blueprints for core mechanics
- Legacy input (axis/action mappings in Config/DefaultInput.ini + direct BindKey calls)

## Classes
- AMyFPSPawn - APawn with manual movement (walk 3 / sprint 6.5 m/s + momentum, slopes <= 45 deg, 40 cm step-up,
  ground snap going down), stamina, breathing, fear
  (heartbeat, hand tremor, vignette - from hunting enemies, the Gaunt, darkness, wounds), fall damage,
  per-surface footsteps (noise for enemies), lean collision, GetVisibility01 (light + torch) for enemy eyes,
  bodycam camera FX, health/death, FP arms, weapon slots (Docs/REALISM.md)
- AMyGameMode - sets AMyFPSPawn + AMyHUD + AAHPlayerController
- AAHPlayerController - title (once per session) / pause (Esc, P in PIE) / settings menus drawn by AMyHUD, polled input
  that works while paused, applies UAHSettingsSave (sensitivity, invert Y, FOV, volume, brightness, bodycam effects,
  motion blur) to the pawn / lens / audio device (Docs/MENUS_PACKAGING.md). `ah.SkipTitle 1`
- UAHSettingsSave - USaveGame slot AHSettings
- UAHAmbienceComponent - on the pawn: fear-driven drone, distant positional building sounds, stingers on first sight of
  AH_Stinger-tagged things (Docs/HORROR_SYSTEMS.md)
- AGun - pistol: real mags + chamber, tactical/empty reloads, spread cone, stacking upward recoil, ADS pose,
  muzzle flash light, gunshot noise; first-person offset, GetMuzzleAimPoint (crosshair + bullets share it).
  Mesh, first one imported wins: SM_AH_Pistol (Meshy), SM_AH_ServicePistol (Tools/build_pistol_blender.py),
  the field sidearm prop, the old Fab pistol; BeginPlay sets grip/muzzle offsets to match
- ABullet - manual gravity + quadratic drag, sphere-swept collision, penetration (wood/sheet metal/glass/leaves),
  ricochets, hit zones, per-surface impact sounds + noise
- AEnemy - ACharacter, FSM Patrol/Chase/Attack/Search/Dead, vision cone + lighting + awareness meter, hearing
  (static AEnemy::ReportNoise), own footsteps, predictive chase with adaptive bias, ragdoll death. MoveTowards
  follows NavMesh paths (straight lines with no NavMesh) (Docs/ENEMY_AI_NAVIGATION.md, Docs/REALISM.md).
  Ambush: bDormant (waits; wakes by WakeRadius [+ sight], noise, damage or SendWakeEvent), scream/get-up, charge,
  bLying, bStareWhileDormant, RetreatWhenWatched (Docs/A07_EXPANSION.md)
  Console: ah.DebugSenses 1, ah.DebugNoise 1
  Body (AEnemyBody.cpp, Docs/GRAPPLE.md): weak-point zones, breakable arms/legs, stagger, knockdown, living ragdoll
  (UPhysicalAnimationComponent) while held / down, get-up blend. bGrabbable = false on the Gaunt
- UGrappleComponent - on the pawn: the free left hand grabs, holds, swings, slams and throws enemies (Docs/GRAPPLE.md)
- AHGaitData.h - GENERATED: how real people's arms, shoulders and heads move per stride (CMU mocap, Tools/mocap);
  drives camera, gun sway, shoulders and the free arm. Hand numbers from published studies (Docs/REAL_MOTION.md)
- AAHSmile (AHSmile) - AEnemy, the smiling woman: recurring, can't be killed. Mirrors first (VisibleInSceneCaptureOnly), then asks; own
  states (EAHSmileMood), procedural body like AAHTeke. The pawn hears a nod / head shake (ListenToHead) and X tears your own mouth
  while she's offering (OfferMouth). `ah.Smile come|glass|yes|no|same|leave|forget`. Mesh: Tools/smile/, Tools/smile_ue59.py (not in the repo)
- AAHTeke (AHTeke) - AEnemy, blind, hunts by sound; own small state machine (EAHTekeMood) run from all four state handlers; no
  animations: UPoseableMeshComponent posed every frame (planted hands -> arm IK -> back), Verlet spine/gut/hair. Only
  Crush() kills her. Mesh: Tools/build_teke_blender.py (+ skin_bake/drain_skin.py), imported by Tools/teke_ue59.py; MetaHuman-derived, not in git
- Hospital floor: Tools/hospital_layout.py (metres) -> build_hospital_ue59.py map. Props: build_hospital_props_blender.py + hospital_props_two.py -> Assets/Hospital.
  AAHDoor can wear a modelled leaf (LeafMesh) and be bolted from one side (bBolted, the side local +X points to)
- AAHLift + AAHFuseBox (AHLift) - the way off the first floor: two fuses (AHPickup Fuse) -> switch -> it comes in 38 s, loudly -> get in, press the button -> fade, level restarts
- UAHArmFormComponent (AHArmForm) - what your left arm grows back as (EAHArmForm: Normal, Long, Spike, Club): unlocked + last thing eaten (EAHMeat, AEnemy::GetMeat).
  Long: UOperatorArmsComponent::Lengthen. Spike/Club: UAHLimbsComponent::PlaceTool puts SM_AH_Arm_* on the stump (mirrors too), V = Strike(), damage goes through a hidden
  AMeleeBoneArm. Meshes: Tools/build_arm_forms.py -> build_arm_forms_blender.py -> Assets/ArmForms -> body_parts_ue59.py forms. Test: ah.Arm, ah.Eat, ah.UnlockArm
- AAHLeftover (AHLeftover) - AEnemy, a severed arm that crawls: feels you through the floor (FeelRange: still/creeping/walking/running), plays dead till you look
  away, runs on its fingers, leaps for the throat or takes an ankle and climbs, waits on ceilings (bOverhead), three or more tie into a knot. Cuts and bullets only
  put it down for a while; Crush() ends it: UAHStampComponent (your heel, F, shows your own leg), UGrappleComponent's fist (V, hold LMB), a door that's really
  moving, a blunt or heavy blow. Posed in Animate() with a UPoseableMeshComponent, no anims. Arms that come off anybody can get up (AAHTornLimb::GetsUpAt).
  Test: ah.Leftover [n] [ceiling], ah.LimbsGetUp <seconds>
- AAHBlastDoor / AAHBlastPanel (AHBlastDoor) - drop door and its button; crushes pawns under it, motor and slam are noises
- AAHTestSpawner - keeps a harmless/passive enemy on its spot in /Game/Maps/AH_TestArena
  (Tools/build_test_arena_ue59.py, Docs/TEST_ARENA.md); AEnemy::bHarmless / bPassive
- ASmartEnemy - AEnemy + Q-learning (FQLearningAgent + FPlayerTracker), Saved/QLearning/qtable.json
- AGauntAnomaly - ASmartEnemy with the Gaunt's body: rigged SK_AH_Gaunt + clips if imported, else the static
  stand-in with procedural motion; reports bodycam interference when near (Docs/GAUNT_ANOMALY.md); stalks (frozen
  while watched beyond 11 m), flinches from the torch, grab-then-kill, breathing/clicks/growl (Docs/HORROR_SYSTEMS.md)
- AMyHUD - your body (muscle = health, nerve = stamina, charred where it's lost; Tools/import_ui_ue59.py), what's in your hands, hints,
  menus on a wall of flesh, death screen, optional crosshair, bodycam REC overlay (bodycam look only), A-07 mission text
- AAHInteractable (AHInteractable.h) - base for F-to-use things; the pawn traces from the camera, HUD shows "[F] ..."
- AAHDoor - single/double hinged door from engine shapes; opens away from you, sprint = slam, enemies open it,
  noises, locked doors block the NavMesh (Docs/DOORS_PICKUPS.md)
  Let go of a carried limb (V) at a shut one and it goes through the handles (JamWith): enemies have to shove until the bone goes. Test: ah.JamDoor
- AAHPickup - magazine (pouch, max 6) / bandage (heal over time) / torch battery / a torch / food (blood bag, tin, organ: AMyFPSPawn::Eat). Models: Tools/build_pickups_blender.py -> Assets/Hospital, imported by build_hospital_ue59.py; Tools/place_doors_pickups_ue58.py
  places doors + pickups in the forest maps
- AFacilityMissionDirector - the A-07 mission: 8 ordered steps (card, power, security door, decon, observation log,
  containment -> breach, extraction signal, the vehicle bay gate in the loading yard - maps without one end at the
  signal), HUD text, light roles by tag (AH_PoweredLight/EmergencyLight/FlickerLight),
  lifting security slab, airlock door lock, breach alarm + Gaunt release, checkpoints, restart, light buzz +
  AH_MachineHum generator rumble (Docs/A07_PLAYABLE.md)
- AFacilityInteractionPoint - an AAHInteractable mission device built from engine shapes (lockbox, breaker,
  card reader, decon panel, terminal, beacon) with a red/amber-pulse/green status light; F or G
- UAHMissionProgress - GameInstance subsystem holding the mission checkpoint across the death reload
- AHRealism (RealismUtils) - surface type from a hit (names), per-surface penetration/footstep/impact data,
  generated sound lookup, realistic attenuation (distance low-pass + wall occlusion)
- AMeleeWeapon - physics melee: hand position + weapon rotation on springs; click swings (FMeleeMoves key poses drive
  the springs), hold for heavy, mouse-steered guard, velocity-based damage. Docs/MELEE.md
- UMeleeCombatComponent - glue between pawn and melee weapon, holds the weapon list
- AMeleePipe / AMeleeCrowbar / AMeleeMachete / AMeleeFireAxe (MeleeWeaponTypes) - per-weapon numbers; models from
  Tools/build_melee_weapons_blender.py -> import_melee_weapons_ue59.py (engine shapes until that's been run)
- AMeleeFists (MeleeWeaponTypes) - bare fists: two physics fists (left simulated by swapping its state into
  the base's hand sim), boxer's guard, LMB alternates jab / cross, flick = hook / uppercut, hold = heavy; knuckle hit sweeps;
  the arms close real fists (IsUnarmed, anatomical joint limits, thumb wrapped over)
- UOperatorArmsComponent - PoseableMesh FP arms, two-bone IK + finger curl onto gun/melee grips (no anims).
  With the MetaHuman body it only solves; UAHArmsSkinComponent (AHArmsSkin.h) is the mesh that's drawn: it copies the
  solved pose and runs the body's own ABP_Body_PostProcess (muscle/skin correctives) on top. Every hand/elbow/finger
  output is eased (EaseHand, GlideElbow, PoseFinger) - don't write bone rotations straight past those.
  Uses SK_AH_OperatorArms_Meshy (Meshy gloved forearms on the same rig) when imported, else
  SK_AH_ContainmentOperator_FP (bPreferMeshyArms; Docs/OPERATOR_ARMS_MESHY.md)
- UAHFxComponent - pooled world-space puffs (lit translucent sprites) and sparks from engine shapes: muzzle smoke,
  bullet/melee impact dust, sparks off metal (materials: Tools/build_fx_materials_ue59.py)
- UBodycamLensComponent - camera post-process bodycam look (barrel distortion via M_BodycamLens, fringing,
  grain, vignette, flat colour, slow exposure) + SetInterference / ReportInterference (driven by AGauntAnomaly),
  rolling shutter, glitch bursts (macroblocks, tear, crackle), dropped frames (camera hold), ForceGlitch
- AMyFPSPawn also: Grab(By, Seconds) (view dragged to the grabber), hit knockback + glitch, settings setters
- UBodycamTorchComponent - chest spot light on the camera: lagged aim, shimmer, battery with low-battery stutter
  (Docs/BODYCAM_FX.md)
- UAHAcousticsComponent - room echo measured from the room (Docs/AUDIO.md); AHRealism::PlayAt/PlayOwn/PlayFlesh for all sounds
- Design: Docs/GAME_DESIGN.md
- AAHOpening - waking on the operating table: eyelids, pulling free of the strap, the lamp dying, getting up (ah.SkipOpening 1)
- AAHMirror - a true planar mirror (off-axis scene capture) with the player's MetaHuman in it, posed from the player's own arms
  and eyes. F leans in; the first time you scream and the cheeks tear (morphs Scream, Wider on SKM_AH_Player_TornFace)
- AHType - all screen lettering, Crimson Text drawn straight from Assets/Fonts (Content/Fonts when packaged)
- Torn mouth: Tools/torn_face_ue59.py export -> Tools/build_torn_face_blender.py -> torn_face_ue59.py import. The head is a
  MetaHuman, so neither FBX goes in the repo.
- AHFaceComponent - a head that pulls faces (keeps its own morph list); AHSelfBody - your own body, seen while you wake up on the table
- AHLimbs (UAHLimbsComponent, UAHLimbMeshComponent, AAHTornLimb) - bodies that come apart in 8 places and grow back. Everybody human wears
  SKM_AH_BodyParts; a piece is a set of material slots. AEnemyLimbs.cpp: TakeLimb, Chop (blades), DragAlong (no legs: rolls over and crawls).
  GrappleComponent: hold LMB while holding an arm or leg to pull it off, carry, throw, eat. The pawn: LoseArm, Food, healing by itself
  Tools/build_body_parts_blender.py + Tools/body_parts_ue59.py (export | import | looks). MetaHuman bodies: no FBX in the repo.
- AHFlesh (FAHFlesh, UAHFleshPiece, AHCut) - exact cuts: a CPU copy of the body mesh as it was modelled (rays, outlines through a limb), flesh/bone built
  to measure on UProceduralMeshComponents (stumps, open gashes), and the material params Cut0-3 / Gash0-7 / Only / From that clip skin, clothes and dirt
  (Tools/body_parts_ue59.py cutaway(); its `skins` gives the MetaHuman bodies the project's masked copy of the skin material, M_AH_SkinCut).
  AEnemy::Slice -> UAHWoundsComponent::Slash (deepens a cut, says when it's through) -> AEnemy::FinishCut -> UAHLimbsComponent::Lose(cut)
- AHMeat.cpp (UAHFleshPiece) - what's inside: muscle bellies, fat, bone, tendons, vessels, ribs, lung, gut. Belly() and Jag() are repeated in HLSL in
  Tools/body_parts_ue59.py (MEAT, cutaway): change both
- AHGuts (UAHGutsComponent) - loops of gut that come out of an opened belly; AHFxComponent Bleed/Jet/Feed - arteries that go with the heart, pools that grow
- UAHLimbsComponent::Reserve - how much a body can still grow back (AEnemy::RegrowReserve; an arm takes 1, a leg 1.4, half of one 0.6 of that)
- Dev: ah.Cut belly <height> <lean> <depth>, ah.Dummy 1 (enemies only log hits)
- AHWounds (UAHWoundsComponent) - up to 8 cuts/holes/bruises per body, kept in the body's modelled space and drawn by the overlay M_AH_BloodGrime
  (wounds() in Tools/body_parts_ue59.py); they run, dry and close. AEnemy::Mark decides what a blow leaves; Claw() marks your forearms.
  Tools/skin_bake/preview runs that shader offline on the baked body, to tune it without the editor
- Husk skin: Tools/skin_bake/bake_husk_skin.py (+ husk_skin.c) -> Saved/dev/skins -> Tools/apply_husk_skin_ue59.py. Re-run after re-assembling a MetaHuman
- UAHFxComponent::Blood/Pool - drops that fall and mark what they land on; AHLimbs::Fx(this) is the shared one
- Materials can't be rebuilt while the game is playing in the editor (the script half-empties them): stop first
- AAHBadLights - lights and lamp meshes sharing a Bad_* tag flicker and fail together

## Assets
- Assets/ holds generated WAVs/PNGs (Tools/generate_assets.py); Tools/ue_setup_project.py imports them
  to /Game/Generated, builds materials and /Game/Maps/TestArena. Code loads them by soft path and
  silently skips anything missing. See README_ASSETS.md. Levels need a NavMeshBoundsVolume for enemy
  pathfinding: both level builders add one; Tools/add_navmesh_ue58.py adds one to the open level.
- Assets/OperatorArms holds the rigged Anomaly Hunter operator arms FBX + PBR maps (Tools/OperatorArms/README.md).
  If they aren't imported, the pawn falls back to the old Mixamo ArmsMesh.
- Meshy models: raw downloads go in Assets/Meshy (git-ignored); Tools/prepare_meshy_weapons_blender.py turns
  pistol.glb into Assets/Weapons/SM_AH_Pistol (real size, Unreal frame, pivots, measured grip/muzzle numbers,
  2K textures with DirectX normals); Tools/import_meshy_weapons_ue58.py imports it and AGun uses it when it's there.
  Don't run its pipe step any more: it would overwrite our own SM_AH_Pipe (Tools/build_melee_weapons_blender.py).
- Meshy arms: Assets/Meshy/arms/ (FBX + PNGs) -> Tools/build_meshy_arms_blender.py fits them onto the operator
  rig -> Assets/OperatorArmsMeshy/SK_AH_OperatorArms_Meshy.fbx + T_AH_MeshyArms_*; Tools/import_meshy_arms_ue58.py.
- A-07 map: duplicate AH_ForestResearch_MeshyPass01 as AH_ForestResearch_A07_Expanded, run
  Tools/build_a07_expanded_ue58.py, Tools/setup_a07_playable_ue58.py (doors, pickups, tags, Gaunt, sounds, NavMesh),
  then Tools/dress_a07_ue58.py (Meshy props + invisible collision boxes, light fittings, generator/light hum tags,
  reverb Audio Volumes, asset inventory in Saved/AH_AssetInventory.txt).
- A-07 kit: Assets/MeshyFacility/Kit (Tools/prepare_a07_kit_blender.py from the user's Meshy ZIPs: vessel, decon pod,
  console, vault door, wall panel, mount ring, catwalk - real size, front +Y, pivot bottom-centre, kit_report.json has
  the catwalk deck height) -> Tools/import_a07_kit_ue58.py -> /Game/ForestResearch/A07Kit ->
  Tools/build_a07_kit_level_ue58.py (walkable catwalks + stairs, wall cladding, cells, consoles, vessel, decon pod).
- Rugged surfaces: Tools/generate_rugged_textures.py -> Assets/Textures/Rugged (tileable concrete wall / worn floor) ->
  Tools/retexture_a07_ue58.py (M_AH_WorldAligned world-projected master + MI_AH_RuggedWall/WornFloor/StainedCeiling,
  swaps the blockout materials on the open level, volumetric dust fog so the torch beam shows).
- Story: Tools/pose_dead_operators_blender.py (rigged Meshy Tactical Operator -> 3 baked death poses in
  Assets/DeadOperators) + Tools/generate_blood_decals.py (Assets/Textures/Blood) -> Tools/place_story_ue58.py
  (bodies + M_AH_BloodDecal decals; the access card objective moves onto the storage body).
- A-07 expansion (Docs/A07_EXPANSION.md): Tools/a07_expansion_layout.py (data) -> staff wing + pump access in the
  shell/dress passes, Tools/build_photoreal_expansion_ue59.py (upper floor, flooded sub-level, stairs, catwalk,
  doors, pickups, 4 placed enemies, gate panel), the exterior's loading yard; terrain has the stairwell hole.
- A-07 narrow corridors: Tools/a07_narrow.py warps the old wide corridors to ~2 m (tunnel 3 m) for every pass
  (walls, zones, layout data; moves live gameplay actors once, tag AH_NarrowV1). Extra Fab Megascans under /Game/Fab
  are scattered by the dress pass by their folder name (trash, bags, barrels, rubble, furniture).
- Mixamo zombie clips: Assets/ThirdParty/Mixamo (git-ignored) -> Tools/prepare_mixamo_zombies_blender.py ->
  Tools/import_mixamo_zombies_ue59.py (IK retarget onto the MetaHuman body, fills Config/AHMetaHumans.json anims:
  idle/walk/run/attack x3/hit/death/dormant/dormant_lying/wake/wake_lying).
- Tools/fix_project_ue58.py: one-shot catch-up (Gaunt review clips -> Anims, audio import, retexture + fog, NavMesh, save).
- Tools/import_audio_ue58.py imports only new Assets/Audio WAVs (+ loops); Tools/setup_packaging.py edits local
  Config inis for a packaged build (cook /Game/Generated etc. - soft-loaded assets aren't referenced).
- Content/ is not in git: Claude only sees assets pushed under Assets/ (and Saved/AH_AssetInventory.txt if sent).
- Hospital: Tools/build_hospital_props_blender.py -> Assets/Hospital/*.fbx, Tools/generate_hospital_textures.py ->
  Assets/Textures/Hospital, Tools/hospital_layout.py says where everything goes, and Tools/build_hospital_ue59.py
  (inside the editor) imports it all to /Game/AnomalyHunter/Hospital and builds /Game/Maps/AH_Hospital_F1.

## Controls
WASD move, Shift sprint, Ctrl crouch (slide while sprinting), Space jump, Q/E head tilt, Z/C lean,
1 gun, 2 melee (press 2 again to cycle pipe/crowbar/machete/axe/fists). Gun: LMB fire, RMB aim, R reload. Melee: LMB swing (flick the mouse to choose the side), hold LMB heavy overhead, hold RMB + move mouse to steer, LMB then jabs.
V / middle mouse (hold) grab an enemy with the free hand; holding: RMB + mouse swing, LMB while swinging slam, LMB hit, release drop/throw. Bare hands on an arm or a leg: hold LMB to pull it off;
then F eats it, letting go throws it. V on a crawling arm: hold LMB to crush it. F stamps on whatever's at your feet. X (hold) tears off your own left arm and throws it. Test: ah.Tear uarm_l|farm_l|thigh_l|shin_l|..._r
F use (doors, pickups, mission devices; G also works on mission devices), T torch. Esc pause (P in PIE).

## Still to do
- Reverb volumes exist only in the A-07 map so far (Tools/dress_a07_ue58.py)

## History
Source was lost in Oct 2026 and rebuilt from chat history. MyFPSPawn/AGun/MyHUD/MyGameMode are
the last full versions from those chats; ABullet/AEnemy/ASmartEnemy/FQLearningAgent/FPlayerTracker
were reconstructed from the coursework excerpts (same design, names and tuning values).
