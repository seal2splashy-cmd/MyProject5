// AEnemyLimbs.cpp
// AEnemy losing arms and legs, getting by without them, and growing them back (AHLimbs.h).

#include "AEnemy.h"
#include "ABullet.h"
#include "AHFxComponent.h"
#include "AHGuts.h"
#include "AHLimbs.h"
#include "MeleeWeapon.h"
#include "AHWounds.h"
#include "RealismUtils.h"

#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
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

    // ah.Shoot bone aside up: a pistol bullet into the nearest one, from in front
    FAutoConsoleCommandWithWorldAndArgs CmdShoot(TEXT("ah.Shoot"), TEXT("Shoots the nearest enemy from in front: bone, cm to its right, cm up"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            APawn* Player = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
            AEnemy* Best = nullptr;
            for (TActorIterator<AEnemy> It(World); Player && It; ++It)
            {
                if (!Best || It->GetSquaredDistanceTo(Player) < Best->GetSquaredDistanceTo(Player)) Best = *It;
            }
            if (!Best || Args.Num() < 1) return;
            const FVector To = Best->GetMesh()->GetSocketLocation(FName(*Args[0])) + Best->GetActorRightVector() * (Args.IsValidIndex(1) ? FCString::Atof(*Args[1]) : 0.f) + FVector(0.f, 0.f, Args.IsValidIndex(2) ? FCString::Atof(*Args[2]) : 0.f);
            const FVector From = To + Best->GetActorForwardVector() * 130.f, Dir = (To - From).GetSafeNormal();
            FActorSpawnParameters Params;
            Params.Owner = Player;
            Params.Instigator = Player;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            if (ABullet* Bullet = World->SpawnActor<ABullet>(ABullet::StaticClass(), From, Dir.Rotation(), Params))
            {
                Bullet->Init(Dir * 26000.f, 12.f);
            }
        }));

    // ah.Cut 0-3 (arm l, arm r, leg l, leg r) along lean depth: a blade in the nearest one, just there. Again: deeper
    FAutoConsoleCommandWithWorldAndArgs CmdCut(TEXT("ah.Cut"), TEXT("Cuts the nearest enemy: limb 0-3 or 4 the neck, how far along it 0-2, lean in degrees, depth in cm"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            APawn* Player = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
            AEnemy* Best = nullptr;
            for (TActorIterator<AEnemy> It(World); Player && It; ++It)
            {
                if (!Best || It->GetSquaredDistanceTo(Player) < Best->GetSquaredDistanceTo(Player)) Best = *It;
            }
            auto Arg = [&Args](int32 i, float Else) { return Args.IsValidIndex(i) ? FCString::Atof(*Args[i]) : Else; };
            if (Args.Num() > 0 && Args[0] == TEXT("belly"))
            {
                if (Best) Best->CutBelly(Arg(1, 104.f), Arg(2, 10.f), Arg(3, 6.f), Player);
                return;
            }
            if (Best) Best->CutAt(FMath::Clamp(FMath::RoundToInt(Arg(0, 0.f)), 0, 4), Arg(1, 0.6f), Arg(2, 0.f), Arg(3, 4.f), Player);
        }));
}

