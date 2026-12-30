// GrappleComponent.h
// Your free (left) hand: reach out, take hold of an enemy by the throat / head / collar / arm / leg, hold it
// as a living ragdoll, swing it into things, throw it. Works with the gun, a melee weapon or bare fists in
// the other hand. Docs/GRAPPLE.md.
//
// The hand is a mass on a muscle: a spring pulls it towards where you want it, but never harder than a real
// arm can pull (grip strength in newtons), and it carries the mass of whatever it is holding. The enemy hangs
// off it by a physics joint at the exact spot you grabbed. So nothing here is an animation - how fast you can
// slam something depends on how heavy and how limp it is, and how tired you are.
//
// V or middle mouse (hold) = reach and grab, let go = drop it, or throw it if it's moving.
// While holding: right mouse + move = swing it, left mouse while swinging = slam, left mouse = hit it.
// Holding an arm or a leg with nothing in the other hand: hold left mouse to pull it off (AHLimbs.h). It stays in your
// hand; let go to throw it, and whatever hears it land goes to look. Limbs on the floor can be picked up the same way.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AEnemy.h"
#include "GrappleComponent.generated.h"

class AAHLeftover;
class AAHTornLimb;
class AMyFPSPawn;
class UCameraComponent;
class UPhysicsHandleComponent;

/** What the arms need to draw the hand (world space). */
struct FAHGrabHand
{
	FVector Centre = FVector::ZeroVector;      // middle of what's being held
	FVector PalmDir = FVector::ForwardVector;  // out of the palm
	FVector HandDir = FVector::UpVector;       // wrist -> knuckles
	FVector LimbAxis = FVector::UpVector;      // cylinder grip only
	float Radius = 5.f;
	float Curl = 0.3f;
	bool bThroat = false;                      // LimbAxis = up the neck, PalmDir = the way the palm faces
	bool bCylinder = false;                    // wrap a limb instead of clamping a throat / head / collar
};

