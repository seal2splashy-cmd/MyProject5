# MetaHuman characters: real first-person hands and human enemies (UE 5.9)

The player's arms and the human enemies can now be **MetaHumans** made in the in-editor MetaHuman Creator.
Nothing is required: until a MetaHuman is assembled, the game keeps the old meshes (Meshy arms, the enemies'
own meshes) and logs why.

| Profile | Used by | Look | Assembled to |
|---|---|---|---|
| `Operator` | the player: `UOperatorArmsComponent` (first-person body, gloved hands, sleeves) | adult male, fit, tactical clothing | `/Game/MetaHumans/AH_Operator` |
| `Husk` | `AEnemy` (via `UAHMetaHumanBodyComponent`, profile `Auto`) | infected staff: pale, thin, scrubs/coveralls, blood overlay | `/Game/MetaHumans/AH_Husk` |
| `RogueOperator` | `ASmartEnemy` (profile `Auto`) | heavier security operator in tactical kit | `/Game/MetaHumans/AH_RogueOperator` |
| - | `AGauntAnomaly` | stays a creature; gets `MI_AH_GauntSkin` (subsurface, wet) | - |

Where the meshes are is read from **`Config/AHMetaHumans.json`** (written by the script below). Without it the
C++ tries `/Game/MetaHumans/AH_<Name>/{Body,Face}/SKM_AH_<Name>_{Body,Face}Mesh`.

## 1. One-time setup (the lead)

1. **Plugins** (Edit > Plugins), then restart: **MetaHuman Creator** (MetaHumanCharacter; pulls in MetaHuman Core
   Tech / RigLogic), **Groom** (HairStrands, for hair/eyebrows) - and keep Python + Editor Scripting on.
   MetaHuman Creator Core Data must be installed with the engine (Epic Launcher > UE 5.9 > Options).
2. **Project setting**: Rendering > *Allow Static Lighting* **off** (`r.AllowStaticLighting=False`). First-person
   rendering's scale works without it, but its self-shadow and the first-person GBuffer bit need it off
   (render agent owns `DefaultEngine.ini`).
3. **UE5 Mannequin clips** for the enemies' idle/walk/jog: Content Browser > *Add* > *Add Feature or Content
   Pack* > *Third Person* > *Add to Project* (puts `MM_Idle`, `MF_Unarmed_Walk_Fwd`, `MF_Unarmed_Jog_Fwd` under
   `/Game/Characters/Mannequins`).
4. Sign in to your Epic account in the editor when asked (auto-rig and texture download are cloud services).

## 2. Scripts, in order

1. `Tools/build_metahuman_gear_materials_ue59.py` - weapon PBR set, `MI_AH_TacticalGlove`, `MI_AH_GauntSkin`,
   `MI_AH_BloodGrime`. Re-run after importing Megascans surfaces (rust, painted metal, scratched steel, wood,
   rubber, fabric, leather): each instance picks up a matching Megascans texture set by name.
2. `Tools/create_operator_metahuman_ue59.py` with `MODE = "list"` first: logs the installed wardrobe items, the
   body constraint names and the skin-settings fields. Adjust `PROFILES` (wardrobe keywords, body targets) if
   the names differ.
3. Same script, `MODE = "all"`: creates `MHC_AH_<Name>` in `/Game/AnomalyHunter/Characters/MetaHumans`, sets the
   body, dresses it, auto-rigs (joints only), downloads textures, assembles (UE Optimized, High) and writes the
   manifest. Takes a while per character (cloud). Every step logs `[AHMetaHuman]` and failures don't stop it.
4. After any hand edit or re-assembly: `MODE = "manifest"` (seconds).

Set the mode by editing `MODE = ...` at the top or the environment variable `AH_MH_MODE`.

## 3. What to do by hand in MetaHuman Creator (the API can't do it well)

Double-click `MHC_AH_<Name>`:
- **Presets** / **Blend**: pick a start face (Operator: 30-40 y/o male, short hair; Husk: gaunt, older;
  Rogue: broad, stubble).