void AEnemy::CutAt(int32 LimbIndex, float Along, float LeanDegrees, float Depth, AActor* By)
{
    const FAHFlesh* Flesh = FAHFlesh::Get();
    if (!Flesh || !Wounds || !GetMesh() || !AHCut::CanCut(GetMesh()))
    {
        UE_LOG(LogTemp, Warning, TEXT("[Flesh] can't cut %s: flesh %d, skin %d"), *GetName(), Flesh ? 1 : 0, AHCut::CanCut(GetMesh()) ? 1 : 0);
        return;
    }
    Wounds->Use(GetMesh());
    UAHWoundsComponent::FSlash Blow;
    FAHFlesh::HasNeck(Wounds->GetHead());
    Blow.Region = LimbIndex == 4 ? EAHRegion::Neck : static_cast<EAHRegion>(LimbIndex);
    const FVector Mid = Flesh->OnLimb(Blow.Region, Along), Axis = Flesh->LimbDir(Blow.Region, Mid);
    Blow.Dir = FVector::VectorPlaneProject(-FVector::RightVector, Axis).GetSafeNormal();
    Blow.N = Axis.RotateAngleAxis(LeanDegrees, Blow.Dir);
    Blow.Depth = Depth;
    if (!Flesh->Ray(Mid - Blow.Dir * 25., Blow.Dir, 40.f, Blow.Region, Blow.At))
    {
        return;
    }
    FAHCut Cut;
    FSliced Out;
    if (Wounds->Slash(Blow, Cut, Out.Near))
    {
        Out.N = Cut.N;
        Out.D = Cut.D;
        Out.bHead = Blow.Region == EAHRegion::Neck;
        Out.Limb = AHLimbs::In(Blow.Region, Flesh->AlongLimb(Blow.Region, Out.Near) < 1.f);
        FinishCut(Out, GetActorRightVector(), By);
        return;
    }
    const FTransform Back = Flesh->At(GetMesh(), Blow.Region, Blow.At.P);
    UAHWoundsComponent::FSpot On;
    On.bExact = true;
    On.Out = Back;
    On.Point = Back.TransformPosition(Blow.At.P);
    On.Normal = Back.TransformVectorNoScale(Blow.At.N).GetSafeNormal();
    On.Bone = Blow.At.Bone;
    Wounds->Cut(On, Back.TransformVectorNoScale(Blow.Along), Blow.Half + 0.25f, 2.f * Blow.Gape + 0.45f, 20.f, 0.35f);
}

void AEnemy::CutBelly(float High, float LeanDegrees, float Depth, AActor* By)
{
    const FAHFlesh* Flesh = FAHFlesh::Get();
    UAHWoundsComponent::FSlash Blow;
    if (!Flesh || !Wounds || !AHCut::CanCut(GetMesh()) || !Flesh->Ray(FVector(1.f, 40.f, High), -FVector::RightVector, 60.f, EAHRegion::Trunk, Blow.At))
    {
        return;
    }
    Wounds->Use(GetMesh());
    Blow.Dir = -FVector::RightVector;
    Blow.N = FVector::UpVector.RotateAngleAxis(LeanDegrees, FVector::RightVector);
    Blow.Depth = Depth;
    Blow.Half = 7.5f;
    FAHCut Cut;
    FVector Near;
    Wounds->Slash(Blow, Cut, Near);
    UAHWoundsComponent::FSpot On;
    On.bExact = true;
    On.Out = Flesh->At(GetMesh(), EAHRegion::Trunk, Blow.At.P);
    On.Point = On.Out.TransformPosition(Blow.At.P);
    On.Normal = On.Out.TransformVectorNoScale(Blow.At.N).GetSafeNormal();
    On.Bone = Blow.At.Bone;
    Wounds->Cut(On, On.Out.TransformVectorNoScale(Blow.Along), Blow.Half + 0.25f, 2.f * Blow.Gape + 0.45f, 26.f, 0.35f);
    if (Blow.bSpilled) SpillGuts(Blow.Which, On.Out.TransformVectorNoScale(Blow.Along), Blow.Half, By);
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
    if (NeckStump)
    {
        if (FBodyInstance* Part = Skel->GetBodyInstance(TEXT("head"))) Part->SetResponseToChannels(FCollisionResponseContainer(ECR_Ignore));
    }
}

bool AEnemy::JustCameApart() const
{
    return GetWorld() && GetWorld()->GetTimeSeconds() - CameApartAt < 0.02;
}

bool AEnemy::HasBodyShapes() const
{
    const USkeletalMeshComponent* Skel = GetMesh();
    return Skel && Skel->GetSkeletalMeshAsset() && Skel->GetPhysicsAsset() && Skel->Bodies.Num() > 5 && Skel->IsQueryCollisionEnabled();
}

void AEnemy::SeePastCapsules(const UWorld* World, FCollisionQueryParams& Params)
{
    for (TActorIterator<AEnemy> It(World); It; ++It)
    {
        if (It->HasBodyShapes())
        {
            Params.AddIgnoredComponent(It->GetCapsuleComponent());
        }
    }
}

