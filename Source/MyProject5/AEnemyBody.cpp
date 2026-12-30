// AEnemyBody.cpp
// The physical half of AEnemy: weak points, broken limbs, staggers, and the "living ragdoll" it becomes when
// you get hold of it or put it on the floor. Docs/GRAPPLE.md has the reasoning and the real-world numbers.
//
//   Animated --(grabbed)--> Held --(let go on its feet)--> GettingUp (standing) --> Animated
//                            |---(thrown / slammed down)--> Down --> GettingUp (off the floor) --> Animated
//
// While it isn't Animated every body simulates, and UPhysicalAnimationComponent drives the joints towards the
// animated pose with a strength that follows how much fight it has left (MuscleTone). Stunned or dead = limp.

#include "AEnemy.h"
#include "AHLimbs.h"
#include "AHMetaHumanBodyComponent.h"
#include "GauntAnimInstance.h"
#include "GrappleComponent.h"
#include "RealismUtils.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicalAnimationComponent.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "ReferenceSkeleton.h"
#include "TimerManager.h"
#include "HAL/IConsoleManager.h"
#include "PhysicsEngine/ConstraintInstance.h"

// ------------------------------------------------------------------ which part of the body

EAHHitZone AEnemy::ZoneFromBone(FName Bone)
{
    if (Bone.IsNone())
    {
        return EAHHitZone::None;
    }
    const FString B = Bone.ToString().ToLower();
    const bool bLeft = B.EndsWith(TEXT("_l")) || B.Contains(TEXT("_l_")) || B.Contains(TEXT("left"));
    auto Has = [&B](std::initializer_list<const TCHAR*> Words)
    {
        for (const TCHAR* W : Words)
        {
            if (B.Contains(W)) return true;
        }
        return false;
    };
    if (Has({ TEXT("head"), TEXT("jaw"), TEXT("face"), TEXT("skull") })) return EAHHitZone::Head;
    if (Has({ TEXT("neck") })) return EAHHitZone::Neck;
    if (Has({ TEXT("thigh"), TEXT("calf"), TEXT("foot"), TEXT("ball_"), TEXT("toe"), TEXT("leg") }))
    {
        return bLeft ? EAHHitZone::LegL : EAHHitZone::LegR;
    }
    if (Has({ TEXT("arm"), TEXT("hand"), TEXT("index"), TEXT("middle"), TEXT("ring_"), TEXT("pinky"), TEXT("thumb"), TEXT("wrist") }))
    {
        return bLeft ? EAHHitZone::ArmL : EAHHitZone::ArmR;
    }
    return EAHHitZone::Torso;
}

const TCHAR* AEnemy::ZoneName(EAHHitZone Zone)
{
    switch (Zone)
    {
    case EAHHitZone::Head:  return TEXT("head");
    case EAHHitZone::Neck:  return TEXT("throat");
    case EAHHitZone::Torso: return TEXT("collar");
    case EAHHitZone::ArmL:
    case EAHHitZone::ArmR:  return TEXT("arm");
    case EAHHitZone::LegL:
    case EAHHitZone::LegR:  return TEXT("leg");
    default:                return TEXT("body");
    }
}

FName AEnemy::FindBone(std::initializer_list<const TCHAR*> Names) const
{
    const USkeletalMeshComponent* Skel = GetMesh();
    if (!Skel) return NAME_None;
    for (const TCHAR* N : Names)
    {
        const FName Bone(N);
        if (Skel->GetBoneIndex(Bone) != INDEX_NONE) return Bone;
    }
    return NAME_None;
}

FName AEnemy::FindBodyBone(FName Bone) const
{
    const USkeletalMeshComponent* Skel = GetMesh();
    while (Skel && !Bone.IsNone())
    {
        if (Skel->GetBodyInstance(Bone)) return Bone;
        Bone = Skel->GetParentBone(Bone);
    }
    return NAME_None;
}

EAHHitZone AEnemy::ResolveZone(const FHitResult& Hit, const FVector& Dir) const
{
    const EAHHitZone ByBone = ZoneFromBone(Hit.BoneName);
    if (ByBone != EAHHitZone::None)
    {
        return ByBone;
    }
    const USkeletalMeshComponent* Skel = GetMesh();
    const FName Head = FindBone({ TEXT("head"), TEXT("Head") });
    const FName Neck = FindBone({ TEXT("neck_01"), TEXT("Neck") });
    const FName Hips = FindBone({ TEXT("pelvis"), TEXT("Hips") });
    if (!Skel || Head.IsNone() || Neck.IsNone() || Hips.IsNone())
    {
        return EAHHitZone::Torso;
    }

    // It was the capsule: carry the blow on through and see which limb it goes nearest to (relative to
    // how thick that limb is), using where the animation has actually put them this frame.
    const FVector Along = Dir.GetSafeNormal(UE_SMALL_NUMBER, -Hit.ImpactNormal);
    const FVector A0 = Hit.ImpactPoint - Along * 12.f;
    const FVector A1 = Hit.ImpactPoint + Along * 75.f;
    float BestScore = 1.e9f;
    EAHHitZone Best = EAHHitZone::Torso;
    auto Try = [&](const FVector& B0, const FVector& B1, float Radius, EAHHitZone Zone)
    {
        FVector P, Q;
        FMath::SegmentDistToSegmentSafe(A0, A1, B0, B1, P, Q);
        const float Score = static_cast<float>(FVector::Dist(P, Q)) / Radius;
        if (Score < BestScore)
        {
            BestScore = Score;
            Best = Zone;
        }
    };
    const FVector HeadP = Skel->GetSocketLocation(Head);
    const FVector NeckP = Skel->GetSocketLocation(Neck);
    const FVector HipsP = Skel->GetSocketLocation(Hips);
    const FVector Up = (HeadP - NeckP).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
    Try(HeadP + Up * 3.f, HeadP + Up * 14.f, 11.f, EAHHitZone::Head);
    Try(NeckP + Up * 2.f, HeadP, 6.5f, EAHHitZone::Neck);
    Try(HipsP, NeckP - Up * 6.f, 17.f, EAHHitZone::Torso);
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const TCHAR* X = Side == 0 ? TEXT("l") : TEXT("r");
        auto P = [&](const TCHAR* Base) { return Skel->GetSocketLocation(FName(*FString::Printf(TEXT("%s_%s"), Base, X))); };
        if (Skel->GetBoneIndex(FName(*FString::Printf(TEXT("upperarm_%s"), X))) == INDEX_NONE)
        {
            continue;
        }
        const EAHHitZone Arm = Side == 0 ? EAHHitZone::ArmL : EAHHitZone::ArmR;
        const EAHHitZone Leg = Side == 0 ? EAHHitZone::LegL : EAHHitZone::LegR;
        Try(P(TEXT("upperarm")), P(TEXT("lowerarm")), 6.f, Arm);
        Try(P(TEXT("lowerarm")), P(TEXT("hand")), 5.f, Arm);
        Try(P(TEXT("thigh")), P(TEXT("calf")), 9.f, Leg);
        Try(P(TEXT("calf")), P(TEXT("foot")), 7.f, Leg);
    }
    return Best;
}