- **Skin**: Husk - lightest tone, raise roughness, add redness round the eyes; Operator - natural, slight
  stubble via Beard groom.
- **Body**: Operator fit/medium, Husk thin, Rogue heavy (or let the script's height/chest/waist do it).
- **Wardrobe / Outfit Clothing**: Operator - long-sleeved tactical/utility top + cargo trousers + boots (long
  sleeves matter: in first person only the hands and sleeves show). Husk - scrubs/coveralls if installed (Fab has
  MetaHuman outfits; any long-sleeve top works, the blood overlay does the rest). There are no gloves in the
  stock wardrobe: the FP body's skin gets `MI_AH_TacticalGlove`, so the hands read as black tactical gloves.
- **Rig** (Auto-rig) and **Textures** (Download high-res) if the script couldn't.
- **Assembly**: pipeline **UE Optimized**, quality **High**, name override `AH_<Name>` (so it lands in
  `/Game/MetaHumans/AH_<Name>/BP_AH_<Name>`). Different name? Put the BP path in `MANUAL_BLUEPRINTS`.
- Save, then run the script with `MODE = "manifest"`.

## 4. How it works in game

**First-person arms** (`UOperatorArmsComponent`, a PoseableMesh on the camera; no animations):
- Mesh priority: MetaHuman `Operator` body > Meshy arms > original operator arms (`bPreferMetaHuman`,
  `bPreferMeshyArms`). Log: `OperatorArms: using SKM_..._BodyMesh (MetaHuman body, first-person)`.
- Calibrates the MetaHuman/UE5 skeleton: `clavicle/upperarm/lowerarm/hand_X`, `lowerarm_twist_01/02_X` (leaf
  bones, each takes a share of the roll by how far down the forearm it is), `*_metacarpal_X` + `*_01..03_X`.
  There is no wrist bone - `hand_X` is the wrist. A-pose body, so forward/up come from pelvis -> neck.
- Real size (no scaling): shoulder joints `BodyShoulderOffset` (-7, 0, -21) cm from the eye, elbows down/out
  (`BodyElbowPole`), the pistol ~40 cm out.
- Hides `neck_01`, `thigh_l`, `thigh_r` (+ children) - `FirstPersonHiddenBones`. Clothing follows by leader pose;
  the face and hair aren't spawned in first person.
- **Grips**: weapons report a handle radius (`AGun::GripRadiusCm` 1.6, `SupportGripRadiusCm` 3.4 - the support
  hand wraps the firing fist; melee: pipe 2.2, crowbar 1.6, machete 1.6, axe 1.8). Each finger's joints are put on
  a circle of (radius + `FingerPadCm`) round the handle, so the fingers close until they touch it; the handle sits
  `PalmPadCm` + radius under the knuckles. The rest-pose finger curl of the MetaHuman is subtracted.
- **Wrist**: flexion 70 / extension 60 / ulnar 35 / radial 20 degrees (elliptical), forearm roll 80; when a
  grip asks for more, the hand stops at the limit and the arm re-solves so the fist still lands on the grip.
- **No wall clipping**: UE 5.9 first-person rendering. Arms, clothing, pistol and melee parts are
  `EFirstPersonPrimitiveType::FirstPerson`; the pawn turns on the camera's `FirstPersonScale`
  (`AMyFPSPawn::FirstPersonScale` = 0.5) but **not** a separate first-person FOV, so the projection is the same as
  the world's: sights, crosshair and bullets still agree (bullets leave the real muzzle). The editor viewport shows
  them unscaled; check in PIE. First-person primitives cast no shadows (they didn't before either).
- Fallback: if the MetaHuman doesn't calibrate, it logs and uses the old arms.

**Human enemies** (`UAHMetaHumanBodyComponent` on every `AEnemy`):
- In BeginPlay, if the enemy has no mesh yet (or `bReplaceExistingMesh`), puts the profile's body on the
  Character mesh (feet on the capsule bottom, yaw -90), face + clothing as leader-pose followers, grooms (found by
  class name, so no Build.cs change), the profile's overlay material (Husk: blood/grime).
- Locomotion: `UGauntAnimInstance` (engine-only sequence mixer): idle / walk / run by real speed, rate-matched
  (`NominalWalkSpeed` 160, `NominalRunSpeed` 400, `RunSpeedThreshold` 280), optional attack clip when the enemy
  swings (`anims.attack` in the manifest). AI is untouched.
- Death: AEnemy plays a death clip only if its skeleton fits the mesh (the profile's `anims.death`, else the old
  `/Game/Dying` if compatible), then ragdolls on the body's physics asset.
- Per enemy: `HumanBody > Profile Name` (`Auto`, `Husk`, `RogueOperator`, `None`).

## 5. Manifest format (`Config/AHMetaHumans.json`)

```json
{ "version": 1, "profiles": { "Operator": {
    "body": "/Game/MetaHumans/AH_Operator/Body/SKM_AH_Operator_BodyMesh.SKM_AH_Operator_BodyMesh",
    "face": "...", "clothing": ["..."], "physics": "...",
    "grooms": [{"groom": "...", "binding": "...", "parent": "face"}],
    "body_material_override": "/Game/AnomalyHunter/Characters/Materials/MI_AH_TacticalGlove.MI_AH_TacticalGlove",
    "overlay_material": "", "anims": {"idle": "...", "walk": "...", "run": "...", "attack": "", "death": ""} } } }
```
Hand-editable. Packaged builds: add `Config/AHMetaHumans.json` to *Additional Non-Asset Directories to Copy*
(or rely on the folder convention) and cook `/Game/MetaHumans` + `/Game/AnomalyHunter`.

## 6. Tunables

| Where | Property | Default | What |
|---|---|---|---|
| Pawn | `FirstPersonScale` / `bFirstPersonRendering` | 0.5 / on | how far towards the eye FP geometry is drawn (lower = less clipping, but the chest torch lights the hands as if that close) |
| Arms | `BodyShoulderOffset`, `BodyElbowPole` | (-7,0,-21), (-0.25,0.5,-1) | real-body shoulder position, elbow direction |
| Arms | `PalmPadCm`, `FingerPadCm`, `GripAlongWrap` | 1.2, 0.9, 0.92 | how the fist sits on a handle |
| Arms | `Wrist*Degrees`, `ForearmTwistDegrees` | 70/60/35/20, 80 | human wrist range |
| Arms | `bGloveHands`, `GloveMaterial`, `bShowClothing` | on | gloved hands, sleeves |
| Gun | `GripRadiusCm`, `SupportGripRadiusCm`, `SupportHandOffset` | 1.6, 3.4, (1,-4.5,-1.5) | pistol hands |
| Gun | `PistolMaterialOverride` | empty | optional material on the pistol |
| Melee | `GripRadiusCm`, `ModelGripRadiusCm`, `ModelMaterialOverride` | per weapon | handles; real models at `/Game/AnomalyHunter/Weapons/Melee/SM_AH_{Pipe,Crowbar,Machete,FireAxe}` (MELEE.md) |
| Enemy | `HumanBody.*` | Auto | profile, face/clothing/grooms, clip speeds |
| Gaunt | `SkinMaterial` | `MI_AH_GauntSkin` | wet subsurface skin |

Debug: arms `bDrawDebug` draws grips, elbows, handle axes and the handle circle the fingers wrap.

## 7. Known limits

- The face is neutral (no facial animation without the MetaHuman face AnimBP); fine for enemies at distance.
- Grooms are skipped in first person (not supported by first-person rendering) and need the Groom plugin.
- The Mannequin clips are generic human locomotion; a shambling Husk wants zombie clips (Fab) listed as
  `anims.idle/walk/run` in the manifest.
- Weapons are still engine shapes until real models are imported at the paths above (pivot at the butt, handle
  along +X, edge +Z, real size - same convention as `Tools/prepare_meshy_weapons_blender.py`).