bool AEnemy::IsFleshThere(const FHitResult& Hit) const
{
    if (!Limbs || !Limbs->IsReady() || Hit.BoneName.IsNone() || Hit.GetComponent() != GetMesh())
    {
        return true;
    }
    if (NeckStump && Hit.BoneName == TEXT("head")) return false;
    const EAHRegion Region = FAHFlesh::RegionOfBone(Hit.BoneName);
    return Region >= EAHRegion::Trunk || Limbs->IsThere(Region, FAHFlesh::ToModel(GetMesh(), Hit.BoneName).TransformPosition(Hit.ImpactPoint));
}

bool AEnemy::Slice(const FHitResult& Hit, const FVector& Dir, float Raw, const AMeleeWeapon* Blade, FSliced& Out)
{
    USkeletalMeshComponent* Skel = GetMesh();
    const FAHFlesh* Flesh = FAHFlesh::Get();
    if (!Wounds || !Limbs || !Limbs->IsReady() || !Flesh || !AHCut::CanCut(Skel) || Hit.GetComponent() != Skel)
    {
        return false;
    }
    UAHWoundsComponent::FSlash Blow;
    Wounds->Use(Skel);
    FAHFlesh::HasNeck(Wounds->GetHead());
    FTransform Back;            // modelled -> the world, just there
    if (!Flesh->Locate(Skel, Hit, Dir, Blow.At, Blow.Region, Back) || Blow.Region == EAHRegion::Head || !Limbs->IsThere(Blow.Region, Blow.At.P)
        || (Blow.Region == EAHRegion::Neck && Flesh->AlongLimb(Blow.Region, Blow.At.P) > 1.75f))        // that's the jaw
    {
        UE_LOG(LogTemp, Verbose, TEXT("[Flesh] %s: nothing to open where it was hit, %s"), *GetName(), *Hit.BoneName.ToString());
        return false;
    }
    if (Blow.Region == EAHRegion::Neck && NeckStump)
    {
        return true;            // there's nothing above that
    }
    if (Raw < 1.5f)
    {
        return true;            // it only touched
    }
    const FTransform In = Back.Inverse();
    const FVector Axis = In.TransformVectorNoScale(Blade->GetBladeAxis());
    Blow.Dir = In.TransformVectorNoScale(Dir).GetSafeNormal();
    // The plane it goes through in: along the blade, and the way it's moving. Straight in on the point: the flat of the blade
    const FVector Swept = FVector::CrossProduct(Axis, Blow.Dir);
    const bool bStab = Swept.Size() < 0.35;
    Blow.N = bStab ? In.TransformVectorNoScale(Blade->GetBladeFlat()) : Swept.GetSafeNormal();
    const float Hard = FMath::Clamp(Raw / 35.f, 0.f, 1.f);
    Blow.Depth = Raw * Blade->GetSever() * BladeDepth;
    Blow.Half = bStab ? 2.4f : FMath::Lerp(4.f, 11.f, FMath::Sqrt(Hard));
    FAHCut Cut;
    const bool bThrough = Wounds->Slash(Blow, Cut, Out.Near);
    if (bThrough && bGrabbable)
    {
        Out.bThrough = true;
        Out.N = Cut.N;
        Out.D = Cut.D;
        Out.bHead = Blow.Region == EAHRegion::Neck;
        Out.Limb = AHLimbs::In(Blow.Region, Flesh->AlongLimb(Blow.Region, Out.Near) < 1.f);
    }
    // the skin round it: raw at the edge, and it runs
    UAHWoundsComponent::FSpot On;
    On.bExact = true;
    On.Out = Back;
    On.Point = Back.TransformPosition(Blow.At.P);
    On.Normal = Back.TransformVectorNoScale(Blow.At.N).GetSafeNormal();
    On.Bone = Blow.At.Bone;
    if (!bThrough)
    {
        Wounds->Cut(On, Back.TransformVectorNoScale(Blow.Along), Blow.Half + 0.25f, 2.f * Blow.Gape + 0.45f, FMath::Lerp(9.f, 34.f, FMath::Sqrt(Hard)), 0.35f);
    }
    if (Blow.bSpilled)
    {
        SpillGuts(Blow.Which, Back.TransformVectorNoScale(Blow.Along), Blow.Half, Blade->GetOwner());
    }
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        const FVector Skid = FVector::VectorPlaneProject(Dir, On.Normal);
        Fx->Blood(On.Point + On.Normal, Skid * FMath::Lerp(110.f, 280.f, Hard) + On.Normal * 80.f + FVector(0.f, 0.f, 50.f), FMath::RoundToInt(FMath::Lerp(8.f, 28.f, Hard)), 0.4f);
    }
    return true;
}

