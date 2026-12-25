// AEnemyLimbs.cpp
// AEnemy losing arms and legs, getting by without them, and growing them back (AHLimbs.h).

#include "AEnemy.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "MeleeWeapon.h"
#include "AHWounds.h"
#include "RealismUtils.h"

#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/BodyInstance.h"

namespace
{
    // ah.Tear uarm_l | farm_r | thigh_l | shin_r ... : takes that off the nearest one, for testing
    FAutoConsoleCommandWithWorldAndArgs CmdTear(TEXT("ah.Tear"), TEXT("Takes a piece off the nearest enemy: uarm_l farm_l thigh_l shin_l uarm_r farm_r thigh_r shin_r"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            static const TCHAR* Names[] = { TEXT("uarm_l"), TEXT("farm_l"), TEXT("thigh_l"), TEXT("shin_l"), TEXT("uarm_r"), TEXT("farm_r"), TEXT("thigh_r"), TEXT("shin_r") };
            APawn* Player = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
            AEnemy* Best = nullptr;
            if (Player)
            {
                for (TActorIterator<AEnemy> It(World); It; ++It)
                {
                    if (!Best || It->GetSquaredDistanceTo(Player) < Best->GetSquaredDistanceTo(Player)) Best = *It;
                }
            }
            for (int32 i = 0; Best && Args.Num() > 0 && i < AHNumLimbs; ++i)
            {
                if (Args[0] == Names[i])
                {
                    const FVector Away = (Player->GetActorLocation() - Best->GetActorLocation()).GetSafeNormal2D();
                    const bool bDone = Best->TakeLimb(static_cast<EAHLimb>(i), Away * 160.f + FVector(0.f, 0.f, 120.f), Player) != nullptr;
                    UE_LOG(LogTemp, Log, TEXT("[Limbs] %s off %s: %s"), Names[i], *Best->GetName(), bDone ? TEXT("yes") : TEXT("no"));
                }
            }
        }));
}

bool AEnemy::HasLost(EAHLimb Limb) const
{
    return Limbs && Limbs->IsReady() && Limbs->IsGone(Limb);
}

bool AEnemy::CanLose(EAHLimb Limb) const
{
    return bGrabbable && Limbs && Limbs->IsReady() && Limb != EAHLimb::None && !Limbs->IsGone(Limb);
}

bool AEnemy::CanStand() const
{
    return !HasLost(EAHLimb::ShinL) && !HasLost(EAHLimb::ShinR);
}

void AEnemy::ApplyMissingLimbs()
{
    USkeletalMeshComponent* Skel = GetMesh();
    if (!Skel || !Limbs || !Limbs->IsReady())
    {
        return;
    }
    for (int32 k = 0; k < 4; ++k)
    {
        const bool bArm = k < 2, bLeft = (k & 1) == 0;
        const bool bOuter = HasLost(AHLimbs::Make(bArm, bLeft, false)), bWhole = HasLost(AHLimbs::Make(bArm, bLeft, true));
        const TCHAR* Side = bLeft ? TEXT("l") : TEXT("r");
        auto Touch = [&](const TCHAR* Bone, bool bOff)
        {
            if (FBodyInstance* Part = Skel->GetBodyInstance(FName(*FString::Printf(TEXT("%s_%s"), Bone, Side))))
            {
                // still simulated (it's what the stump hangs on), it just doesn't meet anything
                Part->SetResponseToChannels(bOff ? FCollisionResponseContainer(ECR_Ignore) : Skel->GetCollisionResponseToChannels());
            }
        };
        Touch(bArm ? TEXT("lowerarm") : TEXT("calf"), bWhole);        // a stump of a forearm still gets in the way
        Touch(bArm ? TEXT("hand") : TEXT("foot"), bOuter);
        if (!bArm)
        {
            Touch(TEXT("ball"), bOuter);
        }
    }
}

