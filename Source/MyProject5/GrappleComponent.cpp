// GrappleComponent.cpp

#include "GrappleComponent.h"

#include "AGun.h"
#include "AHArmForm.h"
#include "AHDoor.h"
#include "AHFxComponent.h"
#include "AHLeftover.h"
#include "AHLimbs.h"
#include "MeleeCombatComponent.h"
#include "MeleeWeapon.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"

#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"

UGrappleComponent::UGrappleComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;   // the hand moves, then the physics step drags the body after it
}

void UGrappleComponent::BeginPlay()
{
	Super::BeginPlay();
	if (AActor* Owner = GetOwner())
	{
		AddTickPrerequisiteActor(Owner);              // after the pawn has moved the camera
		Handle = NewObject<UPhysicsHandleComponent>(Owner, TEXT("GrappleHandle"));
		Handle->bInterpolateTarget = false;           // our own arm model does the moving
		Handle->bSoftLinearConstraint = false;        // a grip is a joint, not a rubber band (a soft one sags with a whole body on it)
		Handle->RegisterComponent();
	}
}

void UGrappleComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Handle)
	{
		Handle->ReleaseComponent();
	}
	Super::EndPlay(EndPlayReason);
}

AMyFPSPawn* UGrappleComponent::GetPawn() const
{
	return Cast<AMyFPSPawn>(GetOwner());
}

UCameraComponent* UGrappleComponent::GetCamera() const
{
	const AActor* Owner = GetOwner();
	return Owner ? Owner->FindComponentByClass<UCameraComponent>() : nullptr;
}

// ------------------------------------------------------------------ finding something to hold

FVector UGrappleComponent::GrabPoint(const FGrab& G) const
{
	if (const AAHLeftover* Arm = G.Crawler.Get())
	{
		return Arm->GetGripPoint();
	}
	if (const AAHTornLimb* Limb = G.Limb.Get())
	{
		return Limb->GetGripPoint();
	}
	const AEnemy* Enemy = G.Enemy.Get();
	const USkeletalMeshComponent* Skel = Enemy ? Enemy->GetMesh() : nullptr;
	if (!Skel || G.Bone.IsNone())
	{
		return FVector::ZeroVector;
	}
	const FVector A = Skel->GetSocketLocation(G.Bone);
	return G.Next.IsNone() ? A : FMath::Lerp(A, Skel->GetSocketLocation(G.Next), G.Along);
}

float UGrappleComponent::Reach() const
{
	const AMyFPSPawn* Pawn = GetPawn();
	return ArmReach * (1.f + (Pawn && Pawn->GetArmForm() ? 0.55f * Pawn->GetArmForm()->GetLonger() : 0.f));
}

AAHLeftover* UGrappleComponent::OnThroat(const UWorld* World)
{
	for (TActorIterator<AAHLeftover> It(World); It; ++It)
	{
		if (It->GetMood() == EAHLeftoverMood::OnThroat || It->GetMood() == EAHLeftoverMood::Climbing) return *It;
	}
	return nullptr;
}

bool UGrappleComponent::FindGrab(FGrab& Out) const
{
	const UCameraComponent* Cam = GetCamera();
	UWorld* World = GetWorld();
	if (!Cam || !World)
	{
		return false;
	}
	if (const AMyFPSPawn* Me = GetPawn(); Me && !Me->ArmWorks(true))
	{
		return false;       // with what?
	}
	if (AAHLeftover* On = OnThroat(World))
	{
		Out = FGrab();      // that one first
		Out.Crawler = On;
		return true;
	}
	const FVector Eye = Cam->GetComponentLocation();
	const FVector View = Cam->GetForwardVector();
	const FVector From = Cam->GetComponentTransform().TransformPosition(Shoulder);

	struct FSpot { EAHHitZone Zone; const TCHAR* Bone; const TCHAR* Next; float Along; float Bonus; bool bDownOnly; };
	// Bonus (degrees): the throat is the handhold you'd go for; the rest have to be aimed at
	static const FSpot Spots[] = {
		{ EAHHitZone::Neck,  TEXT("neck_01"),    TEXT("head"),       0.3f,  7.f, false },
		{ EAHHitZone::Head,  TEXT("head"),       nullptr,            0.f,   2.f, false },
		{ EAHHitZone::Torso, TEXT("spine_05"),   nullptr,            0.f,   0.f, false },
		{ EAHHitZone::ArmL,  TEXT("lowerarm_l"), TEXT("hand_l"),     0.75f, 1.f, false },
		{ EAHHitZone::ArmR,  TEXT("lowerarm_r"), TEXT("hand_r"),     0.75f, 1.f, false },
		{ EAHHitZone::ArmL,  TEXT("upperarm_l"), TEXT("lowerarm_l"), 0.6f,  0.f, false },
		{ EAHHitZone::ArmR,  TEXT("upperarm_r"), TEXT("lowerarm_r"), 0.6f,  0.f, false },
		{ EAHHitZone::LegL,  TEXT("calf_l"),     TEXT("foot_l"),     0.8f,  1.f, true },
		{ EAHHitZone::LegR,  TEXT("calf_r"),     TEXT("foot_r"),     0.8f,  1.f, true },
	};

	float Best = 1.e9f;
	for (TActorIterator<AEnemy> It(World); It; ++It)
	{
		AEnemy* Enemy = *It;
		if (!Enemy->CanBeGrabbed() || FVector::DistSquared(Enemy->GetActorLocation(), Eye) > FMath::Square(330.f))
		{
			continue;
		}
		const USkeletalMeshComponent* Skel = Enemy->GetMesh();
		const bool bLow = Enemy->IsDead() || Enemy->GetBodyState() != EAHBodyState::Animated || Enemy->IsLying() || Enemy->IsCrawler();
		for (const FSpot& S : Spots)
		{
			if (S.bDownOnly && !bLow) continue;
			// nothing to hold where there's nothing
			const bool bArm = S.Zone == EAHHitZone::ArmL || S.Zone == EAHHitZone::ArmR, bLeg = S.Zone == EAHHitZone::LegL || S.Zone == EAHHitZone::LegR;
			if (bArm || bLeg)
			{
				const bool bLeft = S.Zone == EAHHitZone::ArmL || S.Zone == EAHHitZone::LegL;
				const bool bOuter = FString(S.Bone).StartsWith(TEXT("lowerarm")) || bLeg;
				if (Enemy->HasLost(AHLimbs::Make(bArm, bLeft, !bOuter))) continue;
			}
			FGrab G;
			G.Enemy = Enemy;
			G.Zone = S.Zone;
			G.Bone = FName(S.Bone);
			G.Next = S.Next ? FName(S.Next) : NAME_None;
			G.Along = S.Along;
			if (Skel->GetBoneIndex(G.Bone) == INDEX_NONE || (S.Next && Skel->GetBoneIndex(G.Next) == INDEX_NONE)) continue;

			const FVector P = GrabPoint(G);
			const float Dist = static_cast<float>(FVector::Dist(P, From));
			if (Dist > (bLow ? FloorReach : Reach() + StepIn)) continue;
			const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(
				static_cast<float>(FVector::DotProduct(View, (P - Eye).GetSafeNormal())), -1.f, 1.f)));
			// right in your face everything is off to one side: open the cone up close
			if (Off > AimCone * FMath::Clamp(120.f / FMath::Max(Dist, 40.f), 1.f, 2.f)) continue;
			// an arm that's coming at you is the one to go for
			const bool bComing = bArm && Enemy->IsArmComing(S.Zone == EAHHitZone::ArmL);
			const float Score = Off + Dist * 0.06f - S.Bonus - (bComing ? 26.f : 0.f);
			if (Score >= Best) continue;

			FHitResult Block;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(GrabSight), false, GetOwner());
			Q.AddIgnoredActor(Enemy);
			if (World->LineTraceSingleByChannel(Block, Eye, P, ECC_Visibility, Q)) continue;
			Best = Score;
			Out = G;
		}
	}
	for (TActorIterator<AAHTornLimb> It(World); It; ++It)
	{
		FGrab G;
		G.Limb = *It;
		const FVector P = GrabPoint(G);
		const float Dist = static_cast<float>(FVector::Dist(P, From));
		const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(View, (P - Eye).GetSafeNormal())), -1.f, 1.f)));
		const float Score = Off + Dist * 0.06f + 3.f;
		if (Dist > FloorReach || Off > AimCone * 0.8f || Score >= Best) continue;
		Best = Score;
		Out = G;
	}
	for (TActorIterator<AAHLeftover> It(World); It; ++It)
	{
		if (It->IsDead() || !It->CanBeHeld() || FVector::DistSquared(It->GetActorLocation(), Eye) > FMath::Square(300.)) continue;
		FGrab G;
		G.Crawler = *It;
		const FVector P = GrabPoint(G);
		const float Dist = static_cast<float>(FVector::Dist(P, From));
		const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(View, (P - Eye).GetSafeNormal())), -1.f, 1.f)));
		const float Score = Off + Dist * 0.06f - 2.f;
		if (Dist > FloorReach || Off > AimCone || Score >= Best) continue;
		Best = Score;
		Out = G;
	}
	return Best < 1.e8f;
}