bool AEnemy::FinishCut(const FSliced& Cut, const FVector& Dir, AActor* By)
{
    FAHCut Plane;
    Plane.N = Cut.N;
    Plane.D = Cut.D;
    if (Cut.bHead)
    {
        return LoseHead(Plane, Cut.Near, Dir, By);
    }
    const int32 k = static_cast<int32>(AHLimbs::RegionOf(Cut.Limb));
    ChopInjury[k] = 0.f;
    // it goes with the blade a little, and drops
    AAHTornLimb* Off = TakeLimb(Cut.Limb, Dir.GetSafeNormal() * 150.f + FVector(0.f, 0.f, 45.f), By, &Plane, &Cut.Near);
    if (Off)
    {
        CameApartAt = static_cast<float>(GetWorld()->GetTimeSeconds());
        Off->GetMesh()->SetAllPhysicsAngularVelocityInDegrees(FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal() * FMath::FRandRange(90.f, 260.f) + FMath::VRand() * 60.f);
    }
    return Off != nullptr;
}

bool AEnemy::LoseHead(const FAHCut& Cut, const FVector& Near, const FVector& Dir, AActor* By)
{
    USkeletalMeshComponent* Skel = GetMesh();
    USkeletalMeshComponent* Head = Wounds ? Wounds->GetHead() : nullptr;
    if (NeckStump || !Skel || !Head || !AHCut::CanCut(Head) || !bGrabbable)
    {
        return false;
    }
    NeckStump = UAHFleshPiece::Stump(Skel, Cut, EAHRegion::Neck, Near, false, FMath::Rand() % 1000);
    if (!NeckStump)
    {
        return false;
    }
    AAHTornHead::Off(this, Skel, Head, Cut, Near, Dir.GetSafeNormal() * 120.f + FVector(0.f, 0.f, 130.f));
    AHCut::SetCut(Skel, EAHRegion::Neck, Cut, Cut);
    AHCut::SetCut(Head, EAHRegion::Neck, Cut, Cut);
    AHCut::OnlySkin(Head);          // the rest of it went with it
    TArray<USceneComponent*> On;
    Head->GetChildrenComponents(true, On);
    for (USceneComponent* Hair : On)
    {
        if (!Hair->IsA<UAHFleshPiece>()) Hair->SetVisibility(false);
    }
    CameApartAt = static_cast<float>(GetWorld()->GetTimeSeconds());
    const FVector At = NeckStump->GetMiddle();
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, At, 1.f, 3200.f);
    ReportNoise(this, At, 1100.f, By);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(At, Dir * 170.f + FVector(0.f, 0.f, 160.f), 26, 0.6f);
    }
    if (!bDead)
    {
        UGameplayStatics::ApplyDamage(this, MaxHealth * 10.f, nullptr, By, UDamageType::StaticClass());
    }
    ApplyMissingLimbs();
    return true;
}

void AEnemy::SpillGuts(int32 Which, const FVector& Along, float Half, AActor* By)
{
    UAHFleshPiece* Hole = Wounds ? Wounds->GetPiece(Which) : nullptr;
    if (Guts || !Hole)
    {
        return;
    }
    Guts = UAHGutsComponent::Spill(GetMesh(), Hole, Along, Half);
    const FVector At = Hole->GetMiddle();
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, At, 0.9f, 2400.f);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(At + Hole->GetOut() * 2.f, Hole->GetOut() * 110.f, 22, 0.5f);
        Fx->Feed(At + Hole->GetOut() * 12.f, 500.f);
    }
    if (!bDead)
    {
        AddStun(0.9f);
        Voice(TEXT("SW_Enemy_Hurt"), 1.f, 3500.f, true);
    }
}

