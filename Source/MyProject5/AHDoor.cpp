// AHDoor.cpp

#include "AHDoor.h"
#include "AHFxComponent.h"
#include "AHLeftover.h"
#include "AHLimbs.h"
#include "GrappleComponent.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"
#include "EngineUtils.h"
#include "AEnemy.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"
#include "AI/NavigationSystemBase.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    struct FDoorPhysicsState
    {
        float AngularVel = 0.f;      // normalized alpha / sec
        float RattleTime = 0.f;      // remaining locked-rattle shake duration
        float AutoCloseTimer = -1.f; // >= 0 counts down to gentle auto-close
        bool bSlamImpact = false;    // play stop-bounce damping when slamming open
    };

    TMap<TWeakObjectPtr<const AAHDoor>, FDoorPhysicsState>& DoorPhysicsMap()
    {
        static TMap<TWeakObjectPtr<const AAHDoor>, FDoorPhysicsState> Map;
        return Map;
    }

    FDoorPhysicsState& GetDoorPhysics(const AAHDoor* Door)
    {
        auto& Map = DoorPhysicsMap();
        if (Map.Num() > 64)
        {
            for (auto It = Map.CreateIterator(); It; ++It)
            {
                if (!It.Key().IsValid())
                {
                    It.RemoveCurrent();
                }
            }
        }
        return Map.FindOrAdd(Door);
    }
    UStaticMeshComponent* MakePart(AActor* Owner, const TCHAR* Name, USceneComponent* Parent, UStaticMesh* Cube)
    {
        UStaticMeshComponent* Part = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Part->SetupAttachment(Parent);
        if (Cube)
        {
            Part->SetStaticMesh(Cube);
        }
        Part->SetCollisionProfileName(TEXT("BlockAll"));
        Part->SetCanEverAffectNavigation(false);   // the NavMesh runs through doorways (unless locked)
        Part->SetMobility(EComponentMobility::Movable);
        return Part;
    }

    UMaterialInterface* LoadOptional(const TSoftObjectPtr<UMaterialInterface>& Soft)
    {
        if (Soft.IsNull())
        {
            return nullptr;
        }
        const FString Package = Soft.ToSoftObjectPath().GetLongPackageName();
        return FPackageName::DoesPackageExist(Package) ? Soft.LoadSynchronous() : nullptr;
    }
}

namespace
{
    // ah.JamDoor: the nearest limb on the floor goes through the handles of the nearest door
    FAutoConsoleCommandWithWorld CmdJamDoor(TEXT("ah.JamDoor"), TEXT("Puts the nearest torn off limb through the handles of the nearest shut door"),
        FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
        {
            AMyFPSPawn* You = World ? Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr;
            AAHDoor* Door = nullptr;
            AAHTornLimb* Limb = nullptr;
            if (!You) return;
            for (TActorIterator<AAHDoor> It(World); It; ++It) if (It->CanJam() && (!Door || It->GetDistanceTo(You) < Door->GetDistanceTo(You))) Door = *It;
            for (TActorIterator<AAHTornLimb> It(World); It; ++It) if (!Limb || It->GetDistanceTo(You) < Limb->GetDistanceTo(You)) Limb = *It;
            if (Door && Limb) Door->JamWith(Limb, You);
        }));
}

AAHDoor::AAHDoor()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;   // only ticks while swinging

    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Cube = CubeFinder.Succeeded() ? CubeFinder.Object : nullptr;

    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = Root;

    HingeLeft = CreateDefaultSubobject<USceneComponent>(TEXT("HingeLeft"));
    HingeLeft->SetupAttachment(Root);
    HingeRight = CreateDefaultSubobject<USceneComponent>(TEXT("HingeRight"));
    HingeRight->SetupAttachment(Root);

    LeafLeft = MakePart(this, TEXT("LeafLeft"), HingeLeft, Cube);
    LeafRight = MakePart(this, TEXT("LeafRight"), HingeRight, Cube);
    HandleLeft = MakePart(this, TEXT("HandleLeft"), HingeLeft, Cube);
    HandleRight = MakePart(this, TEXT("HandleRight"), HingeRight, Cube);
    HandleLeft->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HandleRight->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    JambLeft = MakePart(this, TEXT("JambLeft"), Root, Cube);
    JambRight = MakePart(this, TEXT("JambRight"), Root, Cube);
    FrameHead = MakePart(this, TEXT("FrameHead"), Root, Cube);

    SkinLeft = MakePart(this, TEXT("SkinLeft"), HingeLeft, nullptr);
    SkinRight = MakePart(this, TEXT("SkinRight"), HingeRight, nullptr);
    BoltBar = MakePart(this, TEXT("BoltBar"), HingeRight, Cube);
    for (UStaticMeshComponent* Part : { SkinLeft, SkinRight, BoltBar }) Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    EnemyTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("EnemyTrigger"));
    EnemyTrigger->SetupAttachment(Root);
    EnemyTrigger->SetCollisionProfileName(TEXT("Trigger"));
    EnemyTrigger->SetCanEverAffectNavigation(false);

    JamNear = CreateDefaultSubobject<UPhysicsHandleComponent>(TEXT("JamNear"));
    JamFar = CreateDefaultSubobject<UPhysicsHandleComponent>(TEXT("JamFar"));
    for (UPhysicsHandleComponent* H : { JamNear, JamFar })
    {
        H->LinearStiffness = 2600.f;
        H->LinearDamping = 160.f;
        H->InterpolationSpeed = 60.f;
    }

    // Steel doors to match the facility; anything missing just keeps the engine grey.
    LeafMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/ForestResearch/Materials/M_FR_Steel.M_FR_Steel")));
    FrameMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/ForestResearch/Materials/M_FR_Charcoal.M_FR_Charcoal")));
}

