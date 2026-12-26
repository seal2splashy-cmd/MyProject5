// MeleeWeaponTypes.h
// The starter melee set. Each weapon is just data on top of AMeleeWeapon: a look built
// from engine shapes, where the hitbox runs, and the physics numbers that give it its feel.
// Grip at the origin, weapon along +X, striking edge towards +Z.
//
//   Pipe     1.8 kg  - all-rounder
//   Crowbar  1.4 kg  - quick, hooked tip
//   Machete  0.9 kg  - fast and sharp, bites deep, weak against walls
//   Fire axe 2.8 kg  - slow, laggy, devastating
//   Fists           - bare hands: boxer's guard, alternating jab / cross that corkscrews over

#pragma once

#include "CoreMinimal.h"
#include "MeleeWeapon.h"
#include "MeleeWeaponTypes.generated.h"

UCLASS()
class MYPROJECT5_API AMeleePipe : public AMeleeWeapon
{
	GENERATED_BODY()
public:
	AMeleePipe();
};

UCLASS()
class MYPROJECT5_API AMeleeCrowbar : public AMeleeWeapon
{
	GENERATED_BODY()
public:
	AMeleeCrowbar();
};

UCLASS()
class MYPROJECT5_API AMeleeMachete : public AMeleeWeapon
{
	GENERATED_BODY()
public:
	AMeleeMachete();
};

UCLASS()
class MYPROJECT5_API AMeleeFireAxe : public AMeleeWeapon
{
	GENERATED_BODY()
public:
	AMeleeFireAxe();
};

/**
 * Bare fists. Two physics hands instead of one: the actor (and the base class's hand state) is the
 * RIGHT fist, the left fist is simulated with the same spring-damper + sweeps by swapping its state in.
 * LMB alternates a left jab and a right cross; each fist rotates from a vertical guard fist to an almost
 * palm-down punch as it extends (the "corkscrew"). Hits land on the index/middle knuckles.
 * Hold RMB to raise a tighter guard and steer the right fist with the mouse, like the other weapons.
 */
UCLASS()
class MYPROJECT5_API AMeleeFists : public AMeleeWeapon
{
	GENERATED_BODY()
public:
	AMeleeFists();

	virtual void Tick(float DeltaSeconds) override;
	virtual void PressAttack() override;
	virtual bool GetHandGrip(bool bRightHand, FVector& OutPos, FVector& OutAxis) const override;
	virtual float GetGripRadius() const override { return FistRadiusCm; }
	virtual bool IsUnarmed() const override { return true; }
	virtual float GetElbowLift(bool bRightHand) const override { return ElbowLift[bRightHand ? 0 : 1]; }

protected:
	virtual FVector ComputeTargetWorld(const FTransform& CamXf) const override;
	virtual FQuat ComputeTargetRotation(const FTransform& CamXf, const FVector& Hand, const FVector& RelVel) const override;
	virtual void SnapToTarget(const FTransform& CamXf) override;
	virtual void Drive(const FTransform& CamXf, float H, const FVector& Target, const FVector& RelVel, FDrive& Out) override;
	virtual float HitScale() const override;
	virtual void OnHardHit() override;

	/** Left fist's guard position, camera space (the right one is RestOffset). */
	UPROPERTY(EditAnywhere, Category = "Melee|Fists")
	FVector LeftRestOffset = FVector(39.f, -9.f, -12.f);

	/** Right fist pinky->index direction in guard (camera space): thumb side up, tilted in. Mirrored for the left. */
	UPROPERTY(EditAnywhere, Category = "Melee|Fists")
	FVector RightAxisGuard = FVector(-0.55f, -0.40f, 0.70f);

	/** ...and at full extension: turned almost palm-down. */
	UPROPERTY(EditAnywhere, Category = "Melee|Fists")
	FVector RightAxisPunch = FVector(0.1f, -0.95f, 0.28f);

	/** How far (cm) past the guard the fist is when it has fully turned over (steering it with RMB). */
	UPROPERTY(EditAnywhere, Category = "Melee|Fists")
	float PunchTurnCm = 28.f;

	/** "Handle" the fingers close round: ~0 = a tight fist (fingertips into the palm). */
	UPROPERTY(EditAnywhere, Category = "Melee|Fists", meta = (ClampMin = 0.1, ClampMax = 2))
	float FistRadiusCm = 0.6f;

	/** Seconds: the shoulder loads, the fist goes out, stays for a moment, comes home. (A real jab is out and back in 0.3-0.4.) */
	UPROPERTY(EditAnywhere, Category = "Melee|Fists")
	float LoadSeconds = 0.055f;
	UPROPERTY(EditAnywhere, Category = "Melee|Fists")
	float ExtendSeconds = 0.085f;
	UPROPERTY(EditAnywhere, Category = "Melee|Fists")
	float LandSeconds = 0.03f;
	UPROPERTY(EditAnywhere, Category = "Melee|Fists")
	float ReturnSeconds = 0.20f;

	/** Damage: jab, cross, hook, uppercut (x HeavyDamage when it was held back first). */
	UPROPERTY(EditAnywhere, Category = "Melee|Fists")
	FVector4 PunchDamage = FVector4(0.7, 1.0, 1.25, 1.35);

private:
	enum class EPunch : uint8 { Straight, Hook, Uppercut };
	struct FPunch
	{
		EPunch Kind = EPunch::Straight;
		float Time = -1.f;                          // < 0: this hand is guarding
		float Held = 0.f;                           // held back, loading it up
		float Tired = 1.f;
		bool bOut = false;                          // on its way out (or landing)
		FVector PrevPos = FVector::ZeroVector;
		bool bHasPrev = false;
	};
	FPunch Punches[2];                              // right, left
	float ElbowLift[2] = { 0.f, 0.f };
	float Cover[2] = { 0.f, 0.f };                  // this hand pulled in to the cheek while the other one's out (0..1)
	int32 LastHand = 0;
	bool CanPunch() const;
	void StartPunch();
	FVector PunchAxis(EPunch Kind, bool bLeft, float Turn) const;

	// Left fist state, swapped into the base's HandPos/HandVel/... while it is simulated
	FVector LPos = FVector::ZeroVector;
	FVector LVel = FVector::ZeroVector;
	FQuat LRot = FQuat::Identity;
	FVector LSpin = FVector::ZeroVector;
	TArray<FVector> LPrev;
	TSet<TWeakObjectPtr<AActor>> LHits;
	FVector LBase = FVector::ZeroVector;
	FVector LTip = FVector::ZeroVector;
	FVector LeftLastCam = FVector::ZeroVector;
	bool bSimLeft = false;
	bool bLeftFast = false;
	bool bNextLeft = true;

	void SwapLeft();
	FVector AxisFor(bool bLeft, const FTransform& CamXf, const FVector& Hand) const;
};
