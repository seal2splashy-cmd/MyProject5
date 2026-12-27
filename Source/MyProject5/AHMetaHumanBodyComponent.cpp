// AHMetaHumanBodyComponent.cpp

#include "AHMetaHumanBodyComponent.h"

#include "AEnemy.h"
#include "AHLimbs.h"
#include "AHMetaHumanSetup.h"
#include "ASmartEnemy.h"
#include "GauntAnimInstance.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimationAsset.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "ReferenceSkeleton.h"

UAHMetaHumanBodyComponent::UAHMetaHumanBodyComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;   // on once a body is applied
	PrimaryComponentTick.TickGroup = TG_PrePhysics;

	DefaultIdle = TSoftObjectPtr<UAnimationAsset>(FSoftObjectPath(
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle")));
	DefaultWalk = TSoftObjectPtr<UAnimationAsset>(FSoftObjectPath(
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd.MF_Unarmed_Walk_Fwd")));
	DefaultRun = TSoftObjectPtr<UAnimationAsset>(FSoftObjectPath(
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jog/MF_Unarmed_Jog_Fwd.MF_Unarmed_Jog_Fwd")));
}

FString UAHMetaHumanBodyComponent::ResolveProfileName() const
{
	if (!ProfileName.Equals(TEXT("Auto"), ESearchCase::IgnoreCase))
	{
		return ProfileName;
	}
	return Cast<ASmartEnemy>(GetOwner()) ? FString(TEXT("RogueOperator")) : FString(TEXT("Husk"));
}

void UAHMetaHumanBodyComponent::BeginPlay()
{
	Super::BeginPlay();
	ApplyBody();
}

bool UAHMetaHumanBodyComponent::ApplyBody()
{
	if (bApplied)
	{
		return true;
	}
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Skel = Character ? Character->GetMesh() : nullptr;
	const UWorld* World = GetWorld();
	if (!Skel || !World || !World->IsGameWorld())
	{
		return false;
	}
	if (Skel->GetSkeletalMeshAsset() && !bReplaceExistingMesh)
	{
		return false;   // a Blueprint child chose its own body
	}

	const FString Wanted = ResolveProfileName();
	FAHMetaHumanProfile Profile;
	if (!AHMetaHuman::FindProfile(Wanted, Profile))
	{
		return false;   // not assembled yet: the enemy keeps whatever it had
	}
	USkeletalMesh* Body = AHMetaHuman::LoadSkeletalMesh(Profile.Body);
	if (!Body)
	{
		return false;
	}

	USkeletalMesh* Other = OtherBody.IsNull() ? nullptr : AHMetaHuman::LoadSkeletalMesh(OtherBody.ToSoftObjectPath());
	const bool bOther = Other && AHMetaHuman::SkeletonsCompatible(Other->GetSkeleton(), Body->GetSkeleton());
	if (bOther)
	{
		const auto HipsOf = [](const USkeletalMesh* Mesh)
		{
			const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
			FTransform At = FTransform::Identity;
			for (int32 i = Ref.FindBoneIndex(TEXT("pelvis")); i != INDEX_NONE; i = Ref.GetParentIndex(i)) At = At * Ref.GetRefBonePose()[i];
			return static_cast<float>(At.GetTranslation().Z);
		};
		HipsClip = HipsOf(Body);
		HipsOwn = HipsOf(Other);
		Body = Other;
	}

	// The same body, prepared to come apart (AHLimbs.h)
	UMaterialInterface* OwnSkin = Body->GetMaterials().Num() > 0 ? Body->GetMaterials()[0].MaterialInterface : nullptr;
	UAHLimbsComponent* Limbs = Character->FindComponentByClass<UAHLimbsComponent>();
	USkeletalMesh* Parts = Limbs && !bOther ? AHLimbs::Parts() : nullptr;
	if (Parts && AHMetaHuman::SkeletonsCompatible(Parts->GetSkeleton(), Body->GetSkeleton()))
	{
		Body = Parts;
	}
	else
	{
		Parts = nullptr;
	}

	// The body goes on the Character's own mesh: capsule, hit traces (CharacterMesh profile set by
	// AEnemy), ragdoll (its physics asset) all keep working. Feet on the capsule bottom.
	Skel->SetSkeletalMeshAsset(Body);
	if (UPhysicsAsset* Phys = Cast<UPhysicsAsset>(AHMetaHuman::LoadIfExists(Profile.PhysicsAsset)))
	{
		Skel->SetPhysicsAsset(Phys);
	}
	const float HalfHeight = Character->GetCapsuleComponent()
		? Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 88.f;
	Skel->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -HalfHeight), FRotator(0.f, MeshYaw, 0.f));
	Skel->SetRelativeScale3D(FVector::OneVector);
	Skel->SetVisibility(true);
	if (Parts)
	{
		Limbs->Use(Skel, OwnSkin);
	}
	Skel->SetCastShadow(true);
	Skel->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	if (UMaterialInterface* Overlay = bOther ? nullptr : AHMetaHuman::LoadMaterial(Profile.OverlayMaterial))
	{
		Skel->SetOverlayMaterial(Overlay);
	}

	AHMetaHuman::FFollowerOptions Options;
	Options.bFace = bShowFace;
	Options.bClothing = bShowClothing;
	Options.bGrooms = bShowGrooms;
	Options.bCastShadow = true;
	TArray<USceneComponent*> Made;
	if (!bOther)
	{
		AHMetaHuman::AddFollowers(Character, Skel, Profile, Options, Made);
	}
	for (USceneComponent* Comp : Made)
	{
		Followers.Add(Comp);
		// blood/grime overlay on the clothes too (not on hair)
		if (USkeletalMeshComponent* FollowerMesh = Cast<USkeletalMeshComponent>(Comp))
		{
			if (UMaterialInterface* Overlay = Skel->GetOverlayMaterial())
			{
				FollowerMesh->SetOverlayMaterial(Overlay);
			}
		}
	}

	// Clips: the profile's first, the Mannequin defaults second; each must fit the body's skeleton
	auto Pick = [Body](const FSoftObjectPath& FromProfile, const TSoftObjectPtr<UAnimationAsset>& Fallback) -> UAnimSequence*
	{
		if (UAnimSequence* Clip = AHMetaHuman::LoadCompatibleSequence(FromProfile, Body))
		{
			return Clip;
		}
		return Fallback.IsNull() ? nullptr : AHMetaHuman::LoadCompatibleSequence(Fallback.ToSoftObjectPath(), Body);
	};
	IdleClip = Pick(Profile.IdleAnim, DefaultIdle);
	WalkClip = Pick(Profile.WalkAnim, DefaultWalk);
	RunClip = Pick(Profile.RunAnim, DefaultRun);
	AttackClip = AHMetaHuman::LoadCompatibleSequence(Profile.AttackAnim, Body);
	DeathClip = AHMetaHuman::LoadCompatibleSequence(Profile.DeathAnim, Body);
	DormantClip = AHMetaHuman::LoadCompatibleSequence(Profile.DormantAnim, Body);
	DormantLyingClip = AHMetaHuman::LoadCompatibleSequence(Profile.DormantLyingAnim, Body);
	WakeClip = AHMetaHuman::LoadCompatibleSequence(Profile.WakeAnim, Body);
	WakeLyingClip = AHMetaHuman::LoadCompatibleSequence(Profile.WakeLyingAnim, Body);
	HitClip = AHMetaHuman::LoadCompatibleSequence(Profile.HitAnim, Body);
	AgonizeClip = AHMetaHuman::LoadCompatibleSequence(Profile.AgonizeAnim, Body);
	AttackClips.Reset();
	for (const FSoftObjectPath* P : { &Profile.AttackAnim, &Profile.Attack2Anim, &Profile.Attack3Anim })
	{
		if (UAnimSequence* A = AHMetaHuman::LoadCompatibleSequence(*P, Body))
		{
			AttackClips.Add(A);
		}
	}
	if (!AttackClip && AttackClips.Num() > 0)
	{
		AttackClip = AttackClips[0];
	}
	// the clips' own ground speeds (the Mixamo zombies shuffle at ~0.35 m/s and run at ~3 m/s)
	if (Profile.WalkCmS > 1.f) NominalWalkSpeed = Profile.WalkCmS;
	if (Profile.RunCmS > 1.f) NominalRunSpeed = Profile.RunCmS;
	if (Profile.RunAboveCmS > 1.f) RunSpeedThreshold = Profile.RunAboveCmS;

	if (IdleClip || WalkClip || RunClip)
	{
		Skel->SetAnimInstanceClass(UGauntAnimInstance::StaticClass());
	}

	BodyMesh = Skel;
	bApplied = true;
	CurrentClip = nullptr;
	SetComponentTickEnabled(true);
	UpdateLocomotion(0.f);

	UE_LOG(LogTemp, Log, TEXT("[AHMetaHuman] %s wears MetaHuman '%s' (%s, %d followers, clips: idle %s walk %s run %s)"),
		*GetNameSafe(GetOwner()), *Wanted, *Body->GetName(), Followers.Num(),
		IdleClip ? TEXT("yes") : TEXT("no"), WalkClip ? TEXT("yes") : TEXT("no"), RunClip ? TEXT("yes") : TEXT("no"));
	return true;
}

void UAHMetaHumanBodyComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateLocomotion(DeltaTime);
}

float UAHMetaHumanBodyComponent::GetUpRate() const
{
	return WakeLyingClip ? FMath::Clamp(WakeLyingClip->GetPlayLength() / 2.4f, 0.65f, 1.5f) : 1.f;
}

float UAHMetaHumanBodyComponent::GetGetUpSeconds() const
{
	return WakeLyingClip ? FMath::Clamp(WakeLyingClip->GetPlayLength() / GetUpRate() - 0.1f, 0.6f, 4.5f) : 1.f;
}

void UAHMetaHumanBodyComponent::StandOnFloor(USkeletalMeshComponent* Skel, const AEnemy* Enemy)
{
	// the clips move the hips by so many centimetres, whoever's they are: somebody taller would get up a foot off the floor
	if (HipsClip < 1.f || !Enemy || !Enemy->GetCapsuleComponent() || (Enemy->GetBodyState() != EAHBodyState::Animated && Enemy->GetBodyState() != EAHBodyState::GettingUp))
	{
		return;
	}
	const float Now = static_cast<float>(Skel->GetSocketTransform(TEXT("pelvis"), RTS_Component).GetTranslation().Z);
	const float Share = FMath::Clamp((Now - HipsOwn + HipsClip) / HipsClip, 0.f, 1.3f);
	FVector At = Skel->GetRelativeLocation();
	At.Z = -Enemy->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() - Drop + (HipsOwn - HipsClip) * (Share - 1.f);
	Skel->SetRelativeLocation(At);
}

void UAHMetaHumanBodyComponent::UpdateLocomotion(float DeltaTime)
{
	USkeletalMeshComponent* Skel = BodyMesh.Get();
	const AEnemy* Enemy = Cast<AEnemy>(GetOwner());
	if (!bApplied || !Skel)
	{
		return;
	}
	// Once dead, AEnemy owns the mesh (death clip, then ragdoll): never take it back
	if (Enemy && Enemy->IsDead())
	{
		SetComponentTickEnabled(false);
		return;
	}
	StandOnFloor(Skel, Enemy);
	UGauntAnimInstance* Anim = Cast<UGauntAnimInstance>(Skel->GetAnimInstance());
	if (!Anim)
	{
		return;
	}

	const float Speed = GetOwner() ? static_cast<float>(GetOwner()->GetVelocity().Size2D()) : 0.f;
	SmoothedSpeed = (DeltaTime > 0.f) ? FMath::FInterpTo(SmoothedSpeed, Speed, DeltaTime, 8.f) : Speed;

	// Schmitt thresholds so speed noise doesn't keep restarting the blend
	bMoving = SmoothedSpeed > (bMoving ? 12.f : 25.f);
	const float RunAt = FMath::Max(50.f, RunSpeedThreshold);
	bRunning = bMoving && SmoothedSpeed > RunAt + (bRunning ? -25.f : 25.f);

	const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());

	// ---- off its feet: the ragdoll's muscles aim for whatever plays here (thrashing in your hand, slack on
	//      the floor), then the stand-up clip takes the body back
	if (Enemy && Enemy->GetBodyState() != EAHBodyState::Animated)
	{
		const bool bUp = Enemy->IsGettingUpFromFloor();
		if (bUp && WakeLyingClip)
		{
			Anim->RequestClip(WakeLyingClip, false, GetUpRate(), 0.05f, !bWasGettingUp);
			CurrentClip = WakeLyingClip;
		}
		else if (UAnimSequence* Body = (Enemy->IsHeld() && AgonizeClip) ? AgonizeClip.Get() : IdleClip.Get())
		{
			Anim->RequestClip(Body, true, 1.2f, 0.15f, false);
			CurrentClip = Body;
		}
		bWasGettingUp = bUp;
		return;
	}
	bWasGettingUp = false;

	// ---- ambush: waiting (standing still / lying in the water), then the jolt or the get-up
	if (Enemy && (Enemy->IsDormant() || Enemy->IsScreaming()))
	{
		const bool bLying = Enemy->IsLying();
		UAnimSequence* Wait = bLying ? (DormantLyingClip ? DormantLyingClip.Get() : DormantClip.Get()) : DormantClip.Get();
		UAnimSequence* Up = bLying ? WakeLyingClip.Get() : WakeClip.Get();
		if (Enemy->IsScreaming() && Up)
		{
			const float Len = Up->GetPlayLength();
			const float Rate = FMath::Clamp(Len / FMath::Max(0.2f, Enemy->GetScreamTime()), 0.6f, 2.f);
			Anim->RequestClip(Up, false, Rate, 0.1f, !bWasScreaming);
			bWasScreaming = true;
			CurrentClip = Up;
			return;
		}
		bWasScreaming = Enemy->IsScreaming();
		if (Wait || IdleClip)
		{
			UAnimSequence* W = Wait ? Wait : IdleClip.Get();
			Anim->RequestClip(W, true, 1.f, BlendSeconds, false);
			CurrentClip = W;
			return;
		}
	}
	bWasScreaming = false;

	// ---- flinch when hit (AEnemy stamps LastHitTime)
	if (Enemy && HitClip)
	{
		const float Stamp = Enemy->GetLastHitTime();
		if (Stamp > LastSeenHitTime + KINDA_SMALL_NUMBER && Now - Stamp < 0.3f)
		{
			HitUntil = Stamp + FMath::Min(0.6f, HitClip->GetPlayLength());
			bRestartHit = true;
		}
		LastSeenHitTime = Stamp;
		if (Now < HitUntil)
		{
			Anim->RequestClip(HitClip, false, 1.2f, 0.06f, bRestartHit);
			bRestartHit = false;
			CurrentClip = HitClip;
			return;
		}
	}

	// An attack swing (AEnemy stamps LastAttackTime when it hits out): a random one of its swings
	if (Enemy && AttackClip)
	{
		const float Stamp = Enemy->GetLastAttackTime();
		if (Stamp > LastSeenAttackTime + KINDA_SMALL_NUMBER && Now - Stamp < 0.5f)
		{
			CurrentAttack = AttackClips.Num() > 0 ? AttackClips[FMath::RandRange(0, AttackClips.Num() - 1)].Get() : AttackClip.Get();
			AttackUntil = Stamp + FMath::Min(CurrentAttack->GetPlayLength(), 1.6f);
			bRestartAttack = true;
		}
		LastSeenAttackTime = Stamp;
	}

	UAnimSequence* Want = IdleClip;
	const bool bAttack = AttackClip && Now < AttackUntil;
	float Rate = 1.f;
	if (bAttack)
	{
		Want = CurrentAttack ? CurrentAttack : AttackClip.Get();
	}
	else if (bRunning && (RunClip || WalkClip))
	{
		Want = RunClip ? RunClip.Get() : WalkClip.Get();
		const float Nominal = StepScale * ((Want == RunClip.Get()) ? NominalRunSpeed : NominalWalkSpeed);
		Rate = FMath::Clamp(SmoothedSpeed / FMath::Max(1.f, Nominal), 0.5f, 2.2f);
	}
	else if (bMoving && (WalkClip || RunClip))
	{
		Want = WalkClip ? WalkClip.Get() : RunClip.Get();
		const float Nominal = StepScale * ((Want == WalkClip.Get()) ? NominalWalkSpeed : NominalRunSpeed);
		Rate = FMath::Clamp(SmoothedSpeed / FMath::Max(1.f, Nominal), 0.5f, 2.2f);
	}
	if (!Want)
	{
		Want = WalkClip ? WalkClip.Get() : RunClip.Get();
		Rate = 0.65f;
	}
	if (!Want)
	{
		return;
	}

	Anim->RequestClip(Want, !bAttack, Rate, BlendSeconds, bAttack && bRestartAttack);
	bRestartAttack = false;
	CurrentClip = Want;
}
