// AHMetaHumanBodyComponent.cpp

#include "AHMetaHumanBodyComponent.h"

#include "AEnemy.h"
#include "AHLimbs.h"
#include "AHMetaHumanSetup.h"
#include "AHMoves.h"
#include "ASmartEnemy.h"
#include "GauntAnimInstance.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimationAsset.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "ReferenceSkeleton.h"

static TAutoConsoleVariable<int32> CVarDebugGait(TEXT("ah.DebugGait"), 0, TEXT("1 = say how everybody's walking, once a second."), ECVF_Cheat);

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
	Learn(Body);
	// first whoever's in there decides, then they've moved, then this, and then the pose
	PrimaryComponentTick.AddPrerequisite(Character, Character->PrimaryActorTick);
	if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
	{
		PrimaryComponentTick.AddPrerequisite(Move, Move->PrimaryComponentTick);
	}
	Skel->PrimaryComponentTick.AddPrerequisite(this, PrimaryComponentTick);
	bApplied = true;
	CurrentClip = nullptr;
	SetComponentTickEnabled(true);
	UpdateLocomotion(0.f);

	UE_LOG(LogTemp, Log, TEXT("[AHMetaHuman] %s wears MetaHuman '%s' (%s, %d followers, clips: idle %s walk %s run %s)"),
		*GetNameSafe(GetOwner()), *Wanted, *Body->GetName(), Followers.Num(),
		IdleClip ? TEXT("yes") : TEXT("no"), WalkClip ? TEXT("yes") : TEXT("no"), RunClip ? TEXT("yes") : TEXT("no"));
	return true;
}

// ------------------------------------------------------------------ somebody's moves

UAHMetaHumanBodyComponent::FGait UAHMetaHumanBodyComponent::Find(const TCHAR* Name) const
{
	FGait Out;
	if (!Name)
	{
		return Out;
	}
	if (Name[0] == TEXT('*'))
	{
		// one of the old clips
		const FString Which(Name + 1);
		if (Which == TEXT("Idle")) Out.Move.Clip = IdleClip;
		else if (Which == TEXT("Walk"))
		{
			Out.Move.Clip = WalkClip;
			Out.Move.CmS = NominalWalkSpeed * StepScale;
		}
		else if (Which == TEXT("Run"))
		{
			Out.Move.Clip = RunClip;
			Out.Move.CmS = NominalRunSpeed * StepScale;
		}
		else
		{
			for (const TObjectPtr<UAnimSequence>& One : AttackClips)
			{
				if (One && One->GetName().Contains(Which)) Out.Move.Clip = One;
			}
		}
		return Out;
	}
	Out.bStill = Name[0] == TEXT('=');
	Out.Move.Motion = AHMotion::Find(FName(Out.bStill ? Name + 1 : Name));
	if (Out.Move.Motion)
	{
		Out.Move.CmS = Out.Move.Motion->CmS * OwnLeg / FMath::Max(Out.Move.Motion->Leg, 1.f);
	}
	return Out;
}

void UAHMetaHumanBodyComponent::Learn(USkeletalMesh* Body)
{
	const AEnemy* Enemy = Cast<AEnemy>(GetOwner());
	Ways = Enemy ? Enemy->GetManners() : nullptr;
	Wanders.Reset();
	Hunts.Reset();
	if (!Ways || !Body)
	{
		return;
	}
	// how long are its legs?
	const FReferenceSkeleton& Ref = Body->GetRefSkeleton();
	const auto At = [&Ref](const TCHAR* Bone)
	{
		FTransform T = FTransform::Identity;
		for (int32 i = Ref.FindBoneIndex(Bone); i != INDEX_NONE; i = Ref.GetParentIndex(i)) T = T * Ref.GetRefBonePose()[i];
		return T.GetTranslation();
	};
	const float Leg = static_cast<float>(FVector::Dist(At(TEXT("thigh_l")), At(TEXT("calf_l"))) + FVector::Dist(At(TEXT("calf_l")), At(TEXT("foot_l"))));
	if (Leg > 10.f) OwnLeg = Leg;
	if (UGauntAnimInstance* Anim = BodyMesh.IsValid() ? Cast<UGauntAnimInstance>(BodyMesh->GetAnimInstance()) : nullptr)
	{
		Anim->SetUnder(IdleClip, Body->GetSkeleton());
	}
	FRandomStream Mine(Enemy->GetOwnSeed() * 7919 + 13);
	bFlip = Ways->bEitherWay && Mine.FRand() < 0.5f;
	Own = Mine.FRandRange(0.9f, 1.12f);
	BreathAt = Mine.FRandRange(0.f, 6.f);
	Waits = Find(Ways->Idle);
	Readies = Find(Ways->Ready);
	if (!Waits.Move.IsSet()) Waits.Move.Clip = IdleClip;
	if (!Readies.Move.IsSet()) Readies = Waits;
	for (const TCHAR* Name : Ways->Gaits) if (const FGait G = Find(Name); G.Move.IsSet() && G.Move.CmS > 1.f) Wanders.Add(G);
	for (const TCHAR* Name : Ways->Hunts) if (const FGait G = Find(Name); G.Move.IsSet() && G.Move.CmS > 1.f) Hunts.Add(G);
	if (Wanders.Num() == 0 || Hunts.Num() == 0)
	{
		Ways = nullptr;          // nothing to walk with: the old way
	}
}