void AAHDoor::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Layout();
    if (bStartOpen)
    {
        OpenAlpha = TargetAlpha = 1.f;
    }
    ApplySwing();
}

void AAHDoor::BeginPlay()
{
    Super::BeginPlay();
    DoorPhysicsMap().Remove(this);
    Layout();
    MeasureSwing();
    OpenAlpha = TargetAlpha = bStartOpen ? 1.f : 0.f;
    ApplySwing();
    EnemyTrigger->OnComponentBeginOverlap.AddDynamic(this, &AAHDoor::OnTriggerBegin);
}

void AAHDoor::MeasureSwing()
{
    FCollisionQueryParams Params(SCENE_QUERY_STAT(DoorMeasure), true, this);
    FCollisionObjectQueryParams Walls;
    Walls.AddObjectTypesToQuery(ECC_WorldStatic);
    const float Was = SwingSign;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        SwingSign = Side == 0 ? 1.f : -1.f;
        for (int32 k = 0; k < 2; ++k)
        {
            const bool bRight = k == 1;
            const UStaticMeshComponent* Leaf = bRight ? LeafRight : LeafLeft;
            float& Best = Opens[k][Side];
            Best = 170.f;
            // from flat back towards square: the first one with nothing in the way, all the way there
            float Free = OpenAngle;
            for (float A = 104.f; A <= 170.f; A += 6.f)
            {
                const FTransform Hinge(FRotator(0.f, A * SwingSign * (bRight ? -1.f : 1.f), 0.f), HingeAt(bRight, 1.f));
                const FTransform T = Leaf->GetRelativeTransform() * Hinge * GetActorTransform();
                const FVector Half = (Leaf->GetRelativeScale3D().GetAbs() * 50.f - FVector(0.5f, 5.f, 9.f)).ComponentMax(FVector(1.f));
                if (GetWorld()->OverlapAnyTestByObjectType(T.GetLocation() + FVector(0.f, 0.f, 4.f), T.GetRotation(), Walls, FCollisionShape::MakeBox(Half), Params)) break;
                Free = A;
            }
            Best = Free > 145.f ? Free - 3.f : OpenAngle;       // halfway is no use to anybody
        }
    }
    SwingSign = Was;
}

FVector AAHDoor::HingeAt(bool bRight, float Alpha) const
{
    const float Side = bRight ? Width * 0.5f : -Width * 0.5f;
    const bool bFolds = Opens[bRight ? 1 : 0][SwingSign >= 0.f ? 0 : 1] > 145.f;
    return FVector(bFolds ? -SwingSign * 9.f * FMath::SmoothStep(0.25f, 0.85f, Alpha) : 0.f, Side, 0.f);
}