// ------------------------------------------------------------------ buttons

void UGrappleComponent::PressGrab()
{
	AMyFPSPawn* Pawn = GetPawn();
	if (bButton || Phase != EPhase::Idle || !Pawn || Pawn->IsDead() || Pawn->IsGrabbed() || Cooldown > 0.f)
	{
		return;
	}
	bButton = true;
	if (Pawn->GetCurrentGun() && !Pawn->IsMeleeEquipped() && Pawn->GetCurrentGun()->IsReloading())
	{
		return;   // that hand is full of magazine
	}
	if (!FindGrab(Grab))
	{
		return;
	}
	Phase = EPhase::Reaching;
	ReachTime = 0.f;
	const UCameraComponent* Cam = GetCamera();
	HandPos = Cam ? Cam->GetComponentTransform().TransformPosition(FVector(28.f, -18.f, -34.f)) : GetOwner()->GetActorLocation();

	// Too far for the arm alone: step into it. On the floor: bend down for it.
	const FVector To = GrabPoint(Grab) - (Cam ? Cam->GetComponentTransform().TransformPosition(Shoulder) : HandPos);
	const float Short = static_cast<float>(To.Size()) - Reach() * 0.85f;
	if (Short > 0.f)
	{
		Pawn->AddBodyPush(FVector(To.X, To.Y, 0.f).GetSafeNormal() * FMath::Min(Short * 6.f, 540.f));
	}
	if (To.Z < -70.f)
	{
		Pawn->AddBodyDip(-95.f);
	}
}

void UGrappleComponent::ReleaseGrab()
{
	bButton = false;
	if (Phase == EPhase::Reaching)
	{
		Phase = EPhase::Idle;
	}
	else if (Phase == EPhase::Holding)
	{
		EndHold(true, false);
	}
	else if (Phase == EPhase::Carrying)
	{
		if (AAHDoor* Door = GetDoorToJam())
		{
			AAHTornLimb* Limb = Carried.Get();
			Drop(false);
			Door->JamWith(Limb, GetPawn());
			return;
		}
		Drop(true);
	}
}

AAHDoor* UGrappleComponent::GetDoorToJam() const
{
	const AMyFPSPawn* Pawn = GetPawn();
	AAHDoor* Door = Pawn && Phase == EPhase::Carrying && Carried.IsValid() ? Cast<AAHDoor>(Pawn->GetFocused()) : nullptr;
	return Door && Door->CanJam() ? Door : nullptr;
}

bool UGrappleComponent::Take(AAHTornLimb* Limb)
{
	const AMyFPSPawn* Pawn = GetPawn();
	if (Phase != EPhase::Idle || !Limb || !Pawn || !Pawn->ArmWorks(true))
	{
		return false;
	}
	Carry(Limb);
	bButton = true;
	return Phase == EPhase::Carrying;
}

void UGrappleComponent::LetGo()
{
	bButton = false;
	if (Phase == EPhase::Holding)
	{
		EndHold(false, false);
	}
	if (Phase == EPhase::Carrying)
	{
		Drop(false);
	}
	Phase = EPhase::Idle;
}

void UGrappleComponent::SetSteering(bool bOn)
{
	bSteering = bOn;
}

void UGrappleComponent::Slam()
{
	AMyFPSPawn* Pawn = GetPawn();
	const UCameraComponent* Cam = GetCamera();
	UWorld* World = GetWorld();
	const AEnemy* Enemy = Held.Get();
	if (Phase != EPhase::Holding || !Pawn || !Cam || !World || !Enemy)
	{
		return;
	}
	const float Now = static_cast<float>(World->GetTimeSeconds());
	if (Now < SlamUntil + 0.18f || Pawn->GetStamina() < SlamStamina * 0.6f)
	{
		return;
	}
	const FTransform Xf = Cam->GetComponentTransform();
	const FVector Fwd = Xf.GetUnitAxis(EAxis::X), Right = Xf.GetUnitAxis(EAxis::Y), Up = Xf.GetUnitAxis(EAxis::Z);
	if (Steer.Size() > 14.f)
	{
		const FVector2D S = Steer.GetSafeNormal();         // the way you're already swinging it
		SlamDir = (Right * S.X + Up * S.Y + Fwd * 0.35f).GetSafeNormal();
	}
	else
	{
		// Something solid in front: put its head into that. Otherwise the floor.
		FHitResult Wall;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(SlamWall), false, GetOwner());
		Q.AddIgnoredActor(Enemy);
		const bool bWall = World->LineTraceSingleByChannel(Wall, Xf.GetLocation(), Xf.GetLocation() + Fwd * 150.f, ECC_Visibility, Q);
		SlamDir = bWall ? (Fwd + Up * 0.1f).GetSafeNormal() : (FVector(Fwd.X, Fwd.Y, 0.f).GetSafeNormal() * 0.85f - FVector::UpVector).GetSafeNormal();   // down in front of you, not onto your own feet
	}
	SlamUntil = Now + SlamSeconds;
	if (SlamDir.Z < -0.5f)
	{
		WatchUntil = Now + 0.6f;     // you look where you're putting it...
		Pawn->Stoop(SlamStoopCm, SlamSeconds + 0.12f);   // ...and go down with it: an arm alone doesn't reach the floor
	}
	Pawn->SpendStamina(SlamStamina);
	// your weight goes with it: a step in, hips and shoulders first
	Pawn->AddBodyPush(FVector(SlamDir.X, SlamDir.Y, 0.f) * 130.f);
	Pawn->AddBodyDip(SlamDir.Z < -0.4f ? -70.f : -22.f);
	Pawn->AddArmKick(Xf.InverseTransformVectorNoScale(SlamDir) * -45.f, FVector(-20.f, 0.f, 25.f));
	AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Melee_Whoosh"), 2), HandPos, 0.8f, 0.65f, 1200.f);
}

FVector2D UGrappleComponent::FilterLook(const FVector2D& Raw)
{
	if (Phase != EPhase::Holding)
	{
		return Raw;
	}
	if (!bSteering)
	{
		// Turning means dragging the whole body round with you
		const float M = Held.IsValid() ? Held->GetBodyMass() : 80.f;
		return Raw * FMath::Clamp(0.72f - 0.0012f * (M - 80.f), 0.5f, 0.85f);
	}
	Steer += Raw * SteerSensitivity;
	if (Steer.Size() > SteerRadius)
	{
		Steer = Steer.GetSafeNormal() * SteerRadius;
	}
	return Raw * 0.3f;
}

