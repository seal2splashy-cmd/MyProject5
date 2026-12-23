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
	float BodySpringHz = 3.5f;

	/** 1 = settles with no overshoot, lower = wobbles past and back. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness", meta = (ClampMin = 0.15, ClampMax = 1.5))
	float BodySpringDamping = 1.05f;

	/** Seconds the shoulders trail behind when you turn the camera. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	float TurnLagSeconds = 0.025f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Looseness")
	float MaxTurnLagDegrees = 7.f;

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
	float ForearmTwistDegrees = 80.f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip", meta = (ClampMin = 0, ClampMax = 1))
	float ThumbCurlScale = 0.45f;

	/** Most each finger joint can flex (MCP knuckle, PIP middle, DIP tip), degrees. Measured active ranges:
	 *  MCP ~86, PIP ~97-107, DIP ~70-82 (PMC11436331, PMC4372184). Wrapped grips never bend past these. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip")
	FVector AnatomicalMaxDegrees = FVector(86.f, 104.f, 78.f);

	/** Thumb in a closed fist: flexed over the middle phalanges of the index and middle fingers. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip", meta = (ClampMin = 0, ClampMax = 1))
	float FistThumbCurl = 0.95f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip", meta = (ClampMin = 0, ClampMax = 80))
	float FistThumbOppositionDegrees = 20.f;

	/** Thumb joints in a closed fist (CMC, MCP, IP), degrees: folded across the middle phalanges of the
	 *  index and middle fingers. Solved offline against the MetaHuman hand (Tools/handsim). */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip")
	FVector FistThumbDegrees = FVector(10.f, 40.f, 75.f);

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

	/** Seconds to move a hand to a new grip when you switch weapons. */
	UPROPERTY(EditAnywhere, Category = "Operator Arms|Grip", meta = (ClampMin = 0.15, ClampMax = 0.25))
	float SwitchBlendTime = 0.2f;

	UPROPERTY(EditAnywhere, Category = "Operator Arms|Debug")
	bool bDrawDebug = false;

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
		FVector ThumbOppAxis;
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
	};

	FArmRig Arms[2];                // 0 = right, 1 = left
	FHandTarget Out[2], From[2];
	float Blend[2] = { 1.f, 1.f };
	int32 Source[2] = { -1, -1 };   // -1 unset, 0 idle, 1 melee, 2 gun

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

	TWeakObjectPtr<AGun> Gun;
	TWeakObjectPtr<UMeleeCombatComponent> Melee;

	bool CalibrateRig();
	void ResetDynamics();
	void UpdateBody(float Dt);
	void GatherTargets(FHandTarget OutTargets[2], int32 OutSources[2]) const;
	void SolveArm(const FArmRig& A, bool bRight, const FHandTarget& T, const FVector& ElbowExtraCam, float Squeeze);
	void SetBoneRotationCS(FName Bone, const FQuat& Q);
};
