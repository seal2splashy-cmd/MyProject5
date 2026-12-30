// OperatorArmsComponent.h
// First-person "Containment Operator" arms, posed entirely from C++ (no animations, no AnimBP).
//
// Every frame it:
//   1. asks the gun / melee weapon where each hand should grip (world space)
//   2. moves the BODY (shoulders/torso) with inertia: it trails the camera when you turn or
//      move, bobs with your steps, breathes, turns into your swings and leans to keep reach
//   3. builds the hand orientation from the handle axis (index finger towards the head)
//   4. solves a two-bone IK (shoulder -> elbow -> wrist); the shoulder follows the hand a
//      little and the elbow drags behind fast hand movement
//   5. curls the fingers and thumb around the grip (tighter when swinging, trigger squeeze on fire)
// The hands always land exactly on the weapon; everything behind them is loose.
//
// The mesh is self-calibrating: forward / right / up and the unit scale are worked out from
// the bone positions, so it doesn't matter which axis convention the FBX came in with.
//
// Meshes, first one present wins:
//   1. The MetaHuman "Operator" body (AHMetaHumanSetup.h, Docs/METAHUMAN_CHARACTERS.md): a real
//      full body in an A-pose, real centimetres, UE5/MetaHuman skeleton - clavicle_X, upperarm_X,
//      lowerarm_X, lowerarm_twist_01/02_X, hand_X (no wrist bone: the hand bone IS the wrist),
//      X_metacarpal_X, index/middle/ring/pinky/thumb_01..03_X. Head/neck and legs are hidden,
//      clothing follows by leader pose, the bare skin gets the glove material (gloved hands).
//   2. The Meshy arms, 3. the original operator arms (Tools/OperatorArms/rig_and_export_fbx_fixed.py):
//      clavicle_X, upperarm_X, lowerarm_X, forearm_twist_X, wrist_X, hand_X,
//      index/middle/ring/pinky/thumb_01..03_X       (X = r / l)
//
// Grips: each weapon reports a handle radius; the fingers are bent so their joints sit on a circle
// round the handle (they stop at its surface), the fist centre is placed one palm-pad + radius
// below the knuckles, and the wrist is held inside human flexion/extension/deviation limits (the
// arm re-solves so the fist still lands on the grip). Rendered with UE 5.9 first-person rendering
// (EFirstPersonPrimitiveType::FirstPerson + the camera's FirstPersonScale) so it never clips walls.

#pragma once

#include "CoreMinimal.h"
#include "Components/PoseableMeshComponent.h"
#include "OperatorArmsComponent.generated.h"

class AGun;
class UAHArmsSkinComponent;
class UMeleeCombatComponent;
class USkeletalMesh;
class UMaterialInterface;
class USceneComponent;
struct FAHMetaHumanProfile;

UCLASS(ClassGroup = (Rendering), meta = (BlueprintSpawnableComponent))
class MYPROJECT5_API UOperatorArmsComponent : public UPoseableMeshComponent
{
	GENERATED_BODY()

public:
	UOperatorArmsComponent();

	/** Loads the mesh and calibrates the rig. Returns false (and stays hidden) if anything is missing. */
	bool InitOperatorArms();

	void SetSources(AGun* InGun, UMeleeCombatComponent* InMelee);