float UGrappleComponent::GetMoveScale() const
{
	if (Phase == EPhase::Reaching)
	{
		return 0.8f;
	}
	if (bPulling && Torn > 0.f)
	{
		return 0.12f;       // feet planted
	}
	if (Phase != EPhase::Holding || !Held.IsValid())
	{
		return 1.f;
	}
	// walking somebody who can still walk is slow; dragging dead weight is slower
	return FMath::Lerp(0.34f, 0.52f, Held->GetMuscleTone());
}

// ------------------------------------------------------------------ got it

FVector UGrappleComponent::HoldOffset() const
{
	switch (Grab.Zone)   // camera space: arm most of the way out, whatever you've got at a height you can control
	{
	case EAHHitZone::Neck:  return FVector(52.f, -7.f, -21.f);
	case EAHHitZone::Head:  return FVector(50.f, -6.f, -13.f);
	case EAHHitZone::Torso: return FVector(47.f, -11.f, -26.f);
	case EAHHitZone::LegL:
	case EAHHitZone::LegR:  return FVector(42.f, -18.f, -46.f);
	default:                return FVector(45.f, -20.f, -27.f);
	}
}

float UGrappleComponent::PullNewtons() const
{
	const AMyFPSPawn* Pawn = GetPawn();
	const float Fresh = Pawn ? Pawn->GetStamina() / FMath::Max(Pawn->GetMaxStamina(), 1.f) : 1.f;
	return HumanGripNewtons * ExperimentStrength * FMath::Lerp(0.5f, 1.f, FMath::Clamp(Fresh * 1.4f, 0.f, 1.f));
}

void UGrappleComponent::SetHandsBusy(bool bBusy)
{
	AMyFPSPawn* Pawn = GetPawn();
	if (!Pawn)
	{
		return;
	}
	// First-person rendering draws the arms shrunk towards the eye: always in front. Holding somebody, the
	// fingers have to go behind the neck, so everything is drawn at its real place until you let go.
	Pawn->SetHandsAtRealDepth(bBusy);
	if (UMeleeCombatComponent* Melee = Pawn->GetMelee())
	{
		Melee->SetOffhandBusy(bBusy, bBusy ? Held.Get() : nullptr);
	}
}

bool UGrappleComponent::Catch(AEnemy* Coming)
{
	if (Phase != EPhase::Reaching || !Coming || Grab.Enemy.Get() != Coming || !Coming->CanBeGrabbed())
	{
		return false;
	}
	Latch();
	return Held.Get() == Coming;
}

void UGrappleComponent::Latch()
{
	AMyFPSPawn* Pawn = GetPawn();
	if (AAHLeftover* Arm = Grab.Crawler.Get())
	{
		Phase = EPhase::Idle;
		if (!Pawn || Arm->IsDead() || !Arm->CanBeHeld()) return;
		HandPos = Arm->GetGripPoint();
		HandVel = FVector::ZeroVector;
		Fist = Arm;
		Squeeze = FistTime = CarryTime = 0.f;
		bPulling = false;
		Arm->TakeInHand();
		Phase = EPhase::Carrying;
		SetHandsBusy(true);
		Pawn->AddArmKick(FVector(-60.f, -12.f, 10.f), FVector(-10.f, 0.f, 8.f));
		Pawn->AddViewKick(2.4f);
		AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, HandPos, 1.f, 1200.f);
		return;
	}
	if (AAHTornLimb* Limb = Grab.Limb.Get())
	{
		Phase = EPhase::Idle;
		Carry(Limb);
		return;
	}
	AEnemy* Enemy = Grab.Enemy.Get();
	USkeletalMeshComponent* Skel = Enemy ? Enemy->GetMesh() : nullptr;
	Phase = EPhase::Idle;
	if (!Pawn || !Skel || !Handle)
	{
		return;
	}
	const FVector Point = GrabPoint(Grab);
	const FVector ToMe = (Pawn->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D();
	bFromBehind = Enemy->GetBodyState() == EAHBodyState::Animated && FVector::DotProduct(Enemy->GetActorForwardVector(), ToMe) < -0.25f;
	// caught in the middle of a swing, it's got all its weight going the wrong way
	const bool bReeling = Enemy->IsStaggered() || Enemy->IsInBlow();
	const FVector Moving = Enemy->GetVelocity();

	if (!Enemy->BeginHeld(Pawn))
	{
		return;
	}
	++TimesGrabbed;
	HeldBody = Enemy->FindBodyBone(Grab.Bone);
	const FBodyInstance* Body = HeldBody.IsNone() ? nullptr : Skel->GetBodyInstance(HeldBody);
	if (!Body)
	{
		Enemy->EndHeld(FVector::ZeroVector, 0.2f, true);
		return;
	}
	HeldLocal = Body->GetUnrealWorldTransform().InverseTransformPosition(Point);
	Handle->GrabComponentAtLocation(Skel, HeldBody, Point);
	Handle->SetTargetLocation(Point);

	Held = Enemy;
	Phase = EPhase::Holding;
	HandPos = Point;
	HandVel = Moving * 0.6f;                // it was moving: you have to stop it
	const UCameraComponent* Cam = GetCamera();
	LastCam = Cam ? Cam->GetComponentLocation() : Pawn->GetActorLocation();
	CamVel = FVector::ZeroVector;
	Steer = FVector2D::ZeroVector;
	StuckTime = 0.f;
	bPulling = false;
	Torn = 0.f;
	TearStage = 0;
	Escape = bFromBehind || bReeling ? 0.f : 0.12f;
	const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
	SlamUntil = -1.f;
	NextPull = Now + 0.4f;
	NextClaw = Now + 1.1f;
	if (bReeling)
	{
		Enemy->AddStun(0.4f);
	}
	SetHandsBusy(true);

	Pawn->OnGrabbedEnemy();
	Pawn->AddArmKick(FVector(-30.f, 0.f, -12.f), FVector(-12.f, 0.f, 0.f));
	Pawn->AddViewKick(1.2f);
	AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, Point, 0.6f, 900.f);
	AEnemy::ReportNoise(this, Point, 350.f, Pawn);
}