float UAHMetaHumanBodyComponent::WalkingSpeed(bool bBrisk) const
{
	if (!bApplied || !Ways || Wanders.Num() == 0)
	{
		return 0.f;
	}
	const float Tall = BodyMesh.IsValid() ? static_cast<float>(BodyMesh->GetRelativeScale3D().Z) : 1.f;
	return Wanders[bBrisk ? FMath::Min(1, Wanders.Num() - 1) : 0].Move.CmS * Own * Tall;
}

float UAHMetaHumanBodyComponent::GetPace() const
{
	const UGauntAnimInstance* Anim = bApplied && Ways && bGoing && BodyMesh.IsValid() ? Cast<UGauntAnimInstance>(BodyMesh->GetAnimInstance()) : nullptr;
	return Anim && BodyMesh->bRecentlyRendered ? Anim->GetPace() : 1.f;
}

bool UAHMetaHumanBodyComponent::GetSteps(int32& OutLeft, int32& OutRight, float& OutDragging) const
{
	const UGauntAnimInstance* Anim = bApplied && Ways && BodyMesh.IsValid() ? Cast<UGauntAnimInstance>(BodyMesh->GetAnimInstance()) : nullptr;
	if (!Anim || !(BodyMesh->bRecentlyRendered || BodyMesh->VisibilityBasedAnimTickOption == EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones))
	{
		return false;            // nobody's looking, so it isn't moving its legs
	}
	OutLeft = Anim->GetSteps(0);
	OutRight = Anim->GetSteps(1);
	OutDragging = Anim->GetDragging();
	return true;
}

UStaticMeshComponent* UAHMetaHumanBodyComponent::PutInHand(UStaticMesh* What, bool bLeft, float Lean, const FTransform* Lies)
{
	USkeletalMeshComponent* Skel = BodyMesh.Get();
	const USkeletalMesh* Body = Skel ? Skel->GetSkeletalMeshAsset() : nullptr;
	if (!Body || !What)
	{
		return nullptr;
	}
	const FReferenceSkeleton& Ref = Body->GetRefSkeleton();
	const TCHAR* const S = bLeft ? TEXT("l") : TEXT("r");
	bool bAll = true;
	const auto At = [&](const TCHAR* Bone)
	{
		FTransform T = FTransform::Identity;
		int32 i = Ref.FindBoneIndex(*FString::Printf(TEXT("%s_%s"), Bone, S));
		bAll &= i != INDEX_NONE;
		for (; i != INDEX_NONE; i = Ref.GetParentIndex(i)) T = T * Ref.GetRefBonePose()[i];
		return T;
	};
	const FTransform Hand = At(TEXT("hand"));
	if (Lies && bAll)
	{
		// somebody's worked out where it goes: those fingers are shut already
		return Hang(What, bLeft, Lies->GetRelativeTransform(Hand));
	}
	const FVector Middle = At(TEXT("middle_01")).GetTranslation(), Index = At(TEXT("index_01")).GetTranslation(), Pinky = At(TEXT("pinky_01")).GetTranslation();
	if (!bAll)
	{
		return nullptr;
	}
	const FVector Along = (Middle - Hand.GetTranslation()).GetSafeNormal(), Across = (Index - Pinky).GetSafeNormal();
	FVector Palm = FVector::CrossProduct(Across, Along).GetSafeNormal();
	if (Palm.X * (bLeft ? -1. : 1.) < 0.) Palm = -Palm;
	const FVector Stick = (Across * FMath::Cos(FMath::DegreesToRadians(Lean)) + Along * FMath::Sin(FMath::DegreesToRadians(Lean))).GetSafeNormal();
	const FTransform Grip(FRotationMatrix::MakeFromXZ(Stick, Palm).ToQuat(), Middle * 0.9 + Hand.GetTranslation() * 0.1 + Palm * 3.1);
	Fists[bLeft ? 0 : 1] = 1.f;
	return Hang(What, bLeft, Grip.GetRelativeTransform(Hand));
}

