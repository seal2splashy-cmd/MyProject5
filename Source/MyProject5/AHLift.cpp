// AHLift.cpp

#include "AHLift.h"
#include "AEnemy.h"
#include "AHArchive.h"
#include "AHFarm.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "AHMemory.h"
#include "AHQuarters.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"

namespace
{
    void DressLift(UStaticMeshComponent* Part, const TCHAR* Name)
    {
        const FString Package = FString(TEXT("/Game/AnomalyHunter/Hospital/Meshes/")) + Name;
        if (FPackageName::DoesPackageExist(Package))
        {
            Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + Name)));
        }
    }
    constexpr float LeafTravel = 71.f;
}

AAHLift::AAHLift()
{
    PrimaryActorTick.bCanEverTick = true;
    InteractRange = 170.f;
    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = Root;
    Car = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Car"));
    Car->SetupAttachment(Root);
    Car->SetCollisionProfileName(TEXT("BlockAll"));
    for (int32 i = 0; i < 2; ++i)
    {
        Leaves[i] = CreateDefaultSubobject<UStaticMeshComponent>(i ? TEXT("LeafB") : TEXT("LeafA"));
        Leaves[i]->SetupAttachment(Root);
        Leaves[i]->SetMobility(EComponentMobility::Movable);
        Leaves[i]->SetCollisionProfileName(TEXT("BlockAll"));
        Leaves[i]->SetCanEverAffectNavigation(false);
    }
    CarLight = CreateDefaultSubobject<URectLightComponent>(TEXT("CarLight"));
    CarLight->SetupAttachment(Root);
    CarLight->SetRelativeLocationAndRotation(FVector(0.f, 130.f, 212.f), FRotator(-90.f, 0.f, 0.f));
    CarLight->SetSourceWidth(60.f);
    CarLight->SetSourceHeight(60.f);
    CarLight->SetBarnDoorLength(0.f);
    CarLight->SetIntensityUnits(ELightUnits::Lumens);
    CarLight->SetIntensity(190.f);
    CarLight->SetUseTemperature(true);
    CarLight->SetTemperature(4300.f);
    CarLight->SetAttenuationRadius(620.f);
    CallLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CallLight"));
    CallLight->SetupAttachment(Root);
    CallLight->SetRelativeLocation(FVector(4.f, -12.f, 229.f));
    CallLight->SetIntensityUnits(ELightUnits::Lumens);
    CallLight->SetIntensity(9.f);
    CallLight->SetLightColor(FLinearColor(1.f, 0.42f, 0.10f));
    CallLight->SetAttenuationRadius(260.f);
    CallLight->SetCastShadows(false);
}

void AAHLift::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    DressLift(Car, TEXT("SM_AH_LiftCar"));
    DressLift(Leaves[0], TEXT("SM_AH_LiftLeaf"));
    DressLift(Leaves[1], TEXT("SM_AH_LiftLeaf"));
    Place();
}

void AAHLift::BeginPlay()
{
    Super::BeginPlay();
    CarLumens = CarLight->Intensity;
    // (died, and back further on: it came and went a while ago)
    const UAHMemory* Memory = UAHMemory::Get(this);
    const bool bJustNow = bArrive && !(Memory && Memory->HasMark(this));
    Go(bJustNow ? EState::Arriving : EState::Dead);
    if (bJustNow)
    {
        if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0); PC && PC->PlayerCameraManager)
        {
            PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, 2.6f, FLinearColor::Black);
        }
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_BlastDoor_Motor"), 1), GetActorLocation() + GetActorRightVector() * 130.f + FVector(0.f, 0.f, 260.f), 0.7f, 0.62f, 2500.f);
    }
    Place();
}