float AEnemy::ZoneDamageScale(EAHHitZone Zone) const
{
    switch (Zone)
    {
    case EAHHitZone::Head: return HeadDamageScale;
    case EAHHitZone::Neck: return NeckDamageScale;
    case EAHHitZone::ArmL:
    case EAHHitZone::ArmR:
    case EAHHitZone::LegL:
    case EAHHitZone::LegR: return LimbDamageScale;
    default: return 1.f;
    }
}

// ------------------------------------------------------------------ taking a blow

bool AEnemy::IsStaggered() const
{
    const UWorld* W = GetWorld();
    return W && static_cast<float>(W->GetTimeSeconds()) < StaggerUntil;
}

void AEnemy::ReactToBlow(EAHHitZone Zone, float Amount, const FVector& Dir, bool bMelee)
{
    if (!bGrabbable || Amount < 1.f)
    {
        return;
    }
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const FVector Push = FVector(Dir.X, Dir.Y, 0.f).GetSafeNormal();
    float Stagger = 0.f;
    bool bDrop = false;
    float DropSeconds = 1.3f;

    auto Snap = [&](const FVector& Where)
    {
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, Where, 1.f, 2500.f);
    };

    switch (Zone)
    {
    case EAHHitZone::Head:
        Stagger = 0.4f + 0.02f * Amount;
        bDrop = bMelee && Amount >= HeadKnockdownDamage;
        DropSeconds = 2.2f;
        break;
    case EAHHitZone::Neck:
        Stagger = 0.9f;                          // can't breathe: everything else stops mattering
        break;
    case EAHHitZone::ArmL:
    case EAHHitZone::ArmR:
    {
        const int32 i = Zone == EAHHitZone::ArmL ? 0 : 1;
        Stagger = 0.2f;
        ArmInjury[i] += Amount;
        if (!bArmBroken[i] && ArmInjury[i] >= LimbBreakDamage)
        {
            bArmBroken[i] = true;
            Stagger = 0.8f;
            Snap(GetActorLocation());
            ApplyBrokenArms();
        }
        break;
    }
    case EAHHitZone::LegL:
    case EAHHitZone::LegR:
    {
        const int32 i = Zone == EAHHitZone::LegL ? 0 : 1;
        Stagger = 0.3f;
        LegInjury[i] += Amount;
        if (!bLegBroken[i] && LegInjury[i] >= LimbBreakDamage)
        {
            bLegBroken[i] = true;
            bDrop = true;                        // the knee goes and so does it
            Snap(GetActorLocation() - FVector(0.f, 0.f, 40.f));
        }
        break;
    }
    default:
        Stagger = 0.2f + 0.012f * Amount;
        break;
    }

    if (BodyState != EAHBodyState::Animated)
    {
        AddStun(Stagger * 0.8f);                 // in your hand or on the floor: it loses its fight instead
        return;
    }
    if (bDrop)
    {
        KnockDown(DropSeconds, Push * (120.f + 3.f * Amount));
        return;
    }

    // Reeling again straight after the last one works less well (no stun-locking it for ever)
    if (Now - LastStaggerTime < 1.2f)
    {
        Stagger *= 0.55f;
    }
    if (!bMelee)
    {
        Stagger *= 0.5f;
    }
    if (Hitting.What && Hitting.Stage != EAHBlow::Open && Stagger < 0.4f)
    {
        return;                                  // it's already coming. That won't stop it
    }
    LastStaggerTime = Now;
    StaggerUntil = FMath::Max(StaggerUntil, Now + FMath::Min(Stagger, 1.3f));
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        // momentum of a real blow, not a movie one: tens of cm/s, a step or two backwards
        Move->Velocity *= 0.25f;
        Move->AddImpulse(Push * FMath::Clamp(60.f + 5.f * Amount, 60.f, 260.f), true);
    }
}

void AEnemy::ApplyBrokenArms()
{
    // A broken arm hangs: just that arm simulates while the rest of the body keeps playing its animation
    USkeletalMeshComponent* Skel = GetMesh();
    if (bBodyPhysics || !Skel || !Skel->GetPhysicsAsset() || !(bArmBroken[0] || bArmBroken[1]))
    {
        return;
    }
    Skel->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    for (int32 i = 0; i < 2; ++i)
    {
        const FName Arm = FindBodyBone(i == 0 ? FindBone({ TEXT("upperarm_l"), TEXT("LeftArm") }) : FindBone({ TEXT("upperarm_r"), TEXT("RightArm") }));
        const bool bGone = !AHLimbs::Parts() ? false : HasLost(AHLimbs::Make(true, i == 0, false));      // what's left of that one still works
        if (bArmBroken[i] && !bGone && !Arm.IsNone() && ZoneFromBone(Arm) != EAHHitZone::Torso)
        {
            Skel->SetAllBodiesBelowSimulatePhysics(Arm, true, true);
            Skel->SetAllBodiesBelowPhysicsBlendWeight(Arm, 1.f, false, true);
        }
    }
}

// ------------------------------------------------------------------ animation -> living ragdoll