UStaticMeshComponent* UAHMetaHumanBodyComponent::Hang(UStaticMesh* What, bool bLeft, const FTransform& OnHand)
{
	UStaticMeshComponent* It = NewObject<UStaticMeshComponent>(GetOwner());
	It->SetStaticMesh(What);
	It->SetMobility(EComponentMobility::Movable);
	It->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	It->SetCanEverAffectNavigation(false);
	It->SetupAttachment(BodyMesh.Get(), bLeft ? TEXT("hand_l") : TEXT("hand_r"));
	It->SetRelativeTransform(OnHand);
	It->RegisterComponent();
	return It;
}

void UAHMetaHumanBodyComponent::PlayGait(UGauntAnimInstance* Anim, const FGait& It, float Rate, float Blend)
{
	FAHMove Move = It.Move;
	Move.bMirror = bFlip && Move.Motion;
	if (It.bStill) Anim->RequestAt(Move, 0.35f, Blend, false);
	else Anim->Request(Move, true, Rate, Blend, false);
	CurrentClip = Move.Clip;
}

void UAHMetaHumanBodyComponent::PlayGait(UGauntAnimInstance* Anim, const AEnemy* Enemy, float Dt)
{
	const bool bHunts = Enemy && Enemy->IsOnToYou();
	const TArray<FGait>& Which = bHunts ? Hunts : Wanders;
	const float Tall = FMath::Max(0.2f, static_cast<float>(BodyMesh->GetRelativeScale3D().Z));
	// how fast it means to go, not how fast it's going at this moment of the stride
	const float Means = SmoothedSpeed / FMath::Max(SmoothPace, 0.35f);
	bGoing = SmoothedSpeed > (bGoing ? 9.f : 17.f);
	if (!bGoing)
	{
		Gait = INDEX_NONE;
		PlayGait(Anim, bHunts ? Readies : Waits, Own, 0.28f);
		return;
	}
	int32 Best = INDEX_NONE;
	float Least = 1.e6f;
	for (int32 i = 0; i < Which.Num(); ++i)
	{
		float Off = FMath::Abs(FMath::Loge(FMath::Max(Means, 5.f) / (Which[i].Move.CmS * Tall)));
		if (bHunts == bGaitHunts && i == Gait) Off -= 0.24f;
		if (Off < Least)
		{
			Least = Off;
			Best = i;
		}
	}
	const bool bNew = Best != Gait || bHunts != bGaitHunts;
	Gait = Best;
	bGaitHunts = bHunts;
	const float Rate = FMath::Clamp(Means / (Which[Best].Move.CmS * Tall), 0.5f, 1.85f);
	PlayGait(Anim, Which[Best], Rate * Backs, bNew ? 0.26f : 0.2f);
	if (CVarDebugGait.GetValueOnGameThread() > 0)
	{
		SlidAlong += Anim->GetDragging() * Dt;
		if ((SaidGait -= Dt) < 0.f)
		{
			SaidGait = 1.f;
			UE_LOG(LogTemp, Log, TEXT("[gait] %s %s at %.0f cm/s (means %.0f, one is %.0f): x%.2f, feet slid %.0f cm in a second"), *GetNameSafe(GetOwner()),
				Which[Best].Move.Motion ? *Which[Best].Move.Motion->Name.ToString() : *GetNameSafe(Which[Best].Move.Clip), SmoothedSpeed, Means, Which[Best].Move.CmS * Tall, Rate * Backs, SlidAlong);
			SlidAlong = 0.f;
		}
	}
}

