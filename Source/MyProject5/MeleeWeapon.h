// MeleeWeapon.h
// Physically-swayed melee weapon for a bodycam-style FPS.
//
// The weapon is NOT attached to the camera. Its grip is a mass on a spring that
// chases a target point in camera space. Turning, walking and (while guarding)
// moving the mouse all move that target, and the spring does the rest — so the
// sway you get from looking around and the attack itself are the same system.
//
// Damage comes from how fast the blade is actually moving into the thing it hits,
// measured by sweeping several points along the blade every physics sub-step.
//
// Two ways to use it (Docs/MELEE.md):
//   - click: a real swing. The hands and the blade are asked to follow a wind-up -> strike -> follow-through path
//     (forehand, backhand, overhead; flick the mouse to pick one, hold the button for a heavy overhead), but it is
//     still the same mass on the same springs, so it lags, whips, drags through flesh and bounces off walls.
//   - hold RMB: steer the weapon yourself with the mouse, click to jab.
//
// Mesh convention: grip at the actor root, blade along local +X, cutting edge facing +Z.
// BladeBase/BladeTip are children of the grip, so their positions are in grip space.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/HitResult.h"
#include "MeleeWeapon.generated.h"

class UCameraComponent;
class USceneComponent;
class UStaticMeshComponent;
class UStaticMesh;
class USoundBase;
class UMaterialInterface;

class AMyFPSPawn;

/** One moment of a swing, camera space: where the main hand is, where the head points, where the edge faces. */
struct FMeleeKey
{
	FVector Hand = FVector::ZeroVector;
	FQuat Rot = FQuat::Identity;       // X = up the handle to the head, Z = the edge

	FMeleeKey() = default;
	FMeleeKey(const FVector& InHand, const FVector& Blade, const FVector& Edge)
		: Hand(InHand), Rot(FRotationMatrix::MakeFromXZ(Blade, Edge).ToQuat()) {}
};

struct FMeleeSwing
{
	FMeleeKey Wind, Hit, End;
};

/** How a weapon is carried and swung: one set for two hands, one for a single hand. */
struct FMeleeMoves
{
	FMeleeKey Rest, Sprint;
	FMeleeKey Tuck;                    // something right in front of you: drawn in and upright
	FMeleeSwing Swings[3];             // forehand (from the right), backhand (from the left), overhead
	static const FMeleeMoves& TwoHanded();
	static const FMeleeMoves& OneHanded();
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnMeleeImpact, const FHitResult&, Hit, float, ImpactSpeed, bool, bHitFlesh);

UCLASS()
class MYPROJECT5_API AMeleeWeapon : public AActor
{
	GENERATED_BODY()

public:
	AMeleeWeapon();

	virtual void Tick(float DeltaSeconds) override;

	/** Call once from the pawn right after spawning the weapon. */
	void InitialiseFor(UCameraComponent* InCamera);

	/** Feed the raw look delta here every frame, BEFORE applying it to the camera. */
	void AddMouseInput(const FVector2D& LookDelta);

	/** Multiply your camera look input by this (guarding steals most of the mouse for the blade). */
	float GetLookScale() const { return bGuarding ? LookScaleWhileGuarding : 1.f; }

	virtual void BeginGuard();
	virtual void EndGuard();
	virtual void Thrust();

	/** The attack button. Down: swing (or jab while guarding); kept down: wind up for a heavy blow, up: let it go. */
	virtual void PressAttack();
	virtual void ReleaseAttack();
	void CancelSwing();
	bool IsSwinging() const { return Phase != ESwing::None; }

	/** For hand IK in the arms AnimBP — the grip is the actor root. */
	UFUNCTION(BlueprintPure, Category = "Melee")
	FTransform GetGripTransform() const { return GetActorTransform(); }

	/** World-space speed of the blade tip this frame (cm/s). Good for motion blur, whoosh audio, stamina drain. */
	UFUNCTION(BlueprintPure, Category = "Melee")
	float GetTipSpeed() const { return TipSpeed; }