void AEnemy::TickNeck(float DeltaTime)
{
    NeckSince += DeltaTime;
    if (UAHFxComponent* Fx = NeckStump && NeckSince < 40.f ? AHLimbs::Fx(this) : nullptr)
    {
        Fx->Bleed(NeckStump, NeckStump->GetMiddle(), NeckStump->GetOut(), NeckStump, NeckSince, 6.f, 1.35f, NeckSpurt, NeckFed, DeltaTime);
    }
}

AAHTornLimb* AEnemy::TakeLimb(EAHLimb Limb, const FVector& Pull, AActor* By, const FAHCut* Cut, const FVector* Near)
{
    USkeletalMeshComponent* Skel = GetMesh();
    FAHCut Torn1;
    FVector Middle1 = FVector::ZeroVector;
    if (!Cut && CanLose(Limb) && AHCut::CanCut(Skel))
    {
        // by hand: it comes apart where it's weakest, and not neatly
        Torn1 = AHLimbs::TearPlane(Limb);
        Torn1.N = (Torn1.N + FMath::VRand() * 0.22).GetSafeNormal();
        Torn1.Rag = 1.f;
        Middle1 = FAHFlesh::Get()->OnLimb(AHLimbs::RegionOf(Limb), AHLimbs::TearsAt(Limb));
        Torn1.D = static_cast<float>(FVector::DotProduct(Torn1.N, Middle1));
        Cut = &Torn1;
        Near = &Middle1;
    }
    // (a blade can take another slice off what's left of one)
    const bool bCan = Cut ? bGrabbable && Limbs && Limbs->IsReady() && Limb != EAHLimb::None && !(!AHLimbs::IsUpper(Limb) && Limbs->IsGone(AHLimbs::Other(Limb))) : CanLose(Limb);
    if (!bCan || !Skel)
    {
        return nullptr;
    }
    FVector Point = GetActorLocation(), Dir = FVector::DownVector;
    AHLimbs::Where(Skel, Limb, Point, Dir);
    const bool bArm = AHLimbs::IsArm(Limb), bLeft = AHLimbs::IsLeft(Limb);
    const EAHRegion Region = AHLimbs::RegionOf(Limb);
    const bool bWas = Limbs->IsGone(AHLimbs::Make(bArm, bLeft, false));
    // the end of it had been torn off already (cut off, the skin knows by itself)
    const bool bOuterGone = bWas && !Limbs->GetCut(Region).IsOn() && (Cut || AHLimbs::IsUpper(Limb));
    AAHTornLimb* Torn = AAHTornLimb::TearFrom(this, Skel, Limb, Limbs->GetSkin(), bOuterGone, Pull, Cut, Near);
    if (Wounds && AHCut::CanCut(Skel))
    {
        Wounds->Give(Torn && Cut ? Torn->GetMesh() : nullptr, Region, Cut ? *Cut : AHLimbs::TearPlane(Limb));
    }
    if (Cut)
    {
        Limbs->Lose(Limb, *Cut, *Near);
        Limbs->GetStump(Limb, Point, Dir);
    }
    else
    {
        Limbs->Lose(Limb);
    }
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
        const FAHFlesh* Flesh = FAHFlesh::Get();
        FAHFlesh::HasNeck(Wounds->GetHead());
        UAHWoundsComponent::FSlash Pit;
        if (Flesh && AHCut::CanCut(GetMesh()) && Hit.GetComponent() == GetMesh() && Flesh->Locate(GetMesh(), Hit, Dir, Pit.At, Pit.Region, At.Out))
        {
            At.bExact = true;
            At.Point = At.Out.TransformPosition(Pit.At.P);
            At.Normal = At.Out.TransformVectorNoScale(Pit.At.N).GetSafeNormal();
            At.Bone = Pit.At.Bone;
            Pit.bHole = true;
            Pit.Half = FMath::FRandRange(0.42f, 0.56f);
            Pit.Depth = FMath::FRandRange(2.2f, 3.2f);
            Pit.Dir = At.Out.InverseTransformVectorNoScale(Dir).GetSafeNormal();
            Pit.N = FVector::CrossProduct(Pit.Dir, FMath::Abs(Pit.Dir.Z) < 0.9 ? FVector::UpVector : FVector::RightVector).GetSafeNormal();
            FAHCut None;
            FVector Nowhere;
            Wounds->Slash(Pit, None, Nowhere);
        }
        Wounds->Hole(At, FMath::FRandRange(0.62f, 0.80f), FMath::FRandRange(12.f, 28.f));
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
    if (NeckStump) TickNeck(DeltaTime);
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
        UE_LOG(LogTemp, Verbose, TEXT("[Crawl] %s: passive %d, down for %.1f more, stun %.2f, tone %.2f, phase %.2f, front %.2f, upright %.2f, away %.0f, chest %.0f cm/s, spin %.1f"), *GetName(), bPassive ? 1 : 0, DownUntil - Now, Stun, MuscleTone, DragPhase, DragFront, DragUp, FVector::Dist2D(PlayerPawn ? PlayerPawn->GetActorLocation() : FVector::ZeroVector, GetActorLocation()),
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
    DragUp = static_cast<float>(Spine.Z);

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
    const float Off = !bOver && High < 27.f ? 85.f * (1.f - FMath::Exp(-14.f * DeltaTime)) : 0.f;       // off the floor a little: there's an arm under it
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
    if (bOver == bDragTucked)
    {
        // Rolling, the arms go up past its ears, out of the way, and don't prop it up on its side
        bDragTucked = !bOver;
        ApplyMissingLimbs();
        for (const TCHAR* Bone : { TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("lowerarm_r"), TEXT("hand_r") })
        {
            if (FBodyInstance* Part = bDragTucked ? Skel->GetBodyInstance(Bone) : nullptr)
            {
                Part->SetResponseToChannels(FCollisionResponseContainer(ECR_Ignore));
            }
        }
    }
    if (!bOver)
    {
        DragPhase = 0.f;
        for (int32 i = 0; i < 2; ++i)
        {
            if (HandBone[i].IsNone()) continue;
            FVector Past = Chest + Along * 62.f + FVector::CrossProduct(FVector::UpVector, Along) * (i == 0 ? -9.f : 9.f);
            Past.Z = Floor + 9.f;
            Lean(HandBone[i], ((Past - Skel->GetSocketLocation(HandBone[i])) * 9.f).GetClampedToMaxSize(420.f), 32.f, true);
        }
        return;
    }
    // ...and the head up, to see you
    Lean(HeadBone, ((Chest + Way * 27.f + FVector(0.f, 0.f, 20.f)) - Head) * 7.f, 30.f, true);

    if (Dist < 115.f)
    {
        // up on its elbows, and then at your legs
        if (DragBite < 0.f && Now - LastAttackTime > AttackCooldown * 1.5f)
        {
            LastAttackTime = Now;
            DragBite = 0.55f;
            Voice(TEXT("SW_Enemy_Attack"), 1.f, 3000.f, true);
            Skel->AddImpulse(FVector(0.f, 0.f, 95.f) - Way * 30.f, ChestBone, true);
        }
        else if (DragBite >= 0.f)
        {
            const float Before = DragBite;
            DragBite -= DeltaTime;
            if (Before > 0.2f && DragBite <= 0.2f) Skel->AddImpulse(Way * 230.f + FVector(0.f, 0.f, 70.f), ChestBone, true);
            if (DragBite < 0.f)
            {
                DragBite = -1.f;
                if (Dist < 105.f && PlayerPawn && FVector::Dist(Skel->GetSocketLocation(HeadBone), PlayerPawn->GetActorLocation()) < 135.) PerformAttack();
            }
        }
        return;
    }

    DragBite = -1.f;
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
        Haul(Way * Pull + Across * 10.f, 48.f);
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
    const FRotator Lie = FRotationMatrix::MakeFromXZ(-Floor.ImpactNormal, Way.RotateAngleAxis(FMath::FRandRange(-9.f, 9.f), FVector::UpVector)).Rotator();
    if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(this, Look, FVector(7.f, FMath::FRandRange(11.f, 17.f), FMath::FRandRange(26.f, 38.f)), Floor.ImpactPoint, Lie, 150.f))
    {
        D->SetFadeScreenSize(0.003f);
        D->SetFadeIn(0.f, 0.2f);
    }
}