void UGrappleComponent::EndHold(bool bThrow, bool bBrokeFree)
{
	AMyFPSPawn* Pawn = GetPawn();
	AEnemy* Enemy = Held.Get();
	if (Handle)
	{
		Handle->ReleaseComponent();
	}
	Phase = EPhase::Idle;
	Cooldown = bBrokeFree ? 0.7f : 0.25f;
	Held.Reset();
	bPulling = false;
	Torn = 0.f;
	if (Pawn && Pawn->GetMelee() && Pawn->GetMelee()->GetWeapon())
	{
		Pawn->GetMelee()->GetWeapon()->SetHelp(false);
	}
	SetHandsBusy(false);
	if (!Enemy || !Pawn)
	{
		return;
	}

	const FVector Rel = HandVel - CamVel;
	const float Speed = static_cast<float>(Rel.Size());
	const bool bUpright = !Enemy->IsDead() && Enemy->IsBodyUpright() && Enemy->GetStun() < 0.6f;
	if (bBrokeFree)
	{
		// It wrenches itself loose and shoves you off
		Enemy->EndHeld(FVector::ZeroVector, 0.5f, bUpright);
		const FVector Away = (Pawn->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D();
		Pawn->AddBodyPush(Away * 260.f);
		Pawn->AddArmKick(FVector(-60.f, -30.f, -20.f), FVector(-30.f, -25.f, 35.f));
		Pawn->AddViewKick(4.f);
		Pawn->SpendStamina(10.f);
		if (!Enemy->IsDead())
		{
			UGameplayStatics::ApplyDamage(Pawn, Enemy->GetAttackDamage() * 0.4f, Enemy->GetController(), Enemy, UDamageType::StaticClass());
		}
		return;
	}
	if (bThrow && Speed > ThrowSpeed)
	{
		// The last push off the fingers, then it's momentum's problem
		const FVector V = (HandVel + Rel.GetSafeNormal() * 90.f).GetClampedToMaxSize(950.f);
		Enemy->EndHeld(V * 0.35f, 1.3f + Speed / 420.f, false);   // added to the speed it already has from your hand
		Pawn->AddArmKick(FVector(12.f, 8.f, 0.f), FVector(4.f, 6.f, -8.f));
		return;
	}
	Enemy->EndHeld(FVector::ZeroVector, 1.1f, bUpright);
}

// ------------------------------------------------------------------ every frame

void UGrappleComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AMyFPSPawn* Pawn = GetPawn();
	const UCameraComponent* Cam = GetCamera();
	if (!Pawn || !Cam || DeltaTime <= 0.f)
	{
		return;
	}
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	Cooldown = FMath::Max(0.f, Cooldown - Dt);
	const FVector CamPos = Cam->GetComponentLocation();
	CamVel = FMath::VInterpTo(CamVel, ((CamPos - LastCam) / DeltaTime).GetClampedToMaxSize(900.f), Dt, 18.f);
	LastCam = CamPos;

	if (static_cast<float>(GetWorld()->GetTimeSeconds()) < WatchUntil && !Pawn->IsDead())
	{
		if (AController* C = Pawn->GetController())
		{
			FRotator R = C->GetControlRotation();
			const float Pitch = static_cast<float>(FRotator::NormalizeAxis(R.Pitch));
			if (Pitch > WatchPitch)
			{
				R.Pitch = FMath::FInterpTo(Pitch, WatchPitch, Dt, 7.f);
				C->SetControlRotation(R);
			}
		}
	}

	if ((Pawn->IsDead() || Pawn->IsGrabbed()) && Phase != EPhase::Idle)
	{
		LetGo();
		return;
	}

	if (Phase == EPhase::Idle)
	{
		CandidateTimer -= DeltaTime;
		if (CandidateTimer <= 0.f)
		{
			CandidateTimer = 0.1f;
			if (!FindGrab(Candidate))
			{
				Candidate = FGrab();
			}
		}
		return;
	}

	if (Phase == EPhase::Reaching)
	{
		if (!Grab.Limb.IsValid() && !Grab.Crawler.IsValid() && (!Grab.Enemy.IsValid() || !Grab.Enemy->CanBeGrabbed()))
		{
			Phase = EPhase::Idle;
			return;
		}
		// People's hands travel on a minimum-jerk path: smooth away, smooth in, fastest in the middle
		ReachTime += DeltaTime;
		const float T = FMath::Clamp(ReachTime / FMath::Max(ReachSeconds, 0.05f), 0.f, 1.f);
		const float S = T * T * T * (10.f + T * (-15.f + 6.f * T));
		const FVector Start = Cam->GetComponentTransform().TransformPosition(FVector(28.f, -18.f, -34.f));
		HandPos = FMath::Lerp(Start, GrabPoint(Grab), S);
		if (T >= 1.f)
		{
			const FVector From = Cam->GetComponentTransform().TransformPosition(Shoulder);
			const float Dist = static_cast<float>(FVector::Dist(GrabPoint(Grab), From));
			const bool bLow = Grab.Limb.IsValid() || Grab.Crawler.IsValid() || Grab.Enemy->IsDead() || Grab.Enemy->GetBodyState() != EAHBodyState::Animated || Grab.Enemy->IsLying();
			if (Dist <= (bLow ? FloorReach : Reach() + 26.f))
			{
				Latch();
			}
			else if (ReachTime > ReachSeconds + 0.22f)
			{
				Phase = EPhase::Idle;      // it moved: a handful of air
				Cooldown = 0.25f;
				Pawn->AddArmKick(FVector(14.f, 0.f, -8.f), FVector::ZeroVector);
			}
		}
		return;
	}

	if (Phase == EPhase::Carrying)
	{
		TickCarrying(Dt);
		return;
	}
	TickHolding(Dt);
}

