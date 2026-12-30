// AHArmsSkin.h
// The skin you actually see on the first-person arms.
//
// UOperatorArmsComponent works out where every bone goes, but it is a poseable mesh, and a poseable mesh never runs
// the body's own post-process animation blueprint. On a MetaHuman that blueprint (ABP_Body_PostProcess -> RigLogic)
// is what makes flesh behave: the biceps bunches as the elbow folds, the wrist and palm crease, knuckles rise,
// the forearm's skin winds round it instead of shearing. So the arms component now only solves (it isn't drawn) and
// hands its pose to this component: the same body as a normal skeletal mesh, with those correctives running on top.
//
// Everything happens inside the arms' own tick, in order, on the game thread: solve -> copy -> correctives -> girth.
// Nothing here is a frame late, so the hands can't slide on the gun.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "AHArmsSkin.generated.h"

/** Plays whatever pose its UAHArmsSkinComponent (or UAHLimbMeshComponent) was last given. */
UCLASS(Transient, NotBlueprintable)
class MYPROJECT5_API UAHPoseCopyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};

UCLASS(ClassGroup = (Rendering))
class MYPROJECT5_API UAHArmsSkinComponent : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	UAHArmsSkinComponent();

	/** True once the body's own post-process blueprint (the correctives) is up and running. */
	bool HasCorrectives() const;

	/** Thickness of a bone's flesh this frame (1 = as modelled): scales it across, never along. */
	void SetGirth(int32 Bone, float Scale);

	/** This frame's pose (one parent-space transform per mesh bone): poses, corrects and updates the mesh right now. */
	void Present(const TArray<FTransform>& LocalPose, float DeltaTime);

	/** How far the correctives moved things this frame (cm, biggest joint): for the log and the test scripts. */
	float GetCorrectiveCm() const { return CorrectiveCm; }

	const TArray<FTransform>& GetWantedPose() const { return WantedPose; }

	/** Muscle is soft: when the arm under it is jerked about (a blow landing, a heel hitting the floor) the belly of it
	 *  lags and wobbles. Most it can move (cm), how fast it wobbles (Hz), how soon it stops (damping ratio). */
	UPROPERTY(EditAnywhere, Category = "Skin|Flesh")
	float WobbleCm = 0.55f;
	UPROPERTY(EditAnywhere, Category = "Skin|Flesh")
	float WobbleHz = 7.f;
	UPROPERTY(EditAnywhere, Category = "Skin|Flesh")
	float WobbleDamping = 0.24f;

	virtual void FinalizeBoneTransform() override;

private:
	struct FGirth
	{
		int32 Bone = INDEX_NONE;
		float Scale = 1.f;
		TArray<int32> Children;      // everything hanging off it, parents first
		FVector Flesh = FVector::ZeroVector, FleshVel = FVector::ZeroVector;   // the muscle's own movement (world, cm)
		FVector LastPos = FVector::ZeroVector, LastVel = FVector::ZeroVector;
		bool bMoving = false;
	};
	TArray<FGirth> Girths;
	TArray<FTransform> WantedPose;
	float PresentDt = 0.f;
	bool bGirthPending = false;      // once per Present: FinalizeBoneTransform also runs when nothing was evaluated
	float CorrectiveCm = 0.f;
};