void AAHLift::Place()
{
    // one of them sticks a little on its way
    const float Late = FMath::Clamp(Open * 1.22f - 0.22f, 0.f, 1.f);
    Leaves[0]->SetRelativeLocationAndRotation(FVector(-LeafTravel * Open - 1.f, 10.f, 0.f), FRotator::ZeroRotator);
    Leaves[1]->SetRelativeLocationAndRotation(FVector(LeafTravel * Late + 1.f, 10.f, 0.f), FRotator(0.f, 180.f, 0.f));
    Car->SetRelativeLocation(FVector(FMath::FRandRange(-0.5f, 0.5f), FMath::FRandRange(-0.4f, 0.4f), FMath::FRandRange(-0.6f, 0.6f)) * Shake);
}

void AAHLift::Go(EState New)
{
    State = New;
    Time = 0.f;
    const bool bCar = State >= EState::Arriving;
    Car->SetVisibility(bCar);
    CarLight->SetVisibility(bCar);
    CallLight->SetVisibility(State != EState::Dead && State != EState::Gone);
    for (UStaticMeshComponent* Leaf : Leaves) Leaf->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
}

void AAHLift::Clunk(float Loud, float Pitch) const
{
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Metal"), 3), GetActorLocation() + GetActorRightVector() * 120.f + FVector(0.f, 0.f, State == EState::Coming ? 380.f - 300.f * Time / Journey : 210.f), Loud, Pitch, 3000.f);
}

void AAHLift::Call()
{
    if (State != EState::Dead)
    {
        return;
    }
    Go(EState::Coming);
    NextNoise = 0.f;
    NextClunk = 1.2f;
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_BlastDoor_Motor"), 1), GetActorLocation() + FVector(0.f, 0.f, 300.f), 0.7f, 0.7f, 4500.f);
}

bool AAHLift::IsInside(const AActor* Who) const
{
    if (!Who)
    {
        return false;
    }
    const FVector P = GetActorTransform().InverseTransformPosition(Who->GetActorLocation());
    return FMath::Abs(P.X) < 92.f && P.Y > 34.f && P.Y < 240.f;
}

bool AAHLift::IsWaitingFor(const AMyFPSPawn* User) const { return !bArrive && State == EState::Waiting && IsInside(User); }

FString AAHLift::GetPrompt(const AMyFPSPawn* User) const
{
    switch (State)
    {
    case EState::Dead:
        if (bArrive) return FString();
        if (bNeedsCard)
        {
            const AAHRoutine* Hours = AAHRoutine::Get(this);
            if (!Hours || !Hours->HasCard()) return TEXT("It wants a card");
            return Hours->IsCardFull() ? FString(TEXT("Put your card in")) : TEXT("Your card isn't finished: ") + Hours->StillToDo();
        }
        if (bNeedsPower)
        {
            const AAHFarm* Farm = AAHFarm::Get(this);
            const int32 Lit = Farm ? Farm->CountOn() : 0;
            return Lit ? FString::Printf(TEXT("No power. The lamps have it all: %d still lit"), Lit) : FString(TEXT("Call it"));
        }
        if (bNeedsRegister)
        {
            const AAHArchive* All = AAHArchive::Get(this);
            const int32 Short = All ? AAHArchive::Wanted - All->CountHome() : 0;
            return Short > 0 ? FString::Printf(TEXT("It won't answer. %d still to go home"), Short) : FString(TEXT("Call it"));
        }
        return TEXT("No power");
    case EState::Coming: return TEXT("It's coming");
    case EState::Waiting: return !bArrive && IsInside(User) ? FString(TEXT("Go up")) : FString();
    default: return FString();
    }
}