bool AEnemy::CanBeGrabbed() const
{
    const USkeletalMeshComponent* Skel = GetMesh();
    return bGrabbable && Skel && Skel->GetSkeletalMeshAsset() && Skel->GetPhysicsAsset()
        && BodyState != EAHBodyState::Held;
}

float AEnemy::GetBodyMass() const
{
    const USkeletalMeshComponent* Skel = GetMesh();
    const float M = Skel ? Skel->GetMass() : 80.f;
    return FMath::Clamp(M, 55.f, 110.f);
}

bool AEnemy::IsBodyUpright() const
{
    const USkeletalMeshComponent* Skel = GetMesh();
    if (!Skel || HeadBone.IsNone() || PelvisBone.IsNone())
    {
        return false;
    }
    const FVector H = Skel->GetSocketLocation(HeadBone), P = Skel->GetSocketLocation(PelvisBone);
    FHitResult Floor;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(EnemyFloor), false, this);
    if (AActor* Holder = BodyHolder.Get()) Q.AddIgnoredActor(Holder);
    const bool bFloor = GetWorld()->LineTraceSingleByChannel(Floor, P, P - FVector(0.f, 0.f, 160.f), ECC_WorldStatic, Q);
    return H.Z - P.Z > 34.f && bFloor && Floor.Distance > 62.f && Floor.Distance < 125.f;
}

/** What every joint of the nearest body will do, for when one's stuck somewhere it shouldn't be. */
static FAutoConsoleCommandWithWorldAndArgs CmdDieTest(TEXT("ah.DieTest"), TEXT("Kills a row of them, each with something different left out: ah.DieTest <class path>"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
{
    APawn* You = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
    UClass* What = Args.Num() ? LoadClass<AEnemy>(nullptr, *Args[0]) : AEnemy::StaticClass();
    if (!You || !What) return;
    static const int32 Without[] = { 0, 1, 2, 3, 4, 8, 16, 31 };
    for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(Without)); ++i)
    {
        const FVector At = You->GetActorLocation() + You->GetActorForwardVector() * (260. + 170. * (i / 4)) + You->GetActorRightVector() * (170. * (i % 4) - 255.);
        FActorSpawnParameters How;
        How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
        AEnemy* One = World->SpawnActor<AEnemy>(What, At, (You->GetActorLocation() - At).GetSafeNormal2D().Rotation(), How);
        if (!One) continue;
        One->DieWithout = Without[i];
        FTimerHandle Later;
        World->GetTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(One, [One, You]() { UGameplayStatics::ApplyDamage(One, 5000.f, You->GetController(), You, nullptr); }), 1.6f, false);
    }
}));

static FAutoConsoleCommandWithWorld CmdJoints(TEXT("ah.Joints"), TEXT("Says how far each joint of whoever's nearest can go"), FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    for (TActorIterator<AEnemy> It(World); It; ++It)
    {
        const USkeletalMeshComponent* Skel = It->GetMesh();
        if (!Skel) continue;
        for (const FConstraintInstance* C : Skel->Constraints)
        {
            if (!C) continue;
            UE_LOG(LogTemp, Log, TEXT("[joint] %s: swing1 %d %.0f, swing2 %d %.0f, twist %d %.0f, now %.0f %.0f %.0f"), *C->ConstraintBone1.ToString(), static_cast<int32>(C->GetAngularSwing1Motion()), C->GetAngularSwing1Limit(),
                static_cast<int32>(C->GetAngularSwing2Motion()), C->GetAngularSwing2Limit(), static_cast<int32>(C->GetAngularTwistMotion()), C->GetAngularTwistLimit(),
                FMath::RadiansToDegrees(C->GetCurrentSwing1()), FMath::RadiansToDegrees(C->GetCurrentSwing2()), FMath::RadiansToDegrees(C->GetCurrentTwist()));
        }
        return;
    }
}));

/** Nothing in it that pulls: the joints only drag, this hard. The muscles pull every joint to the middle of what it can do, and on somebody dead that's
 *  elbows and knees bent, lying there with everything in the air. */
void AEnemy::SlackenJoints(float Drag)
{
    USkeletalMeshComponent* Skel = GetMesh();
    if (!Skel) return;
    if (Muscles)
    {
        Muscles->DestroyComponent();
        Muscles = nullptr;
    }
    for (FConstraintInstance* C : Skel->Constraints)
    {
        if (!C) continue;
        C->SetAngularDriveMode(EAngularDriveMode::SLERP);
        C->SetOrientationDriveTwistAndSwing(false, false);
        C->SetOrientationDriveSLERP(false);
        C->SetAngularVelocityDriveTwistAndSwing(false, false);
        C->SetAngularVelocityDriveSLERP(true);
        C->SetAngularVelocityTarget(FVector::ZeroVector);
        C->SetAngularDriveParams(0.f, Drag, 0.f);
    }
}

void AEnemy::GiveMuscles()
{
    USkeletalMeshComponent* Skel = GetMesh();
    if (PelvisBone.IsNone()) PelvisBone = FindBodyBone(FindBone({ TEXT("pelvis"), TEXT("Hips") }));
    if (!Skel || PelvisBone.IsNone() || Muscles) return;
    // flesh damps itself: joints don't swing on like a string puppet's
    for (FBodyInstance* Part : Skel->Bodies)
    {
        if (Part)
        {
            Part->LinearDamping = 0.15f;
            Part->AngularDamping = bDead ? 2.f : 3.f;
            if (bDead)
            {
                // it comes down on its own shins, and they used to come out from under it like springs
                Part->SetMaxDepenetrationVelocity(45.f);
                if (!(DieWithout & 1)) Part->SetMaxAngularVelocityInRadians(6.5f, false);
            }
            Part->UpdateDampingProperties();
        }
    }
    if (bDead)
    {
        SlackFor = 0.f;
        SlackenJoints(DieWithout & 4 ? 0.f : 16.f);
        // his shins and feet don't push against the rest of him: he sits down on them, and they were squeezed out from under him into the air
        if (!(DieWithout & 16)) for (const TCHAR* Name : { TEXT("calf_l"), TEXT("calf_r"), TEXT("foot_l"), TEXT("foot_r"), TEXT("ball_l"), TEXT("ball_r") })
        {
            if (FBodyInstance* Part = Skel->GetBodyInstance(FName(Name))) Part->SetResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
        }
        return;
    }
    Muscles = NewObject<UPhysicalAnimationComponent>(this);
    Muscles->RegisterComponent();
    Muscles->SetSkeletalMeshComponent(Skel);
    FPhysicalAnimationData Drive;
    Drive.bIsLocalSimulation = true;         // joint against joint, like muscles - nothing holds it up from outside
    Drive.OrientationStrength = MuscleStrength;
    Drive.AngularVelocityStrength = MuscleStrength * 0.1f;
    Drive.PositionStrength = 0.f;
    Drive.VelocityStrength = 0.f;
    Drive.MaxLinearForce = 0.f;
    Drive.MaxAngularForce = 0.f;
    Muscles->ApplyPhysicalAnimationSettingsBelow(PelvisBone, Drive, true);
    AppliedTone = -1.f;
    SetMuscleTone(MuscleTone);
}