void AAHDoor::Layout()
{
    // Unit cube is 100 cm; parts are scaled boxes. Hinges sit at the doorway edges.
    const float LeafWidth = bDoubleDoor ? Width * 0.5f - 1.f : Width - 2.f;
    const float LeafHeight = Height - 1.f;
    const FVector LeafScale(Thickness / 100.f, LeafWidth / 100.f, LeafHeight / 100.f);

    HingeLeft->SetRelativeLocation(FVector(0.f, -Width * 0.5f, 0.f));
    HingeRight->SetRelativeLocation(FVector(0.f, Width * 0.5f, 0.f));

    // Left leaf runs +Y from its hinge, right leaf -Y from its hinge
    LeafLeft->SetRelativeLocation(FVector(0.f, LeafWidth * 0.5f + 1.f, LeafHeight * 0.5f + 0.5f));
    LeafLeft->SetRelativeScale3D(LeafScale);
    LeafRight->SetRelativeLocation(FVector(0.f, -(LeafWidth * 0.5f + 1.f), LeafHeight * 0.5f + 0.5f));
    LeafRight->SetRelativeScale3D(LeafScale);

    // Push-bar style handles across both faces, near the free edge
    const FVector HandleScale((Thickness + 9.f) / 100.f, 0.035f, 0.035f);
    HandleLeft->SetRelativeLocation(FVector(0.f, LeafWidth * 0.82f, 105.f));
    HandleLeft->SetRelativeScale3D(FVector(HandleScale.X, 0.22f, HandleScale.Z));
    HandleRight->SetRelativeLocation(FVector(0.f, -LeafWidth * 0.82f, 105.f));
    HandleRight->SetRelativeScale3D(FVector(HandleScale.X, 0.22f, HandleScale.Z));

    const bool bRight = bDoubleDoor;
    LeafRight->SetVisibility(bRight);
    HandleRight->SetVisibility(bRight);
    LeafRight->SetCollisionEnabled(bRight ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);

    // Frame
    const float FrameDepth = Thickness + 10.f;
    JambLeft->SetRelativeLocation(FVector(0.f, -Width * 0.5f - 4.f, Height * 0.5f + 2.f));
    JambLeft->SetRelativeScale3D(FVector(FrameDepth / 100.f, 0.08f, (Height + 4.f) / 100.f));
    JambRight->SetRelativeLocation(FVector(0.f, Width * 0.5f + 4.f, Height * 0.5f + 2.f));
    JambRight->SetRelativeScale3D(FVector(FrameDepth / 100.f, 0.08f, (Height + 4.f) / 100.f));
    FrameHead->SetRelativeLocation(FVector(0.f, 0.f, Height + 4.f));
    FrameHead->SetRelativeScale3D(FVector(FrameDepth / 100.f, (Width + 16.f) / 100.f, 0.08f));
    for (UStaticMeshComponent* Part : { JambLeft, JambRight, FrameHead })
    {
        Part->SetVisibility(bShowFrame);
        Part->SetCollisionEnabled(bShowFrame ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    }

    // Enemies coming through from either side
    EnemyTrigger->SetBoxExtent(FVector(110.f, Width * 0.5f + 20.f, Height * 0.5f));
    EnemyTrigger->SetRelativeLocation(FVector(0.f, 0.f, Height * 0.5f));

    // A locked door is a wall as far as the NavMesh is concerned (rebuild navigation after changing it)
    LeafLeft->SetCanEverAffectNavigation(bLocked);
    LeafRight->SetCanEverAffectNavigation(bLocked && bDoubleDoor);

    if (UMaterialInterface* Mat = LoadOptional(LeafMaterial))
    {
        LeafLeft->SetMaterial(0, Mat);
        LeafRight->SetMaterial(0, Mat);
    }
    if (UMaterialInterface* Mat = LoadOptional(FrameMaterial))
    {
        for (UStaticMeshComponent* Part : { JambLeft, JambRight, FrameHead, HandleLeft, HandleRight })
        {
            Part->SetMaterial(0, Mat);
        }
        BoltBar->SetMaterial(0, Mat);
    }

    // The bolt: across the gap, on the side it can be drawn from
    BoltBar->SetVisibility(bBolted);
    BoltBar->SetRelativeScale3D(FVector(0.022f, 0.34f, 0.022f));
    BoltBar->SetRelativeLocation(FVector(Thickness * 0.5f + 2.2f, -LeafWidth + (bLocked ? -4.f : 15.f), 128.f));

    // Something better looking hung on the same hinges
    UStaticMesh* Better = !LeafMesh.IsNull() && FPackageName::DoesPackageExist(LeafMesh.ToSoftObjectPath().GetLongPackageName()) ? LeafMesh.LoadSynchronous() : nullptr;
    SkinLeft->SetStaticMesh(Better);
    SkinRight->SetStaticMesh(bDoubleDoor ? Better : nullptr);
    if (Better)
    {
        // No two of them have been through the same: how much of the blood that's painted on it each leaf's been spared (Tools/surfaces_ue59.py)
        FRandomStream Luck(static_cast<int32>(GetTypeHash(FIntVector(GetActorLocation() * 0.1))));
        Luck.FRand();
        for (UStaticMeshComponent* Skin : { SkinLeft, SkinRight })
        {
            const float Dice = Luck.FRand();
            Skin->SetDefaultCustomPrimitiveDataFloat(0, Dice < 0.5f ? 0.85f : Dice < 0.78f ? 0.4f : 0.f);
        }
        const FBox B = Better->GetBoundingBox();
        const FVector Fit(LeafWidth / FMath::Max(1., B.Max.X), 1.f, LeafHeight / FMath::Max(1., B.Max.Z));
        SkinLeft->SetRelativeTransform(FTransform(FRotator(0.f, 90.f, 0.f), FVector(0.f, 1.f, 0.5f), Fit));
        SkinRight->SetRelativeTransform(FTransform(FRotator(0.f, -90.f, 0.f), FVector(0.f, -1.f, 0.5f), Fit));
        for (UStaticMeshComponent* Part : { LeafLeft, LeafRight, HandleLeft, HandleRight })
        {
            // it still has to count as there: only nothing of it is drawn
            Part->SetRenderInMainPass(false);
            Part->SetRenderInDepthPass(false);
            Part->SetCastShadow(false);
            Part->bVisibleInRayTracing = false;
            Part->bAffectDynamicIndirectLighting = false;
            Part->bAffectDistanceFieldLighting = false;
        }
    }
}

bool AAHDoor::AtBolt(const AActor* Who) const
{
    return bBolted && Who && GetActorTransform().InverseTransformPosition(Who->GetActorLocation()).X > 0.;
}

void AAHDoor::ApplySwing()
{
    const FDoorPhysicsState& Phys = GetDoorPhysics(this);
    float RattleDeg = 0.f;
    if (Phys.RattleTime > 0.f)
    {
        const float Decay = FMath::Clamp(Phys.RattleTime / 0.35f, 0.f, 1.f);
        RattleDeg = FMath::Sin(Phys.RattleTime * 75.f) * 1.8f * Decay;
    }
    // held by an arm, there's a hand's breadth of give in it
    const float Give = Jam.IsValid() ? 3.4f * JamKick * PushSide : 0.f;
    HingeLeft->SetRelativeLocationAndRotation(HingeAt(false, OpenAlpha), FRotator(0.f, LeafAngle(false, OpenAlpha) * SwingSign + RattleDeg + Give, 0.f));
    HingeRight->SetRelativeLocationAndRotation(HingeAt(true, OpenAlpha), FRotator(0.f, -(LeafAngle(true, OpenAlpha) * SwingSign + RattleDeg + Give), 0.f));

    // Standing open square to the wall it'd catch everyone who comes through at a slant: they brush past it
    const bool bWant = OpenAlpha > 0.4f || bGivesWay;
    // shutting on somebody who's halfway through it: not solid again until they're out, or they're stuck in it
    const auto Somebody = [this](const UStaticMeshComponent* Leaf)
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(DoorSomebody), false, this);
        return GetWorld() && Leaf->IsVisible() && GetWorld()->OverlapAnyTestByObjectType(Leaf->GetComponentLocation(), Leaf->GetComponentQuat(), FCollisionObjectQueryParams(ECC_Pawn),
            FCollisionShape::MakeBox(Leaf->GetComponentScale().GetAbs() * 50.f + FVector(1.f)), Params);
    };
    if (bWant != bLetsBy && (bWant || !(Somebody(LeafLeft) || (bDoubleDoor && Somebody(LeafRight)))))
    {
        bLetsBy = bWant;
        LeafLeft->SetCollisionResponseToChannel(ECC_Pawn, bWant && LeafAngle(false, 1.f) < 145.f ? ECR_Ignore : ECR_Block);
        LeafRight->SetCollisionResponseToChannel(ECC_Pawn, bWant && LeafAngle(true, 1.f) < 145.f ? ECR_Ignore : ECR_Block);
    }
}

