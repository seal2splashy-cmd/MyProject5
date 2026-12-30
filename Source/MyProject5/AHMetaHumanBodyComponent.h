// AHMetaHumanBodyComponent.h
// Gives a human enemy (AEnemy / ASmartEnemy) a MetaHuman body when one is assembled: the body skeletal
// mesh goes on the Character's own mesh component (so AI, hit traces and the ragdoll keep working
// unchanged), the face and clothing follow it by leader pose, hair/eyebrows are added as grooms if the
// HairStrands plugin is loaded. Locomotion is engine-only (UGauntAnimInstance's sequence mixer, no
// AnimBP): idle / walk / run picked from the real speed, rate-matched to it, an attack clip when the
// enemy swings. Profiles: Docs/METAHUMAN_CHARACTERS.md. Nothing happens when the MetaHuman isn't in the
// project, or when the enemy already has a mesh (a Blueprint child), unless bReplaceExistingMesh.
// Visual only - no AI state is read except speed, IsDead() and the last attack time.

#pragma once

#include "CoreMinimal.h"
#include "AHMotion.h"
#include "Components/ActorComponent.h"
#include "AHMetaHumanBodyComponent.generated.h"

class AEnemy;
class UAnimSequence;
class UAnimationAsset;
class UGauntAnimInstance;
class UMaterialInterface;
struct FAHManners;
struct FAHSwing;
class USceneComponent;
class USkeletalMesh;
class USkeletalMeshComponent;

UCLASS(ClassGroup = (Rendering), meta = (BlueprintSpawnableComponent))
class MYPROJECT5_API UAHMetaHumanBodyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAHMetaHumanBodyComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Profile in Config/AHMetaHumans.json. "Auto" = RogueOperator on ASmartEnemy, Husk on AEnemy;
	 *  "None" (or empty) = off. */
	UPROPERTY(EditAnywhere, Category = "MetaHuman")
	FString ProfileName = TEXT("Auto");

	/** Somebody else's whole body on the same skeleton (face, clothes and all in one mesh): the profile's clips, nothing else of it (AHResident.h). */
	UPROPERTY(EditAnywhere, Category = "MetaHuman")
	TSoftObjectPtr<USkeletalMesh> OtherBody;

	/** Replace a mesh a Blueprint child already assigned. */
	UPROPERTY(EditAnywhere, Category = "MetaHuman")
	bool bReplaceExistingMesh = false;

	UPROPERTY(EditAnywhere, Category = "MetaHuman")
	bool bShowFace = true;

	UPROPERTY(EditAnywhere, Category = "MetaHuman")
	bool bShowClothing = true;

	/** Hair, eyebrows, eyelashes as grooms (needs the HairStrands plugin, on with MetaHumans). */
	UPROPERTY(EditAnywhere, Category = "MetaHuman")
	bool bShowGrooms = true;

	/** MetaHumans face +Y; a Character faces +X. */
	UPROPERTY(EditAnywhere, Category = "MetaHuman")
	float MeshYaw = -90.f;

	// ---- Locomotion clips. The profile's anims win; these are the UE5 Mannequin clips from the Third
	//      Person template (MetaHuman bodies play them once the skeletons are marked compatible -
	//      Tools/create_operator_metahuman_ue59.py does that). Missing clips: the body stays in its pose.
	UPROPERTY(EditAnywhere, Category = "MetaHuman|Animation")
	TSoftObjectPtr<UAnimationAsset> DefaultIdle;

	UPROPERTY(EditAnywhere, Category = "MetaHuman|Animation")
	TSoftObjectPtr<UAnimationAsset> DefaultWalk;

	UPROPERTY(EditAnywhere, Category = "MetaHuman|Animation")
	TSoftObjectPtr<UAnimationAsset> DefaultRun;

	/** Above this (cm/s) it runs. */
	UPROPERTY(EditAnywhere, Category = "MetaHuman|Animation", meta = (ClampMin = 50))
	float RunSpeedThreshold = 280.f;

	/** Ground speed the walk / run clips were authored at, for rate matching (no foot sliding). */
	UPROPERTY(EditAnywhere, Category = "MetaHuman|Animation", meta = (ClampMin = 20))
	float NominalWalkSpeed = 160.f;

	UPROPERTY(EditAnywhere, Category = "MetaHuman|Animation", meta = (ClampMin = 50))
	float NominalRunSpeed = 400.f;

	/** How long its legs are, against a person's: small feet have to go faster. */
	UPROPERTY(EditAnywhere, Category = "MetaHuman|Animation", meta = (ClampMin = 0.1))
	float StepScale = 1.f;

	/** Sunk this far into whatever it's standing in (cm). */
	float Drop = 0.f;

	UPROPERTY(EditAnywhere, Category = "MetaHuman|Animation", meta = (ClampMin = 0.05, ClampMax = 0.5))
	float BlendSeconds = 0.18f;

	/** True once the MetaHuman body is on the mesh. */
	bool IsApplied() const { return bApplied; }

	/** The profile's death clip if it fits the body (else null: AEnemy goes straight to ragdoll). */
	UAnimSequence* GetDeathAnim() const { return DeathClip; }

	/** How long getting up off the floor takes (the stand-up clip at the rate it's played). */
	float GetGetUpSeconds() const;

	/** Applies the body now (called from BeginPlay; safe to call again). */
	bool ApplyBody();

	/** How fast it goes when it isn't in a hurry (cm/s), or when it is a bit. 0: it hasn't got a walk of its own. */
	float WalkingSpeed(bool bBrisk) const;
	/** A bad leg's slower than a good one: how fast it's going at this moment of its stride, against its average. */
	float GetPace() const;
	/** Something with its handle at the origin and the rest of it along +X: shuts that hand round it. Lean: how far it tips the way the fingers point (degrees).
	 *  Lies: or exactly there (component space, in the pose it was made in), for a hand that's already shut. */
	class UStaticMeshComponent* PutInHand(class UStaticMesh* What, bool bLeft, float Lean = 20.f, const FTransform* Lies = nullptr);
	/** Feet put down (left, right) and dragged (cm/s), for whoever has to make the noise. False: nobody's counting. */
	bool GetSteps(int32& OutLeft, int32& OutRight, float& OutDragging) const;