	UFUNCTION(BlueprintPure, Category = "Melee")
	bool IsGuarding() const { return bGuarding; }
	/** How long it's been up (s). */
	float GetGuardAge() const;
	/** Something's just come down on it. */
	void Jar(const FVector& Way, float Hard);

	/** Name shown on the HUD. */
	const FString& GetDisplayName() const { return DisplayName; }

	/**
	 * Where a hand grips the handle (world space) and the handle axis (towards the head).
	 * Returns false for the left hand on one-handed weapons.
	 */
	virtual bool GetHandGrip(bool bRightHand, FVector& OutPos, FVector& OutAxis) const
	{
		OutAxis = GetActorForwardVector();
		OutPos = GetActorLocation() + OutAxis * (bRightHand ? MainHandOffset : SecondHandOffset);
		return bRightHand || bTwoHanded;
	}

	/** Half the handle's thickness where the hands are (cm): the fingers wrap a handle this size. */
	virtual float GetGripRadius() const { return bUsingModel ? ModelGripRadiusCm : GripRadiusCm; }

	/** The handle's outline where a hand holds it: half-thickness across and front to back (towards the edge), and
	 *  how square it is (2 = an ellipse). */
	void GetGripShape(float& Across, float& Deep, float& Square) const
	{
		const bool bOval = bUsingModel && ModelGripDeepCm > 0.f;
		Across = GetGripRadius();
		Deep = bOval ? ModelGripDeepCm : Across;
		Square = bOval ? 2.5f : 2.f;
	}
	/** 0..1: how freely the hands may sit round the handle to keep the wrists straight (a pipe: anywhere; an axe: near its edge). */
	float GetGripSlip() const { return GripSlip; }

	/** How well it goes through an arm or a leg: 0 doesn't (a pipe), 1 a machete, more for an axe. */
	float GetSever() const { return Sever; }
	/** The swing that's on right now has your whole weight behind it. */
	bool IsHeavyBlow() const { return bHeavy; }

	/** Where the blade points right now, and which way its flat faces (between frames as well). */
	FVector GetBladeAxis() const { return HandRot.GetAxisX(); }
	FVector GetBladeFlat() const { return HandRot.GetAxisY(); }

	/** True for bare fists (AMeleeFists): the arms close the hands into real fists, thumb wrapped over. */
	virtual bool IsUnarmed() const { return false; }
	/** 0..1: how far this elbow is swung up and out (a hook; 0 = hanging by the ribs). */
	virtual float GetElbowLift(bool /*bRightHand*/) const { return 0.f; }

	/** One hand on it while the other holds somebody: heavier and slower if it's a two-handed weapon, and
	 *  it only touches the one being held when it's actually swung at them. */
	void SetOffhandBusy(bool bBusy, AActor* InHeldActor)
	{
		bOffhandBusy = bBusy;
		HeldActor = InHeldActor;
	}
	bool IsOffhandBusy() const { return bOffhandBusy; }

	/** Bare hands only: the right one goes there too, and helps. */
	void SetHelp(bool bOn, const FVector& At = FVector::ZeroVector)
	{
		bHelping = bOn;
		HelpAt = At;
	}

	/** The gripping hand's velocity relative to the camera (cm/s, world axes): the free arm balances it. */
	FVector GetHandVelocityRelative() const { return HandVelRel; }

	/** Fires on every contact. Hook camera shake, hit-stop, sparks, blood and audio here. */
	UPROPERTY(BlueprintAssignable, Category = "Melee")
	FOnMeleeImpact OnMeleeImpact;

protected:
	bool bHelping = false;
	FVector HelpAt = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Melee")
	float Sever = 0.f;

	virtual void BeginPlay() override;

	/**
	 * Adds a visual part built from an engine basic shape (no import needed, so the
	 * orientation is always right). Call from a subclass constructor. Location/scale are
	 * in grip space; a cylinder's long axis is its local Z (use pitch -90 to point it along +X).
	 * MaterialPath is optional (e.g. a generated /Game/Generated/Materials/... material);
	 * if it doesn't exist the part falls back to the engine's tintable BasicShapeMaterial.
	 */
	UStaticMeshComponent* AddPart(FName Name, bool bCube, const FVector& Loc, const FRotator& Rot,
		const FVector& Scale, const FLinearColor& Colour, const TCHAR* MaterialPath = nullptr);