void AAHDoor::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    FDoorPhysicsState& Phys = GetDoorPhysics(this);
    const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.05f);

    if (Phys.RattleTime > 0.f)
    {
        Phys.RattleTime = FMath::Max(0.f, Phys.RattleTime - Dt);
    }

    auto IsPawnBlockingAngle = [&](float CandidateAlpha) -> bool
    {
        UWorld* World = GetWorld();
        if (!World)
        {
            return false;
        }
        FCollisionQueryParams Params(SCENE_QUERY_STAT(DoorSwingCheck), false, this);
        FCollisionObjectQueryParams PawnObjects;
        PawnObjects.AddObjectTypesToQuery(ECC_Pawn);
        auto TestLeaf = [&](USceneComponent* Hinge, UStaticMeshComponent* Leaf, float YawDeg) -> bool
        {
            if (!Hinge || !Leaf || !Leaf->IsVisible())
            {
                return false;
            }
            const FTransform ActorT = GetActorTransform();
            const FTransform HingeLocal(FRotator(0.f, YawDeg, 0.f), HingeAt(Hinge == HingeRight, CandidateAlpha));
            const FTransform LeafWorld = Leaf->GetRelativeTransform() * HingeLocal * ActorT;
            const FVector HalfExtent = (LeafWorld.GetScale3D().GetAbs() * 50.f - FVector(1.5f, 4.f, 6.f)).ComponentMax(FVector(1.f));
            return World->OverlapAnyTestByObjectType(
                LeafWorld.GetLocation(), LeafWorld.GetRotation(), PawnObjects,
                FCollisionShape::MakeBox(HalfExtent), Params);
        };
        return TestLeaf(HingeLeft, LeafLeft, LeafAngle(false, CandidateAlpha) * SwingSign)
            || (bDoubleDoor && TestLeaf(HingeRight, LeafRight, -LeafAngle(true, CandidateAlpha) * SwingSign));
    };

    // Spring-damper hinge dynamics: heavy steel inertia + stop rebound on slams.
    const float SpeedScale = FMath::Clamp(SwingSpeed, 0.5f, 6.f);
    const float Omega = 4.5f * FMath::Sqrt(SpeedScale);
    const float Stiffness = Omega * Omega;
    const float Damping = (Phys.bSlamImpact ? 1.55f : 1.95f) * Omega;

    const float Accel = (TargetAlpha - OpenAlpha) * Stiffness - Phys.AngularVel * Damping;
    float NextVel = Phys.AngularVel + Accel * Dt;
    float NextAlpha = OpenAlpha + NextVel * Dt;

    // Bounce lightly off the physical door stop (1.0) or latch frame (0.0).
    if (NextAlpha > 1.f)
    {
        NextAlpha = 1.f;
        NextVel = (Phys.bSlamImpact && NextVel > 0.35f) ? -NextVel * 0.28f : 0.f;
        Phys.bSlamImpact = false;
    }
    else if (NextAlpha < 0.f)
    {
        NextAlpha = 0.f;
        NextVel = (NextVel < -0.5f) ? -NextVel * 0.14f : 0.f;
    }

    TickJam(Dt);

    // An arm on its own in the way of a door that's really moving: the door wins
    if (FMath::Abs(NextVel) > 0.8f)
    {
        for (TActorIterator<AAHLeftover> It(GetWorld()); It; ++It)
        {
            if (It->IsDead() || FVector::DistSquared(It->GetActorLocation(), GetActorLocation()) > FMath::Square(320.)) continue;
            for (UStaticMeshComponent* Leaf : { LeafLeft, bDoubleDoor ? LeafRight : nullptr })
            {
                if (!Leaf || !Leaf->IsVisible()) continue;
                const FTransform T = Leaf->GetComponentTransform();
                const FVector P = It->ClosestPoint(T.GetLocation() - FVector(0.f, 0.f, T.GetScale3D().Z * 50.f)), In = T.InverseTransformPositionNoScale(P);
                const FVector Half = T.GetScale3D().GetAbs() * 50.f + FVector(5.f, 7.f, 5.f);
                if (FMath::Abs(In.X) < Half.X && FMath::Abs(In.Y) < Half.Y && FMath::Abs(In.Z) < Half.Z)
                {
                    It->Crush(P, (P - T.GetLocation()).GetSafeNormal2D(), this);
                    break;
                }
            }
        }
    }

    const bool bMoving = FMath::Abs(NextAlpha - OpenAlpha) > KINDA_SMALL_NUMBER;
    const bool bInitialSwingOpen = (TargetAlpha > 0.5f && OpenAlpha < 0.25f);
    if (bMoving && !bInitialSwingOpen && !bGivesWay && IsPawnBlockingAngle(NextAlpha))
    {
        // Yield cleanly to any pawn in the swing arc instead of shoving them into a wall.
        Phys.AngularVel *= 0.2f;
        HeldUp += TargetAlpha < 0.5f ? Dt : 0.f;
        if (HeldUp > 0.35f && !bLocked)
        {
            // if it's one of them, half in and half out: it shoves the door open again, or it'd stand there all night
            for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
            {
                if (It->IsDead() || FVector::DistSquared2D(It->GetActorLocation(), GetActorLocation()) > FMath::Square(170.) || FMath::Abs(It->GetActorLocation().Z - GetActorLocation().Z) > 220.) continue;
                bGivesWay = true;
                TargetAlpha = 1.f;
                Phys.AutoCloseTimer = 3.f;
                break;
            }
            HeldUp = 0.f;
        }
    }
    else
    {
        HeldUp = 0.f;
        if (OpenAlpha > 0.85f) bGivesWay = false;
        OpenAlpha = NextAlpha;
        Phys.AngularVel = NextVel;
    }

    ApplySwing();

    // Gentle auto-close for enemy-opened doors once the doorway is clear.
    if (Phys.AutoCloseTimer >= 0.f && TargetAlpha > 0.5f)
    {
        Phys.AutoCloseTimer -= Dt;
        if (Phys.AutoCloseTimer <= 0.f)
        {
            if (IsPawnBlockingAngle(0.5f) || IsPawnBlockingAngle(0.05f))
            {
                Phys.AutoCloseTimer = 1.5f;
            }
            else
            {
                Phys.AutoCloseTimer = -1.f;
                Close(nullptr);
            }
        }
    }

    const bool bSettled = FMath::IsNearlyEqual(OpenAlpha, TargetAlpha, 0.002f)
        && FMath::Abs(Phys.AngularVel) < 0.01f
        && Phys.RattleTime <= 0.f
        && Phys.AutoCloseTimer < 0.f
        && !Jam.IsValid();
    if (bSettled)
    {
        OpenAlpha = TargetAlpha;
        Phys.AngularVel = 0.f;
        ApplySwing();
        SetActorTickEnabled(false);
    }
}