bool AEnemy::StartBodyPhysics()
{
    USkeletalMeshComponent* Skel = GetMesh();
    if (!Skel || !Skel->GetPhysicsAsset())
    {
        return false;
    }
    if (HeadBone.IsNone())
    {
        HeadBone = FindBodyBone(FindBone({ TEXT("head"), TEXT("Head") }));
        ChestBone = FindBodyBone(FindBone({ TEXT("spine_04"), TEXT("spine_03"), TEXT("Spine2"), TEXT("Spine1") }));
        PelvisBone = FindBodyBone(FindBone({ TEXT("pelvis"), TEXT("Hips") }));
        HandBone[0] = FindBodyBone(FindBone({ TEXT("hand_l"), TEXT("LeftHand") }));
        HandBone[1] = FindBodyBone(FindBone({ TEXT("hand_r"), TEXT("RightHand") }));
        if (PelvisBone.IsNone())
        {
            return false;
        }
        if (ChestBone.IsNone()) ChestBone = PelvisBone;
        if (HeadBone.IsNone()) HeadBone = ChestBone;
    }
    if (bDead && !bBodyPhysics)
    {
        GetWorldTimerManager().ClearTimer(TimerHandle_Ragdoll);   // still in its death clip: it's a ragdoll from now
        EnableRagdoll();
    }
    if (!bBodyPhysics)
    {
        const FVector Momentum = GetVelocity();
        MeshRest = Skel->GetRelativeTransform();
        if (UCharacterMovementComponent* Move = GetCharacterMovement())
        {
            Move->StopMovementImmediately();
            Move->DisableMovement();
        }
        GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Skel->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
        Skel->SetCollisionProfileName(TEXT("Ragdoll"));
        Skel->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
        Skel->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
        Skel->SetAllBodiesSimulatePhysics(true);
        Skel->SetSimulatePhysics(true);
        Skel->SetAllBodiesPhysicsBlendWeight(1.f);
        Skel->WakeAllRigidBodies();
        Skel->bBlendPhysics = true;
        Skel->SetAllPhysicsLinearVelocity(Momentum);
        bBodyPhysics = true;
        BodyPhysicsSince = static_cast<float>(GetWorld()->GetTimeSeconds());

        GiveMuscles();
    }
    // Anything it hits from now on reports back (slams)
    Skel->SetNotifyRigidBodyCollision(true);
    Skel->OnComponentHit.AddUniqueDynamic(this, &AEnemy::OnBodyHit);
    for (FVector& V : TrackedVel) V = FVector::ZeroVector;
    for (FVector& V : PeakVel) V = FVector::ZeroVector;
    ApplyMissingLimbs();
    return true;
}

void AEnemy::SetMuscleTone(float Tone)
{
    MuscleTone = FMath::Clamp(Tone, 0.f, 1.f);
    if (Muscles && FMath::Abs(MuscleTone - AppliedTone) > 0.02f)
    {
        AppliedTone = MuscleTone;
        Muscles->SetStrengthMultiplyer(FMath::Max(MuscleTone * MuscleTone, 0.002f));
    }
}

bool AEnemy::BeginHeld(AActor* Holder)
{
    if (!CanBeGrabbed() || !Holder)
    {
        return false;
    }
    if (bDormantNow)
    {
        Wake(false);
    }
    if (BodyState == EAHBodyState::GettingUp)
    {
        FinishGetUp();
    }
    ScreamUntil = -1.f;
    StaggerUntil = -1.f;
    CancelBlow();
    if (!StartBodyPhysics())
    {
        return false;
    }
    if (bDead)
    {
        SetLifeSpan(60.f);     // don't vanish out of your hand
    }
    if (BodyState == EAHBodyState::Animated)
    {
        const FVector ToHolder = Holder->GetActorLocation() - GetActorLocation();
        HeldFacing = FVector::DotProduct(GetActorForwardVector(), ToHolder.GetSafeNormal2D()) < -0.25f ? -1.f : 1.f;
    }
    BodyHolder = Holder;
    BodyState = EAHBodyState::Held;
    bClawAtHand = false;
    return true;
}

void AEnemy::EndHeld(const FVector& ThrowVelocity, float DownSeconds, bool bRecover)
{
    if (BodyState != EAHBodyState::Held)
    {
        return;
    }
    USkeletalMeshComponent* Skel = GetMesh();
    if (Skel && !ThrowVelocity.IsNearlyZero())
    {
        Skel->SetAllPhysicsLinearVelocity(ThrowVelocity, true);
    }
    BodyState = EAHBodyState::Down;
    bClawAtHand = false;
    DownUntil = static_cast<float>(GetWorld()->GetTimeSeconds()) + DownSeconds;
    if (bDead)
    {
        SetLifeSpan(15.f);
        return;
    }
    if (bRecover && CanStand())
    {
        BeginGetUp(true);
    }
}

