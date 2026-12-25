// AEnemyLimbs.cpp
// AEnemy losing arms and legs, getting by without them, and growing them back (AHLimbs.h).

#include "AEnemy.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "MeleeWeapon.h"
#include "AHWounds.h"
#include "RealismUtils.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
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
    // No legs to get up on. It comes anyway.
    USkeletalMeshComponent* Skel = GetMesh();
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (!Skel || bPassive || Now < DownUntil || Stun > 0.35f || !PlayerPawn)
    {
        return;
    }
    const FVector Chest = Skel->GetSocketLocation(ChestBone);
    const FVector To = PlayerPawn->GetActorLocation() - Chest;
    const float Dist = static_cast<float>(To.Size2D());
    if (Dist > 2200.f)
    {
        return;
    }
    const FVector Way = To.GetSafeNormal2D();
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
    if (Now < NextDrag)
    {
        return;
    }
    // One arm at a time: reach, dig in, haul. With one arm left it's half as often; with none it still squirms.
    int32 Arms = 0;
    for (int32 i = 0; i < 2; ++i) Arms += bArmBroken[i] ? 0 : 1;
    DragSide = 1 - DragSide;
    if (bArmBroken[DragSide])
    {
        DragSide = 1 - DragSide;
    }
    NextDrag = Now + DragInterval * FMath::FRandRange(0.8f, 1.25f) * (Arms == 2 ? 1.f : 1.7f);
    const float Pull = DragSpeed * (Arms == 0 ? 0.3f : 1.f);
    if (Arms > 0 && !HandBone[DragSide].IsNone())
    {
        Skel->AddImpulse(Way * 420.f + FVector(0.f, 0.f, 140.f), HandBone[DragSide], true);
    }
    const FVector Across = FVector::CrossProduct(FVector::UpVector, Way) * (DragSide == 0 ? -1.f : 1.f);
    Skel->AddImpulse(Way * Pull + Across * 25.f + FVector(0.f, 0.f, 55.f), ChestBone, true);
    Skel->AddImpulse(Way * Pull * 0.8f, PelvisBone, true);
    Skel->AddImpulse(Way * Pull * 0.9f + FVector(0.f, 0.f, 45.f), HeadBone, true);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, Chest, 0.4f, 1600.f);
}