void AAHDoor::DoorSound(const TCHAR* Prefix, int32 Variants, float Volume, float NoiseRange, AActor* NoiseMaker)
{
    const FVector Where = GetActorLocation() + FVector(0.f, 0.f, 110.f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(Prefix, Variants), Where, Volume, FMath::FRandRange(0.94f, 1.06f), 2500.f);
    AEnemy::ReportNoise(this, Where, NoiseRange, NoiseMaker);
}

void AAHDoor::OpenAwayFrom(const FVector& From, bool bSlam, AActor* Opener)
{
    if (bLocked)
    {
        return;
    }
    if (Jam.IsValid())
    {
        if (AEnemy* Enemy = Cast<AEnemy>(Opener))
        {
            Shove(Enemy);
            return;
        }
        Unjam(false);
    }
    // Which side are they on? Swing the other way.
    const FVector Local = GetActorTransform().InverseTransformPosition(From);
    const bool bWasShut = OpenAlpha < 0.05f;
    if (bWasShut)
    {
        SwingSign = Local.X >= 0.f ? 1.f : -1.f;
    }
    TargetAlpha = 1.f;
    SwingSpeed = (bSlam ? 3.f : 1.f) / FMath::Max(SwingTime, 0.05f);
    FDoorPhysicsState& Phys = GetDoorPhysics(this);
    Phys.AngularVel = FMath::Max(Phys.AngularVel, (bSlam ? 4.2f : 1.1f) / FMath::Max(SwingTime, 0.1f));
    Phys.bSlamImpact = bSlam;
    if (Cast<AEnemy>(Opener))
    {
        Phys.AutoCloseTimer = 7.f;
    }
    else
    {
        Phys.AutoCloseTimer = -1.f;
    }
    SetActorTickEnabled(true);

    if (bSlam)
        DoorSound(TEXT("SW_Door_Slam"), 1, 1.f, SlamNoiseRange, Opener);
    else
        DoorSound(TEXT("SW_Door_Open"), 2, 0.8f, OpenNoiseRange, Opener);
}