	bool IsOperatorReady() const { return bReady; }
	/** A whole body, not a pair of gloves: it can do more than hold things. */
	bool HasWholeBody() const { return bReady && bFullBody; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// ---------------- MetaHuman ----------------
	/** Use the MetaHuman body (profile below) when it's assembled and listed in Config/AHMetaHumans.json. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|MetaHuman")
	bool bPreferMetaHuman = true;

	/** Profile name in Config/AHMetaHumans.json (Tools/create_operator_metahuman_ue59.py writes it). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|MetaHuman")
	FString MetaHumanProfile = TEXT("Operator");

	/** 1 = the MetaHuman's real size. Leave at 1: the body is already in centimetres. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|MetaHuman", meta = (ClampMin = 0.8, ClampMax = 1.2))
	float MetaHumanArmsScale = 1.f;

	/** Midpoint between the shoulder JOINTS relative to the eye (camera space, cm) for a real body:
	 *  adult male ~7 cm behind and ~21 cm below the eyes. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|MetaHuman")
	FVector BodyShoulderOffset = FVector(-7.f, 0.f, -21.f);

	/** Elbow direction for the real body (right arm, camera space): down, a little out and back. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|MetaHuman")
	FVector BodyElbowPole = FVector(-0.25f, 0.5f, -1.f);

	/** ...with both hands up on the pistol: out to the sides, so the forearms make a wide triangle with the gun at the top. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|MetaHuman")
	FVector PistolElbowPole = FVector(0.f, 0.9f, -0.8f);
	/** ...and not as far with the sights up: any wider and his wrists can't bring the palms round to it. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|MetaHuman")
	FVector PistolElbowPoleAimed = FVector(-0.15f, 0.55f, -1.f);

	/** Put GloveMaterial on the body's skin. Off: the operator is bare-armed (his MetaHuman skin shows). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|MetaHuman")
	bool bGloveHands = false;

	/** Built by Tools/build_metahuman_gear_materials_ue59.py. The profile's body_material_override wins. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|MetaHuman")
	TSoftObjectPtr<UMaterialInterface> GloveMaterial;

	/** Extra forearm thickness on top of the MetaHuman body (1 = as built). Scales the forearm twist
	 *  bones' cross-section, so the forearm gets thicker without getting longer. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|MetaHuman", meta = (ClampMin = 0.8, ClampMax = 1.6))
	float ForearmGirthScale = 1.55f;   // tuned in game: "thicker bulkier forearms like a lot more"

	/** Hidden on the first-person body (with everything below them): head/neck and legs. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|MetaHuman")
	TArray<FName> FirstPersonHiddenBones = { TEXT("neck_01"), TEXT("thigh_l"), TEXT("thigh_r") };

	/** Show the face/clothing/hair? Clothing yes (sleeves), the rest is hidden anyway. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|MetaHuman")
	bool bShowClothing = true;

	// ---------------- Rendering ----------------
	/** UE 5.9 first-person rendering: drawn scaled towards the eye (camera FirstPersonScale), so arms
	 *  and weapon never go through walls. Same projection, so the sights stay truthful. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Rendering")
	bool bFirstPersonRendering = true;

	/** First-person arms/gun on lighting channel 1 (see UBodycamTorchComponent::FirstPersonSpillScale); the
	 *  level's other lights are switched on for channel 1 too so the room still lights the hands. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Rendering")
	bool bFirstPersonLightingChannel = true;

	// ---------------- Setup ----------------
	/** Imported by Tools/ue_setup_project.py. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms")
	TSoftObjectPtr<USkeletalMesh> OperatorMesh;

	/** The Meshy gloved forearms + hands on the same rig (Tools/build_meshy_arms_blender.py,
	 *  imported by Tools/import_meshy_arms_ue58.py). Used instead of OperatorMesh when imported. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms")
	TSoftObjectPtr<USkeletalMesh> MeshyArmsMesh;

	/** Untick to go back to the original operator arms even when the Meshy ones are imported. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms")
	bool bPreferMeshyArms = true;

	/** 1 = the mesh's authored size. The authored arms are long, so they're scaled down a bit. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms", meta = (ClampMin = 0.3, ClampMax = 2))
	float ArmsScale = 0.75f;

	/** Where the midpoint between the shoulders sits, camera space (X fwd, Y right, Z up), cm. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms")
	FVector ShoulderOffset = FVector(-18.f, 0.f, -34.f);

	/** Direction the RIGHT elbow points, camera space (mirrored for the left). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms")
	FVector ElbowPole = FVector(-0.3f, 0.6f, -1.f);

	// ---------------- Looseness ----------------
	/** THE knob. 0 = rigid (arms welded to the camera), 1 = default, 2 = very floppy.
	 *  Scales everything in this section at once. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness", meta = (ClampMin = 0, ClampMax = 3))
	float Looseness = 0.75f;

	/** How fast the body catches up with the camera (Hz). Lower = heavier, lazier arms. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness", meta = (ClampMin = 0.5, ClampMax = 8))
	float BodySpringHz = 2.8f;

	/** 1 = settles with no overshoot, lower = wobbles past and back. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness", meta = (ClampMin = 0.15, ClampMax = 1.5))
	float BodySpringDamping = 1.05f;

	/** Seconds the shoulders trail behind when you turn the camera. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	float TurnLagSeconds = 0.05f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	float MaxTurnLagDegrees = 9.f;

	/** Seconds the shoulders trail behind when you move. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	float MoveLagSeconds = 0.002f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	float MaxMoveLagCm = 3.f;

	/** How much the torso turns towards where the hands are (0..1). Makes wind-ups use the whole body. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness", meta = (ClampMin = 0, ClampMax = 1))
	float TorsoFollow = 0.25f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	float MaxTorsoDegrees = 18.f;

	/** How much each shoulder moves towards its hand (0..1). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness", meta = (ClampMin = 0, ClampMax = 1))
	float ShoulderFollow = 0.12f;

	/** Limit on that shoulder movement, as a fraction of the upper-arm length. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness", meta = (ClampMin = 0, ClampMax = 0.5))
	float MaxShoulderShift = 0.22f;

	/** How much the elbow swings out behind a fast-moving hand. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	float ElbowDrag = 0.0015f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	float BobHeightCm = 0.8f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	float BobSwayCm = 0.6f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	float BobRollDegrees = 0.9f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	float BreathCm = 0.3f;

	/** How much the fingers relax when the hand is still (they tighten as it speeds up). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness", meta = (ClampMin = 0, ClampMax = 0.35))
	float GripSqueeze = 0.1f;

	/** Backwards jolt through the shoulders per shot (cm/s). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	float RecoilKick = 55.f;

	/** The body leans towards a hand that's further than ComfortReach, so elbows stay bent
	 *  and hands stay on the weapon. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	bool bLeanToReach = true;

	/** ...but never further than this (cm). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	float MaxLeanCm = 9.f;

	/** Fraction of full arm length the arms are happy to extend to (1 = dead straight).
	 *  Lower = more bent, relaxed elbows. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness", meta = (ClampMin = 0.5, ClampMax = 1))
	float ComfortReach = 0.90f;

	// ---------------- Grip shape ----------------
	/** How far from the wrist to the knuckles the fist centre is (0..1 of palm length). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip")
	float GripAlong = 0.85f;

	/** How far below the palm the fist centre is (fraction of palm length). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip")
	float GripPalmDepth = 0.35f;

	/** Bend per finger joint for a full fist (knuckle, middle, tip), degrees. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip")
	FVector JointCurlDegrees = FVector(55.f, 70.f, 45.f);

	/** Index, middle, ring, pinky, thumb gains; runtime clamped to 0..1.5. */
	UPROPERTY(EditAnywhere, EditFixedSize, Category = "Operator Arms|Grip")
	TArray<float> FingerCurlGains = { 1.f, 1.f, 0.95f, 0.9f, 1.f };

	/** Per-digit normalized min/max, same order. Applied AFTER squeeze and idle drift. */
	UPROPERTY(EditAnywhere, EditFixedSize, Category = "Operator Arms|Grip")
	TArray<FVector2D> FingerCurlLimits = { FVector2D(0.f, 0.85f), FVector2D(0.f, 0.95f),
		FVector2D(0.f, 0.90f), FVector2D(0.f, 0.85f), FVector2D(0.f, 0.80f) };

	/** FP-03: camera-axis offsets from the current firing-hand grip, cm; never mesh props. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Reload")
	FVector ReloadMagazineOffset = FVector(-1.f, -3.f, -6.f);

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Reload")
	FVector ReloadPouchOffset = FVector(-5.f, -10.f, -13.f);

	/** Empty reload hand gesture only: the inseparable weapon mesh is not animated. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Reload")
	FVector ReloadUpperOffset = FVector(1.f, -3.f, 4.f);

	/** Wrapped grip (weapons report a handle radius): knuckles-to-fist-centre fraction of the palm. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip", meta = (ClampMin = 0.5, ClampMax = 1.1))
	float GripAlongWrap = 0.92f;

	/** Bone-to-skin thickness of the palm and of a finger (cm) - the handle surface sits that far out. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip", meta = (ClampMin = 0.3, ClampMax = 3))
	float PalmPadCm = 1.2f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip", meta = (ClampMin = 0.3, ClampMax = 2))
	float FingerPadCm = 0.9f;

	/** Human wrist range relative to the forearm (degrees). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Wrist", meta = (ClampMin = 10, ClampMax = 90))
	float WristFlexDegrees = 70.f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Wrist", meta = (ClampMin = 10, ClampMax = 90))
	float WristExtendDegrees = 60.f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Wrist", meta = (ClampMin = 5, ClampMax = 60))
	float WristUlnarDegrees = 35.f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Wrist", meta = (ClampMin = 5, ClampMax = 60))
	float WristRadialDegrees = 20.f;

	/** Pronation/supination the forearm can take (degrees each way). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Wrist", meta = (ClampMin = 30, ClampMax = 100))
	float ForearmTwistDegrees = 88.f;   // the forearm roll now all lives here (hinge elbow): ~85-90 each way is human

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip", meta = (ClampMin = 0, ClampMax = 1))
	float ThumbCurlScale = 0.45f;

	/** Most each finger joint can flex (MCP knuckle, PIP middle, DIP tip), degrees. Measured active ranges:
	 *  MCP ~86, PIP ~97-107, DIP ~70-82 (PMC11436331, PMC4372184). Wrapped grips never bend past these. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip")
	FVector AnatomicalMaxDegrees = FVector(86.f, 104.f, 78.f);

	/** A closed fist, joint by joint (knuckle, middle, tip, degrees), index to little finger. Solved on the MetaHuman hand's
	 *  own skin (Tools/meleesim/fist_solve.py), then closed a little further in game: fingertips rolled into the palm, knuckles level. */
	UPROPERTY(EditAnywhere, EditFixedSize, Category = "Operator Arms|Fist")
	TArray<FVector> FistFingerDegrees = { FVector(93.f, 118.f, 94.f), FVector(90.f, 114.f, 84.f), FVector(86.f, 112.f, 80.f), FVector(84.f, 106.f, 76.f) };

	/** ...and how far each leans sideways to close the gaps (degrees). */
	UPROPERTY(EditAnywhere, EditFixedSize, Category = "Operator Arms|Fist")
	TArray<float> FistFingerSpread = { 5.f, 1.f, -2.5f, 3.f };

	/** The thumb of a fist lies outside, across the middle bones of the index and middle fingers, below the knuckles that
	 *  hit: root joint (lifted out of the palm, swung across it, rolled), then the two hinges (degrees). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Fist")
	FVector FistThumbRoot = FVector(17.f, 3.f, 8.f);
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Fist")
	FVector2D FistThumbBend = FVector2D(42.f, 46.f);

	/** A fist is only squeezed tight as it lands; in the guard it's closed but loose (fraction it opens). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Fist", meta = (ClampMin = 0, ClampMax = 0.2))
	float FistLoose = 0.03f;

	/** Pistol support hand: knuckles point forward and a little down/in (wrist cammed forward), so its
	 *  thumb lies forward along the frame instead of crossing behind the slide. Camera space. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip")
	FVector SupportKnuckleHint = FVector(1.f, 0.15f, -0.35f);

	/** Pistol thumbs point here (camera space): forward along the frame, a touch down. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip")
	FVector PistolThumbAim = FVector(1.f, 0.f, -0.08f);

	/** How far the thumb may swing at its base joint to reach that aim (CMC range is roughly 45-60 deg). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip", meta = (ClampMin = 0, ClampMax = 90))
	float ThumbAimMaxDegrees = 55.f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip")
	float ThumbOppositionDegrees = 35.f;

	/** Right index finger curl while holding the pistol (resting on the trigger). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip", meta = (ClampMin = 0, ClampMax = 1))
	float TriggerFingerCurl = 0.45f;

	/** Index finger curl at the moment of a trigger pull. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip", meta = (ClampMin = 0, ClampMax = 1))
	float TriggerPullCurl = 0.8f;

	/** Curl for a hand that isn't holding anything. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip", meta = (ClampMin = 0, ClampMax = 1))
	float RelaxedCurl = 0.25f;

	/** How much of the hand's roll the forearm twist bone takes (stops candy-wrapper wrists). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip", meta = (ClampMin = 0, ClampMax = 1))
	float TwistShare = 0.6f;

	/** Free hand rest position, camera space (left hand; mirrored for the right). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip")
	FVector IdleHandOffset = FVector(30.f, -20.f, -42.f);

	// ---- Free arm (left hand with nothing in it): a hanging arm, not a pose. Docs/GRAPPLE.md ----
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	bool bPhysicalFreeArm = true;

	/** Shoulder (camera position, body yaw) and segment lengths to the elbow and the palm (cm). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	FVector FreeShoulder = FVector(-6.f, -20.f, -23.f);

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	float FreeUpperLength = 29.f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	float FreeForeLength = 33.f;

	/** Shoulder swing either side of vertical (degrees), walking and sprinting. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	float WalkSwingDegrees = 17.f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	float RunSwingDegrees = 36.f;

	/** Elbow bend walking and sprinting: runners fold it to about a right angle to shorten the pendulum. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	float WalkElbowDegrees = 20.f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	float RunElbowDegrees = 95.f;

	/** Swing like the measured people (AHGaitData.h) instead of the two sine waves above. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	bool bMeasuredSwing = true;

	/** The measured runners topped out at 4.3 m/s. In a flat-out sprint the hand comes up to about shoulder height:
	 *  extra lift at the front of the swing (shoulder and elbow, degrees). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	FVector2D SprintLiftDegrees = FVector2D(30.f, 14.f);

	/** The hand is a weight on the end of a loose wrist: it trails the forearm and swings past (Hz, damping). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	float WristFlopHz = 3.4f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	float WristFlopDamping = 0.55f;

	/** How much of the measured shoulder and chest movement the body behind the arms gets (free arm / both hands on
	 *  a weapon, where the arms tie the chest down). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	FVector2D GaitBodyScale = FVector2D(1.f, 0.55f);

	/** The arm as a damped spring: relaxed (loose, swings past) and ready (tense). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	float FreeRelaxedHz = 1.5f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	float FreeReadyHz = 3.2f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	float FreeDamping = 0.62f;

	/** Where it waits when something is near, and while guarding (camera space). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	FVector ReadyHand = FVector(33.f, -18.f, -27.f);

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	FVector GuardHand = FVector(30.f, -13.f, -14.f);

	/** Steadies itself on walls you're close to while moving slowly or out of breath. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	bool bBraceOnWalls = true;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	float BraceReach = 54.f;

	/** Once you've walked this far past it (cm still in front of the shoulder), the hand trails along with you. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Free Arm")
	float BraceTrailCm = 35.f;   // it leads: feeling the way ahead, and just inside the view

	/** Seconds to move a hand to a new grip when you switch weapons. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip", meta = (ClampMin = 0.15, ClampMax = 0.25))
	float SwitchBlendTime = 0.25f;

	// ---------------- Pistol contact grip ----------------
	// Solved offline against the real MetaHuman hand and the Glock 21 mesh (Tools/handsim/grip3.py renders it):
	// the palm lies flat on the grip's real cross-section (a rounded rectangle), the knuckles are placed by
	// position, and every finger bone closes until it touches the section (contact marching). The trigger
	// finger is aimed so its last joint sits on the trigger face; the thumbs are put on targets. Section
	// coordinates: X towards the muzzle (across the grip), Y to the gun's right, H up the grip axis, cm.

	/** Use the contact grip on guns that report a measured section (AGun::GetGripSection). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	bool bPistolContactGrip = true;

	/** Measured this frame: how far a wrist fell short of the hold it was asked for (deg), and each fingertip's distance off what it holds (cm). 0 = right hand. */
	float EasyNow[2] = { 0.f, 0.f };
	float GetWristMiss(int32 Side) const { return WristMiss[Side & 1]; }
	float GetPadGap(int32 Side, int32 Finger) const { return PadGap[Side & 1][Finger & 3]; }

	/** Firing palm: direction of its normal round the section (deg; 90 = flat on the right panel, more =
	 *  wrapping round towards the backstrap), skin thickness under the knuckles, and where the middle
	 *  knuckle sits (section X, height H). Roll tilts the palm along the grip so the wrist drops below
	 *  the beavertail (forearm behind the bore, high grip). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	float FirePalmAngle = 105.2f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	float FirePalmPadCm = 1.58f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	FVector2D FireKnuckle = FVector2D(-0.70f, 1.51f);
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	float FirePalmRoll = 30.6f;

	/** Firing thumb: its MCP joint goes here (section X, Y, H - left of the frame, under the beavertail) and
	 *  the thumb points along FireThumbAim (gun frame: X fwd, Y right, Z up). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	FVector FireThumbBase = FVector(0.421f, -4.438f, 5.073f);
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	FVector FireThumbAim = FVector(0.970f, 0.154f, 0.118f);

	/** Support palm (left panel + the firing fingertips), knuckles, roll, thumb - as above. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	float SupportPalmAngle = -91.0f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	float SupportPalmPadCm = 0.61f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	FVector2D SupportKnuckle = FVector2D(2.08f, 0.61f);
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	float SupportPalmRoll = 37.9f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	FVector SupportThumbBase = FVector(2.343f, -3.689f, 4.196f);
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	FVector SupportThumbAim = FVector(0.970f, -0.031f, 0.494f);

	/** Finger bone-to-skin radius (MetaHuman fingers: ~1.2 cm palmar), how much the pads squash, and
	 *  the radius the firing fingers count as for the support hand that wraps over them. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0.3, ClampMax = 2))
	float ContactFingerRadius = 1.15f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0.3, ClampMax = 2))
	float SupportFingerRadius = 1.1f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0, ClampMax = 0.6))
	float ContactPadCompress = 0.15f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0.3, ClampMax = 2))
	float FiringFingerHullRadius = 0.617f;

	/** How thick each finger is under its three bones (cm, bone to skin on the palm side: index, middle, ring, pinky), measured on
	 *  the MetaHuman's own skin, and how much of that a hard grip squashes. All the numbers in this section were solved together
	 *  against that skin and the real gun (Tools/handsim/fit): the pads land within 1 mm, the left palm fills the left panel. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	TArray<FVector> FingerThickness = { FVector(1.18, 0.89, 0.85), FVector(1.16, 0.81, 0.69), FVector(1.13, 0.75, 0.61), FVector(0.85, 0.69, 0.70) };
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0, ClampMax = 0.6))
	float GunPadCompress = 0.27f;
	/** Firing hand: how much further the last joints of the three holding fingers bend than lying along the grip (deg). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip")
	float GunTipPress = 15.f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0, ClampMax = 40))
	float SupportKnuckleDeviation = 31.2f;
	/** The end joint of each thumb, bent back a little by what it's pressing on (deg). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	float FireThumbTipDegrees = -11.1f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	float SupportThumbTipDegrees = -3.0f;

	/** A shot: the hands are this far behind the gun (s), and this much of that is skin sliding on the grip. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0, ClampMax = 0.1))
	float SlipSeconds = 0.024f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0, ClampMax = 1))
	float SlipShare = 0.55f;

	/** Knuckle (MCP) side-to-side freedom used to line each finger's curl up with the grip (deg). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0, ClampMax = 40))
	float MaxKnuckleDeviation = 28.f;

	/** Trigger finger: runs this far above the trigger face point (clears the guard bar), presses this far
	 *  in front of it, and the press point moves back this much on a pull (cm). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	float TriggerFingerRaise = 0.5f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	float TriggerFingerInset = 0.15f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	float TriggerPullTravel = 0.6f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0, ClampMax = 40))
	float ThumbTipBendDegrees = 12.f;

	/** Trigger discipline: the index finger lies straight along the frame above the guard and only goes onto the
	 *  trigger while aiming, while you're pressing fire, or for a few seconds after a shot. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	bool bTriggerDiscipline = true;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0, ClampMax = 10))
	float TriggerReadyHoldSeconds = 2.5f;
	/** Seconds for the finger to move from the frame to the trigger (and back, x2). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0.03, ClampMax = 0.5))
	float TriggerFingerTravelSeconds = 0.08f;
	/** Indexed finger: how far out from the side of the frame it lies, and how far above the trigger it rides (cm). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	float IndexedBesideCm = 0.95f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0, ClampMax = 4))
	float IndexedRaiseCm = 1.4f;

	/** Living hands: every so often (when you're not shooting) a hand re-seats its grip - the fingers lift off and
	 *  close again one after another, pinky first. Seconds between re-grips (random in this range), and lift (deg). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	FVector2D RegripIntervalSeconds = FVector2D(5.f, 12.f);
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0, ClampMax = 40))
	float RegripLiftDegrees = 16.f;

	// ---------------- Melee contact grip ----------------
	/** Melee handles use the contact grip too: palm flat against the round handle (measured palm depth),
	 *  each finger bone closes until it touches, thumb wrapped over the fingers (offline: grip3.solve_handle). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Melee Grip")
	bool bMeleeContactGrip = true;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Melee Grip")
	float MeleePalmPadCm = 2.1f;
	/** Middle knuckle position across the handle (X, towards the knuckles) and along it (H), cm. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Melee Grip")
	FVector2D MeleeKnuckle = FVector2D(0.4f, 0.f);
	/** Hammer-grip thumb joints (CMC, MCP, IP) and opposition, degrees. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Melee Grip")
	FVector MeleeThumbDegrees = FVector(6.f, 42.f, 55.f);
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Melee Grip")
	float MeleeThumbOpposition = 28.f;

	/** A handle runs diagonally across the palm, not straight across it (degrees): that's what lets the forearm and
	 *  the handle make a natural angle. The more the two line up, the more of it is used. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Melee Grip")
	FVector2D MeleePalmDiagonal = FVector2D(14.f, 46.f);

	/** How quickly the grip and the elbow follow what suits the joints best (1/s). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Melee Grip", meta = (ClampMin = 1, ClampMax = 60))
	float MeleeErgoSpeed = 18.f;

	/** Pistol grip: choose the elbow so the forearm runs along the hand (wrist stays near neutral, the hand
	 *  isn't twisted off the grip by the wrist limits). Natural weight keeps it near the usual elbow pole. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip")
	bool bContactElbowSearch = true;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0, ClampMax = 2))
	float ContactElbowNaturalWeight = 2.0f;   // tuned in game: elbows down and out, forearms in a V

	/** Extra wrist range (each way) while holding the pistol grip, degrees. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Pistol Grip", meta = (ClampMin = 0, ClampMax = 30))
	float ContactWristExtraDegrees = 15.f;

	// ---------------- Joints, muscle and skin ----------------
	/** Real elbow: the forearm only bends about the elbow's hinge, so the upper arm rolls with it (no rubber-hose
	 *  elbow twisting through itself); pronation/supination is spread down the forearm twist bones. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy")
	bool bHingeElbow = true;

	/** Upper-arm twist bones undo this much of the humerus roll near the shoulder (the deltoid doesn't twist with
	 *  the bone) - first value for the bone nearest the shoulder. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0, ClampMax = 1))
	float UpperTwistCounterNear = 0.65f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0, ClampMax = 1))
	float UpperTwistCounterMid = 0.3f;

	/** Biceps swell as the elbow bends (cross-section x (1 + this) at full flexion), and how much the forearm
	 *  flexors swell when the hand clamps down. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0, ClampMax = 0.3))
	float BicepsBulge = 0.09f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0, ClampMax = 0.15))
	float FlexorBulge = 0.04f;

	/** The forearm tapers to the wrist: the twist bone at the wrist keeps this share of the extra girth. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0, ClampMax = 1))
	float ForearmTaper = 0.6f;

	/** Fingers have mass and tendons: every joint follows its target through a spring (Hz, damping ratio), so a
	 *  grip closes and a trigger pull happens over a few frames with a hint of settle, instead of snapping. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 4, ClampMax = 40))
	float FingerSpringHz = 8.5f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0.3, ClampMax = 1.5))
	float FingerSpringDamping = 0.9f;

	/** MetaHuman helper joints that an anim blueprint normally drives: every finger knuckle's *_half joint, the
	 *  elbow/shoulder corrective roots and the wrist pads take part of the joint's bend, so the skin round a joint
	 *  bends smoothly (rounded knuckles, a full elbow) instead of pinching. 0 = off, 0.5 = MetaHuman's own. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0, ClampMax = 1))
	float HelperJointBlend = 0.5f;

	/** A hand with nothing in it. Joint bends at rest, knuckle / middle / tip, degrees: measured on relaxed hands
	 *  (Lee & Jung 2014) - every finger is a bit more curled than the one before it. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy")
	FVector RestIndexDegrees = FVector(29.f, 29.f, 10.f);
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy")
	FVector RestMiddleDegrees = FVector(32.f, 30.f, 11.f);
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy")
	FVector RestRingDegrees = FVector(29.f, 34.f, 10.f);
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy")
	FVector RestPinkyDegrees = FVector(32.f, 37.f, 13.f);

	/** Tendons run over the wrist: bending it back curls the fingers, dropping it opens them (degrees of finger per
	 *  degree of wrist: knuckle, middle, tip - from the same measurements, neutral vs palm-up). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy")
	FVector TenodesisGain = FVector(0.05f, 0.28f, 0.12f);

	/** Fingers can't move alone (shared tendons): share of one finger's movement the others are dragged along by.
	 *  1 = as measured (van den Noort 2016: the ring finger follows the little finger by 64%). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0, ClampMax = 1.5))
	float FingerEnslaving = 1.f;

	/** Small restless movements of an empty hand's fingers (degrees at the middle joint). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0, ClampMax = 25))
	float FingerFidgetDegrees = 5.f;

	/** Holding a throat: the hand wraps the neck like a handle, fingers one side, thumb the other. Palm position round
	 *  the neck (degrees; 180 = square on the front, towards -90 = round its side), roll (fingers up), and neck radius. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Throat Grip")
	bool bThroatContactGrip = true;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Throat Grip")
	float ThroatPalmAngle = -150.f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Throat Grip")
	float ThroatPalmRoll = 35.f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Throat Grip")
	FVector2D ThroatRadii = FVector2D(5.6f, 6.0f);   // across, front to back
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Throat Grip")
	FVector ThroatThumbDegrees = FVector(0.f, 8.f, 28.f);
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Throat Grip")
	float ThroatThumbOpposition = 40.f;

	/** Knuckles: how far the knuckle-top skin markers rise per radian of finger bend (cm), and how far the palm-side
	 *  crease markers sink. A closed fist shows its knuckles; a flat hand doesn't. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0, ClampMax = 1.5))
	float KnuckleRiseCm = 0.4f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0, ClampMax = 1))
	float CreaseSinkCm = 0.15f;

	/** Flesh pads that bunch up when the joint folds towards them and flatten when it opens away from them
	 *  (cm per radian of signed bend from rest): wrist pads (flexor/extensor side) and biceps / triceps. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0, ClampMax = 3))
	float WristPadBunchCm = 0.55f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0, ClampMax = 3))
	float WristPadStretchCm = 0.2f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0, ClampMax = 3))
	float BicepPeakCm = 0.7f;
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Anatomy", meta = (ClampMin = 0, ClampMax = 3))
	float TricepFlattenCm = 0.3f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Debug")
	bool bDrawDebug = false;

	/** What's drawn (null when this component draws itself). */
	UAHArmsSkinComponent* GetSkin() const { return Skin; }
	/** The left forearm and its fingers go on past where they should stop (0-1, AHArmForm.h). */
	void SetLonger(float Alpha) { LongerWanted = Alpha; }
	UPROPERTY(EditAnywhere, Category = "Arms|Longer")
	float LongerForearm = 0.62f;
	UPROPERTY(EditAnywhere, Category = "Arms|Longer")
	float LongerFingers = 0.80f;

	/** Draw the arms with the body's own muscle and skin correctives (AHArmsSkin.h). Off, or if the body has none:
	 *  the older hand-made version (helper joints and flesh pads below). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Operator Arms|Skin")
	bool bBodyCorrectives = true;

	/** How quickly flesh swells and slackens (1/s): a muscle takes about a tenth of a second to tighten. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Operator Arms|Skin", meta = (ClampMin = 1, ClampMax = 30))
	float MuscleSpeed = 6.f;

	/** The elbow gliding round to a new place (Hz), and a hand easing from one hold into another (Hz). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Operator|Smoothing", meta = (ClampMin = 0.5, ClampMax = 20))
	float ElbowGlideHz = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Operator|Smoothing", meta = (ClampMin = 0.5, ClampMax = 20))
	float HandEaseHz = 2.6f;

	/** Keep the skin's texture tiles loaded, so an arm coming into view is never blurry for a few frames. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Operator Arms|Skin")
	bool bKeepSkinTexturesLoaded = true;

protected:
	/** Clothing followers are attached children: hide/show them with the arms (death, swaps). */
	virtual void OnVisibilityChanged() override;

private:
	enum EDigit { Index = 0, Middle, Ring, Pinky, Thumb, NumDigits };

	struct FArmRig
	{
		FName Clav, Upper, Lower, Twist, Wrist, Hand;
		FName Digit[NumDigits][3];

		// Extra forearm twist bones (MetaHuman: lowerarm_twist_01/02), each taking a share of the roll
		enum { MaxTwists = 3 };
		FName Twists[MaxTwists];
		FQuat RTwists[MaxTwists];
		float TwistShares[MaxTwists] = { 0.f, 0.f, 0.f };
		int32 NumTwists = 0;

		// Reference pose, component space
		FVector C0, S, E0, M0, W0, H0, Mid1;
		FQuat RClav, RUpper, RLower, RTwist, RWrist, RHand;
		FQuat RDigit[NumDigits][3];
		FVector DigitAxis[NumDigits];      // curl axis per digit
		FVector DigitHinge[NumDigits];     // the axis the finger's own joints really bend about (from its bent rest pose)
		FVector ThumbDirRest = FVector::ForwardVector;
		FVector DigitPos[NumDigits][3];    // rest joint positions (component space)
		FVector ThumbOppAxis;
		FVector HingeRest = FVector::ZeroVector;      // elbow hinge axis in the rest pose (component space)
		// upper-arm twist bones (MetaHuman / UE5: upperarm_twist_01/02), counter-rolling the humerus
		FName UpTwists[2];
		FQuat RUpTwists[2];
		float UpTwistAlong[2] = { 0.f, 0.f };
		int32 NumUpTwists = 0;
		float RestElbowBend = 0.f;
		FVector ThumbRestDir = FVector::ZeroVector;   // rest direction of the thumb's middle bone
		FQuat HandBasisRest;
		FVector TwistAxis;
		FVector Palmar = -FVector::UpVector;          // rest-pose palm normal (towards what the hand grips)
		FVector FlexAxis = FVector::RightVector;      // +rotation = wrist flexion (palm-wards)
		FVector DevAxis = FVector::UpVector;          // +rotation = ulnar deviation (pinky-wards)
		float DigitLen[NumDigits][3];
		float DigitRestBend[NumDigits][3];
		float L1 = 0.f, L2 = 0.f;
		float PalmLen = 0.f;
	};

	struct FHandTarget   // camera space
	{
		FVector Grip = FVector::ZeroVector;
		FVector Axis = FVector::UpVector;
		float Curl = 0.f;
		float IndexCurl = 0.f;
		float GripRadius = 0.f;   // cm; 0 = not wrapped round a handle (relaxed / idle hand)
		bool bFist = false;       // bare-fisted melee: tight fist, thumb wrapped over index/middle
		float GripDepth = 0.f;    // cm; > GripRadius = an oval grip (pistol: ~3 cm wide, ~5 cm front to back)
		float ThumbCurl = -1.f;   // 0..1 override (pistols: thumbs lie forward along the frame); <0 = default
		float ThumbOpposition = -1.f;   // degrees override; <0 = default
		FVector FwdHint = FVector::ZeroVector;   // camera space: where the knuckles point (zero = away from the shoulder)
		FVector ThumbAim = FVector::ZeroVector;  // camera space: where the thumb should point (zero = natural)

		// Contact grip (pistols): Grip = section centre, Axis = grip axis
		bool bContact = false;
		bool bSupportHull = false;           // wrap the firing hand's fingers, not the bare grip
		FVector SecFwd = FVector::ForwardVector;   // the gun's forward
		float SecA = 1.4f, SecB = 2.75f, SecN = 4.5f;
		float PalmAngle = 90.f, PalmPad = 2.f, PalmRoll = 0.f;
		FVector2D Knuckle = FVector2D::ZeroVector;
		float FingerR = 1.15f;
		bool bThickness = false;             // use FingerThickness (guns)
		float ThumbTip = 0.f;                // degrees
		float Open = 0.f;                    // degrees the fingers are held off what's in the hand
		float Slip = 0.f;                    // degrees the gun has turned in the hand
		FVector SlipAxis = FVector::ZeroVector;
		bool bTrigger = false;
		FVector TriggerPos = FVector::ZeroVector;
		float TriggerPull = 0.f;             // 0..1
		float IndexOff = 0.f;                // 0..1: trigger finger indexed along the frame
		FVector ThumbBase = FVector::ZeroVector;   // section coordinates (X, Y, H); hammer grip: thumb joint degrees
		bool bThumbFist = false;             // hammer grip (melee handles): thumb closes over the fingers
		bool bThumbReal = false;             // thumb posed joint by joint about its real hinges (root: lift, across, roll; then two bends)
		FVector ThumbRoot = FVector::ZeroVector;
		FVector2D ThumbBend = FVector2D::ZeroVector;
		bool bElbowSearch = false;           // pistol: elbow chosen so the forearm runs along the hand
		float Easy = 0.f;                    // how free it is to turn about what it's holding, to save its wrist (0..1)

		FVector ElbowDir = FVector::ZeroVector;    // camera space: where the elbow points (zero = the usual pole)
		bool bRelaxed = false;               // empty hand: measured rest pose, x Openness (0 = flat, 1 = rest, 2 = loose fist)
		float Openness = 1.f;
		float FingerLag = 0.f;               // degrees the loose fingers are thrown open (+) or shut (-) by the hand's jolts
	};

	FArmRig Arms[2];                // 0 = right, 1 = left
	float LongerWanted = 0.f, LongerNow = 0.f;
	float ShotSlip = 0.f, TossedLate = 0.f;
	/** The meat on his forearms is hung on the bone, not nailed to it: a shot sets it going (degrees about the bone, about 14 times a second). */
	UPROPERTY(EditAnywhere, Category = "OperatorArms|Muscle", meta = (ClampMin = "0", ClampMax = "2"))
	float FleshShake = 1.8f;
	float Shaken[2] = { 0.f, 0.f }, ShakenV[2] = { 0.f, 0.f }, TossedWas = 0.f, TossedV = 0.f;
	bool bHandBusy = false, bJobChanged = false;
	float WristMiss[2] = {}, PadGap[2][4] = {};
	FArmRig ShortArm;               // the left one as it was measured
	bool bShortKept = false;
	void Lengthen();
	FHandTarget Out[2], From[2];
	float Blend[2] = { 1.f, 1.f };
	int32 Source[2] = { -1, -1 };   // -1 unset, 0 idle, 1 melee, 2 gun, 3 holding somebody

	// free arm state (world space, so turning and stopping swing it by themselves)
	FVector FreePos = FVector::ZeroVector;
	FVector FreeVel = FVector::ZeroVector;
	FVector FreeLastCam = FVector::ZeroVector;
	FVector FreeCamVel = FVector::ZeroVector;
	FVector PrevHangLocal = FVector::ZeroVector;
	FVector TipPos = FVector::ZeroVector, TipVel = FVector::ZeroVector;   // the loose hand's far end (world)
	bool bTipInit = false;
	bool bFreeInit = false;
	float FreeReady = 0.f;
	float ThreatTimer = 0.f;
	bool bThreat = false;
	float LastSwingTime = -100.f;
	bool bBracing = false;
	float BraceAlpha = 0.f;
	float BraceCooldown = 0.f;
	float BraceTime = 0.f, BraceHold = 1.8f, BraceStart = 40.f;
	FVector PrevBraceAt = FVector::ZeroVector;
	FVector BraceAt = FVector::ZeroVector;
	FVector BraceNormal = FVector::RightVector;
	/** Left hand: takes over the target while it's grabbing or free. */
	void DriveFreeHand(FHandTarget& T, int32& InOutSource, float Dt);
	/** Fingers hooked in the corners of your own mouth, pulling (AMyFPSPawn::OfferMouth). */
	void HandsToMouth(FHandTarget* Targets, int32* Sources) const;
	/** Something's coming at your face: whatever isn't holding anything goes up in front of it, by itself. */
	void HandsToFace(FHandTarget* Targets, int32* Sources) const;
	/** Fistfuls of the Choir, or one of its heads between them. */
	void HandsToChoir(FHandTarget* Targets, int32* Sources) const;
	/** Neither of them's holding anything any more (AHDying.h): one's under you, stretched out, palm up; the other comes down in front of it. */
	void HandsToFloor(FHandTarget* Targets, int32* Sources) const;
	/** The left one, round the handle of whatever it's carrying (AHArchive.h). */
	void HandToLure(FHandTarget* Targets, int32* Sources) const;

	FQuat MeshBasis = FQuat::Identity;   // mesh (fwd, right, up) -> component
	FVector ShoulderMid = FVector::ZeroVector;
	FVector MeshDown = -FVector::UpVector;
	float ShoulderHalfWidth = 20.f;      // mesh units
	float UnitFix = 1.f;
	bool bReady = false;
	bool bFullBody = false;          // MetaHuman / UE5 full-body skeleton (A-pose, real cm)

	float ActiveScale() const { return bFullBody ? MetaHumanArmsScale : ArmsScale * UnitFix; }
	FVector ActiveShoulderOffset() const { return bFullBody ? BodyShoulderOffset : ShoulderOffset; }

	/** Face/clothing followers made for the MetaHuman body. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> Followers;

	TArray<FName> HiddenBones;

	// Component-space pose cache for fast bone edits (UPoseableMeshComponent's own setters rebuild the
	// whole pose on every call, which is slow on a 200+ bone MetaHuman body).
	TArray<FTransform> PoseCS;
	TArray<uint8> PoseCSValid;
	void ResetPoseCache();
	const FTransform& GetBoneCS(int32 BoneIndex);

	bool SelectMesh(USkeletalMesh*& OutMesh, FAHMetaHumanProfile* OutProfile, bool& bOutMetaHuman);
	void ClearMetaHumanExtras();
	void ApplyMetaHumanExtras(const FAHMetaHumanProfile& Profile);
	void ApplyFirstPersonRendering();

	// ---- body dynamics (camera space; cm and degrees) ----
	FVector LagPos = FVector::ZeroVector, LagPosVel = FVector::ZeroVector;
	FVector LagRot = FVector::ZeroVector, LagRotVel = FVector::ZeroVector;   // (pitch, yaw, roll)
	FVector Lean = FVector::ZeroVector;
	FVector2D Torso = FVector2D::ZeroVector;                                 // (pitch, yaw)
	FVector PrevCamPos = FVector::ZeroVector;
	FQuat PrevCamQuat = FQuat::Identity;
	bool bHasPrevCam = false;
	float BobPhase = 0.f, MoveAlpha = 0.f, BreathTime = 0.f;
	FVector HandVel[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector PrevGrip[2] = { FVector::ZeroVector, FVector::ZeroVector };
	bool bHasPrevGrip[2] = { false, false };
	int32 LastAmmo = -1;

	// contact grip: firing finger joints (component space) the support hand wraps, and a short blend when a
	// hand switches between the contact grip and the old wrap (reload: the support hand leaves the gun)
	TArray<FVector, TInlineAllocator<16>> FiringJoints;
	bool bFiringJointsValid = false;
	bool bWasContact[2] = { false, false };
	bool bWasWrap[2] = { false, false };

	// ---- nothing on the arms is allowed to jump ----
	// Whatever decides where a hand goes (gun, handle, wall, throat, swinging free) may change its mind between two
	// frames. The difference is kept as an offset, with the speed the hand had, and dies away as a damped spring:
	// the hand is exactly where it was, moving how it was, and glides into the new hold.
	struct FHandEase
	{
		FVector P = FVector::ZeroVector, V = FVector::ZeroVector;         // wrist offset (cm) and its speed
		FVector R = FVector::ZeroVector, W = FVector::ZeroVector;         // hand turn offset (rotation vector) and its speed
		FVector RawP = FVector::ZeroVector, RawV = FVector::ZeroVector;   // last asked-for wrist, and how it was moving
		FQuat RawQ = FQuat::Identity;
		FVector RawW = FVector::ZeroVector;
		bool bInit = false;
	};
	FHandEase HandEase[2];
	bool bHoldChanged[2] = { false, false };        // this hand's source changed this frame
	void EaseHand(int32 SideIdx, FQuat& Q, FVector& P, bool bChanged);

	FVector ElbowSide[2] = { FVector::ZeroVector, FVector::ZeroVector };   // which way the elbow points (component space)
	float ElbowSideVel[2] = { 0.f, 0.f };
	FVector GlideElbow(int32 SideIdx, const FVector& WantedPole, const FVector& ArmDir);

	FVector ShoulderShift[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float MuscleTension[2] = { 0.1f, 0.1f }, MuscleFlex[2] = { 0.f, 0.f };
	float WristSlack[2] = { 0.f, 0.f };             // 0..1: the extra wrist angle a firm contact grip allows
	FVector ForeDirCam[2] = { FVector::ForwardVector, FVector::ForwardVector };   // elbow -> wrist, last frame (camera space)
	FVector ArmRootCam[2] = { FVector::ZeroVector, FVector::ZeroVector };       // last frame (camera space)
	float FreeTuck = 0.f;                        // the empty hand drawn in out of the way of a one-handed swing (0..1)
	float GripTurn[2] = { 0.f, 0.f }, GripElbow[2] = { 0.f, 0.f };       // eased: hand round the handle, elbow round the arm (radians)
	double ErgoTurn[2] = { 0.0, 0.0 }, ErgoElbow[2] = { 0.0, 0.0 };      // where the search is
	bool bHasGripTurn[2] = { false, false };
	/** Melee: turn each hand round its handle, and the handle across its palm, so the wrist stays as straight as it can. */
	void FitMeleeHands(FHandTarget Targets[2], const int32 Sources[2], float Dt);
	void SetFlesh(int32 Bone, float Girth);         // on the skin if there is one, else on the bone itself

	/** The drawn arms (this component only solves when it's there). */
	UPROPERTY(Transient)
	TObjectPtr<UAHArmsSkinComponent> Skin;
	void MakeSkin();
	void KeepSkinTexturesLoaded(float Dt);

	/** The hair on his forearms (Tools/build_arm_hair_blender.py): left, right. Nothing if it hasn't been brought in. */
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Hair[2];
	void MakeHair();
	/** An arm that's come off takes its hair with it; and he sweats when he's worked for it, or frightened. */
	void TickSkin(float Dt);
	float SkinTickTimer = 0.f, Sweat = 0.f, ShownSweat = -1.f;

public:
	/** 0 dry .. 1 running with it. */
	float GetSweat() const { return Sweat; }
	/** How rough the skin's fine grain is, dry and soaked (the skin material's own scale). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Skin")
	FVector2D SweatRoughness = FVector2D(1.18, 0.62);

private:
	float SkinTextureTimer = 0.f;
	float SkinLogTimer = 2.f;
	float LastDt = 1.f / 60.f;
	float TriggerReady = 0.f;   // 0 = finger on the frame, 1 = on the trigger
	float RegripCountdown[2] = { 4.f, 7.f };
	float RegripTime[2] = { 10.f, 10.f };   // seconds since this hand's re-grip started (>= 1 = idle)
	bool bWasReloading = false;
	float RegripLift(int32 SideIdx, int32 Digit) const;   // 0..1 lift of this finger right now
	float OwnLift(int32 SideIdx, int32 Digit) const;      // the part it does itself; the rest is its neighbours pulling
	float Fidget(int32 SideIdx, int32 Digit) const;       // -1..1, neighbours included

	// finger joint springs: how each finger bone is turned against the hand, and how fast that is changing (rad/s)
	FQuat FingerQ[2][NumDigits][3];
	FVector FingerVel[2][NumDigits][3];
	bool bFingerInit[2] = { false, false };
	/** Pose one finger bone. Wanted is its turn from the rest pose (component space), like the hand's own QHand. */
	void PoseFinger(const FArmRig& A, int32 SideIdx, int32 Digit, int32 Joint, const FQuat& QHand, const FQuat& Wanted);
	/** The thumb, joint by joint (degrees): root lifted out of the palm / swung across it / rolled, then its two hinges. */
	void PoseThumb(const FArmRig& A, int32 SideIdx, const FQuat& QHand, const FVector& RootDeg, const FVector2D& BendDeg);

	struct FHelperJoint
	{
		int32 Bone = INDEX_NONE, Child = INDEX_NONE, Parent = INDEX_NONE;   // helper, the bone it rides, the joint's other side
		FQuat RBone = FQuat::Identity, RChild = FQuat::Identity, RParent = FQuat::Identity;
		float Weight = 0.5f;
		// skin markers riding this helper (knuckle tops, palm creases): pushed along their rest offset by
		// Gain cm per radian of the joint's bend (MetaHuman's pose drivers do the same with fixed poses)
		int32 Bump[3] = { INDEX_NONE, INDEX_NONE, INDEX_NONE };
		FVector BumpRest[3];
		float BumpGain[3] = { 0.f, 0.f, 0.f };
	};
	TArray<FHelperJoint> HelperJoints;

	// Flesh pads (wrist_inner/outer, upperarm_bicep/tricep): translated along their rest offset by the signed
	// bend of the joint they sit over - folding towards the pad bunches it, opening away stretches it flat.
	struct FFlexPad
	{
		int32 Bone = INDEX_NONE, Prox = INDEX_NONE, Dist = INDEX_NONE;
		FVector RestLocal = FVector::ZeroVector;   // pad offset in its parent
		FVector DistAxisLocal = FVector::XAxisVector;   // distal direction in Dist's frame
		FVector RestDistInProx = FVector::XAxisVector;  // rest distal direction in Prox's frame
		FVector PadSideInProx = FVector::YAxisVector;   // pad side (orthogonal to the rest distal direction) in Prox's frame
		float BunchCm = 0.f, StretchCm = 0.f;
		uint8 Kind = 0;   // 0 wrist, 1 biceps, 2 triceps (picks the tuning properties at runtime)
	};
	TArray<FFlexPad> FlexPads;
	void DriveFlexPads();
	void DriveHelperJoints();

	TWeakObjectPtr<AGun> Gun;
	TWeakObjectPtr<UMeleeCombatComponent> Melee;

	bool CalibrateRig();
	void ResetDynamics();
	void UpdateBody(float Dt);
	void GatherTargets(FHandTarget OutTargets[2], int32 OutSources[2]) const;
	void SolveArm(const FArmRig& A, bool bRight, const FHandTarget& T, const FVector& ElbowExtraCam, float Squeeze);
	void SetBoneRotationCS(FName Bone, const FQuat& Q);
};