protected:
	virtual void BeginPlay() override;

private:
	class UStaticMeshComponent* Hang(class UStaticMesh* What, bool bLeft, const FTransform& OnHand);
	FString ResolveProfileName() const;
	void UpdateLocomotion(float DeltaTime);

	// ---- somebody's moves (AHMoves.h)
	struct FGait
	{
		FAHMove Move;
		/** It's a moment, not a movement. */
		bool bStill = false;
	};
	FGait Find(const TCHAR* Name) const;
	void Learn(USkeletalMesh* Body);
	/** The one that goes with this speed. It doesn't change its mind over nothing. */
	void PlayGait(UGauntAnimInstance* Anim, const AEnemy* Enemy, float Dt);
	void PlayGait(UGauntAnimInstance* Anim, const FGait& It, float Rate, float Blend);
	/** Your eye, the last thing that hit it, which way it's really going: laid over whatever's playing. */
	void Sense(float Dt, USkeletalMeshComponent* Skel, const AEnemy* Enemy, UGauntAnimInstance* Anim);
	const FAHManners* Ways = nullptr;
	FGait Waits, Readies;
	TArray<FGait> Wanders, Hunts;
	int32 Gait = INDEX_NONE;
	bool bGaitHunts = false, bGoing = false;
	/** This one: the other way round, and a bit quicker or slower than the next. */
	bool bFlip = false;
	float Own = 1.f, OwnLeg = 84.f, SmoothPace = 1.f, Hips = 0.f, Backs = 1.f, LookShare = 0.f, BreathAt = 0.f, Weighed = 0.f, Keen = 0.f, WeighedSide = 0.f, WeighedHow = 1.f, Sagged = 0.f, SagSpeed = 0.f, FeltHit = -1000.f;
	float Fists[2] = { 0.f, 0.f };
	int32 SeenBlow = 0;
	float SlidAlong = 0.f, SaidGait = 0.f;
	FVector LookingAt = FVector::ZeroVector;
	/** Four springs: back, head, and an arm each (component space, axis times degrees). */
	FVector Sprung[4], SprungSpeed[4];

	bool bApplied = false;
	/** Somebody else's body: how high its hips are, and how high they are on whoever the clips were made for (cm). */
	float HipsOwn = 0.f, HipsClip = 0.f;
	void StandOnFloor(USkeletalMeshComponent* Skel, const class AEnemy* Enemy);

	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> Followers;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> IdleClip;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> WalkClip;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> RunClip;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AttackClip;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> DeathClip;

	// ambush + reactions (any can be missing)
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> DormantClip;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> DormantLyingClip;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> WakeClip;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> WakeLyingClip;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> HitClip;

	/** Thrashing: what its muscles are trying to do while something has hold of it. */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AgonizeClip;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> AttackClips;

	bool bWasGettingUp = false;
	float GetUpRate() const;

	bool bWasScreaming = false;
	float LastSeenHitTime = -1000.f;
	float HitUntil = -1.f;
	bool bRestartHit = false;
	UAnimSequence* CurrentAttack = nullptr;

	TWeakObjectPtr<USkeletalMeshComponent> BodyMesh;
	float SmoothedSpeed = 0.f;
	bool bMoving = false;
	bool bRunning = false;
	float LastSeenAttackTime = -1000.f;
	float AttackUntil = -1.f;
	bool bRestartAttack = false;
	UAnimSequence* CurrentClip = nullptr;
};