void AAHDoor::Close(AActor* Closer)
{
    TargetAlpha = 0.f;
    SwingSpeed = 1.f / FMath::Max(SwingTime, 0.05f);
    FDoorPhysicsState& Phys = GetDoorPhysics(this);
    Phys.AngularVel = FMath::Min(Phys.AngularVel, -0.8f / FMath::Max(SwingTime, 0.1f));
    Phys.bSlamImpact = false;
    Phys.AutoCloseTimer = -1.f;
    SetActorTickEnabled(true);
    DoorSound(TEXT("SW_Door_Close"), 1, 0.9f, CloseNoiseRange, Closer);
}

void AAHDoor::SetLocked(bool bInLocked)
{
    bLocked = bInLocked;
    LeafLeft->SetCanEverAffectNavigation(bLocked);
    LeafRight->SetCanEverAffectNavigation(bLocked && bDoubleDoor);
    FNavigationSystem::UpdateComponentData(*LeafLeft);
    FNavigationSystem::UpdateComponentData(*LeafRight);
    if (bLocked && (TargetAlpha > 0.f || OpenAlpha > 0.05f))
    {
        Close(nullptr);
    }
}

FString AAHDoor::GetPrompt(const AMyFPSPawn* User) const
{
    if (bLocked)
    {
        return AtBolt(User) ? FString(TEXT("Draw the bolt")) : bBolted ? FString(TEXT("Bolted from the other side")) : LockedPrompt;
    }
    if (Jam.IsValid())
    {
        return TEXT("Take it out");
    }
    return IsOpen() ? TEXT("Close door") : TEXT("Open door");
}