void AEnemy::KnockDown(float Seconds, const FVector& Velocity)
{
    if (!bGrabbable || bDead)
    {
        return;
    }
    if (bDormantNow)
    {
        Wake(false);
    }
    if (BodyState == EAHBodyState::Held)
    {
        AddStun(Seconds * 0.5f);
        return;
    }
    if (BodyState == EAHBodyState::GettingUp)
    {
        FinishGetUp();
    }
    CancelBlow();
    if (!StartBodyPhysics())
    {
        StaggerUntil = static_cast<float>(GetWorld()->GetTimeSeconds()) + FMath::Min(Seconds, 1.2f);
        return;
    }
    BodyHolder.Reset();
    GetMesh()->SetAllPhysicsLinearVelocity(Velocity, true);
    Stun = FMath::Max(Stun, Seconds * 0.6f);
    BodyState = EAHBodyState::Down;
    DownUntil = static_cast<float>(GetWorld()->GetTimeSeconds()) + Seconds;
}

// ------------------------------------------------------------------ every frame

void AEnemy::TickBody(float DeltaTime)
{
    if (BodyState == EAHBodyState::Animated)
    {
        if (bDead && bBodyPhysics && SlackFor < 1.6f)
        {
            // it goes out of them, it isn't switched off: joints that give slowly, and then don't hold anything
            const float Was = SlackFor;
            SlackFor += DeltaTime;
            const float Left = 1.f - FMath::SmoothStep(0.05f, 0.65f, SlackFor);     // (any longer and it goes over like a plank, feet in the air)
            if (!(DieWithout & 4)) SlackenJoints(FMath::Lerp(1.2f, 16.f, Left * Left));
            // dead legs are a third of him and nothing's lifting them: thrown on his back they don't follow him over
            if (USkeletalMeshComponent* Skel = GetMesh(); Skel && !PelvisBone.IsNone())
            {
                const double Hips = Skel->GetBoneLocation(PelvisBone).Z;
                FVector Middle = Skel->GetPhysicsLinearVelocity(PelvisBone);
                if (FMath::FloorToInt(Was * 10.f) != FMath::FloorToInt(SlackFor * 10.f))
                {
                    const double Floor = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
                    UE_LOG(LogTemp, Log, TEXT("[die] %s without %d, %.1f s: middle %.0f off the floor, hips %.0f, head %.0f, feet %.0f %.0f, hands %.0f %.0f"), *GetName(), DieWithout, SlackFor, Skel->GetSkeletalCenterOfMass().Z - Floor, Hips - Floor,
                        Skel->GetBoneLocation(TEXT("head")).Z - Floor, Skel->GetBoneLocation(TEXT("foot_l")).Z - Floor, Skel->GetBoneLocation(TEXT("foot_r")).Z - Floor, Skel->GetBoneLocation(TEXT("hand_l")).Z - Floor, Skel->GetBoneLocation(TEXT("hand_r")).Z - Floor);
                }
                if (Middle.Z > 25. && !(DieWithout & 2)) { Middle.Z = 25.; Skel->SetPhysicsLinearVelocity(Middle, false, PelvisBone); }
                if (!(DieWithout & 2)) for (const TCHAR* Name : { TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"), TEXT("calf_r"), TEXT("foot_l"), TEXT("foot_r") })
                {
                    const FName Bone = FindBodyBone(FName(Name));
                    if (Bone.IsNone() || Bone == PelvisBone) continue;
                    const double Up = Skel->GetBoneLocation(Bone).Z - Hips;
                    if (Up > 4.) Skel->AddForce(FVector(0., 0., -1100. * FMath::Min(1., Up / 25.)), Bone, true);
                    // ...and whatever the joints make of the landing, nothing dead goes up faster than it could bounce
                    FVector Going = Skel->GetPhysicsLinearVelocity(Bone);
                    if (Going.Z > 35.) { Going.Z = 35.; Skel->SetPhysicsLinearVelocity(Going, false, Bone); }
                }
            }
            if (Was < 1.05f && SlackFor >= 1.05f && GetMesh())
            {
                for (FBodyInstance* Part : GetMesh()->Bodies)
                {
                    if (!Part) continue;
                    Part->AngularDamping = 1.2f;
                    Part->LinearDamping = 0.08f;
                    Part->UpdateDampingProperties();
                }
                GetMesh()->WakeAllRigidBodies();
            }
        }
        return;
    }
    USkeletalMeshComponent* Skel = GetMesh();
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (BodyState == EAHBodyState::GettingUp)
    {
        if (Now >= GetUpUntil)
        {
            FinishGetUp();
        }
        return;
    }
    if (!Skel || !bBodyPhysics)
    {
        return;
    }

    // How fast the important parts are going into this physics step: what a slam is judged by
    TrackedVel[0] = Skel->GetPhysicsLinearVelocity(HeadBone);
    TrackedVel[1] = Skel->GetPhysicsLinearVelocity(ChestBone);
    TrackedVel[2] = Skel->GetPhysicsLinearVelocity(PelvisBone);
    FeelForStops(DeltaTime);

    // The actor goes where the body goes, so the AI, the HUD and noises all know where it is
    const FVector Hips = Skel->GetSocketLocation(PelvisBone);
    SetActorLocation(Hips, false, nullptr, ETeleportType::TeleportPhysics);

    Stun = FMath::Max(0.f, Stun - DeltaTime * 0.6f);
    float Want = 0.f;
    if (!bDead)
    {
        const float Awake = 1.f - FMath::Clamp(Stun, 0.f, 1.f);
        Want = BodyState == EAHBodyState::Held
            ? Awake * FMath::Lerp(0.45f, 1.f, GetHealth01())
            : FMath::Max(0.12f, FMath::SmoothStep(DownUntil - 0.7f, DownUntil + 0.3f, Now) * 0.5f) * FMath::Max(Awake, 0.2f);
        if (BodyState == EAHBodyState::Down && !CanStand())
        {
            Want *= 0.45f;      // what it knows how to do is stand: too much of that and it folds up on the floor
        }
    }
    SetMuscleTone(FMath::FInterpTo(MuscleTone, Want, DeltaTime, Want < MuscleTone ? 9.f : 2.5f));

    if (BodyState == EAHBodyState::Held && !bDead)
    {
        // It keeps its feet under itself. Only the floor can push it up (ground reaction), so this needs a floor
        // in reach of its legs, and fades out when it's being swung faster than anyone could step.
        const float Calm = 1.f - FMath::SmoothStep(170.f, 420.f, static_cast<float>(TrackedVel[1].Size()));
        FHitResult Floor;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(EnemyFeet), false, this);
        if (AActor* Holder = BodyHolder.Get()) Q.AddIgnoredActor(Holder);
        if (Calm > 0.02f && MuscleTone > 0.15f
            && GetWorld()->LineTraceSingleByChannel(Floor, Hips + FVector(0.f, 0.f, 20.f), Hips - FVector(0.f, 0.f, 115.f), ECC_WorldStatic, Q))
        {
            const FVector Chest = Skel->GetSocketLocation(ChestBone);
            const FVector Head = Skel->GetSocketLocation(HeadBone);
            const float FloorZ = static_cast<float>(Floor.ImpactPoint.Z);
            const float K = MuscleTone * Calm;
            // hips under the shoulders, a little behind (it's leaning away from you), as high as its legs allow
            FVector Back = Chest - HolderHand;
            Back.Z = 0.f;
            const FVector Stand(Head.X + Back.X * 0.35f, Head.Y + Back.Y * 0.35f, FMath::Min(FloorZ + 80.f, Head.Z - 42.f));
            const FVector Drive = ((Stand - Hips) * 70.f - TrackedVel[2] * 11.f).GetClampedToMaxSize(2600.f);
            Skel->AddForce(Drive * (3.f * K), PelvisBone, true);        // x3: the hips take the legs with them
            const FVector StepAcross = (Skel->GetSocketLocation(FName(TEXT("thigh_r"))) - Skel->GetSocketLocation(FName(TEXT("thigh_l")))).GetSafeNormal2D();
            for (const TCHAR* Name : { TEXT("foot_l"), TEXT("foot_r") })
            {
                const FName Foot = FindBodyBone(FName(Name));
                if (Foot.IsNone() || Foot == PelvisBone) continue;
                const FVector P = Skel->GetSocketLocation(Foot);
                // one foot either side, on the floor. x6: the foot has the weight of the whole leg to bring down.
                const float Side = Name[5] == TEXT('l') ? -13.f : 13.f;
                const FVector To(Stand.X + StepAcross.X * Side, Stand.Y + StepAcross.Y * Side, FloorZ + 9.f);
                Skel->AddForce(((To - P) * FVector(30.f, 30.f, 70.f) - Skel->GetPhysicsLinearVelocity(Foot) * 11.f).GetClampedToMaxSize(2600.f) * (6.f * K), Foot, true);
            }
        }

        // It squares up to whoever has it (or, taken from behind, can't get round). Feet planted, hips and chest turn.
        const FName ShL = FindBone({ TEXT("upperarm_l"), TEXT("LeftArm") }), ShR = FindBone({ TEXT("upperarm_r"), TEXT("RightArm") });
        if (Calm > 0.02f && MuscleTone > 0.15f && BodyHolder.IsValid() && !ShL.IsNone() && !ShR.IsNone())
        {
            const FVector Across = Skel->GetSocketLocation(ShR) - Skel->GetSocketLocation(ShL);
            const FVector Facing = FVector::CrossProduct(Across, FVector::UpVector).GetSafeNormal2D();
            const FVector Want2 = (BodyHolder->GetActorLocation() - Hips).GetSafeNormal2D() * HeldFacing;
            if (!Facing.IsNearlyZero() && !Want2.IsNearlyZero())
            {
                const float Off = FMath::Atan2(static_cast<float>(FVector::CrossProduct(Facing, Want2).Z), static_cast<float>(FVector::DotProduct(Facing, Want2)));
                // the whole body goes round together, about the line from your hand to the floor
                const float Spin = 0.5f * static_cast<float>(Skel->GetPhysicsAngularVelocityInRadians(ChestBone).Z + Skel->GetPhysicsAngularVelocityInRadians(PelvisBone).Z);
                const float Turn = FMath::Clamp(Off * 55.f - Spin * 11.f, -45.f, 45.f) * MuscleTone * Calm;
                const FVector Axis = Skel->GetSocketLocation(HeadBone);
                for (FBodyInstance* Part : Skel->Bodies)
                {
                    if (!Part || !Part->IsInstanceSimulatingPhysics()) continue;
                    const FVector Arm = Part->GetCOMPosition() - Axis;
                    Part->AddForce(FVector(-Arm.Y, Arm.X, 0.f) * Turn, true, true);
                    Part->AddTorqueInRadians(FVector(0.f, 0.f, Turn), true, true);
                }
            }
        }

        // Both hands go for the hand that has it (a spring on each, ~11 rad/s)
        if (bClawAtHand && MuscleTone > 0.25f)
        {
            for (int32 i = 0; i < 2; ++i)
            {
                if (HandBone[i].IsNone() || bArmBroken[i]) continue;
                const FVector P = Skel->GetSocketLocation(HandBone[i]);
                const FVector V = Skel->GetPhysicsLinearVelocity(HandBone[i]) - TrackedVel[1];
                const FVector Accel = ((HolderHand - P) * 120.f - V * 14.f).GetClampedToMaxSize(6500.f) * MuscleTone;
                Skel->AddForce(Accel, HandBone[i], true);
                // muscles pull both ways: what drags the hands up drags the chest down
                if (const FBodyInstance* Palm = Skel->GetBodyInstance(HandBone[i]))
                {
                    Skel->AddForce(Accel * -Palm->GetBodyMass(), ChestBone, false);
                }
            }
        }
        // ...and it throws itself about
        if (Now > NextThrash && MuscleTone > 0.2f)
        {
            NextThrash = Now + FMath::FRandRange(0.3f, 0.8f);
            const FVector Side = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-0.4f, 0.3f)).GetSafeNormal();
            Skel->AddImpulse(Side * 130.f * MuscleTone, ChestBone, true);
            Skel->AddImpulse(Side * -80.f * MuscleTone, PelvisBone, true);
        }
    }

    // A body going this fast takes out whoever it goes into
    const float Speed = static_cast<float>(TrackedVel[1].Size());
    if (Speed > 330.f && Now - LastBowlTime > 0.35f)
    {
        const FVector Chest = Skel->GetSocketLocation(ChestBone);
        for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
        {
            AEnemy* Other = *It;
            if (Other == this || Other->bDead || Other->BodyState != EAHBodyState::Animated) continue;
            const FVector To = Other->GetActorLocation() - Chest;
            if (To.SizeSquared2D() < FMath::Square(72.f) && FMath::Abs(To.Z) < 110.f && FVector::DotProduct(To, TrackedVel[1]) > 0.f)
            {
                LastBowlTime = Now;
                UGameplayStatics::ApplyDamage(Other, Speed * 0.025f, nullptr, BodyHolder.Get(), UDamageType::StaticClass());
                Other->KnockDown(1.6f, TrackedVel[1] * 0.55f);
                if (!bDead)
                {
                    AddStun(0.6f);
                    UGameplayStatics::ApplyDamage(this, Speed * 0.02f, nullptr, BodyHolder.Get(), UDamageType::StaticClass());
                }
                break;
            }
        }
    }
    if (bDead)
    {
        return;
    }

    if (BodyState == EAHBodyState::Down && !CanStand())
    {
        DragAlong(DeltaTime);
        return;
    }
    if (BodyState == EAHBodyState::Down && Now >= DownUntil && Stun < 0.35f)
    {
        // settled (or it has been rolling about long enough): get up
        if (TrackedVel[2].SizeSquared() < FMath::Square(70.f) || Now > DownUntil + 3.f)
        {
            BeginGetUp(false);
        }
    }
}