	/** Restyle the default Mesh component (index 0 of the parts). */
	void SetMainPart(bool bCube, const FVector& Loc, const FRotator& Rot, const FVector& Scale,
		const FLinearColor& Colour, const TCHAR* MaterialPath = nullptr);

	void SetBladePoints(const FVector& Base, const FVector& Tip);

	// ---------- Hands (operator arms) ----------
	UPROPERTY(EditAnywhere, Category = "Melee|Hands")
	bool bTwoHanded = true;

	/** Right hand, cm up the handle from the grip origin. */
	UPROPERTY(EditAnywhere, Category = "Melee|Hands")
	float MainHandOffset = 12.f;

	/** Left hand (two-handed weapons only). */
	UPROPERTY(EditAnywhere, Category = "Melee|Hands")
	float SecondHandOffset = 2.f;

	/** Handle radius under the hands (cm) for the engine-shape look... */
	UPROPERTY(EditAnywhere, Category = "Melee|Hands", meta = (ClampMin = 0.5, ClampMax = 5))
	float GripRadiusCm = 2.f;

	/** ...and for the imported model. */
	UPROPERTY(EditAnywhere, Category = "Melee|Model", meta = (ClampMin = 0.5, ClampMax = 5))
	float ModelGripRadiusCm = 2.f;

	/** Oval handles: half-depth towards the edge (0 = round). */
	UPROPERTY(EditAnywhere, Category = "Melee|Model", meta = (ClampMin = 0, ClampMax = 5))
	float ModelGripDeepCm = 0.f;

	UPROPERTY(EditAnywhere, Category = "Melee|Hands", meta = (ClampMin = 0, ClampMax = 1))
	float GripSlip = 0.65f;

	/** Draw with UE 5.9 first-person rendering while held (scaled towards the eye: no wall clipping;
	 *  the hit sweeps still use the real, unscaled blade). */
	UPROPERTY(EditAnywhere, Category = "Melee|Look")
	bool bFirstPersonRendering = true;

	// ---------- Look ----------
	UPROPERTY(EditAnywhere, Category = "Melee|Look")
	FString DisplayName = TEXT("Pipe");

	UPROPERTY(VisibleAnywhere, Category = "Melee|Look")
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;   // [0] = Mesh

	UPROPERTY(EditAnywhere, Category = "Melee|Look")
	TArray<FLinearColor> PartColours;

	UPROPERTY(EditAnywhere, Category = "Melee|Look")
	TArray<TSoftObjectPtr<UMaterialInterface>> PartMaterials;

	/** Per part: used when PartMaterials[i] isn't in the project (older generated materials). */
	UPROPERTY(EditAnywhere, Category = "Melee|Look")
	TArray<TSoftObjectPtr<UMaterialInterface>> PartFallbackMaterials;

	/** Optional material for the imported model (all slots); empty / missing = the model's own. */
	UPROPERTY(EditAnywhere, Category = "Melee|Model")
	TSoftObjectPtr<UMaterialInterface> ModelMaterialOverride;

	/** Sets the fallback material of the part added last (call right after AddPart/SetMainPart). */
	void SetPartFallback(int32 PartIndex, const TCHAR* MaterialPath);

	// ---------- Imported model (optional) ----------
	/**
	 * A real model shown instead of the engine-shape parts once it's imported (e.g. from Meshy via
	 * Tools/prepare_meshy_weapons_blender.py). Pivot at the end of the handle, handle along +X.
	 * If it isn't imported the shapes are used, so nothing breaks.
	 */
	UPROPERTY(EditAnywhere, Category = "Melee|Model")
	TSoftObjectPtr<UStaticMesh> ModelMesh;

	/** Hands and striking surface while the model is shown (its grip can sit elsewhere than the shapes'). */
	UPROPERTY(EditAnywhere, Category = "Melee|Model")
	float ModelMainHandOffset = 12.f;