void UGrappleComponent::TickHolding(float Dt)
{
	AMyFPSPawn* Pawn = GetPawn();
	const UCameraComponent* Cam = GetCamera();
	UWorld* World = GetWorld();
	AEnemy* Enemy = Held.Get();
	USkeletalMeshComponent* Skel = Enemy ? Enemy->GetMesh() : nullptr;
	const FBodyInstance* Body = Skel ? Skel->GetBodyInstance(HeldBody) : nullptr;
	if (!Enemy || !Body || !Enemy->IsHeld())
	{
		EndHold(false, false);
		return;
	}
	const float Now = static_cast<float>(World->GetTimeSeconds());
	const FTransform Xf = Cam->GetComponentTransform();
	const FVector From = Xf.TransformPosition(Shoulder);
	const float Tone = Enemy->GetMuscleTone();
	const float Mass = Enemy->GetBodyMass();
	const bool bSlam = Now < SlamUntil;

	// ---- where you want it
	if (!bSteering)
	{
		Steer = FMath::Vector2DInterpTo(Steer, FVector2D::ZeroVector, Dt, 4.f);
	}
	const FVector2D Reach2 = Steer;
	FVector Local = HoldOffset() + FVector(-0.12f * static_cast<float>(Reach2.Size()), Reach2.X, Reach2.Y);
	if (Torn > 0.f)
	{
		// both arms and your back into it: in to your chest and away to the side
		const float Shake = FMath::PerlinNoise1D(Now * 13.f) * Torn;
		Local += FVector(-13.f * Torn + 2.5f * Shake, 11.f * FMath::Min(Torn * 4.f, 1.f) + 2.f * Shake, 5.f * Torn + 2.f * FMath::PerlinNoise1D(Now * 11.f + 40.f) * Torn);
	}
	FVector Target = bSlam ? From + SlamDir * (Reach() + 14.f) : Xf.TransformPosition(Local);
	const FVector Arm = Target - From;
	const float MaxArm = Reach() + (bSlam ? 14.f : 4.f);   // the shoulder comes round with a slam
	if (Arm.Size() > MaxArm)
	{
		Target = From + Arm.GetSafeNormal() * MaxArm;
	}

	// ---- the arm: a spring that can only pull as hard as an arm can, moving the body's mass
	const float Share = FMath::Lerp(LoadShareLimp, LoadShareAwake, Tone);
	const float M = ArmMassKg + Share * Mass;
	const float W = 2.f * UE_PI * HoldHz * (bSlam ? 2.4f : (bSteering ? 1.35f : 1.f));
	const float MaxForce = PullNewtons() * 100.f * (bSlam ? SlamPower : 1.f);          // N -> kg cm/s^2
	// a limp body is dead weight; with its feet (or its legs along the floor) under it, most of it isn't
	const float Height = static_cast<float>(HandPos.Z - (Pawn->GetActorLocation().Z - 88.f));
	const float Hangs = Mass * FMath::Lerp(FMath::GetMappedRangeValueClamped(FVector2f(60.f, 150.f), FVector2f(0.1f, 0.5f), Height), 0.12f, Tone);
	const FVector Weight(0.f, 0.f, -981.f * Hangs);
	const int32 Steps = 4;
	const float H = Dt / Steps;
	const FVector Before = HandPos;
	for (int32 i = 0; i < Steps; ++i)
	{
		FVector F = (Target - HandPos) * (M * W * W) - (HandVel - CamVel) * (2.f * HoldDamping * M * W);
		F = (F - Weight).GetClampedToMaxSize(MaxForce) + Weight;    // holding it up comes out of the same strength
		HandVel += F * (H / M);
		HandPos += HandVel * H;
	}
	HandVel = HandVel.GetClampedToMaxSize(1100.f);

	// ---- it doesn't want to be there
	if (Now > NextPull && Tone > 0.2f)
	{
		NextPull = Now + FMath::FRandRange(0.25f, 0.7f);
		const FVector Yank = (FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-0.7f, 0.2f))
			+ Xf.GetUnitAxis(EAxis::X) * 0.4f).GetSafeNormal();
		HandVel += Yank * (95.f * Tone);
		Pawn->AddArmKick(Xf.InverseTransformVectorNoScale(Yank) * (16.f * Tone), FVector(FMath::FRandRange(-6.f, 6.f), FMath::FRandRange(-6.f, 6.f), FMath::FRandRange(-9.f, 9.f)) * Tone);
		Pawn->AddBodyPush(FVector(Yank.X, Yank.Y, 0.f) * (28.f * Tone));   // it drags you about too
	}

	// ---- your hand can't go through walls
	FHitResult Wall;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(GrappleHand), false, GetOwner());
	Q.AddIgnoredActor(Enemy);
	FCollisionObjectQueryParams Solid;
	Solid.AddObjectTypesToQuery(ECC_WorldStatic);
	Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
	if (World->SweepSingleByObjectType(Wall, Before, HandPos, FQuat::Identity, Solid, FCollisionShape::MakeSphere(9.f), Q) && !Wall.bStartPenetrating)
	{
		HandPos = Wall.Location + Wall.ImpactNormal * 0.5f;
		const float Into = static_cast<float>(FVector::DotProduct(HandVel, Wall.ImpactNormal));
		if (Into < 0.f)
		{
			HandVel -= Wall.ImpactNormal * (Into * 1.15f);
		}
		if (bSlam)
		{
			SlamUntil = Now;
		}
	}

	// ---- jammed (its body is against something): your hand gets pulled back to it, and the grip can tear
	const FVector Spot = Body->GetUnrealWorldTransform().TransformPosition(HeldLocal);
	const FVector Gap = Spot - HandPos;
	const float GapLen = static_cast<float>(Gap.Size());
	if (GapLen > 11.f + 0.02f * static_cast<float>(HandVel.Size()))
	{
		HandPos += Gap * FMath::Min(1.f, Dt * 14.f);
		HandVel *= FMath::Max(0.f, 1.f - Dt * 9.f);
	}
	StuckTime = GapLen > 42.f ? StuckTime + Dt : 0.f;
	if (StuckTime > 0.22f || FVector::Dist(HandPos, From) > Reach() + 75.f)
	{
		EndHold(false, false);
		return;
	}
	Handle->SetTargetLocation(HandPos);
	Enemy->SetHolderHand(HandPos - Xf.GetUnitAxis(EAxis::X) * 14.f, Grab.Zone == EAHHitZone::Neck || Grab.Zone == EAHHitZone::Head || Grab.Zone == EAHHitZone::Torso);

	// Driven into the floor: let go at the bottom (or when the push has run out)
	const float AboveFloor = static_cast<float>(HandPos.Z - (Pawn->GetActorLocation().Z - 88.f));
	if (bSlam && SlamDir.Z < -0.5f && HandVel.Z < -200.f && (AboveFloor < 42.f || Now > SlamUntil - 0.03f))
	{
		EndHold(true, false);
		return;
	}

	TickPull(Dt);
	if (Phase != EPhase::Holding)
	{
		return;     // it came off
	}

	// ---- how long you can keep this up
	const float Effort = FMath::Clamp((Share * Mass) / 45.f, 0.3f, 1.4f) + static_cast<float>((HandVel - CamVel).Size()) * 0.002f;
	Pawn->SpendStamina(StaminaPerSecond * Effort * Dt);
	if (Pawn->GetStamina() <= 0.5f)
	{
		EndHold(false, !Enemy->IsDead() && Tone > 0.35f);
		return;
	}
	if (Enemy->IsDead())
	{
		Escape = 0.f;
		return;
	}
	float Seconds = TorsoHoldSeconds;
	switch (Grab.Zone)
	{
	case EAHHitZone::Neck: Seconds = NeckHoldSeconds; break;
	case EAHHitZone::Head: Seconds = HeadHoldSeconds; break;
	case EAHHitZone::Torso: break;
	default: Seconds = LimbHoldSeconds; break;
	}
	Seconds *= (bFromBehind ? 1.5f : 1.f) * FMath::Lerp(1.7f, 1.f, Enemy->GetHealth01())
		* FMath::Lerp(0.6f, 1.f, Pawn->GetStamina() / FMath::Max(Pawn->GetMaxStamina(), 1.f));
	Escape = Tone > 0.3f ? Escape + Dt * Tone / FMath::Max(Seconds, 0.5f) : FMath::Max(0.f, Escape - Dt * 0.25f);
	if (Escape >= 1.f)
	{
		EndHold(false, true);
		return;
	}

	// A throat or a head leaves it nothing to hit you with. By the collar or an arm, it still has the other one.
	if (Now > NextClaw && Tone > 0.4f)
	{
		NextClaw = Now + FMath::FRandRange(1.2f, 1.9f);
		const bool bArmHold = Grab.Zone == EAHHitZone::ArmL || Grab.Zone == EAHHitZone::ArmR;
		const bool bFreeArm = !Enemy->IsArmBroken(true) || !Enemy->IsArmBroken(false);
		if (!bFromBehind && bFreeArm && (Grab.Zone == EAHHitZone::Torso || bArmHold))
		{
			UGameplayStatics::ApplyDamage(Pawn, Enemy->GetAttackDamage() * 0.35f, Enemy->GetController(), Enemy, UDamageType::StaticClass());
		}
	}
}

// ------------------------------------------------------------------ out

void UGrappleComponent::OnBodySlammed(AEnemy* Enemy, const FHitResult& Hit, float Speed, EAHHitZone Zone)
{
	AMyFPSPawn* Pawn = GetPawn();
	USkeletalMeshComponent* Skel = Enemy ? Enemy->GetMesh() : nullptr;
	if (!Pawn || !Skel)
	{
		return;
	}
	const FVector P = Hit.ImpactPoint;
	FVector N = Hit.ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	if (FVector::DotProduct(N, Enemy->GetActorLocation() - P) < 0.f)
	{
		N = -N;    // out of the wall, towards the body
	}
	const float Hard = FMath::Clamp(Speed / 600.f, 0.2f, 1.4f);
	const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());

	// Bone and meat on whatever it was, plus the sound of what it was
	AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, P, Hard, 2600.f);
	const AHRealism::FSurfaceInfo& Info = AHRealism::Info(AHRealism::SurfaceFromHit(Hit));
	AHRealism::PlayAt(this, AHRealism::RandomVariant(Info.ImpactSound, Info.ImpactVariants), P, 0.7f * Hard, 0.62f, 2600.f);
	AEnemy::ReportNoise(this, P, FMath::Lerp(500.f, 1500.f, FMath::Min(Hard, 1.f)), Pawn);

	if (Phase == EPhase::Holding && Held.Get() == Enemy)
	{
		// it comes back up your arm
		Pawn->AddArmKick(FVector(-40.f, 0.f, 10.f) * Hard, FVector(-14.f, 0.f, FMath::FRandRange(-12.f, 12.f)) * Hard);
		Escape = FMath::Max(0.f, Escape - 0.18f * Hard);
	}
	if (UMeleeCombatComponent* Melee = Pawn->GetMelee(); Melee && Now - LastSlamFx > 0.12f)
	{
		LastSlamFx = Now;
		FHitResult Fake(Enemy, Skel, P + N * 5.f, N);
		Fake.ImpactPoint = P + N * 5.f;
		Fake.ImpactNormal = N;
		const bool bSkull = Zone == EAHHitZone::Head || Zone == EAHHitZone::Neck;
		Melee->PlayImpact(Fake, Speed * (bSkull ? 1.6f : 1.1f));
	}
}