void AEnemy::FeelForStops(float DeltaTime)
{
    // What injures you isn't the speed, it's how suddenly it stops. Head, chest and hips each remember how fast
    // they were just going; if that has gone in a frame or two and there's something solid there, that was a slam.
    const FName Bones[3] = { HeadBone, ChestBone, PelvisBone };
    const EAHHitZone Zones[3] = { EAHHitZone::Head, EAHHitZone::Torso, EAHHitZone::Torso };
    for (int32 i = 0; i < 3; ++i)
    {
        const FVector Was = PeakVel[i];
        const FVector Is = TrackedVel[i];
        PeakVel[i] = Is.SizeSquared() >= Was.SizeSquared() ? Is : FMath::Lerp(Was, Is, 1.f - FMath::Exp(-DeltaTime * 22.f));
        const float Speed = static_cast<float>(Was.Size());
        if (Speed < SlamMinSpeed) continue;
        const FVector Dir = Was / Speed;
        if (Speed - static_cast<float>(FVector::DotProduct(Is, Dir)) < Speed * 0.45f) continue;

        FHitResult Hit;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(EnemySlam), false, this);
        if (AActor* Holder = BodyHolder.Get()) Q.AddIgnoredActor(Holder);
        FCollisionObjectQueryParams Solid;
        Solid.AddObjectTypesToQuery(ECC_WorldStatic);
        Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
        const FVector P = GetMesh()->GetSocketLocation(Bones[i]);
        if (!GetWorld()->LineTraceSingleByObjectType(Hit, P - Dir * 8.f, P + Dir * 34.f, Solid, Q)) continue;
        PeakVel[i] = Is;
        TakeSlam(Hit, static_cast<float>(FMath::Abs(FVector::DotProduct(Was, Hit.ImpactNormal))), Zones[i], Bones[i]);
        if (!bBodyPhysics) return;
    }
}