void UAHMetaHumanBodyComponent::Sense(float Dt, USkeletalMeshComponent* Skel, const AEnemy* Enemy, UGauntAnimInstance* Anim)
{
	FAHFeel Feel;
	if (!Ways || !Enemy || Dt <= 0.f)
	{
		Feel.Plant = 0.f;
		if (!Ways) Anim->SetFeel(Feel);
		return;
	}
	const FTransform& Mine = Skel->GetComponentTransform();
	const bool bUp = Enemy->GetBodyState() == EAHBodyState::Animated && !Enemy->IsLying();

	// ---- your eye
	FVector To = FVector::ZeroVector;
	const bool bWants = bUp && !Enemy->IsStaggered() && Ways->Watch > 0.f && Enemy->GetGaze(To);
	if (bWants) LookingAt = LookShare < 0.03f ? To : FMath::VInterpTo(LookingAt, To, Dt, 9.f);
	LookShare = FMath::FInterpTo(LookShare, bWants ? Ways->Watch : 0.f, Dt, bWants ? 4.f : 2.f);
	Feel.LookAt = Mine.InverseTransformPosition(LookingAt);
	Feel.Look = LookShare;

	// ---- which way it's really going, against which way it's facing
	const FVector V = Enemy->GetVelocity();
	float WantHips = 0.f;
	if (bUp && !Enemy->IsSwinging() && V.Size2D() > 22.)
	{
		float Off = static_cast<float>(FMath::FindDeltaAngleDegrees(Enemy->GetActorRotation().Yaw, V.Rotation().Yaw));      // + to its right
		const bool bBackwards = FMath::Abs(Off) > (Backs < 0.f ? 95.f : 118.f);
		Backs = bBackwards ? -1.f : 1.f;
		if (bBackwards) Off -= FMath::Sign(Off) * 180.f;
		WantHips = -FMath::Clamp(Off, -62.f, 62.f);
	}
	else
	{
		Backs = 1.f;
	}
	Hips = FMath::FInterpTo(Hips, WantHips, Dt, 6.f);
	Feel.Hips = Hips;

	// ---- the last thing that hit it
	if (Enemy->GetLastHitTime() > FeltHit + KINDA_SMALL_NUMBER)
	{
		const bool bFirst = FeltHit < -900.f;
		FeltHit = Enemy->GetLastHitTime();
		if (!bFirst || GetWorld()->GetTimeSeconds() - FeltHit < 0.2)
		{
			const float A = FMath::Clamp(Enemy->HurtAmount / 28.f, 0.18f, 1.25f);
			const FVector D = Mine.InverseTransformVectorNoScale(Enemy->HurtDir.GetSafeNormal()), Up = FVector::UpVector;
			const FVector Over = FVector::CrossProduct(Up, FVector(D.X, D.Y, 0.).GetSafeNormal());       // turning about this takes the top of it the way the blow went
			const float Any = FMath::FRandRange(-1.f, 1.f);
			switch (Enemy->HurtZone)
			{
			case EAHHitZone::Head:
			case EAHHitZone::Neck:
				SprungSpeed[1] += (Over * 760.f + Up * 420.f * Any) * A;
				SprungSpeed[0] += Over * 210.f * A;
				break;
			case EAHHitZone::ArmL:
			case EAHHitZone::ArmR:
			{
				const int32 s = Enemy->HurtZone == EAHHitZone::ArmL ? 0 : 1;
				SprungSpeed[2 + s] += (Over * 900.f + Up * 260.f * Any) * A;
				// that shoulder goes back, and takes the rest round with it
				SprungSpeed[0] += (Over * 120.f + Up * (s == 0 ? 1.f : -1.f) * -260.f * FMath::Sign(static_cast<float>(D.Y))) * A;
				break;
			}
			case EAHHitZone::LegL:
			case EAHHitZone::LegR:
				SagSpeed += 170.f * A;
				SprungSpeed[0] += (Over * -190.f + FVector(0., 1., 0.) * (Enemy->HurtZone == EAHHitZone::LegL ? 150.f : -150.f)) * A;
				break;
			default:
				// the middle goes, and the head hasn't heard yet
				SprungSpeed[0] += (Over * 470.f + Up * 190.f * Any) * A;
				SprungSpeed[1] -= Over * 330.f * A;
				SagSpeed += 45.f * A;
				break;
			}
		}
	}
	static const float Stiff[4] = { 190.f, 240.f, 130.f, 130.f }, Slack[4] = { 15.f, 14.f, 12.f, 12.f }, Most[4] = { 42.f, 52.f, 75.f, 75.f };
	const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Dt / 0.008f), 1, 12);
	const float H = FMath::Min(Dt, 0.1f) / static_cast<float>(Steps);
	for (int32 k = 0; k < Steps; ++k)
	{
		for (int32 i = 0; i < 4; ++i)
		{
			SprungSpeed[i] += (Sprung[i] * -Stiff[i] - SprungSpeed[i] * Slack[i]) * H;
			Sprung[i] = (Sprung[i] + SprungSpeed[i] * H).GetClampedToMaxSize(Most[i]);
		}
		SagSpeed += (Sagged * -150.f - SagSpeed * 15.f) * H;
		Sagged = FMath::Clamp(Sagged + SagSpeed * H, -1.f, 22.f);
	}
	Feel.Knock = Sprung[0];
	Feel.HeadKnock = Sprung[1];
	Feel.ArmKnock[0] = Sprung[2];
	Feel.ArmKnock[1] = Sprung[3];
	Feel.Sag = FMath::Max(0.f, Sagged);

	// ---- down on its haunches, for a look at you
	if (Enemy->GetBentOver() > 0.01f)
	{
		const float Down = FMath::SmoothStep(0.f, 1.f, Enemy->GetBentOver());
		Feel.Sag += 45.f * Down;
		Feel.Lean.X += 27.f * Down;
		Feel.Look = FMath::Max(Feel.Look, 0.95f * Down);
	}

	// ---- it's got you, and it wants to see your face
	if (Enemy->GetHoldDown() > 0.01f)
	{
		const float Down = FMath::SmoothStep(0.f, 1.f, Enemy->GetHoldDown());
		Feel.Sag += 52.f * Down;
		Feel.Lean.X += 34.f * Down;
		Feel.Look = FMath::Max(Feel.Look, Down);
	}

	// ---- nobody who's after you stands up straight, and nobody stands the way the next one does
	{
		const FRandomStream Built(static_cast<int32>(GetOwner()->GetUniqueID()));
		const TArray<FGait>& Which = bGaitHunts ? Hunts : Wanders;
		const FAHMotion* Going = bGoing && Which.IsValidIndex(Gait) ? Which[Gait].Move.Motion : !bGoing ? Readies.Move.Motion : nullptr;
		const float Fast = FMath::Clamp(static_cast<float>(V.Size2D()) / 330.f, 0.f, 1.f);
		const float Want = bUp && Enemy->IsOnToYou() && !Enemy->IsStaggered() ? FMath::Max(0.f, 9.f + 15.f * Fast - (Going ? Going->Stoop : 6.f)) * (Backs < 0.f ? 0.4f : 1.f) : 0.f;
		Keen = FMath::FInterpTo(Keen, FMath::Min(Want, 24.f), Dt, 3.2f);
		Feel.Lean.X += Keen + Built.FRandRange(0.f, 6.f);
		Feel.Lean.Y += Built.FRandRange(-5.f, 5.f);
		Feel.Lean.Z += Built.FRandRange(-6.f, 6.f);
	}

	// ---- a blow comes out of the ground: the weight goes back, the shoulder with it, and then all of it goes at you
	float Side = 0.f, How = 1.f;
	const float Weight = bUp ? Enemy->GetWeight(Side, How) : 0.f;
	Weighed = Enemy->IsInBlow() ? Weight : FMath::FInterpTo(Weighed, 0.f, Dt, 9.f);
	if (FMath::Abs(Weighed) > 0.01f)
	{
		if (Enemy->IsInBlow()) WeighedSide = Side, WeighedHow = How;
		const float W = Weighed * WeighedHow, Away = FMath::Max(0.f, -W), At = FMath::Max(0.f, W), One = FMath::Abs(WeighedSide);
		Feel.Lean.X += At * FMath::Lerp(19.f, 13.f, One) - Away * FMath::Lerp(13.f, 7.f, One);
		Feel.Lean.Y += WeighedSide * (At * 7.f - Away * 6.f);
		Feel.Lean.Z += WeighedSide * (At * 25.f - Away * 30.f);
		Feel.Sag += 0.1f + Away * 5.5f + At * 3.5f;
		Feel.Back = Away * 7.f - At * 6.f;
	}

	// ---- in, and out. Quicker when it's after you
	BreathAt += Dt * (Enemy->IsOnToYou() ? 3.4f : 1.7f) * Own;
	Feel.Breath = Ways->Breath * FMath::Sin(BreathAt) * (Enemy->IsOnToYou() ? 1.35f : 1.f);

	// ---- and where its hands are going
	FVector Aim = FVector::ZeroVector;
	uint8 With = 0;
	const float Sure = Enemy->GetAim(Aim, With);
	if (Sure > 0.01f)
	{
		const FVector At = Mine.InverseTransformPosition(Aim);
		const bool bBoth = (With & EAHPart::Hands) == EAHPart::Hands;
		for (int32 s = 0; s < 2; ++s)
		{
			if (!(With & (1 << s))) continue;
			Feel.Hand[s] = At + FVector(bBoth ? (s == 0 ? 11. : -11.) : 0., 0., 0.);
			Feel.HandPull[s] = FMath::Lerp(0.55f, 0.93f, Sure) * Sure;
		}
		if (With & EAHPart::Head)
		{
			Feel.LookAt = At;
			Feel.Look = FMath::Max(Feel.Look, Sure);
			// it isn't the neck that does it, it's the back
			if (With == EAHPart::Head) Feel.Lean.X += 17.f * Sure;
		}
	}
	Feel.Fist[0] = Fists[0];
	Feel.Fist[1] = Fists[1];
	Feel.Plant = bUp ? (Enemy->IsSwinging() ? 0.7f : 1.f) : 0.f;
	Anim->SetFeel(Feel);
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
	const UGauntAnimInstance* Anim = Ways ? Cast<UGauntAnimInstance>(Skel->GetAnimInstance()) : nullptr;
	const float Clips = Anim ? 1.f - Anim->GetMotionShare() : 1.f;        // moves know how tall it is already
	FVector At = Skel->GetRelativeLocation();
	At.Z = -Enemy->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() - Drop + (HipsOwn - HipsClip) * (Share - 1.f) * Clips;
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
	SmoothPace = DeltaTime > 0.f && Ways && bGoing ? FMath::FInterpTo(SmoothPace, Anim->GetPace(), DeltaTime, 8.f) : 1.f;
	Sense(DeltaTime, Skel, Enemy, Anim);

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

	// ---- hitting you: it's exactly as far into it as it says it is
	if (Enemy && Ways && Enemy->IsInBlow())
	{
		int32 Serial = 0;
		bool bMirror = false;
		float Seconds = 0.f;
		if (const FAHSwing* Swing = Enemy->GetSwing(Serial, bMirror, Seconds))
		{
			FGait It = Find(Swing->Move);
			if (!It.Move.IsSet()) It.Move.Clip = AttackClip;
			It.Move.bMirror = bMirror && It.Move.Motion;
			Anim->RequestAt(It.Move, Seconds, SeenBlow != Serial ? 0.16f : 0.1f, SeenBlow != Serial);
			SeenBlow = Serial;
			LastSeenAttackTime = Enemy->GetLastAttackTime();
			AttackUntil = -1.f;
			CurrentClip = It.Move.Clip;
			bGoing = false;
			return;
		}
	}

	// ---- flinch when hit (AEnemy stamps LastHitTime). With moves of its own it's only the ones that stop it that stop it
	if (Enemy && HitClip && Ways)
	{
		if (Enemy->GetStaggerLeft() > 0.f)
		{
			if (HitUntil < Now && Enemy->GetStaggerLeft() > 0.3f)
			{
				HitUntil = Now + FMath::Min(Enemy->GetStaggerLeft(), HitClip->GetPlayLength());
				bRestartHit = true;
			}
			if (Now < HitUntil)
			{
				Anim->RequestClip(HitClip, false, 1.1f, 0.08f, bRestartHit);
				bRestartHit = false;
				CurrentClip = HitClip;
				bGoing = false;
				return;
			}
		}
		else
		{
			HitUntil = -1.f;
		}
	}
	else if (Enemy && HitClip)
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
	if (!bAttack && Ways)
	{
		PlayGait(Anim, Enemy, DeltaTime);
		return;
	}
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