bool UGrappleComponent::GetHand(FAHGrabHand& Out) const
{
	const UCameraComponent* Cam = GetCamera();
	if (const AAHLeftover* Arm = Phase == EPhase::Carrying ? Fist.Get() : (Phase == EPhase::Reaching ? Grab.Crawler.Get() : nullptr); Arm && Cam)
	{
		const FTransform Eyes = Cam->GetComponentTransform();
		const float Near = Phase == EPhase::Reaching ? FMath::Clamp(ReachTime / FMath::Max(ReachSeconds, 0.05f), 0.f, 1.f) : 1.f;
		Out.Centre = Phase == EPhase::Carrying ? Arm->GetGripPoint() : HandPos;
		Out.PalmDir = (Out.Centre - Eyes.TransformPosition(Shoulder)).GetSafeNormal(UE_SMALL_NUMBER, Eyes.GetUnitAxis(EAxis::X));
		Out.LimbAxis = Arm->GetAxis();
		if (FVector::DotProduct(Out.LimbAxis, Eyes.GetUnitAxis(EAxis::Z)) < 0.f) Out.LimbAxis = -Out.LimbAxis;
		Out.HandDir = FVector::CrossProduct(Out.PalmDir, Out.LimbAxis).GetSafeNormal(UE_SMALL_NUMBER, Eyes.GetUnitAxis(EAxis::Z));
		Out.Radius = FMath::Lerp(3.4f, 2.5f, Squeeze);
		Out.Curl = (0.8f + 0.2f * Squeeze) * Near;
		Out.bCylinder = Near >= 1.f;
		return true;
	}
	const AAHTornLimb* Limb = Phase == EPhase::Carrying ? Carried.Get() : (Phase == EPhase::Reaching ? Grab.Limb.Get() : nullptr);
	if (Limb && Cam)
	{
		const FTransform View = Cam->GetComponentTransform();
		const float T = Phase == EPhase::Reaching ? FMath::Clamp(ReachTime / FMath::Max(ReachSeconds, 0.05f), 0.f, 1.f) : 1.f;
		Out.Centre = Phase == EPhase::Carrying ? Limb->GetGripPoint() : HandPos;
		Out.PalmDir = (Out.Centre - View.TransformPosition(Shoulder)).GetSafeNormal(UE_SMALL_NUMBER, View.GetUnitAxis(EAxis::X));
		Out.LimbAxis = Limb->GetAxis();
		if (FVector::DotProduct(Out.LimbAxis, View.GetUnitAxis(EAxis::Z)) < 0.f)
		{
			Out.LimbAxis = -Out.LimbAxis;
		}
		Out.HandDir = FVector::CrossProduct(Out.PalmDir, Out.LimbAxis).GetSafeNormal(UE_SMALL_NUMBER, View.GetUnitAxis(EAxis::Z));
		Out.Radius = AHLimbs::IsArm(Limb->GetLimb()) ? 3.f : 4.f;
		Out.Curl = 0.8f * T;
		Out.bCylinder = T >= 1.f;
		return true;
	}
	const AEnemy* Enemy = Phase == EPhase::Holding ? Held.Get() : Grab.Enemy.Get();
	const USkeletalMeshComponent* Skel = Enemy ? Enemy->GetMesh() : nullptr;
	if (Phase == EPhase::Idle || !Cam || !Skel)
	{
		return false;
	}
	const FTransform Xf = Cam->GetComponentTransform();
	const FVector Fwd = Xf.GetUnitAxis(EAxis::X), Right = Xf.GetUnitAxis(EAxis::Y), Up = Xf.GetUnitAxis(EAxis::Z);
	const FVector From = Xf.TransformPosition(Shoulder);

	Out.Centre = HandPos;
	if (Phase == EPhase::Holding)
	{
		// exactly where the physics has the bit you're holding, so the fingers never slide on it
		if (const FBodyInstance* Body = Skel->GetBodyInstance(HeldBody))
		{
			Out.Centre = Body->GetUnrealWorldTransform().TransformPosition(HeldLocal);
		}
	}
	const FVector Push = (Out.Centre - From).GetSafeNormal(UE_SMALL_NUMBER, Fwd);
	const float T = Phase == EPhase::Reaching ? FMath::Clamp(ReachTime / FMath::Max(ReachSeconds, 0.05f), 0.f, 1.f) : 1.f;

	auto Clamp = [&](const FVector& HandDir, float Radius, float Curl)
	{
		// palm faces what it's grabbing; the hand lies across that
		Out.PalmDir = Push;
		Out.HandDir = (HandDir - Push * FVector::DotProduct(HandDir, Push)).GetSafeNormal(UE_SMALL_NUMBER, Up);
		Out.Radius = Radius;
		// people open the hand widest about 60% of the way there, then close it as it slows down
		Out.Curl = T < 0.6f ? FMath::Lerp(0.25f, 0.f, FMath::SmoothStep(0.f, 0.6f, T)) : FMath::Lerp(0.f, Curl, FMath::SmoothStep(0.6f, 1.f, T));
	};
	switch (Grab.Zone)
	{
	case EAHHitZone::Neck:
		Clamp(Up * 0.75f - Right * 0.55f + Fwd * 0.4f, 5.f, 0.5f);      // web of the hand on the throat
		if (T >= 1.f && Phase == EPhase::Holding)
		{
			const FVector N0 = Skel->GetSocketLocation(Grab.Bone);
			const FVector N1 = Grab.Next.IsNone() ? N0 + Up : Skel->GetSocketLocation(Grab.Next);
			Out.LimbAxis = (N1 - N0).GetSafeNormal(UE_SMALL_NUMBER, Up);
			// only while its head is more or less the right way up in front of you
			Out.bThroat = FVector::DotProduct(Out.LimbAxis, Up) > 0.35f && FMath::Abs(FVector::DotProduct(Out.LimbAxis, Push)) < 0.8f;
		}
		break;
	case EAHHitZone::Head:
		Clamp(Up + Fwd * 0.3f, 9.f, 0.3f);
		break;
	case EAHHitZone::Torso:
		Clamp(Up * 0.8f + Fwd * 0.5f, 9.f, 0.85f);                      // a fistful of it
		break;
	default:
	{
		Out.bCylinder = T >= 1.f;
		const FVector A = Skel->GetSocketLocation(Grab.Bone);
		const FVector B = Grab.Next.IsNone() ? A + Up : Skel->GetSocketLocation(Grab.Next);
		Out.LimbAxis = (B - A).GetSafeNormal(UE_SMALL_NUMBER, Up);
		if (FVector::DotProduct(Out.LimbAxis, Up + Right * 0.4f) < 0.f)
		{
			Out.LimbAxis = -Out.LimbAxis;                                // thumb uppermost
		}
		const bool bLeg = Grab.Zone == EAHHitZone::LegL || Grab.Zone == EAHHitZone::LegR;
		Clamp(FVector::CrossProduct(Push, Out.LimbAxis), bLeg ? 4.4f : 3.6f, 0.8f);
		break;
	}
	}
	return true;
}

FString UGrappleComponent::GetPrompt() const
{
	if (Phase == EPhase::Holding)
	{
		if (CanPull())
		{
			return bPulling ? TEXT("Pull") : TEXT("Hold LMB: pull it off   RMB: swing   let go: drop");
		}
		return bSteering ? TEXT("Move mouse: swing   LMB: slam   let go: throw") : TEXT("RMB: swing   LMB: hit   let go: drop");
	}
	if (Phase == EPhase::Carrying)
	{
		return Fist.IsValid() ? TEXT("Hold LMB: crush it   let go: throw") : GetDoorToJam() ? TEXT("Let go: through the door handles") : TEXT("Let go: throw");
	}
	if (Phase == EPhase::Idle && Candidate.Crawler.IsValid())
	{
		return Candidate.Crawler->IsOnYou() ? TEXT("[V]  TEAR IT OFF") : TEXT("[V]  Grab it");
	}
	if (Phase == EPhase::Idle && Candidate.Limb.IsValid())
	{
		return AHLimbs::IsArm(Candidate.Limb->GetLimb()) ? TEXT("[V]  Pick up the arm") : TEXT("[V]  Pick up the leg");
	}
	if (Phase == EPhase::Idle && Candidate.Enemy.IsValid() && TimesGrabbed < 3)       // you know by now
	{
		return FString::Printf(TEXT("[V]  Grab %s"), AEnemy::ZoneName(Candidate.Zone));
	}
	return FString();
}