void AAHLift::Interact(AMyFPSPawn* User)
{
    if (bArrive)
    {
        return;
    }
    if (AAHRoutine* Hours = bNeedsCard && State == EState::Dead ? AAHRoutine::Get(this) : nullptr; Hours && Hours->IsCardFull())
    {
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Power_On"), 1), GetActorLocation() + FVector(0.f, 0.f, 120.f), 1.f, 0.9f, 3500.f);
        Call();
        // everybody up, to see you off
        Hours->LightsOut(true);
        return;
    }
    if (const AAHFarm* Farm = bNeedsPower && State == EState::Dead ? AAHFarm::Get(this) : nullptr; Farm && Farm->CountOn() == 0)
    {
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Power_On"), 1), GetActorLocation() + FVector(0.f, 0.f, 120.f), 1.f, 0.9f, 3500.f);
        Call();
        return;
    }
    if (const AAHArchive* All = bNeedsRegister && State == EState::Dead ? AAHArchive::Get(this) : nullptr; All && All->CanLeave())
    {
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Power_On"), 1), GetActorLocation() + FVector(0.f, 0.f, 120.f), 1.f, 0.9f, 3500.f);
        Call();
        return;
    }
    if (State == EState::Waiting && IsInside(User))
    {
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Torch_Click"), 1), User->GetPawnViewLocation(), 1.f, 0.55f, 900.f);
        Go(EState::Closing);
        Clunk(0.8f, 0.7f);
        AEnemy::ReportNoise(this, GetActorLocation(), NoiseRange, this);
    }
    else if (State == EState::Dead)
    {
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Torch_Click"), 1), GetActorLocation() + FVector(0.f, 0.f, 110.f), 0.8f, 0.6f, 700.f);
    }
}