void AAHDoor::Interact(AMyFPSPawn* User)
{
    if (!User)
    {
        return;
    }
    if (bLocked && AtBolt(User))
    {
        SetLocked(false);
        Layout();
        DoorSound(TEXT("SW_Door_Locked"), 1, 0.8f, RattleNoiseRange, User);
        return;
    }
    if (bLocked)
    {
        const float Now = GetWorld()->GetTimeSeconds();
        if (Now - LastRattleTime > 0.6f)
        {
            LastRattleTime = Now;
            GetDoorPhysics(this).RattleTime = 0.35f;
            SetActorTickEnabled(true);
            DoorSound(TEXT("SW_Door_Locked"), 1, 0.9f, RattleNoiseRange, User);
        }
        return;
    }
    if (Jam.IsValid())
    {
        AAHTornLimb* Limb = Unjam(false);
        if (UGrappleComponent* Hand = User->GetGrapple())
        {
            Hand->Take(Limb);
        }
        return;
    }
    if (IsOpen())
    {
        Close(User);
    }
    else
    {
        // Barging through at a sprint slams it
        const bool bSlam = User->GetPlanarSpeed() > User->GetWalkSpeed() * 1.4f;
        OpenAwayFrom(User->GetActorLocation(), bSlam, User);
    }
}

void AAHDoor::OnTriggerBegin(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
    int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
    if (bLocked || IsOpen())
    {
        return;
    }
    if (bEnemiesCanOpen)
    {
        if (const AEnemy* Enemy = Cast<AEnemy>(OtherActor))
        {
            if (!Enemy->IsDead() && !Cast<AAHLeftover>(OtherActor))         // (that one can't reach the handle)
            {
                const bool bHunting = Enemy->GetState() == EAIState::Chase || Enemy->GetState() == EAIState::Attack;
                OpenAwayFrom(Enemy->GetActorLocation(), bHunting, OtherActor);
                return;
            }
        }
    }
    if (Jam.IsValid())
    {
        return;
    }
    // Player sprinting directly into an unlocked door physically barges it open.
    if (AMyFPSPawn* Player = Cast<AMyFPSPawn>(OtherActor))
    {
        if (Player->GetPlanarSpeed() > Player->GetWalkSpeed() * 1.35f)
        {
            const FVector LocalPos = GetActorTransform().InverseTransformPosition(Player->GetActorLocation());
            const FVector ToDoor = (GetActorLocation() - Player->GetActorLocation()).GetSafeNormal2D();
            const FVector PlayerFwd = Player->GetActorForwardVector().GetSafeNormal2D();
            if (FMath::Abs(LocalPos.Y) < Width * 0.55f && FVector::DotProduct(ToDoor, PlayerFwd) > 0.35f)
            {
                OpenAwayFrom(Player->GetActorLocation(), true, Player);
            }
        }
    }
}

// ------------------------------------------------------------------ an arm through the handles

void AAHDoor::JamWith(AAHTornLimb* Limb, AMyFPSPawn* By)
{
    if (!Limb || !By || !CanJam())
    {
        return;
    }
    FName FarBone;
    const FVector Near = Limb->GetGripPoint(), Far = Limb->GetFarPoint(FarBone);
    Jam = Limb;
    // as long as it is when it's straight, however it was lying
    const FVector Joint = Limb->GetMesh()->GetSocketLocation(Limb->GetGripBone());
    JamApart = FMath::Clamp(static_cast<float>(FarBone == Limb->GetGripBone() ? FVector::Dist(Near, Far) : (FVector::Dist(Near, Joint) + FVector::Dist(Joint, Far)) * 1.05), 14.f, 64.f);        // (pulled tight: it's wedged)
    JamSide = GetActorTransform().InverseTransformPosition(By->GetActorLocation()).X >= 0. ? 1.f : -1.f;
    // whole, half of one, or half eaten: it's as good as the bone that's in it
    JamMax = JamLeft = ArmHolds * (AHLimbs::IsArm(Limb->GetLimb()) ? 1.f : 2.f) * (AHLimbs::IsUpper(Limb->GetLimb()) ? 1.f : 0.62f) / (1.f + 0.2f * Limb->GetBites());
    JamKick = 0.6f;
    NextShove = 0.8f;
    Limb->SetJammed(true);
    JamNear->GrabComponentAtLocation(Limb->GetMesh(), Limb->GetGripBone(), Near);
    JamFar->GrabComponentAtLocation(Limb->GetMesh(), FarBone, Far);
    JamNear->SetTargetLocation(Near);
    JamFar->SetTargetLocation(Far);
    GetDoorPhysics(this).RattleTime = 0.22f;
    SetActorTickEnabled(true);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, Near, 1.f, 900.f);
    DoorSound(TEXT("SW_Door_Locked"), 1, 0.5f, RattleNoiseRange, By);
}