void AEnemy::OnBodyHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
    FVector NormalImpulse, const FHitResult& Hit)
{
    if (!bBodyPhysics || OtherActor == this || !OtherComp)
    {
        return;
    }
    if (OtherActor && OtherActor->IsA<APawn>())
    {
        return;   // you, or another one of them (TickBody deals with bowling them over)
    }
    const EAHHitZone Zone = ZoneFromBone(Hit.MyBoneName);
    const bool bLimb = Zone == EAHHitZone::ArmL || Zone == EAHHitZone::ArmR || Zone == EAHHitZone::LegL || Zone == EAHHitZone::LegR;
    const FVector N = Hit.ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
    float Into = 0.f;
    if (Zone == EAHHitZone::Head || Zone == EAHHitZone::Neck)
    {
        Into = static_cast<float>(FMath::Abs(FVector::DotProduct(TrackedVel[0], N)));
    }
    else
    {
        Into = static_cast<float>(FMath::Max(FMath::Abs(FVector::DotProduct(TrackedVel[1], N)), FMath::Abs(FVector::DotProduct(TrackedVel[2], N))));
    }
    if (Into < SlamMinSpeed * (bLimb ? 1.7f : 1.f))
    {
        return;
    }
    TakeSlam(Hit, Into, Zone, Hit.MyBoneName);
}

void AEnemy::TakeSlam(const FHitResult& Hit, float Into, EAHHitZone Zone, FName Bone)
{
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (Now - LastSlamTime < 0.16f || Into < SlamMinSpeed || Now - BodyPhysicsSince < 0.25f)
    {
        return;
    }
    LastSlamTime = Now;
    const bool bLimb = Zone == EAHHitZone::ArmL || Zone == EAHHitZone::ArmR || Zone == EAHHitZone::LegL || Zone == EAHHitZone::LegR;
    const FVector N = Hit.ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);

    const float Over = (Into - SlamMinSpeed) / 100.f;
    const bool bSkull = Zone == EAHHitZone::Head || Zone == EAHHitZone::Neck;
    // Falling over by itself isn't being thrown: it knows how to land
    const float Amount = Over * SlamDamagePer100 * (bSkull ? 2.2f : (bLimb ? 0.35f : 1.f)) * (BodyHolder.IsValid() ? 1.f : 0.2f);
    AddStun(Over * (bSkull ? 0.5f : 0.22f) + 0.15f);

    if (AActor* Holder = BodyHolder.Get())
    {
        if (UGrappleComponent* Grapple = Holder->FindComponentByClass<UGrappleComponent>())
        {
            Grapple->OnBodySlammed(this, Hit, Into, Zone);
        }
    }
    if (!bDead)
    {
        FHitResult Self = Hit;
        Self.BoneName = Bone;
        AController* Who = BodyHolder.IsValid() ? BodyHolder->GetInstigatorController() : nullptr;
        UGameplayStatics::ApplyPointDamage(this, Amount, -N, Self, Who, BodyHolder.Get(), UDamageType::StaticClass());
    }
}