	UPROPERTY(EditAnywhere, Category = "Melee|Model")
	float ModelSecondHandOffset = 2.f;

	UPROPERTY(EditAnywhere, Category = "Melee|Model")
	FVector ModelBladeBase = FVector(25.f, 0.f, 0.f);

	UPROPERTY(EditAnywhere, Category = "Melee|Model")
	FVector ModelBladeTip = FVector(90.f, 0.f, 0.f);

	UPROPERTY(VisibleAnywhere, Category = "Melee|Model")
	TObjectPtr<UStaticMeshComponent> ModelComp;

	/** True when the imported model is in use instead of the shapes. */
	bool bUsingModel = false;

	// ---------- Audio ----------
	UPROPERTY(EditAnywhere, Category = "Melee|Audio")
	TArray<TSoftObjectPtr<USoundBase>> WhooshSounds;

	UPROPERTY(EditAnywhere, Category = "Melee|Audio")
	TArray<TSoftObjectPtr<USoundBase>> FleshHitSounds;

	UPROPERTY(EditAnywhere, Category = "Melee|Audio")
	TArray<TSoftObjectPtr<USoundBase>> HardHitSounds;

	/** Hand speed relative to the camera (cm/s) that counts as a swing worth a whoosh. */
	UPROPERTY(EditAnywhere, Category = "Melee|Audio")
	float WhooshSpeed = 450.f;

	/** Below this into-surface speed a contact is silent (resting against a wall, etc). */
	UPROPERTY(EditAnywhere, Category = "Melee|Audio")
	float MinImpactSoundSpeed = 150.f;

	UPROPERTY(EditAnywhere, Category = "Melee|Audio")
	float SoundVolume = 1.f;

	// ---------- Components ----------
	UPROPERTY(VisibleAnywhere, Category = "Melee")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Melee")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Move these in the BP to sit at the start and end of the cutting surface. */
	UPROPERTY(VisibleAnywhere, Category = "Melee")
	TObjectPtr<USceneComponent> BladeBase;

	UPROPERTY(VisibleAnywhere, Category = "Melee")
	TObjectPtr<USceneComponent> BladeTip;

	// ---------- Feel ----------
	/** Where the main hand is held for steering (RMB; plus GuardPose), camera space (X fwd, Y right, Z up), cm. The
	 *  carried pose and the swings are FMeleeMoves (MeleeWeapon.cpp). */
	UPROPERTY(EditAnywhere, Category = "Melee|Feel")
	FVector RestOffset = FVector(41.f, 14.f, -20.f);

	/** Added to RestOffset while guarding — brings the weapon up and towards centre. */
	UPROPERTY(EditAnywhere, Category = "Melee|Feel")
	FVector GuardPose = FVector(0.f, -5.f, 8.f);

	/** Rough shoulder position, camera space. The blade leans away from it like a pendulum. */
	UPROPERTY(EditAnywhere, Category = "Melee|Feel")
	FVector ShoulderOffset = FVector(-10.f, 20.f, -25.f);

	/** THE knob. Knife ~0.5, sword ~1.5, sledgehammer ~5. Heavier = laggier, slower, hits harder. */
	UPROPERTY(EditAnywhere, Category = "Melee|Feel", meta = (ClampMin = 0.1))
	float MassKg = 1.5f;

	/** How hard the arm pulls the grip towards its target. */
	UPROPERTY(EditAnywhere, Category = "Melee|Feel", meta = (ClampMin = 1))
	float Stiffness = 900.f;

	/** 1 = no overshoot, <1 = follow-through wobble. */
	UPROPERTY(EditAnywhere, Category = "Melee|Feel", meta = (ClampMin = 0.05, ClampMax = 2))
	float DampingRatio = 0.55f;

	/** How much the blade tilts up from the shoulder->hand line. */
	UPROPERTY(EditAnywhere, Category = "Melee|Feel")
	float BladeUpBias = 0.8f;