AAHTornLimb* AEnemy::TakeLimb(EAHLimb Limb, const FVector& Pull, AActor* By)
{
    USkeletalMeshComponent* Skel = GetMesh();
    if (!CanLose(Limb) || !Skel)
    {
        return nullptr;
    }
    FVector Point = GetActorLocation(), Dir = FVector::DownVector;
    AHLimbs::Where(Skel, Limb, Point, Dir);
    const bool bArm = AHLimbs::IsArm(Limb), bLeft = AHLimbs::IsLeft(Limb);
    const bool bOuterGone = AHLimbs::IsUpper(Limb) && Limbs->IsGone(AHLimbs::Other(Limb));
    AAHTornLimb* Torn = AAHTornLimb::TearFrom(this, Skel, Limb, Limbs->GetSkin(), bOuterGone, Pull);
    Limbs->Lose(Limb);
    ApplyMissingLimbs();

    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Point, 1.f, 3200.f);
    ReportNoise(this, Point, 1400.f, By);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(Point, Dir * 170.f + FVector(0.f, 0.f, 70.f), 26, 0.8f);
        Fx->Blood(Point, Pull * 0.6f, 14, 0.4f);
        Fx->Puff(Point, Dir * 40.f, 3.f, 20.f, 0.5f, 0.55f, FLinearColor(0.12f, 0.006f, 0.005f));
    }
    const int32 i = bLeft ? 0 : 1;
    if (bArm)
    {
        bArmBroken[i] = true;
        ArmInjury[i] = LimbBreakDamage;
    }
    else
    {
        bLegBroken[i] = true;
        LegInjury[i] = LimbBreakDamage;
    }
    if (bDead)
    {
        return Torn;
    }
    if (bDormantNow)
    {
        Wake(false);
    }
    // It lives through it. They were made to.
    const float Cost = MaxHealth * (bArm ? 0.16f : 0.22f) * (AHLimbs::IsUpper(Limb) ? 1.25f : 1.f);
    UGameplayStatics::ApplyDamage(this, FMath::Min(Cost, FMath::Max(CurrentHealth - 1.f, 0.f)), nullptr, By, UDamageType::StaticClass());
    Voice(TEXT("SW_Enemy_Hurt"), 1.f, 4000.f, true);
    if (bBodyPhysics)
    {
        AddStun(1.2f);
        if (BodyState == EAHBodyState::Down)
        {
            DownUntil = FMath::Max(DownUntil, static_cast<float>(GetWorld()->GetTimeSeconds()) + 1.4f);
        }
    }
    else
    {
        const FVector Away = FVector(-Pull.X, -Pull.Y, 0.f).GetSafeNormal();
        KnockDown(bArm ? 1.5f : 2.2f, Away * (bArm ? 130.f : 60.f));
    }
    return Torn;
}

void AEnemy::Mark(const FHitResult& Hit, const FVector& Dir, float Amount, AActor* By)
{
    if (!Wounds || !GetMesh())
    {
        return;
    }
    Wounds->Use(GetMesh());
    UAHWoundsComponent::FSpot At;
    if (!Wounds->Find(Hit, Dir, At))
    {
        return;
    }
    UAHFxComponent* Fx = AHLimbs::Fx(this);
    const AMeleeWeapon* Weapon = Cast<AMeleeWeapon>(By);
    const float Hard = FMath::Clamp(Amount / 35.f, 0.f, 1.f);
    if (!Weapon)
    {
        // a bullet: a neat hole going in, a mist back out of it, and the rest goes on through
        Wounds->Hole(At, FMath::FRandRange(0.50f, 0.68f), FMath::FRandRange(12.f, 28.f));
        if (Fx)
        {
            Fx->Blood(At.Point + At.Normal, At.Normal * 130.f, 6, 0.6f);
            Fx->Blood(At.Point + Dir * 16.f, Dir * 330.f + FVector(0.f, 0.f, 40.f), 13, 0.28f);
        }
        return;
    }
    const FVector Skid = FVector::VectorPlaneProject(Dir, At.Normal);
    const float Into = static_cast<float>(FMath::Abs(FVector::DotProduct(Dir, At.Normal)));
    if (Weapon->GetSever() > 0.f)
    {
        // Drawn across, it opens the way it went; straight in, it's the shape of the edge
        const FVector Edge = FVector::VectorPlaneProject(Weapon->GetActorForwardVector(), At.Normal);
        const FVector Along = Into > 0.8f || Skid.SizeSquared() < 0.05f ? Edge : Skid;
        Wounds->Cut(At, Along, FMath::Lerp(4.5f, 13.f, FMath::Sqrt(Hard)) * (Into > 0.8f ? 0.7f : 1.f), FMath::Lerp(0.40f, 1.7f, Hard) * Weapon->GetSever(), FMath::Lerp(9.f, 32.f, FMath::Sqrt(Hard)), 0.45f);
        if (Fx && Amount > 2.f)
        {
            Fx->Blood(At.Point + At.Normal, Skid * FMath::Lerp(90.f, 260.f, Hard) + At.Normal * 70.f + FVector(0.f, 0.f, 50.f), FMath::RoundToInt(FMath::Lerp(6.f, 24.f, Hard)), 0.4f);
        }
        return;
    }
    Wounds->Bruise(At, FMath::Lerp(2.2f, 6.f, Hard));
    if (Amount > (Weapon->IsUnarmed() ? 14.f : 9.f))
    {
        // skin splits over bone
        Wounds->Cut(At, FMath::VRand(), FMath::Lerp(0.9f, 2.8f, Hard), FMath::Lerp(0.28f, 0.75f, Hard), FMath::Lerp(4.f, 16.f, Hard), 1.f);
        if (Fx)
        {
            Fx->Blood(At.Point + At.Normal, Skid * 120.f + At.Normal * 60.f, FMath::RoundToInt(FMath::Lerp(3.f, 14.f, Hard)), 0.6f);
        }
    }
}