void AAHDoor::TickJam(float Dt)
{
    if (!Jam.IsValid())
    {
        if (JamNear->GetGrabbedComponent() || JamFar->GetGrabbedComponent())
        {
            // it got up and let itself out (AHLeftover.h)
            JamNear->ReleaseComponent();
            JamFar->ReleaseComponent();
            GetDoorPhysics(this).RattleTime = 0.3f;
        }
        return;
    }
    // across both leaves, or over the edge of the one and the frame
    const float Middle = bDoubleDoor ? 0.f : Width * 0.5f - 6.f, Worn = 1.f - JamLeft / FMath::Max(JamMax, 0.01f);
    JamKick = FMath::Max(0.f, JamKick - Dt * 3.2f);
    const FTransform T = GetActorTransform();
    const float X = JamSide * (Thickness * 0.5f + 6.5f) + PushSide * JamKick * 3.f * FMath::Sin(JamKick * 14.f);
    JamNear->SetTargetLocation(T.TransformPosition(FVector(X, Middle - JamApart * 0.5f - 3.f, 105.f - 2.f * Worn)));
    JamFar->SetTargetLocation(T.TransformPosition(FVector(X, Middle + JamApart * 0.5f - 3.f, 106.f - 6.f * Worn)));
    NextShove -= Dt;
    if (NextShove > 0.f)
    {
        return;
    }
    NextShove = FMath::FRandRange(1.1f, 1.9f);
    TArray<AActor*> There;
    EnemyTrigger->GetOverlappingActors(There, AEnemy::StaticClass());
    for (AActor* One : There)
    {
        AEnemy* Enemy = Cast<AEnemy>(One);
        if (Enemy && !Enemy->IsDead() && !Enemy->IsHeld() && !Cast<AAHLeftover>(Enemy) && Enemy->GetBodyState() != EAHBodyState::Down)
        {
            Shove(Enemy);
            if (!Jam.IsValid()) return;
        }
    }
}

void AAHDoor::Shove(AEnemy* By)
{
    AAHTornLimb* Limb = Jam.Get();
    if (!Limb || !By)
    {
        return;
    }
    const float Before = JamLeft / FMath::Max(JamMax, 0.01f);
    JamLeft -= FMath::Clamp(By->GetBodyMass() / 80.f, 0.7f, 2.4f);
    JamKick = 1.f;
    PushSide = GetActorTransform().InverseTransformPosition(By->GetActorLocation()).X >= 0. ? 1.f : -1.f;
    GetDoorPhysics(this).RattleTime = 0.35f;
    SetActorTickEnabled(true);
    const FVector At = Limb->GetGripPoint();
    DoorSound(TEXT("SW_Door_Locked"), 1, 1.f, RattleNoiseRange, By);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, At, 0.7f, 1200.f);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(At, GetActorForwardVector() * (JamSide * 60.f) + FVector(0.f, 0.f, 20.f), 3, 0.5f);
    }
    // you can hear how long it's got
    const float After = JamLeft / FMath::Max(JamMax, 0.01f);
    if ((Before > 0.55f && After <= 0.55f) || (Before > 0.25f && After <= 0.25f))
    {
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, At, 0.8f, 1800.f);
    }
    UE_LOG(LogTemp, Log, TEXT("[Door] %s shoves: %.1f of %.1f left in the arm"), *By->GetName(), JamLeft, JamMax);
    if (JamLeft <= 0.f)
    {
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, At, 1.f, 2600.f);
        Unjam(true);
        OpenAwayFrom(By->GetActorLocation(), true, By);
    }
}

AAHTornLimb* AAHDoor::Unjam(bool bBroke)
{
    AAHTornLimb* Limb = Jam.Get();
    Jam.Reset();
    JamNear->ReleaseComponent();
    JamFar->ReleaseComponent();
    if (Limb)
    {
        Limb->SetJammed(false);
        if (bBroke)
        {
            const FVector At = Limb->GetGripPoint(), Out = GetActorForwardVector() * JamSide;
            Limb->GetMesh()->AddImpulse(Out * 220.f + FVector(0.f, 0.f, 120.f), Limb->GetGripBone(), true);
            if (UAHFxComponent* Fx = AHLimbs::Fx(this))
            {
                Fx->Blood(At, Out * 170.f + FVector(0.f, 0.f, 60.f), 12, 0.6f);
            }
        }
    }
    return Limb;
}