UCLASS(ClassGroup = (Combat))
class MYPROJECT5_API UGrappleComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGrappleComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "Grapple")
	void PressGrab();
	UFUNCTION(BlueprintCallable, Category = "Grapple")
	void ReleaseGrab();
	UFUNCTION(BlueprintCallable, Category = "Grapple")
	void SetSteering(bool bOn);
	UFUNCTION(BlueprintCallable, Category = "Grapple")
	void Slam();
	/** Both hands on an arm or a leg, and pull. False if that isn't what's in your hand (or the other one is full). */
	UFUNCTION(BlueprintCallable, Category = "Grapple")
	bool PressPull();
	UFUNCTION(BlueprintCallable, Category = "Grapple")
	void ReleasePull() { bPulling = false; }
	/** 0..1: how nearly it's off. */
	float GetTorn01() const { return Torn; }
	/** Carrying an arm or a leg about. */
	bool IsCarrying() const { return Phase == EPhase::Carrying; }
	/** That hand has something in it. */
	bool IsBusy() const { return IsHolding() || IsCarrying(); }
	AAHTornLimb* GetCarried() const { return Carried.Get(); }
	/** The one that has you by the throat, if there is one. */
	static AAHLeftover* OnThroat(const UWorld* World);
	/** The door in front of you, if what you're carrying would hold it shut. */
	class AAHDoor* GetDoorToJam() const;
	/** Gives you this to carry. False if there's no hand for it. */
	bool Take(AAHTornLimb* Limb);
	/** Meat is meat. */
	bool CanBite() const;
	UFUNCTION(BlueprintCallable, Category = "Grapple")
	void Bite();

	/** Drops whatever it has without throwing it (death, being grabbed yourself, level change). */
	void LetGo();

	/** Mouse goes through here first while holding: a held body slows your turn, steering swings it instead. */
	FVector2D FilterLook(const FVector2D& Raw);

	UFUNCTION(BlueprintPure, Category = "Grapple")
	bool IsHolding() const { return Phase == EPhase::Holding; }
	bool IsReaching() const { return Phase == EPhase::Reaching; }
	/** You were already reaching for that one, and here comes its arm. True: you've got it. */
	bool Catch(AEnemy* Coming);
	bool IsSteering() const { return bSteering && IsHolding(); }
	AEnemy* GetHeld() const { return Held.Get(); }

	/** Walking speed multiplier while dragging something about. */
	float GetMoveScale() const;

	/** Where the hand is and how it's holding. False when the arm isn't busy. */
	bool GetHand(FAHGrabHand& Out) const;

	/** HUD line, empty when there's nothing to say. */
	FString GetPrompt() const;
	/** 1 = solid grip, 0 = it's about to get loose. */
	float GetGrip01() const { return 1.f - FMath::Clamp(Escape, 0.f, 1.f); }

	/** AEnemy: the body you're holding (or just threw) hit something hard. */
	void OnBodySlammed(AEnemy* Enemy, const FHitResult& Hit, float Speed, EAHHitZone Zone);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---- Strength (real numbers, then what the experiment did to him) ----
	/** Mean maximal one-hand grip of a healthy young man: 541 N (1,654 men measured, Leyk et al.). */
	UPROPERTY(EditAnywhere, Category = "Grapple|Strength")
	float HumanGripNewtons = 541.f;

	/** How much stronger than a person he is. 1 = ordinary human: he can hold on, but not throw anyone about. */
	UPROPERTY(EditAnywhere, Category = "Grapple|Strength", meta = (ClampMin = 0.5, ClampMax = 5))
	float ExperimentStrength = 1.8f;

	/** Legs and hips behind the arm during a slam. */
	UPROPERTY(EditAnywhere, Category = "Grapple|Strength")
	float SlamPower = 1.7f;

	UPROPERTY(EditAnywhere, Category = "Grapple|Strength")
	float SlamSeconds = 0.36f;

	/** How far down your head goes to follow a slam into the floor (degrees). */
	UPROPERTY(EditAnywhere, Category="Grapple|Slam")
	float WatchPitch = -42.f;

	/** ...and how far you bend down with it (cm). */
	UPROPERTY(EditAnywhere, Category="Grapple|Slam")
	float SlamStoopCm = 45.f;

	/** Hand + forearm (kg): 2.5% of 80 kg, plus the upper arm that has to move with it. */
	UPROPERTY(EditAnywhere, Category = "Grapple|Strength")
	float ArmMassKg = 4.f;

	/** Share of the body's mass the hand has to move when it's fighting (its legs work against you but
	 *  carry it too) and when it's limp. */
	UPROPERTY(EditAnywhere, Category = "Grapple|Strength")
	float LoadShareAwake = 0.3f;

	UPROPERTY(EditAnywhere, Category = "Grapple|Strength")
	float LoadShareLimp = 0.55f;

	/** Hand spring (Hz) and damping. */
	UPROPERTY(EditAnywhere, Category = "Grapple|Strength")
	float HoldHz = 1.7f;

	UPROPERTY(EditAnywhere, Category = "Grapple|Strength")
	float HoldDamping = 0.75f;

	// ---- Reach ----
	/** Shoulder (camera space) and how far from it the palm gets, plus how far you step in to get there. */
	UPROPERTY(EditAnywhere, Category = "Grapple|Reach")
	FVector Shoulder = FVector(-6.f, -19.f, -22.f);

	UPROPERTY(EditAnywhere, Category = "Grapple|Reach")
	float ArmReach = 62.f;
	/** ...with the arm you've got now (AHArmForm.h). */
	float Reach() const;

	UPROPERTY(EditAnywhere, Category = "Grapple|Reach")
	float StepIn = 100.f;

	/** Down on the floor you can bend down for it. */
	UPROPERTY(EditAnywhere, Category = "Grapple|Reach")
	float FloorReach = 185.f;

	/** Cone (degrees off the middle of the view) it looks for something to grab in. */
	UPROPERTY(EditAnywhere, Category = "Grapple|Reach")
	float AimCone = 26.f;

	UPROPERTY(EditAnywhere, Category = "Grapple|Reach")
	float ReachSeconds = 0.24f;

	// ---- Holding ----
	/** Seconds a healthy enemy takes to fight its way out of each grip, at full stamina. */
	UPROPERTY(EditAnywhere, Category = "Grapple|Hold")
	float NeckHoldSeconds = 10.f;

	UPROPERTY(EditAnywhere, Category = "Grapple|Hold")
	float HeadHoldSeconds = 7.f;

	UPROPERTY(EditAnywhere, Category = "Grapple|Hold")
	float LimbHoldSeconds = 5.5f;

	UPROPERTY(EditAnywhere, Category = "Grapple|Hold")
	float TorsoHoldSeconds = 5.f;

	UPROPERTY(EditAnywhere, Category = "Grapple|Hold")
	float StaminaPerSecond = 6.f;

	UPROPERTY(EditAnywhere, Category = "Grapple|Hold")
	float SlamStamina = 9.f;

	/** cm of hand travel per unit of mouse while steering, and how far it can go. */
	UPROPERTY(EditAnywhere, Category = "Grapple|Hold")
	float SteerSensitivity = 4.5f;

	UPROPERTY(EditAnywhere, Category = "Grapple|Hold")
	float SteerRadius = 55.f;

	/** Seconds of squeezing before the bones go, and how long you can hold one of those without. */
	UPROPERTY(EditAnywhere, Category = "Grapple|Tear")
	float CrushSeconds = 1.05f;
	UPROPERTY(EditAnywhere, Category = "Grapple|Tear")
	float SlipSeconds = 5.f;

	/** Seconds of pulling to take an arm / a leg off something that still wants it. Broken or dead: about half. */
	UPROPERTY(EditAnywhere, Category = "Grapple|Tear")
	float TearArmSeconds = 1.7f;
	UPROPERTY(EditAnywhere, Category = "Grapple|Tear")
	float TearLegSeconds = 2.6f;
	UPROPERTY(EditAnywhere, Category = "Grapple|Tear")
	float TearStaminaPerSecond = 13.f;

	/** How hard you throw an arm (cm/s). */
	UPROPERTY(EditAnywhere, Category = "Grapple|Tear")
	float LimbThrowSpeed = 820.f;

	/** Let go faster than this (cm/s, relative to you) and it's a throw. */
	UPROPERTY(EditAnywhere, Category = "Grapple|Hold")
	float ThrowSpeed = 170.f;