bool AEnemy::Chop(EAHHitZone Zone, float Amount, float Sever, const FHitResult& Hit, const FVector& Dir, AActor* By)
{
    int32 k = INDEX_NONE;
    switch (Zone)
    {
    case EAHHitZone::ArmL: k = 0; break;
    case EAHHitZone::ArmR: k = 1; break;
    case EAHHitZone::LegL: k = 2; break;
    case EAHHitZone::LegR: k = 3; break;
    default: return false;
    }
    const bool bArm = k < 2, bLeft = (k & 1) == 0;
    ChopInjury[k] += Amount * Sever;
    if (ChopInjury[k] < LimbSeverDamage * (bArm ? 1.f : 1.45f))
    {
        return false;
    }
    // whichever of the two places it could go is nearer to where the blade went in
    EAHLimb Upper = AHLimbs::Make(bArm, bLeft, true), Outer = AHLimbs::Make(bArm, bLeft, false);
    FVector A, B, D;
    AHLimbs::Where(GetMesh(), Upper, A, D);
    AHLimbs::Where(GetMesh(), Outer, B, D);
    const EAHLimb At = HasLost(Outer) || FVector::DistSquared(Hit.ImpactPoint, A) < FVector::DistSquared(Hit.ImpactPoint, B) ? Upper : Outer;
    if (!TakeLimb(At, Dir.GetSafeNormal() * 190.f + FVector(0.f, 0.f, 90.f), By))
    {
        return false;
    }
    ChopInjury[k] = 0.f;
    return true;
}

void AEnemy::TickLimbs(float DeltaTime)
{
    if (!Limbs || !Limbs->IsReady())
    {
        return;
    }
    Limbs->RegrowRate = bDead ? 0.f : 1.f;
    if (Wounds) Wounds->CloseRate = Limbs->RegrowRate;
    for (const EAHLimb Back : Limbs->TakeGrown())
    {
        const bool bLeft = AHLimbs::IsLeft(Back);
        const int32 i = bLeft ? 0 : 1;
        if (Wounds) Wounds->Forget(AHLimbs::BoneAbove(Back));       // new skin
        ChopInjury[(AHLimbs::IsArm(Back) ? 0 : 2) + i] = 0.f;
        if (AHLimbs::IsArm(Back))
        {
            if (!Limbs->IsArmWhole(bLeft)) continue;
            ArmInjury[i] = 0.f;
            bArmBroken[i] = false;
        }
        else
        {
            if (!Limbs->IsLegWhole(bLeft)) continue;
            LegInjury[i] = 0.f;
            bLegBroken[i] = false;
        }
        ApplyMissingLimbs();
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, GetActorLocation(), 0.5f, 1800.f);     // the joint going in
        Voice(TEXT("SW_Enemy_Alert"), 0.8f, 3000.f, false);
        if (BodyState == EAHBodyState::Down && CanStand())
        {
            DownUntil = static_cast<float>(GetWorld()->GetTimeSeconds()) + 0.4f;
            Stun = 0.f;
        }
    }
}