	/** At this hand speed (cm/s) the edge fully turns to face the swing direction. */
	UPROPERTY(EditAnywhere, Category = "Melee|Feel", meta = (ClampMin = 1))
	float EdgeAlignSpeed = 600.f;

	UPROPERTY(EditAnywhere, Category = "Melee|Feel")
	float RotationSharpness = 18.f;

	/** Share of the arm strength left when a two-handed weapon is swung with one hand. */
	UPROPERTY(EditAnywhere, Category = "Melee|Feel", meta = (ClampMin = 0.2, ClampMax = 1))
	float OneHandedStrength = 0.6f;

	// ---------- Swings ----------
	/** Seconds: cocking it back, the blow itself, and getting back to where another one can start. */
	UPROPERTY(EditAnywhere, Category = "Melee|Swing")
	float WindSeconds = 0.20f;
	UPROPERTY(EditAnywhere, Category = "Melee|Swing")
	float StrikeSeconds = 0.15f;
	UPROPERTY(EditAnywhere, Category = "Melee|Swing")
	float RecoverSeconds = 0.42f;
	/** Holding the button this long past the wind-up makes it a heavy one; after MaxHoldSeconds the arms let go by themselves. */
	UPROPERTY(EditAnywhere, Category = "Melee|Swing")
	float HeavyHoldSeconds = 0.12f;
	UPROPERTY(EditAnywhere, Category = "Melee|Swing")
	float MaxHoldSeconds = 1.4f;
	/** A heavy blow has the back and legs behind it: damage x this on top of what its extra speed does. */
	UPROPERTY(EditAnywhere, Category = "Melee|Swing")
	float HeavyDamage = 1.6f;
	/** Click swings are far faster than the mouse can steer the weapon: damage x this keeps the two comparable. */
	UPROPERTY(EditAnywhere, Category = "Melee|Swing")
	float SwingDamage = 0.47f;
	UPROPERTY(EditAnywhere, Category = "Melee|Swing")
	FVector2D SwingStamina = FVector2D(4.f, 11.f);   // normal, heavy

	/** Fraction of mouse that still turns the camera while guarding. */
	UPROPERTY(EditAnywhere, Category = "Melee|Feel", meta = (ClampMin = 0, ClampMax = 1))
	float LookScaleWhileGuarding = 0.2f;

	/** cm of hand travel per unit of look input while guarding (tuned for legacy MouseX/MouseY axes). */
	UPROPERTY(EditAnywhere, Category = "Melee|Feel")
	float SwingSensitivity = 4.f;

	UPROPERTY(EditAnywhere, Category = "Melee|Feel")
	bool bInvertSwingY = false;

	/** Max distance (cm) the mouse can push the hand away from the guard pose. */
	UPROPERTY(EditAnywhere, Category = "Melee|Feel")
	float ControlRadius = 30.f;

	/** kg*cm/s added along the camera's forward on Thrust(). */
	UPROPERTY(EditAnywhere, Category = "Melee|Feel")
	float ThrustImpulse = 1500.f;

	UPROPERTY(EditAnywhere, Category = "Melee|Feel", meta = (ClampMin = 1, ClampMax = 16))
	int32 SubSteps = 4;

	/** If the camera jumps further than this in one frame (teleport/respawn), snap instead of whipping. */
	UPROPERTY(EditAnywhere, Category = "Melee|Feel")
	float TeleportSnapDistance = 300.f;

	// ---------- Combat ----------
	/** Speed INTO the surface (cm/s) needed to do any damage. Stops idle sway from hurting things. */
	UPROPERTY(EditAnywhere, Category = "Melee|Combat")
	float MinDamageSpeed = 250.f;

	/** Damage per (kg * cm/s) above MinDamageSpeed. */
	UPROPERTY(EditAnywhere, Category = "Melee|Combat")
	float DamagePerMomentum = 0.03f;

	/** Multiplier on the impulse given to physics bodies / ragdolls. */
	UPROPERTY(EditAnywhere, Category = "Melee|Combat")
	float ImpulseScale = 5.f;

	UPROPERTY(EditAnywhere, Category = "Melee|Combat")
	float TraceRadius = 3.f;