// ------------------------------------------------------------------ taking pieces off

bool UGrappleComponent::CanPull() const
{
	const AMyFPSPawn* Pawn = GetPawn();
	const AEnemy* Enemy = Held.Get();
	if (Phase != EPhase::Holding || !Pawn || !Enemy || bSteering)
	{
		return false;
	}
	const UMeleeCombatComponent* Melee = Pawn->GetMelee();
	const bool bFree = Pawn->IsMeleeEquipped() ? (Melee && Melee->GetWeapon() && Melee->GetWeapon()->IsUnarmed()) : Pawn->GetCurrentGun() == nullptr;
	const bool bArm = Grab.Zone == EAHHitZone::ArmL || Grab.Zone == EAHHitZone::ArmR, bLeg = Grab.Zone == EAHHitZone::LegL || Grab.Zone == EAHHitZone::LegR;
	const bool bLeft = Grab.Zone == EAHHitZone::ArmL || Grab.Zone == EAHHitZone::LegL;
	return bFree && (bArm || bLeg) && Enemy->CanLose(AHLimbs::Make(bArm, bLeft, true));
}

bool UGrappleComponent::PressPull()
{
	if (Phase == EPhase::Carrying && Fist.IsValid())
	{
		bPulling = true;
		return true;
	}
	if (!CanPull())
	{
		return false;
	}
	bPulling = true;
	return true;
}

void UGrappleComponent::TickPull(float Dt)
{
	AMyFPSPawn* Pawn = GetPawn();
	AEnemy* Enemy = Held.Get();
	const UCameraComponent* Cam = GetCamera();
	USkeletalMeshComponent* Skel = Enemy ? Enemy->GetMesh() : nullptr;
	if (!Pawn || !Skel || !Cam)
	{
		return;
	}
	AMeleeWeapon* Hands = Pawn->GetMelee() ? Pawn->GetMelee()->GetWeapon() : nullptr;
	if (!bPulling || !CanPull() || Pawn->GetStamina() < 2.f)
	{
		if (Hands) Hands->SetHelp(false);
		bPulling = false;
		Torn = FMath::Max(0.f, Torn - Dt * 0.9f);
		if (Torn <= 0.f)
		{
			TearStage = 0;
		}
		return;
	}
	const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
	const bool bArm = Grab.Zone == EAHHitZone::ArmL || Grab.Zone == EAHHitZone::ArmR;
	const bool bLeft = Grab.Zone == EAHHitZone::ArmL || Grab.Zone == EAHHitZone::LegL;
	const bool bBroken = bArm ? Enemy->IsArmBroken(bLeft) : Enemy->IsLegBroken(bLeft);
	const float Fresh = FMath::Lerp(0.55f, 1.f, Pawn->GetStamina() / FMath::Max(Pawn->GetMaxStamina(), 1.f));
	const float Need = (bArm ? TearArmSeconds : TearLegSeconds) * (bBroken ? 0.55f : 1.f) * (Enemy->IsDead() ? 0.75f : 1.f) / Fresh;
	Torn += Dt / FMath::Max(Need, 0.2f);
	Pawn->SpendStamina(TearStaminaPerSecond * Dt);
	Escape = FMath::Max(0.f, Escape - Dt * 0.12f);       // it's got other things on its mind

	// your boot (or your knee) goes in its ribs: what you pull one way, you push the other
	const FName Chest = Enemy->FindBodyBone(TEXT("spine_04"));
	if (!Chest.IsNone())
	{
		const FVector Away = (Skel->GetSocketLocation(Chest) - Pawn->GetActorLocation()).GetSafeNormal2D();
		Skel->AddForce(Away * (900.f * Torn), Chest, true);
	}

	FVector Point = HandPos, Dir = FVector::DownVector;
	const EAHLimb Upper = AHLimbs::Make(bArm, bLeft, true), Outer = AHLimbs::Make(bArm, bLeft, false);
	// Pulled by the wrist it goes at the elbow; already broken, or held higher up, it goes near the shoulder
	const bool bHigh = Enemy->HasLost(Outer) || bBroken || Grab.Bone.ToString().StartsWith(TEXT("upperarm"));
	const EAHLimb At = bHigh ? Upper : Outer;
	AHLimbs::Where(Skel, At, Point, Dir);

	// the other hand takes it higher up, and you look at what you're doing
	if (Hands)
	{
		Hands->SetHelp(true, HandPos + (Point - HandPos).GetSafeNormal() * 11.f + Cam->GetRightVector() * 3.5f);
	}
	if (AController* C = Pawn->GetController())
	{
		const FRotator Look = (FMath::Lerp(HandPos, Point, 0.6f) - Cam->GetComponentLocation()).Rotation();
		const FRotator Is = C->GetControlRotation();
		FRotator To = FMath::RInterpTo(Is, FRotator(FMath::Clamp(static_cast<float>(FRotator::NormalizeAxis(Look.Pitch)) + 9.f, -50.f, 10.f), Look.Yaw, Is.Roll), Dt, 2.6f);
		C->SetControlRotation(To);
	}

	if (Now > NextStrain)
	{
		NextStrain = Now + FMath::FRandRange(0.10f, 0.24f);
		Pawn->AddArmKick(FVector(FMath::FRandRange(-26.f, 6.f), FMath::FRandRange(-16.f, 16.f), FMath::FRandRange(-10.f, 14.f)) * (0.4f + Torn), FVector(FMath::FRandRange(-7.f, 7.f), FMath::FRandRange(-7.f, 7.f), FMath::FRandRange(-9.f, 9.f)) * (0.4f + Torn));
		Pawn->AddViewKick(0.35f + 0.9f * Torn);
		if (!Enemy->IsDead())
		{
			Enemy->AddStun(0.05f);
		}
	}
	// skin first, then the joint, then all of it at once
	if (TearStage == 0)
	{
		TearStage = 1;
		AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, Point, 1.f, 1500.f);
	}
	else if (TearStage == 1 && Torn > 0.34f)
	{
		TearStage = 2;
		AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Flesh_Tear"), 4), Point, 0.55f, 1.25f, 1800.f);
	}
	else if (TearStage == 2 && Torn > 0.66f)
	{
		TearStage = 3;
		AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, Point, 1.f, 2600.f);
		Pawn->AddViewKick(3.f);
	}
	if (Torn < 1.f)
	{
		return;
	}

	const FVector Pull = (Pawn->GetActorLocation() - Skel->GetSocketLocation(Chest.IsNone() ? Grab.Bone : Chest)).GetSafeNormal2D() * 210.f + FVector(0.f, 0.f, 60.f);
	TearStage = 0;
	EndHold(false, false);
	AAHTornLimb* Off = Enemy->TakeLimb(At, Pull, Pawn);
	// all that pull with nothing on the end of it any more
	Pawn->AddBodyPush(Pull.GetSafeNormal2D() * 240.f);
	Pawn->AddArmKick(FVector(-85.f, -20.f, 25.f), FVector(-22.f, -10.f, 14.f));
	Pawn->AddViewKick(5.f);
	if (Off && bButton)
	{
		Carry(Off);
	}
}

void UGrappleComponent::Carry(AAHTornLimb* Limb)
{
	AMyFPSPawn* Pawn = GetPawn();
	UAHLimbMeshComponent* Mesh = Limb ? Limb->GetMesh() : nullptr;
	if (!Pawn || !Mesh || !Handle || !Mesh->GetBodyInstance(Limb->GetGripBone()))
	{
		return;
	}
	Carried = Limb;
	CarryTime = 0.f;
	Limb->SetHeld(true);
	HandPos = Limb->GetGripPoint();
	HandVel = FVector::ZeroVector;
	Handle->GrabComponentAtLocation(Mesh, Limb->GetGripBone(), HandPos);
	Handle->SetTargetLocation(HandPos);
	Phase = EPhase::Carrying;
	SetHandsBusy(true);
	AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, HandPos, 0.7f, 700.f);
}