void AAHLift::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (State == EState::Dead || State == EState::Gone)
    {
        return;
    }
    Time += DeltaTime;
    AMyFPSPawn* You = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    // the lamp in the car isn't much better than the others
    const float Bad = FMath::PerlinNoise1D(Now * 7.f) > 0.27f || (State == EState::Down && FMath::PerlinNoise1D(Now * 11.f) > 0.05f) ? 0.08f : 1.f;
    CarLight->SetIntensity(CarLumens * Bad);
    CallLight->SetIntensity(State == EState::Coming && FMath::Fmod(Now, 1.1f) > 0.6f ? 1.5f : 9.f);

    switch (State)
    {
    case EState::Arriving:
        Shake = FMath::Clamp((3.6f - Time) * 0.8f, 0.f, 1.f);
        if (You && Now > NextClunk && Time < 3.4f)
        {
            NextClunk = Now + FMath::FRandRange(0.5f, 1.2f);
            You->AddViewKick(FMath::FRandRange(0.4f, 1.2f));
            Clunk(FMath::FRandRange(0.15f, 0.45f), FMath::FRandRange(0.5f, 0.8f));
        }
        if (Time >= 4.4f)
        {
            Shake = 0.f;
            Go(EState::Opening);
            Clunk(0.9f, 0.5f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Terminal_Accept"), 1), GetActorLocation() + FVector(0.f, 0.f, 230.f), 0.9f, 0.55f, 3500.f);
        }
        break;
    case EState::Waiting:
        if (bArrive)
        {
            Outside = You && !IsInside(You) ? Outside + DeltaTime : 0.f;
            if (Outside > 5.f)
            {
                Go(EState::Closing);
                Clunk(0.7f, 0.7f);
            }
        }
        break;
    case EState::Coming:
        NextNoise -= DeltaTime;
        if (NextNoise < 0.f)
        {
            NextNoise = 2.5f;
            // it gets louder the nearer it is
            AEnemy::ReportNoise(this, GetActorLocation() - GetActorRightVector() * 60.f, NoiseRange * FMath::Lerp(0.45f, 1.f, Time / Journey), this);
        }
        NextClunk -= DeltaTime;
        if (NextClunk < 0.f)
        {
            NextClunk = FMath::FRandRange(2.1f, 4.6f);
            const float Near = Time / Journey;
            if (FMath::FRand() < 0.4f) AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Amb_MetalGroan"), 3), GetActorLocation() + GetActorRightVector() * 120.f + FVector(0.f, 0.f, 380.f - 300.f * Near), 0.4f + 0.6f * Near, FMath::FRandRange(0.75f, 1.f), 3500.f);
            else Clunk(0.25f + 0.55f * Near, FMath::FRandRange(0.45f, 0.65f));
        }
        if (Time >= Journey)
        {
            Go(EState::Opening);
            Clunk(1.f, 0.5f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Terminal_Accept"), 1), GetActorLocation() + FVector(0.f, 0.f, 230.f), 0.9f, 0.55f, 3500.f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_BlastDoor_Motor"), 1), GetActorLocation() + FVector(0.f, 0.f, 200.f), 0.45f, 1.5f, 2500.f);
        }
        break;
    case EState::Opening:
        Open = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(Time / DoorSeconds, 0.f, 1.f), 1.7f);
        if (Time >= DoorSeconds)
        {
            Go(EState::Waiting);
            Clunk(0.7f, 0.8f);
        }
        break;
    case EState::Closing:
        Open = 1.f - FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(Time / DoorSeconds, 0.f, 1.f), 1.7f);
        if (You && (bArrive ? IsInside(You) : Open < 0.45f && !IsInside(You)))
        {
            Go(EState::Opening);        // you stepped out: it thinks better of it
            Time = DoorSeconds * (1.f - Open);
            break;
        }
        if (Time >= DoorSeconds && bArrive)
        {
            Open = 0.f;
            Go(EState::Dead);       // and there's no calling it back
        }
        else if (Time >= DoorSeconds)
        {
            Go(EState::Down);
            Clunk(1.f, 0.6f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_BlastDoor_Motor"), 1), GetActorLocation() + GetActorRightVector() * 130.f + FVector(0.f, 0.f, 260.f), 0.8f, 0.62f, 2500.f);
        }
        break;
    case EState::Down:
        Shake = FMath::Clamp(Time * 0.5f, 0.f, 1.f);
        if (You && Now > NextClunk)
        {
            NextClunk = Now + FMath::FRandRange(0.5f, 1.3f);
            You->AddViewKick(FMath::FRandRange(0.4f, 1.5f));
            Clunk(FMath::FRandRange(0.15f, 0.5f), FMath::FRandRange(0.5f, 0.8f));
        }
        if (Time > 5.f && Time - DeltaTime <= 5.f)
        {
            if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0); PC && PC->PlayerCameraManager)
            {
                PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, 2.2f, FLinearColor::Black, false, true);
            }
        }
        if (Time > 7.6f)
        {
            Go(EState::Gone);
            if (!NextLevel.IsNone() && FPackageName::DoesPackageExist(NextLevel.ToString()))
            {
                if (UAHMemory* Memory = UAHMemory::Get(this)) Memory->Leave(You);
                UGameplayStatics::OpenLevel(this, NextLevel);
                break;
            }
            if (You)
            {
                You->BeginScene();
                You->SetScenePrompt(LastLine);
            }
            FTimerHandle Later;
            GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this]() { UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this))); }), 7.f, false);
        }
        break;
    default:
        break;
    }
    Place();
}

// ------------------------------------------------------------------ the box

AAHFuseBox::AAHFuseBox()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    InteractRange = 190.f;
    Box = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Box"));
    RootComponent = Box;
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Box->SetCanEverAffectNavigation(false);
    for (int32 i = 0; i < 2; ++i)
    {
        Fuses[i] = CreateDefaultSubobject<UStaticMeshComponent>(i ? TEXT("FuseB") : TEXT("FuseA"));
        Fuses[i]->SetupAttachment(Box);
        Fuses[i]->SetMobility(EComponentMobility::Movable);
        Fuses[i]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    Handle = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Handle"));
    Handle->SetupAttachment(Box);
    Handle->SetMobility(EComponentMobility::Movable);
    Handle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp"));
    Lamp->SetupAttachment(Box);
    Lamp->SetRelativeLocation(FVector(0.f, -13.f, 25.f));
    Lamp->SetIntensityUnits(ELightUnits::Lumens);
    Lamp->SetIntensity(4.f);
    Lamp->SetLightColor(FLinearColor(1.f, 0.16f, 0.05f));
    Lamp->SetAttenuationRadius(120.f);
    Lamp->SetSourceRadius(1.f);
    Lamp->SetCastShadows(false);
}