	UPROPERTY(EditAnywhere, Category = "Melee|Combat", meta = (ClampMin = 2, ClampMax = 12))
	int32 BladeSamples = 4;

	/** How far to either side of the edge flesh still counts (cm): the whole length of it is swept, not just some points on it. */
	UPROPERTY(EditAnywhere, Category = "Melee|Combat")
	float FleshRadius = 3.5f;

	/** You look at where you want to hit and your arms know the rest: a swing is steered through what's under the crosshair, by at most this
	 *  far (cm) from where it would have gone. 0: only where you swing it. */
	UPROPERTY(EditAnywhere, Category = "Melee|Swing")
	float SwingSteer = 30.f;
	/** ...if it's within this far of your eyes (cm). */
	UPROPERTY(EditAnywhere, Category = "Melee|Swing")
	float SwingReach = 230.f;

	/** Object types the blade can hit (same idea as ABullet). The default Pawn profile
	 *  ignores the Visibility channel, so an object-type sweep is what actually hits enemies. */
	UPROPERTY(EditAnywhere, Category = "Melee|Combat")
	TArray<TEnumAsByte<EObjectTypeQuery>> HitObjectTypes;

	/** How much a wall/prop bounces the blade back. */
	UPROPERTY(EditAnywhere, Category = "Melee|Combat", meta = (ClampMin = 0, ClampMax = 1))
	float HardSurfaceRestitution = 0.35f;

	/** Fraction of velocity kept after biting into flesh (low = it drags/sticks). */
	UPROPERTY(EditAnywhere, Category = "Melee|Combat", meta = (ClampMin = 0, ClampMax = 1))
	float FleshVelocityKeep = 0.25f;

	/** Once the tip slows below this, a new swing starts and actors can be hit again. */
	UPROPERTY(EditAnywhere, Category = "Melee|Combat")
	float SwingResetSpeed = 120.f;

	UPROPERTY(EditAnywhere, Category = "Melee|Debug")
	bool bDrawDebug = false;

protected:
	TWeakObjectPtr<UCameraComponent> Camera;

	FVector HandPos = FVector::ZeroVector;      // the MAIN HAND on the handle (the actor's root is the butt end)
	FVector HandVel = FVector::ZeroVector;
	FQuat HandRot = FQuat::Identity;
	FVector HandSpin = FVector::ZeroVector;     // how fast the weapon is turning (world, rad/s): it has inertia too

	/** Where the root (butt of the handle) is when the main hand is here. */
	FVector RootFor(const FVector& Hand, const FQuat& Rot) const { return Hand - Rot.GetAxisX() * MainHandOffset; }

	// ---- swinging
	enum class ESwing : uint8 { None, Draw, Wind, Held, Strike, Follow };
	ESwing Phase = ESwing::None;
	int32 SwingIndex = 1;                       // the last one: the next click goes the other way
	float PhaseTime = 0.f;
	float SinceSwing = 10.f;                    // seconds since the last one ended
	float HoldTime = 0.f;
	float Fatigue = 1.f;                        // tired arms swing slower
	float DragLeft = 0.f;                       // still pulling through whatever it bit into
	float SprintAlpha = 0.f;
	float TuckAlpha = 0.f;                      // how far it's drawn in from a wall (0..1)
	bool bAttackHeld = false, bQueued = false, bHeavy = false, bWhooshed = false;
	FVector2D Flick = FVector2D::ZeroVector;    // which way the mouse has just been moving
	FVector PrevLocalPos = FVector::ZeroVector; // last sub-step's target, camera space: the hands are fed its speed
	FQuat PrevLocalRot = FQuat::Identity;
	bool bHasPrevLocal = false;
	bool bWasHidden = true;