private:
	enum class EPhase : uint8 { Idle, Reaching, Holding, Carrying };
	/** Somebody whole: after three of them he isn't told how any more. */
	int32 TimesGrabbed = 0;
	EPhase Phase = EPhase::Idle;

	struct FGrab
	{
		TWeakObjectPtr<AEnemy> Enemy;
		TWeakObjectPtr<AAHTornLimb> Limb;  // ...or a limb on the floor
		TWeakObjectPtr<AAHLeftover> Crawler;   // ...or one that isn't dead
		EAHHitZone Zone = EAHHitZone::None;
		FName Bone;        // where the hand goes
		FName Next;        // the bone after it (limb direction, or the head above a neck)
		float Along = 0.f; // 0..1 from Bone to Next
	};

	AMyFPSPawn* GetPawn() const;
	UCameraComponent* GetCamera() const;
	FVector GrabPoint(const FGrab& G) const;
	bool FindGrab(FGrab& Out) const;
	void Latch();
	void EndHold(bool bThrow, bool bBrokeFree);
	void TickHolding(float Dt);
	void SetHandsBusy(bool bBusy);
	bool CanPull() const;
	void TickPull(float Dt);
	void Carry(AAHTornLimb* Limb);
	void TickCarrying(float Dt);
	void Drop(bool bThrow);
	FVector HoldOffset() const;
	float PullNewtons() const;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicsHandleComponent> Handle;

	FGrab Grab;
	TWeakObjectPtr<AEnemy> Held;
	mutable FGrab Candidate;             // what V would take hold of right now (HUD)
	float CandidateTimer = 0.f;
	FName HeldBody;                      // physics body the joint is on
	FVector HeldLocal = FVector::ZeroVector;   // the grabbed spot in that body's space

	FVector HandPos = FVector::ZeroVector;     // world
	FVector HandVel = FVector::ZeroVector;
	FVector LastCam = FVector::ZeroVector;
	FVector CamVel = FVector::ZeroVector;
	FVector2D Steer = FVector2D::ZeroVector;
	bool bSteering = false;
	bool bButton = false;
	bool bFromBehind = false;

	TWeakObjectPtr<AAHTornLimb> Carried;
	TWeakObjectPtr<AAHLeftover> Fist;	// a live one, in your hand
	float Squeeze = 0.f, FistTime = 0.f, CarryTime = 0.f;		// (seconds since it left the floor)
	void TickFist(float Dt);
	bool bPulling = false;
	float Torn = 0.f;
	float NextStrain = 0.f;
	int32 TearStage = 0;

	float ReachTime = 0.f;
	float Escape = 0.f;
	float WatchUntil = -1.f;
	float SlamUntil = -1.f;
	FVector SlamDir = FVector::ZeroVector;     // world
	float StuckTime = 0.f;
	float NextPull = 0.f;
	float NextClaw = 0.f;
	float LastSlamFx = -10.f;
	float Cooldown = 0.f;
};