void AAHFuseBox::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    DressLift(Box, TEXT("SM_AH_FuseBox"));
    DressLift(Fuses[0], TEXT("SM_AH_PU_Fuse"));
    DressLift(Fuses[1], TEXT("SM_AH_PU_Fuse"));
    DressLift(Handle, TEXT("SM_AH_FuseSwitch"));
    Place();
}

void AAHFuseBox::Place()
{
    for (int32 i = 0; i < 2; ++i)
    {
        const bool bThere = i < In;
        Fuses[i]->SetVisibility(bThere);
        const float Out = i == In - 1 ? 5.f * Push * Push : 0.f;
        // it lies along its own X; in the box it stands up between the clips
        Fuses[i]->SetRelativeLocationAndRotation(FVector(i ? 12.f : -12.f, -8.5f + 1.4f - Out, 10.f), FRotationMatrix::MakeFromXZ(FVector::UpVector, -FVector::RightVector).Rotator());
    }
    Handle->SetRelativeLocationAndRotation(FVector(0.f, -8.f, -15.f), FRotator(0.f, 0.f, FMath::Lerp(-38.f, 38.f, Thrown)));
}

void AAHFuseBox::Back(const TMap<FName, int32>& Was)
{
    In = FMath::Clamp(Was.FindRef(TEXT("FusesIn")), 0, 2);
    Push = 0.f;
    if (In == 2) Lamp->SetLightColor(FLinearColor(1.f, 0.55f, 0.08f));
    Place();
}

FString AAHFuseBox::GetPrompt(const AMyFPSPawn* User) const
{
    if (bOn)
    {
        return FString();
    }
    if (In >= 2)
    {
        return TEXT("Throw the switch");
    }
    if (User && User->GetFuses() > 0)
    {
        return TEXT("Put the fuse in");
    }
    return In == 0 ? TEXT("Two fuses missing") : TEXT("One fuse missing");
}

void AAHFuseBox::Interact(AMyFPSPawn* User)
{
    if (!User || bOn)
    {
        return;
    }
    const FVector At = GetActorLocation() - GetActorRightVector() * 9.f;
    if (In >= 2)
    {
        bOn = true;
        SetActorTickEnabled(true);
        Lamp->SetLightColor(FLinearColor(0.12f, 1.f, 0.30f));
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Power_On"), 1), At, 1.f, 0.9f, 3500.f);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Light_Pop"), 1), At, 0.8f, 0.8f, 1800.f);
        AEnemy::ReportNoise(this, At, 1600.f, User);
        User->AddArmKick(FVector(-10.f, 6.f, 30.f), FVector(8.f, 0.f, 0.f));
        if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Sparks(At + FVector(0.f, 0.f, 12.f), -GetActorRightVector(), 22, 260.f);
        if (Lift) Lift->Call();
    }
    else if (User->UseFuse())
    {
        ++In;
        Push = 1.f;
        SetActorTickEnabled(true);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Pickup_Mag"), 1), At, 0.9f, 0.75f, 900.f);
        AEnemy::ReportNoise(this, At, 260.f, User);
        if (In == 2) Lamp->SetLightColor(FLinearColor(1.f, 0.55f, 0.08f));
        UAHMemory::Mark(User);
    }
    else
    {
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Torch_Click"), 1), At, 0.6f, 0.7f, 600.f);
    }
    Place();
}

void AAHFuseBox::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Push = FMath::Max(0.f, Push - DeltaTime * 5.f);
    if (bOn) Thrown = FMath::Min(1.f, Thrown + DeltaTime * 6.f);
    Place();
    if (Push <= 0.f && (!bOn || Thrown >= 1.f)) SetActorTickEnabled(false);
}