void AEnemy::DragAlong(float DeltaTime)
{
    // No legs to get up on. It comes anyway: over onto its front, a hand out, dig in, haul, the other hand.
    USkeletalMeshComponent* Skel = GetMesh();
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (Now > NextDrag)
    {
        NextDrag = Now + 1.f;
        UE_LOG(LogTemp, Log, TEXT("[Crawl] %s: passive %d, down for %.1f more, stun %.2f, tone %.2f, phase %.2f, front %.2f, chest %.0f cm/s, spin %.1f"), *GetName(), bPassive ? 1 : 0, DownUntil - Now, Stun, MuscleTone, DragPhase, DragFront,
            Skel ? Skel->GetPhysicsLinearVelocity(ChestBone).Size() : 0.f, Skel ? Skel->GetPhysicsAngularVelocityInRadians(ChestBone).Size() : 0.f);
    }
    if (!Skel || bPassive || Now < DownUntil || Stun > 0.6f || !PlayerPawn || DeltaTime <= 0.f)
    {
        DragPhase = 0.f;
        return;
    }
    const FVector Chest = Skel->GetSocketLocation(ChestBone), Hips = Skel->GetSocketLocation(PelvisBone), Head = Skel->GetSocketLocation(HeadBone);
    const FVector To = PlayerPawn->GetActorLocation() - Chest;
    const float Dist = static_cast<float>(To.Size2D());
    if (Dist > 2200.f)
    {
        return;
    }
    const FVector Way = To.GetSafeNormal2D();
    const FVector Spine = (Head - Hips).GetSafeNormal();
    const FName ShL = FindBone({ TEXT("upperarm_l"), TEXT("LeftArm") }), ShR = FindBone({ TEXT("upperarm_r"), TEXT("RightArm") });
    if (ShL.IsNone() || ShR.IsNone() || Way.IsNearlyZero() || Spine.IsNearlyZero())
    {
        return;
    }
    const FVector Front = FVector::CrossProduct(Spine, Skel->GetSocketLocation(ShL) - Skel->GetSocketLocation(ShR)).GetSafeNormal();

    DragFront = static_cast<float>(Front.Z);

    // Everything here nudges how the bodies are already moving rather than putting them anywhere: they still lie on, and catch on, what's there
    // (up and down is left to its weight, unless it's holding something up)
    auto Lean = [Skel, DeltaTime](FName Bone, const FVector& Want, float Rate, bool bUp = false)
    {
        const FVector Has = Skel->GetPhysicsLinearVelocity(Bone);
        FVector New = FMath::Lerp(Has, Want, 1.f - FMath::Exp(-Rate * DeltaTime));
        if (!bUp) New.Z = Has.Z;
        Skel->SetPhysicsLinearVelocity(New, false, Bone);
    };
    // All of it at once, or the parts that aren't being pulled hold back the parts that are
    auto Haul = [this, Skel, DeltaTime](const FVector& Want, float Rate)
    {
        const FVector Short = (Want - Skel->GetPhysicsLinearVelocity(ChestBone)) * (1.f - FMath::Exp(-Rate * DeltaTime));
        const FBodyInstance* Dug = DragPhase > 0.f ? Skel->GetBodyInstance(HandBone[DragSide]) : nullptr;
        for (FBodyInstance* Part : Skel->Bodies)
        {
            if (Part && Part != Dug && Part->IsInstanceSimulatingPhysics())
            {
                Part->SetLinearVelocity(FVector(Short.X, Short.Y, 0.f), true);
            }
        }
    };
    FHitResult Under;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(AEnemyDrag), false, this);
    if (!GetWorld()->LineTraceSingleByObjectType(Under, Chest + FVector(0.f, 0.f, 10.f), Chest - FVector(0.f, 0.f, 70.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
    {
        return;     // still falling
    }
    const float Floor = static_cast<float>(Under.ImpactPoint.Z), High = static_cast<float>(Chest.Z) - Floor;
    // All of it at once, or the parts that aren't being pulled hold back the parts that are
    auto Haul = [this, Skel, DeltaTime](const FVector& Want, float Rate)
    {
        const FVector Short = (Want - Skel->GetPhysicsLinearVelocity(ChestBone)) * (1.f - FMath::Exp(-Rate * DeltaTime));
        const FBodyInstance* Dug = DragPhase > 0.f ? Skel->GetBodyInstance(HandBone[DragSide]) : nullptr;
        for (FBodyInstance* Part : Skel->Bodies)
        {
            if (Part && Part != Dug && Part->IsInstanceSimulatingPhysics())
            {
                Part->SetLinearVelocity(FVector(Short.X, Short.Y, 0.f), true);
            }
        }
    };
    FHitResult Under;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(AEnemyDrag), false, this);
    if (!GetWorld()->LineTraceSingleByObjectType(Under, Chest + FVector(0.f, 0.f, 10.f), Chest - FVector(0.f, 0.f, 70.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
    {
        return;     // still falling
    }
    const float Floor = static_cast<float>(Under.ImpactPoint.Z), High = static_cast<float>(Chest.Z) - Floor;
    auto Twist = [Skel, DeltaTime](FName Bone, const FVector& Want, float Rate)
    {
        const FVector Has = Skel->GetPhysicsAngularVelocityInRadians(Bone);
        Skel->SetPhysicsAngularVelocityInRadians(FMath::Lerp(Has, Want, 1.f - FMath::Exp(-Rate * DeltaTime)), false, Bone);
    };

    // Flat, face down, and pointing at you. Until it's over, only over: which way it points can wait.
    const bool bOver = Front.Z < (DragPhase > 0.f ? -0.15f : -0.45f) && FMath::Abs(Spine.Z) < 0.62f;
    const FVector Along = bOver ? Way : Spine.GetSafeNormal2D(UE_SMALL_NUMBER, Way);
    const FQuat Is = FRotationMatrix::MakeFromXZ(Spine, Front).ToQuat();
    const FQuat Should = FRotationMatrix::MakeFromXZ((Along + FVector(0.f, 0.f, 0.20f)).GetSafeNormal(), FVector::DownVector).ToQuat();
    FVector Axis;
    float Angle;
    (Should * Is.Inverse()).GetNormalized().ToAxisAndAngle(Axis, Angle);
    if (Angle > PI)
    {
        Angle -= 2.f * PI;
    }
    const FVector Spin = Axis * FMath::Clamp(Angle * (bOver ? 3.f : 4.5f), -5.f, 5.f);
    // Everything goes round together, the way a throw of the shoulders and hips takes the rest with it
    const FVector Add = (Spin - Skel->GetPhysicsAngularVelocityInRadians(ChestBone)) * (1.f - FMath::Exp((bOver ? -10.f : -22.f) * DeltaTime));
    const float Off = !bOver && High < 24.f ? 60.f * (1.f - FMath::Exp(-14.f * DeltaTime)) : 0.f;       // off the floor a little: there's an arm under it
    for (FBodyInstance* Part : Skel->Bodies)
    {
        if (Part && Part->IsInstanceSimulatingPhysics())
        {
            Part->SetLinearVelocity(FVector::CrossProduct(Add, Part->GetCOMPosition() - Chest) + FVector(0.f, 0.f, Off), true);
            Part->SetAngularVelocityInRadians(Add, true);
        }
    }
    // the hips out straight behind
    const FVector Behind(Chest.X - Along.X * 44.f, Chest.Y - Along.Y * 44.f, FMath::Min(static_cast<float>(Hips.Z), Floor + 13.f));
    Lean(PelvisBone, ((Behind - Hips) * 5.f).GetClampedToMaxSize(160.f), 14.f, true);
    if (!bOver)
    {
        DragPhase = 0.f;
        return;
    }
    // ...and the head up, to see you
    Lean(HeadBone, ((Chest + Way * 27.f + FVector(0.f, 0.f, 20.f)) - Head) * 7.f, 30.f, true);

    if (Dist < 115.f)
    {
        if (Now - LastAttackTime > AttackCooldown * 1.5f)
        {
            LastAttackTime = Now;
            Skel->AddImpulse(Way * 170.f + FVector(0.f, 0.f, 130.f), ChestBone, true);
            PerformAttack();
        }
        return;
    }

    const bool bArms[2] = { !bArmBroken[0] && !HandBone[0].IsNone(), !bArmBroken[1] && !HandBone[1].IsNone() };
    const int32 Arms = (bArms[0] ? 1 : 0) + (bArms[1] ? 1 : 0);
    if (Arms == 0)
    {
        // it squirms, like something on a hook
        const float Wave = FMath::Sin(Now * 5.5f + GetUniqueID());
        const FVector Side = FVector::CrossProduct(FVector::UpVector, Way) * Wave * 60.f;
        Haul(Way * DragSpeed * 0.16f, 20.f);
        Lean(ChestBone, Way * DragSpeed * 0.16f + Side, 26.f);
        Lean(PelvisBone, Way * DragSpeed * 0.16f - Side, 26.f);
        Smear(Hips, Way);
        return;
    }
    if (!bArms[DragSide])
    {
        DragSide = 1 - DragSide;
    }
    const float Was = DragPhase;
    DragPhase += DeltaTime / (DragInterval * (Arms == 2 ? 1.f : 1.6f));
    const FVector Hand = Skel->GetSocketLocation(HandBone[DragSide]);
    const FVector Across = FVector::CrossProduct(FVector::UpVector, Way) * (DragSide == 0 ? -1.f : 1.f);      // its left is on your right
    constexpr float Dig = 0.42f;
    if (DragPhase < Dig)
    {
        // reach: up and over, and down flat
        const float K = DragPhase / Dig;
        FVector Reach = Chest + Way * 60.f + Across * 20.f;
        Reach.Z = Floor + 5.f + 22.f * FMath::Sin(K * PI);
        Lean(HandBone[DragSide], ((Reach - Hand) * 10.f).GetClampedToMaxSize(520.f), 45.f, true);
        Lean(ChestBone, Way * 14.f, 9.f);
    }
    else
    {
        if (Was < Dig)
        {
            DragPlant = FVector(Hand.X, Hand.Y, Floor + 3.f);
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, Hand, 0.45f, 1600.f);
        }
        // haul: the hand stays where it's dug in and the rest comes up to it
        const float K = (DragPhase - Dig) / (1.f - Dig);
        const float Pull = DragSpeed * FMath::Sin(FMath::Clamp(K, 0.f, 1.f) * PI);
        Lean(HandBone[DragSide], ((DragPlant - Hand) * 14.f).GetClampedToMaxSize(300.f), 50.f, true);
        Haul(Way * Pull + Across * 10.f, 24.f);
        Lean(ChestBone, Way * Pull + Across * 10.f + FVector(0.f, 0.f, 26.f), 16.f, High < 17.f && K < 0.5f);
        Smear(Hips, Way);
    }
    if (DragPhase >= 1.f)
    {
        DragPhase = 0.f;
        DragSide = 1 - DragSide;
    }
}

void AEnemy::Smear(const FVector& From, const FVector& Way)
{
    if (FVector::DistSquared2D(From, LastSmear) < FMath::Square(26.f))
    {
        return;
    }
    LastSmear = From;
    static const TSoftObjectPtr<UMaterialInterface> Mark(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Hospital/Materials/MI_AH_HospDecal_FreshSmear.MI_AH_HospDecal_FreshSmear")));
    UMaterialInterface* Look = Mark.LoadSynchronous();
    FHitResult Floor;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(AEnemySmear), false, this);
    if (!Look || !GetWorld()->LineTraceSingleByObjectType(Floor, From + FVector(0.f, 0.f, 20.f), From - FVector(0.f, 0.f, 80.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
    {
        return;
    }
    // laid down the way it's going, each a little over the last
    const FRotator Lie = FRotationMatrix::MakeFromXY(-Floor.ImpactNormal, Way.RotateAngleAxis(FMath::FRandRange(-9.f, 9.f), FVector::UpVector)).Rotator();
    if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(this, Look, FVector(7.f, 27.f, FMath::FRandRange(11.f, 17.f)), Floor.ImpactPoint, Lie, 150.f))
    {
        D->SetFadeScreenSize(0.003f);
        D->SetFadeIn(0.f, 0.2f);
    }
}