	/** What the hands are asked to do this sub-step (world space), and how hard they try. */
	struct FDrive
	{
		FVector Pos = FVector::ZeroVector, Vel = FVector::ZeroVector;
		FQuat Rot = FQuat::Identity;
		FVector Spin = FVector::ZeroVector;
		float PosRate = 20.f, PosDamp = 0.8f, RotRate = 14.f, RotDamp = 0.75f;   // spring rates in rad/s
	};
	virtual void Drive(const FTransform& CamXf, float H, const FVector& Target, const FVector& RelVel, FDrive& Out);
	void StartSwing();
	void EnterPhase(ESwing To);
	int32 PickSwing() const;
	// what this swing is meant for: a place on somebody's body, and it goes where that goes
	TWeakObjectPtr<USceneComponent> AimOn;
	FName AimBone;
	FVector AimLocal = FVector::ZeroVector;
	FName LastHitOn;
	int32 AimSide = 0;                          // 1: it's on their side that's on your right, -1 on your left
	/** How far to move the swing (camera space) for the edge to go through it. */
	FVector Steer = FVector::ZeroVector;
	void TakeAim();
	bool GetAim(FVector& OutWorld) const;
	/** Follows the target; out: how much too far away it still is (cm). */
	float SteerSwing(const FTransform& CamXf);
	/** The flesh the edge has gone through in this step. */
	bool SweepFlesh(const FVector& A0, const FVector& B0, const FVector& A1, const FVector& B1, const struct FCollisionQueryParams& Params, float StepDt);
	const FMeleeMoves& Moves() const;
	/** Carried, right now: at rest, running, or drawn in from a wall. */
	FMeleeKey CarryKey() const;
	/** 0..1: how much of the carried weapon wouldn't fit in front of you. */
	float WallAhead(const FTransform& CamXf) const;
	AMyFPSPawn* GetPawnOwner() const;
	/** Whether the blade is live: in a blow or while you steer it. Not while cocking it back, bringing it home or just
	 *  carrying it (that keeps clear of walls by itself: WallAhead). */
	bool CanTouch() const
	{
		return Phase == ESwing::Strike || Phase == ESwing::Follow || (Phase == ESwing::None && (bGuarding || IsUnarmed()));
	}
	FVector2D GuardOffset = FVector2D::ZeroVector; // (camera Y, camera Z)
	FVector LastCameraPos = FVector::ZeroVector;

	FVector LocalBase = FVector::ZeroVector;
	FVector LocalTip = FVector(90.f, 0.f, 0.f);

	bool bGuarding = false;
	float GuardedAt = -100.f;
	float TipSpeed = 0.f;
	bool bOffhandBusy = false;
	TWeakObjectPtr<AActor> HeldActor;
	FVector HandVelRel = FVector::ZeroVector;

	TArray<FVector> PrevBladePoints;
	TSet<TWeakObjectPtr<AActor>> HitThisSwing;

	// engine shapes, grabbed once in the constructor for AddPart()
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CubeShape;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CylinderShape;

	bool bWasFastLastFrame = false;
	float LastWhooshTime = -10.f;
	float LastImpactSoundTime = -10.f;

	/** One frame of spring-damper motion + blade sweeps for the hand state in HandPos/HandVel/HandRot/
	 *  PrevBladePoints (subclasses with a second hand swap their own state in and call this too). */
	void SimulateHand(const FTransform& CamXf, const FVector& CamVel, float Dt, const FVector& Target);

	virtual FVector ComputeTargetWorld(const FTransform& CamXf) const;
	virtual FQuat ComputeTargetRotation(const FTransform& CamXf, const FVector& Hand, const FVector& RelVel) const;

	void PlayRandom(const TArray<TSoftObjectPtr<USoundBase>>& Sounds, const FVector& Where, float Volume, float Pitch);

private:
	void ApplyLook();
	void ApplyModel();

	void CacheBladeLocals();
protected:
	virtual void SnapToTarget(const FTransform& CamXf);
	void GatherBladePoints(const FVector& Pos, const FQuat& Rot, TArray<FVector>& Out) const;
	bool SweepBlade(const TArray<FVector>& From, const TArray<FVector>& To, float StepDt);
	void HandleHit(const FHitResult& Hit, const FVector& PointVel);
	/** Damage x this for what's being done right now. */
	virtual float HitScale() const;
	/** Hit something that doesn't give. */
	virtual void OnHardHit();
};