// ------------------------------------------------------------------ back to its feet

void AEnemy::BeginGetUp(bool bStanding)
{
    USkeletalMeshComponent* Skel = GetMesh();
    UCapsuleComponent* Cap = GetCapsuleComponent();
    UWorld* World = GetWorld();
    if (!Skel || !Cap || !World)
    {
        return;
    }
    const FVector Hips = Skel->GetSocketLocation(PelvisBone);
    const FVector Head = Skel->GetSocketLocation(HeadBone);

    // Which way it faces once the animation has it back
    FVector Facing = GetActorForwardVector();
    if (bStanding)
    {
        const FName L = FindBone({ TEXT("upperarm_l"), TEXT("LeftArm") }), R = FindBone({ TEXT("upperarm_r"), TEXT("RightArm") });
        if (!L.IsNone() && !R.IsNone())
        {
            const FVector Across = Skel->GetSocketLocation(R) - Skel->GetSocketLocation(L);
            Facing = FVector::CrossProduct(Across, FVector::UpVector);   // right x up = forward
        }
    }
    else
    {
        Facing = (Head - Hips).RotateAngleAxis(-GetUpHeadYaw, FVector::UpVector);   // line the clip's lying pose up with it
    }
    Facing.Z = 0.f;
    if (!Facing.Normalize())
    {
        Facing = FVector(GetActorForwardVector().X, GetActorForwardVector().Y, 0.f).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
    }
    const FRotator Rot = Facing.Rotation();

    FHitResult Floor;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(EnemyGetUp), false, this);
    if (AActor* Holder = BodyHolder.Get()) Q.AddIgnoredActor(Holder);
    const float Half = Cap->GetScaledCapsuleHalfHeight();
    FVector Loc = Hips;
    if (World->LineTraceSingleByChannel(Floor, Hips + FVector(0.f, 0.f, 25.f), Hips - FVector(0.f, 0.f, 260.f), ECC_WorldStatic, Q))
    {
        Loc = Floor.ImpactPoint + FVector(0.f, 0.f, Half + 2.f);
    }

    // Room for the capsule there? (You may be standing right over it.) Decide before the pose is converted.
    Cap->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    World->FindTeleportSpot(this, Loc, Rot);

    // Remember exactly how it's lying, in the space it's about to be animated in, so the clip can take over
    // from there instead of popping.
    UGauntAnimInstance* Anim = Cast<UGauntAnimInstance>(Skel->GetAnimInstance());
    const FTransform NewComp = MeshRest * FTransform(Rot, Loc);
    TArray<FTransform> Pose;
    if (Anim && Skel->GetSkeletalMeshAsset())
    {
        const FReferenceSkeleton& Ref = Skel->GetSkeletalMeshAsset()->GetRefSkeleton();
        const TArray<FTransform>& CS = Skel->GetComponentSpaceTransforms();
        const FTransform OldComp = Skel->GetComponentTransform();
        const int32 Num = FMath::Min(Ref.GetNum(), CS.Num());
        Pose.SetNum(Num);
        for (int32 i = 0; i < Num; ++i)
        {
            const int32 Parent = Ref.GetParentIndex(i);
            if (Parent == INDEX_NONE)
            {
                Pose[i] = Ref.GetRefBonePose()[i];
            }
            else if (Ref.GetParentIndex(Parent) == INDEX_NONE)
            {
                Pose[i] = (CS[i] * OldComp).GetRelativeTransform(Ref.GetRefBonePose()[Parent] * NewComp);
            }
            else
            {
                Pose[i] = CS[i].GetRelativeTransform(CS[Parent]);
            }
        }
    }

    if (Muscles)
    {
        Muscles->DestroyComponent();
        Muscles = nullptr;
    }
    Skel->OnComponentHit.RemoveDynamic(this, &AEnemy::OnBodyHit);
    Skel->SetNotifyRigidBodyCollision(false);
    Skel->SetAllBodiesSimulatePhysics(false);
    Skel->SetAllBodiesPhysicsBlendWeight(0.f);
    Skel->bBlendPhysics = false;
    Skel->SetCollisionProfileName(TEXT("CharacterMesh"));
    bBodyPhysics = false;
    ApplyMissingLimbs();

    SetActorLocationAndRotation(Loc, Rot, false, nullptr, ETeleportType::TeleportPhysics);
    Skel->AttachToComponent(Cap, FAttachmentTransformRules::KeepWorldTransform);
    Skel->SetRelativeTransform(MeshRest, false, nullptr, ETeleportType::TeleportPhysics);
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->SetMovementMode(MOVE_Walking);
        Move->StopMovementImmediately();
    }
    if (Anim && Pose.Num() > 0)
    {
        Anim->StartPoseBlend(MoveTemp(Pose), bStanding ? 0.35f : 0.5f);
    }

    bRecoverStanding = bStanding;
    BodyState = EAHBodyState::GettingUp;
    const float Seconds = bStanding ? 0.55f : (HumanBody ? HumanBody->GetGetUpSeconds() : 1.2f);
    GetUpUntil = static_cast<float>(World->GetTimeSeconds()) + Seconds;
}

void AEnemy::FinishGetUp()
{
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    BodyState = EAHBodyState::Animated;
    bRecoverStanding = false;
    Stun = 0.f;
    MuscleTone = 1.f;
    LastAttackTime = FMath::Max(LastAttackTime, Now - AttackCooldown + 0.45f);   // a beat before it swings
    Awareness = 1.f;
    if (PlayerPawn)
    {
        LastSeenPlayerLocation = PlayerPawn->GetActorLocation();
        LastSeenTime = Now;
    }
    ClearPath();
    SwitchState(EAIState::Chase);
    ApplyBrokenArms();
}