void UGrappleComponent::TickFist(float Dt)
{
	AMyFPSPawn* Pawn = GetPawn();
	const UCameraComponent* Cam = GetCamera();
	AAHLeftover* Arm = Fist.Get();
	if (!Pawn || !Cam || !Arm || Arm->GetMood() != EAHLeftoverMood::Held)
	{
		Drop(false);
		return;
	}
	FistTime += bPulling ? 0.f : Dt;
	const bool bSqueezing = bPulling;
	const float Fresh = FMath::Lerp(0.4f, 1.f, Pawn->GetStamina() / FMath::Max(Pawn->GetMaxStamina(), 1.f));
	Squeeze = FMath::Clamp(Squeeze + Dt * (bSqueezing ? Fresh / FMath::Max(CrushSeconds, 0.1f) : -0.7f), 0.f, 1.f);
	const FTransform View = Cam->GetComponentTransform();
	const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
	// it pulls at you, and the harder you squeeze the more your own arm shakes
	const FVector Shake(FMath::PerlinNoise1D(Now * 17.f), FMath::PerlinNoise1D(Now * 15.f + 30.f), FMath::PerlinNoise1D(Now * 19.f + 70.f));
	const FVector Want = View.TransformPosition(FVector(44.f - 6.f * Squeeze, -10.f + 5.f * Squeeze, -17.f + 4.f * Squeeze) + Shake * (1.8f + 2.2f * Squeeze));
	const float W = 2.f * UE_PI * 4.2f, H = Dt / 4.f;
	for (int32 i = 0; i < 4; ++i)
	{
		HandVel += ((Want - HandPos) * (W * W) - (HandVel - CamVel) * (2.f * 0.8f * W)) * H;
		HandPos += HandVel * H;
	}
	CarryTime += Dt;
	if (CarryTime > 0.7f && FVector::DistSquared(HandPos, Want) > FMath::Square(75.f))
	{
		HandPos = Want;
		HandVel = CamVel;
	}
	Arm->HoldAt(HandPos, View.GetUnitAxis(EAxis::X), Squeeze);
	if (bSqueezing)
	{
		Pawn->SpendStamina(12.f * Dt);
		if (Now > NextStrain)
		{
			NextStrain = Now + FMath::FRandRange(0.12f, 0.24f);
			Pawn->AddViewKick(0.4f + Squeeze);
			AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Flesh_Squeeze"), 3), HandPos, 0.4f + 0.5f * Squeeze, 1.25f - 0.35f * Squeeze, 900.f);
		}
		if (Squeeze >= 1.f)
		{
			Arm->Crush(HandPos, View.GetUnitAxis(EAxis::X), Pawn);
			Pawn->AddArmKick(FVector(30.f, 0.f, -18.f), FVector(10.f, 0.f, 0.f));
			Pawn->AddViewKick(4.f);
			Drop(false);
			return;
		}
	}
	else if (FistTime > SlipSeconds)
	{
		// it's had time to work a finger under yours
		Fist.Reset();
		Drop(false);
		Arm->LetFly(View.GetUnitAxis(EAxis::X) * 130.f);
		Pawn->AddArmKick(FVector(-50.f, -20.f, -16.f), FVector(-20.f, -12.f, 14.f));
	}
}

void UGrappleComponent::TickCarrying(float Dt)
{
	if (Fist.IsValid())
	{
		TickFist(Dt);
		return;
	}
	const UCameraComponent* Cam = GetCamera();
	const AAHTornLimb* Limb = Carried.Get();
	if (!Limb || !Cam)
	{
		Drop(false);
		return;
	}
	// a few kilos of dead weight: the hand gets there a little late, and it swings on the end of it
	const FVector Want = Cam->GetComponentTransform().TransformPosition(FVector(43.f, -17.f, -23.f));
	const float W = 2.f * UE_PI * 3.2f;
	const int32 Steps = 4;
	const float H = Dt / Steps;
	for (int32 i = 0; i < Steps; ++i)
	{
		HandVel += ((Want - HandPos) * (W * W) - (HandVel - CamVel) * (2.f * 0.8f * W)) * H;
		HandPos += HandVel * H;
	}
	CarryTime += Dt;
	const bool bLifting = CarryTime < 0.7f;     // it's coming up off the floor: that's a metre and more
	if (!bLifting && FVector::DistSquared(HandPos, Want) > FMath::Square(60.f))
	{
		HandPos = Want;
		HandVel = CamVel;
	}
	Handle->SetTargetLocation(HandPos);
	if (FVector::DistSquared(Limb->GetGripPoint(), HandPos) > FMath::Square(bLifting ? 160.f : 70.f))
	{
		Drop(false);        // caught on something
	}
}

bool UGrappleComponent::CanBite() const
{
	const AAHTornLimb* Limb = Carried.Get();
	return Phase == EPhase::Carrying && Limb && Limb->CanBite() && Cooldown <= 0.f;
}

void UGrappleComponent::Bite()
{
	AMyFPSPawn* Pawn = GetPawn();
	AAHTornLimb* Limb = Carried.Get();
	if (!Pawn || !CanBite())
	{
		return;
	}
	Limb->Bite();
	Cooldown = 0.75f;
	Pawn->Eat(15.f);
	if (Pawn->GetArmForm()) Pawn->GetArmForm()->Swallow(Limb->Meat);
	const FVector Mouth = Pawn->GetPawnViewLocation() + Pawn->GetActorForwardVector() * 14.f - FVector(0.f, 0.f, 9.f);
	HandVel += (Mouth - HandPos) * 9.f;
	Pawn->AddViewKick(1.6f);
	Pawn->AddBodyDip(-22.f);
	AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Flesh_Tear"), 4), Mouth, 0.5f, 1.35f, 700.f);
	AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, Mouth, 0.7f, 600.f);
	if (UAHFxComponent* Fx = AHLimbs::Fx(this))
	{
		Fx->Blood(Mouth, FVector(0.f, 0.f, -60.f), 5, 0.6f);
	}
}

void UGrappleComponent::Drop(bool bThrow)
{
	AMyFPSPawn* Pawn = GetPawn();
	const UCameraComponent* Cam = GetCamera();
	AAHTornLimb* Limb = Carried.Get();
	AAHLeftover* Arm = Fist.Get();
	if (Handle)
	{
		Handle->ReleaseComponent();
	}
	Carried.Reset();
	Fist.Reset();
	Squeeze = 0.f;
	bPulling = false;
	Phase = EPhase::Idle;
	Cooldown = 0.3f;
	SetHandsBusy(false);
	if (Pawn && !Pawn->HasArm(true) && Pawn->GetMelee())
	{
		Pawn->GetMelee()->SetOffhandBusy(true, nullptr);
	}
	if (Arm && Pawn && Cam)
	{
		Arm->LetFly(bThrow ? Cam->GetForwardVector() * (LimbThrowSpeed * 0.95f) + FVector(0.f, 0.f, 120.f) + CamVel * 0.6f : Cam->GetForwardVector() * 60.f);
		if (bThrow)
		{
			Pawn->AddArmKick(FVector(55.f, 12.f, 20.f), FVector(14.f, 0.f, 0.f));
			Pawn->SpendStamina(5.f);
			AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Melee_Whoosh"), 2), HandPos, 0.6f, 0.8f, 900.f);
		}
	}
	if (!Limb)
	{
		return;
	}
	Limb->SetHeld(false);
	if (bThrow && Pawn && Cam)
	{
		Limb->Throw(Cam->GetForwardVector() * LimbThrowSpeed + FVector(0.f, 0.f, 130.f) + CamVel * 0.6f, Pawn);
		Pawn->AddArmKick(FVector(55.f, 12.f, 20.f), FVector(14.f, 0.f, 0.f));
		Pawn->SpendStamina(5.f);
		AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Melee_Whoosh"), 2), HandPos, 0.6f, 0.8f, 900.f);
	}
}
