// AHFarm.cpp

#include "AHFarm.h"
#include "AEnemy.h"
#include "AHFarmers.h"
#include "AHFxComponent.h"
#include "AHLift.h"
#include "AHLimbs.h"
#include "AHMemory.h"
#include "BodycamTorchComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/DamageType.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"

namespace AHFarmLocal
{
    const FName TagMeat(TEXT("Meat")), TagFan(TEXT("Fan"));
    const TCHAR* const HallLetters[] = { TEXT("A"), TEXT("B"), TEXT("C"), TEXT("D") };
    constexpr float RackHalfLong = 98.f, RackHalfWide = 40.f;

    template <class T> T* FarmAsset(const TCHAR* Folder, const TCHAR* Name)
    {
        const FString Package = FString(TEXT("/Game/AnomalyHunter/Farm/")) + Folder + Name;
        return FPackageName::DoesPackageExist(Package) ? LoadObject<T>(nullptr, *(Package + TEXT(".") + Name)) : nullptr;
    }

    AMyFPSPawn* FarmYou(const UObject* Context)
    {
        AMyFPSPawn* Player = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(Context, 0));
        return Player && !Player->IsDead() ? Player : nullptr;
    }

    float FarmNow(const AActor* Of) { return static_cast<float>(Of->GetWorld()->GetTimeSeconds()); }

    FAutoConsoleCommandWithWorldAndArgs CmdFarm(TEXT("ah.Farm"), TEXT("The farm: A, B, C or D throws that hall's breaker; all: the lot; jets: every jet at once"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            const FString What = Args.Num() ? Args[0].ToUpper() : TEXT("ALL");
            if (What == TEXT("JETS"))
            {
                for (TActorIterator<AAHJet> It(World); It; ++It) It->Interact(nullptr);
                return;
            }
            if (AAHFarm* Farm = AAHFarm::Get(World))
            {
                for (int32 i = 0; i < 4; ++i)
                {
                    if (What == HallLetters[i] || (What == TEXT("ALL") && Farm->IsOn(i))) Farm->Throw(i);
                }
            }
        }));
}
using namespace AHFarmLocal;

// ------------------------------------------------------------------ the lamps

AAHFarm::AAHFarm()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AAHFarm* AAHFarm::Get(const UObject* Context)
{
    const UWorld* World = Context ? Context->GetWorld() : nullptr;
    if (!World) return nullptr;
    TActorIterator<AAHFarm> It(World);
    return It ? *It : nullptr;
}

void AAHFarm::BeginPlay()
{
    Super::BeginPlay();
    Halls.SetNum(4);
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        for (const FName& Tag : It->Tags)
        {
            const FString Name = Tag.ToString();
            if (Tag == TagMeat) Meat.Add(It->GetActorLocation() - FVector(0.f, 0.f, 90.f));
            else if (Tag == TagFan) Fans.Add(*It);
            else if (Name.StartsWith(TEXT("Grow_")))
            {
                const int32 Hall = static_cast<int32>(Name[5]) - static_cast<int32>('A');
                if (!Halls.IsValidIndex(Hall)) continue;
                FLamp& One = Halls[Hall].Lamps.AddDefaulted_GetRef();
                One.Where = It->GetActorLocation();
                One.Set.Add(*It);
            }
        }
    }
    // the row nearest the middle of the building goes first
    for (FHall& Hall : Halls)
    {
        double First = 1.e12;
        for (const FLamp& One : Hall.Lamps) First = FMath::Min(First, FMath::Abs(One.Where.Y - Tree.Y));
        for (FLamp& One : Hall.Lamps) One.Late = static_cast<float>(FMath::Abs(One.Where.Y - Tree.Y) - First) * 0.0021f + FMath::FRandRange(0.f, 0.06f);
    }
}

int32 AAHFarm::HallAt(const FVector& Where) const
{
    for (int32 i = 0; i < FMath::Min(HallMin.Num(), HallMax.Num()); ++i)
    {
        if (Where.X > HallMin[i].X && Where.X < HallMax[i].X && Where.Y > HallMin[i].Y && Where.Y < HallMax[i].Y) return i;
    }
    return INDEX_NONE;
}

bool AAHFarm::IsUnderLamps(const UObject* Context, const FVector& Where)
{
    const AAHFarm* Farm = Get(Context);
    if (!Farm) return false;
    return Farm->IsOn(Farm->HallAt(Where)) || FVector::DistSquared2D(Where, Farm->Tree) < FMath::Square(static_cast<double>(Farm->TreeLight));
}

float AAHFarm::Smother(const UObject* Context, const FVector& Where)
{
    const AAHFarm* Farm = Get(Context);
    if (!Farm) return 0.f;
    double Near = 1.e9;
    for (const FVector& One : Farm->Meat) Near = FMath::Min(Near, FVector::DistSquared2D(One, Where));
    for (TActorIterator<AAHMeatLine> It(Farm->GetWorld()); It; ++It)
    {
        FVector At;
        int32 Which = 0;
        if (It->Nearest(Where, 300.f, At, Which)) Near = FMath::Min(Near, FVector::DistSquared2D(At, Where));
    }
    return FMath::GetMappedRangeValueClamped(FVector2f(110.f, 260.f), FVector2f(1.f, 0.f), static_cast<float>(FMath::Sqrt(Near)));
}

int32 AAHFarm::CountOn() const
{
    int32 On = 0;
    for (const FHall& Hall : Halls) On += Hall.bOn ? 1 : 0;
    return On;
}

void AAHFarm::Tannoy(const FString& Sound, const FString& Line, float Seconds) const
{
    if (AMyFPSPawn* You = FarmYou(this)) You->Hear(Line, Seconds);
    static const FName TagSpeaker(TEXT("Speaker"));
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (It->ActorHasTag(TagSpeaker)) AHRealism::PlayAt(this, AHRealism::RandomVariant(*Sound, 1), It->GetActorLocation(), 0.8f, 1.f, 3200.f);
    }
}

void AAHFarm::Throw(int32 Index)
{
    if (!Halls.IsValidIndex(Index))
    {
        return;
    }
    FHall& Hall = Halls[Index];
    Hall.bOn = !Hall.bOn;
    Hall.bMoving = true;
    Hall.Since = 0.f;
    Hall.NextClunk = 0.f;
    static const TCHAR* const Night[] = { TEXT("Hall A, lights out. Good night, hands"), TEXT("Hall B, lights out. Rest now, hearts"), TEXT("Hall C, lights out. Mind the skins"), TEXT("Hall D, lights out. They can't hear you now") };
    static const TCHAR* const Day[] = { TEXT("Hall A, good morning"), TEXT("Hall B, good morning"), TEXT("Hall C, good morning"), TEXT("Hall D, good morning. Keep your voice down") };
    AMyFPSPawn* You = FarmYou(this);
    const int32 On = CountOn();
    if (On == 0)
    {
        Tannoy(TEXT("SW_F_Say_Dark"), TEXT("Nothing is growing. Power has been returned to the lift"), 7.f);
        if (You) You->Suggest(TEXT("The way out is east. It's dark in all of them now"), 6.f);
    }
    else
    {
        Tannoy(FString(Hall.bOn ? TEXT("SW_F_Say_On") : TEXT("SW_F_Say_Off")) + HallLetters[Index], Hall.bOn ? Day[Index] : Night[Index], 5.5f);
        if (You && !Hall.bOn && On == 3) You->Suggest(TEXT("The things that couldn't stand the light can go in there now"), 5.f);
    }
    if (!Hall.bOn && HallMin.IsValidIndex(Index) && HallMax.IsValidIndex(Index))
    {
        for (TActorIterator<AAHStarved> It(GetWorld()); It; ++It) It->Invite((HallMin[Index] + HallMax[Index]) * 0.5f + FVector(0.f, 0.f, 90.f));
    }
    AEnemy::SendWakeEvent(this, FName(*FString::Printf(TEXT("Dark_%s"), HallLetters[Index])));
    if (!Hall.bOn) UAHMemory::Mark(this);
}

void AAHFarm::Keep(TMap<FName, int32>& Out) const
{
    for (int32 i = 0; i < Halls.Num(); ++i) Out.Add(FName(TEXT("Dark"), i + 1), Halls[i].bOn ? 0 : 1);
}

void AAHFarm::Back(const TMap<FName, int32>& In)
{
    for (int32 i = 0; i < Halls.Num(); ++i)
    {
        if (!In.FindRef(FName(TEXT("Dark"), i + 1))) continue;
        Halls[i].bOn = Halls[i].bMoving = false;
        for (FLamp& One : Halls[i].Lamps)
        {
            One.Level = 0.f;
            One.Set.Set(0.f);
        }
        AEnemy::SendWakeEvent(this, FName(*FString::Printf(TEXT("Dark_%s"), HallLetters[i])));
    }
}

void AAHFarm::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Clock += DeltaTime;
    for (const TWeakObjectPtr<AActor>& Fan : Fans)
    {
        if (AActor* It = Fan.Get()) It->AddActorLocalRotation(FQuat(FVector::YAxisVector, DeltaTime * 2.3f));
    }
    for (FHall& Hall : Halls)
    {
        if (!Hall.bMoving)
        {
            continue;
        }
        Hall.Since += DeltaTime;
        Hall.NextClunk -= DeltaTime;
        bool bStill = true;
        for (FLamp& One : Hall.Lamps)
        {
            const float T = Hall.Since - One.Late, Was = One.Level;
            if (T < 0.f)
            {
                bStill = false;
                continue;
            }
            // on: they catch, and stutter. Off: gone, and then the glow that's left in the tube
            float Want = Hall.bOn ? (T < 0.7f ? (FMath::PerlinNoise1D(T * 21.f + One.Late * 90.f) > 0.f ? 0.7f : 0.05f) : 1.f) : 0.05f * FMath::Exp(-3.f * T);
            if (!Hall.bOn && Want < 0.002f) Want = 0.f;
            if (Want != Was)
            {
                One.Level = Want;
                One.Set.Set(Want);
            }
            if (!Hall.bOn && Was > 0.5f && Hall.NextClunk <= 0.f)
            {
                Hall.NextClunk = 0.22f;
                AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_LampOff"), 2), One.Where, 1.f, FMath::FRandRange(0.94f, 1.04f), 7000.f);
            }
            if (T < 2.5f) bStill = false;
        }
        if (bStill) Hall.bMoving = false;
    }
}

// ------------------------------------------------------------------ the switches

AAHBreaker::AAHBreaker()
{
    PrimaryActorTick.bCanEverTick = true;
    InteractRange = 190.f;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Box = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Box"));
    Box->SetupAttachment(RootComponent);
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Lever = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lever"));
    Lever->SetupAttachment(RootComponent);
    Lever->SetMobility(EComponentMobility::Movable);
    Lever->SetCollisionProfileName(TEXT("BlockAll"));
    Lever->SetRelativeLocation(FVector(0.f, -30.f, 112.f));
    Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp"));
    Lamp->SetupAttachment(RootComponent);
    Lamp->SetRelativeLocation(FVector(0.f, -46.f, 176.f));
    Lamp->SetIntensityUnits(ELightUnits::Lumens);
    Lamp->SetIntensity(26.f);
    Lamp->SetAttenuationRadius(380.f);
    Lamp->SetCastShadows(false);
}

void AAHBreaker::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (UStaticMesh* Mesh = FarmAsset<UStaticMesh>(TEXT("Meshes/"), TEXT("SM_AH_F_Breaker"))) Box->SetStaticMesh(Mesh);
    if (UStaticMesh* Mesh = FarmAsset<UStaticMesh>(TEXT("Meshes/"), TEXT("SM_AH_F_BreakerLever"))) Lever->SetStaticMesh(Mesh);
    Lever->SetRelativeRotation(FRotator(0.f, 0.f, -35.f));
    Lamp->SetLightColor(FLinearColor(0.62f, 0.22f, 1.f));
    Angle = 0.f;
}

void AAHBreaker::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const AAHFarm* Farm = AAHFarm::Get(this);
    const float Want = !Farm || Farm->IsOn(Hall) ? 0.f : 1.f;
    if (FMath::IsNearlyEqual(Angle, Want, 0.001f))
    {
        return;
    }
    Angle = FMath::FInterpConstantTo(Angle, Want, DeltaTime, 4.5f);
    const float T = Angle * Angle * (3.f - 2.f * Angle);
    Lever->SetRelativeRotation(FRotator(0.f, 0.f, FMath::Lerp(-35.f, -145.f, T)));
    Lamp->SetLightColor(Want > 0.5f ? FLinearColor(1.f, 0.05f, 0.03f) : FLinearColor(0.62f, 0.22f, 1.f));
}

FString AAHBreaker::GetPrompt(const AMyFPSPawn* User) const
{
    const AAHFarm* Farm = AAHFarm::Get(this);
    if (!Farm || Hall < 0 || Hall > 3) return FString();
    return (Farm->IsOn(Hall) ? FString(TEXT("Hall ")) + HallLetters[Hall] + TEXT(": lamps off") : FString(TEXT("Hall ")) + HallLetters[Hall] + TEXT(": lamps on"));
}

void AAHBreaker::Interact(AMyFPSPawn* User)
{
    AAHFarm* Farm = AAHFarm::Get(this);
    if (!Farm)
    {
        return;
    }
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Breaker"), 1), Lever->GetComponentLocation(), 1.f, 1.f, 4000.f);
    if (User) User->AddArmKick(FVector(0.f, 0.f, -40.f), FVector(-20.f, 0.f, 0.f));
    AEnemy::ReportNoise(this, GetActorLocation(), 1500.f, User);
    Farm->Throw(Hall);
}

// ------------------------------------------------------------------ what's growing

AAHCrops::AAHCrops()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    for (int32 i = 0; i < 8; ++i)
    {
        UInstancedStaticMeshComponent* Bed = CreateDefaultSubobject<UInstancedStaticMeshComponent>(*FString::Printf(TEXT("Bed_%d"), i));
        Bed->SetupAttachment(RootComponent);
        Bed->SetUsingAbsoluteLocation(true);
        Bed->SetUsingAbsoluteRotation(true);
        Bed->SetUsingAbsoluteScale(true);
        Bed->NumCustomDataFloats = 5;
        Bed->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Bed->SetCanEverAffectNavigation(false);
        Bed->SetCullDistances(0, 5200);
        Beds.Add(Bed);
    }
}

void AAHCrops::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Plant();
}

void AAHCrops::BeginPlay()
{
    Super::BeginPlay();
    Plant();
    for (UInstancedStaticMeshComponent* Bed : Beds)
    {
        for (int32 i = 0; Bed && Bed->GetStaticMesh() && i < Bed->GetNumMaterials(); ++i)
        {
            if (UMaterialInstanceDynamic* Look = Bed->CreateDynamicMaterialInstance(i)) Looks.Add(Look);
        }
    }
}

void AAHCrops::Plant()
{
    Each.Reset();
    const int32 NumGood = FMath::Min(Good.Num(), 5), NumPoor = FMath::Min(Poor.Num(), 8 - NumGood);
    for (int32 i = 0; i < Beds.Num(); ++i)
    {
        Beds[i]->ClearInstances();
        UStaticMesh* Mesh = i < NumGood ? Good[i].Get() : i < NumGood + NumPoor ? Poor[i - NumGood].Get() : nullptr;
        Beds[i]->SetStaticMesh(Mesh);
    }
    if (!NumGood)
    {
        return;
    }
    FRandomStream Dice(1700 + Hall * 31);
    for (int32 r = 0; r < Racks.Num(); ++r)
    {
        FRack& Rack = Each.AddDefaulted_GetRef();
        const float Well = Vigour.IsValidIndex(r) ? Vigour[r] : 1.f;
        for (int32 i = 0; i < PerRack.X; ++i)
        {
            for (int32 j = 0; j < PerRack.Y; ++j)
            {
                if (Dice.FRand() < 0.06f) continue;                 // picked
                const bool bPoor = NumPoor > 0 && Dice.FRand() > Well * 1.5f + 0.1f;
                const int32 Which = bPoor ? NumGood + Dice.RandHelper(NumPoor) : Dice.RandHelper(NumGood);
                const float X = (static_cast<float>(i) + 0.5f) / static_cast<float>(PerRack.X) - 0.5f, Y = (static_cast<float>(j) + 0.5f) / static_cast<float>(PerRack.Y) - 0.5f;
                const FVector At = Racks[r] + FVector(X * 184.f + Dice.FRandRange(-6.f, 6.f), Y * 62.f + Dice.FRandRange(-5.f, 5.f), -0.5f);
                const float Size = Dice.FRandRange(static_cast<float>(Sizes.X), static_cast<float>(Sizes.Y)) * FMath::Lerp(0.8f, 1.f, FMath::Clamp(Well * 1.6f, 0.f, 1.f));
                const FTransform T(FRotator(0.f, Dice.FRandRange(-Turned, Turned) + (Dice.FRand() < 0.5f ? 180.f : 0.f), 0.f), At, FVector(Size));
                const int32 Index = Beds[Which]->AddInstance(T, true);
                const float Data[5] = { 0.3f, Dice.FRand(), static_cast<float>(At.X), static_cast<float>(At.Y), static_cast<float>(At.Z) };
                for (int32 k = 0; k < 5; ++k) Beds[Which]->SetCustomDataValue(Index, k, Data[k], k == 4);
                Rack.Plants.Add(TPair<int32, int32>(Which, Index));
            }
        }
    }
}

float AAHCrops::Overheard(const UWorld* World, const FVector& Where, float Range)
{
    for (TActorIterator<AAHCrops> It(World); It; ++It)
    {
        if (It->Kind != EAHCropKind::Ears) continue;
        const AAHFarm* Farm = AAHFarm::Get(*It);
        if (Farm && Farm->IsOn(It->Hall) && Farm->HallAt(Where) == It->Hall)
        {
            It->Heard = Where;
            It->HeardUntil = FarmNow(*It) + 3.f;
            return Range * 2.6f;
        }
    }
    return Range;
}

void AAHCrops::Grab(AMyFPSPawn* You, int32 Rack, float DeltaTime)
{
    // you can feel every one of them let go as you pull away
    You->Hobble(0.42f);
    const FVector Hold = FVector(You->GetActorLocation().X, FMath::Clamp(static_cast<float>(You->GetActorLocation().Y), static_cast<float>(Racks[Rack].Y) - RackHalfWide, static_cast<float>(Racks[Rack].Y) + RackHalfWide), Racks[Rack].Z + 40.);
    You->AddBodyPush((Hold - You->GetActorLocation()).GetSafeNormal2D() * 210.f * DeltaTime);
    const float T = FarmNow(this);
    if (T > NextScratch)
    {
        NextScratch = T + FMath::FRandRange(0.45f, 0.8f);
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, Hold, 0.6f, 1200.f);
        You->AddArmKick(FVector(0.f, (Hold.Y > You->GetActorLocation().Y ? 1.f : -1.f) * 14.f, -8.f), FVector(4.f, 9.f, 0.f));
        UGameplayStatics::ApplyDamage(You, 2.5f, nullptr, this, UDamageType::StaticClass());
        AEnemy::ReportNoise(this, Hold, 700.f, You);
        if (!bTold)
        {
            bTold = true;
            You->Suggest(TEXT("They only reach as high as they grow. Stay down, or put the light out"), 5.f);
        }
    }
}

void AAHCrops::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    AMyFPSPawn* You = FarmYou(this);
    const AAHFarm* Farm = AAHFarm::Get(this);
    if (!You || !Farm || Each.Num() != Racks.Num())
    {
        return;
    }
    const FVector Me = You->GetActorLocation();
    if (Racks.Num() && FVector::DistSquared2D(Me, Racks[Racks.Num() / 2]) > FMath::Square(4200.))
    {
        return;
    }
    const float T = FarmNow(this);
    const bool bLit = Farm->IsOn(Hall), bHeard = Kind == EAHCropKind::Ears && T < HeardUntil;
    const FVector Want = bHeard ? Heard : Me;
    Toward = Toward.IsZero() ? Want : FMath::VInterpTo(Toward, Want, DeltaTime, 5.f);
    const float Beat = Kind == EAHCropKind::Hearts ? 1.f : 0.f;

    int32 Closest = INDEX_NONE;
    float Least = 1.e9f;
    for (int32 r = 0; r < Racks.Num(); ++r)
    {
        const FVector D(FMath::Max(0.0, FMath::Abs(Me.X - Racks[r].X) - RackHalfLong), FMath::Max(0.0, FMath::Abs(Me.Y - Racks[r].Y) - RackHalfWide), 0.f);
        const float Dist = static_cast<float>(D.Size());
        const bool bTorch = !bLit && Dist < 900.f && (You->IsTorchShiningAt(Racks[r] + FVector(0.f, 0.f, 40.f)) || (Dist < 160.f && You->GetTorch() && You->GetTorch()->IsTorchOn()));
        const float Goal = bLit || bTorch ? (Dist < 330.f || bTorch ? 1.f : 0.36f) : 0.f;
        FRack& Rack = Each[r];
        Rack.Wake = FMath::FInterpTo(Rack.Wake, Goal, DeltaTime, Goal > Rack.Wake ? 2.6f : 1.1f);
        if (FMath::Abs(Rack.Wake - Rack.Shown) > 0.02f)
        {
            Rack.Shown = Rack.Wake;
            for (const TPair<int32, int32>& P : Rack.Plants) Beds[P.Key]->SetCustomDataValue(P.Value, 0, Rack.Wake, true);
        }
        if (Rack.Wake > 0.6f && Dist < Least)
        {
            Least = Dist;
            Closest = r;
        }
    }
    const float Rate = Beat > 0.f ? FMath::GetMappedRangeValueClamped(FVector2f(80.f, 900.f), FVector2f(2.5f, 1.05f), Least) : 1.f;
    for (UMaterialInstanceDynamic* Look : Looks)
    {
        Look->SetVectorParameterValue(TEXT("You"), FLinearColor(static_cast<float>(Toward.X), static_cast<float>(Toward.Y), static_cast<float>(Toward.Z), 0.f));
        if (Beat > 0.f) Look->SetScalarParameterValue(TEXT("Since"), FMath::Max(0.f, 1.f - (NextBeat - T) * Rate));
    }
    if (Closest == INDEX_NONE)
    {
        if (Beat > 0.f && T > NextBeat) NextBeat = T + 1.f / Rate;
        return;
    }
    switch (Kind)
    {
    case EAHCropKind::Hands:
        // under the lip of the tray they can't feel you
        if (Least < 34.f && Each[Closest].Wake > 0.75f && You->GetPawnViewLocation().Z > Racks[Closest].Z + 12.) Grab(You, Closest, DeltaTime);
        if (Least < 500.f && T > NextRustle)
        {
            NextRustle = T + FMath::FRandRange(0.7f, 2.2f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Rustle"), 3), Racks[Closest] + FVector(FMath::FRandRange(-90.f, 90.f), 0.f, 40.f), 0.5f, FMath::FRandRange(0.9f, 1.1f), 1100.f);
        }
        break;
    case EAHCropKind::Hearts:
        if (T > NextBeat)
        {
            NextBeat = T + 1.f / Rate;
            const float Near = FMath::GetMappedRangeValueClamped(FVector2f(60.f, 900.f), FVector2f(1.f, 0.12f), Least);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Heart"), 2), Racks[Closest] + FVector(0.f, 0.f, 50.f), 0.25f + 0.75f * Near, FMath::Lerp(0.9f, 1.12f, Near), 2600.f);
            if (Least < 230.f) AEnemy::ReportNoise(this, Racks[Closest], 500.f + 1500.f * Near, You);
        }
        break;
    case EAHCropKind::Ears:
        if (bHeard && T > NextRustle)
        {
            NextRustle = T + FMath::FRandRange(0.9f, 1.6f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Rustle"), 3), Racks[Closest] + FVector(0.f, 0.f, 40.f), 0.7f, FMath::FRandRange(1.25f, 1.45f), 1800.f);
            if (!bTold)
            {
                bTold = true;
                You->Suggest(TEXT("They all turned round. Whatever you do in here, everything hears it"), 5.f);
            }
        }
        break;
    }
}

// ------------------------------------------------------------------ the line

AAHMeatLine::AAHMeatLine()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Carriers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Carriers"));
    Bodies = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Bodies"));
    for (UInstancedStaticMeshComponent* Each : { Carriers.Get(), Bodies.Get() })
    {
        Each->SetupAttachment(RootComponent);
        Each->SetMobility(EComponentMobility::Movable);
        Each->SetUsingAbsoluteLocation(true);
        Each->SetUsingAbsoluteRotation(true);
        Each->SetUsingAbsoluteScale(true);
        Each->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Each->SetCanEverAffectNavigation(false);
    }
}

namespace AHFarmLocal
{
    constexpr float LineCorner = 80.f, LineDrop = 56.f, HookDrop = 72.f;        // the rail's own hangers; where the hook goes
}

float AAHMeatLine::Length() const
{
    const float W = static_cast<float>(High.X - Low.X), D = static_cast<float>(High.Y - Low.Y);
    return 2.f * (W + D) - 8.f * LineCorner + 2.f * PI * LineCorner;
}

void AAHMeatLine::At(float S, FVector& Where, float& Yaw) const
{
    const float W = static_cast<float>(High.X - Low.X) - 2.f * LineCorner, D = static_cast<float>(High.Y - Low.Y) - 2.f * LineCorner, C = 0.5f * PI * LineCorner;
    S = FMath::Fmod(S, Length());
    if (S < 0.f) S += Length();
    const float Runs[4] = { W, D, W, D };
    // starts bottom left, goes along X, then Y, and back
    FVector2D P(Low.X + LineCorner, Low.Y);
    float Way = 0.f;
    for (int32 i = 0; i < 4; ++i)
    {
        const FVector2D Dir(FMath::Cos(FMath::DegreesToRadians(Way)), FMath::Sin(FMath::DegreesToRadians(Way))), Left(-Dir.Y, Dir.X);
        if (S <= Runs[i])
        {
            P += Dir * S;
            break;
        }
        P += Dir * Runs[i];
        S -= Runs[i];
        if (S <= C)
        {
            const float A = S / LineCorner;
            P += Dir * (LineCorner * FMath::Sin(A)) + Left * (LineCorner * (1.f - FMath::Cos(A)));
            Way += FMath::RadiansToDegrees(A);
            break;
        }
        P += Dir * LineCorner + Left * LineCorner;
        S -= C;
        Way += 90.f;
    }
    Where = FVector(P.X, P.Y, Low.Z - LineDrop);
    Yaw = Way;
}

void AAHMeatLine::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Hang();
}

void AAHMeatLine::BeginPlay()
{
    Super::BeginPlay();
    if (Hung.IsEmpty()) Hang();     // a level that's loaded, instead of built, comes with the meat on it but nobody's counted it
}

void AAHMeatLine::Hang()
{
    Carriers->ClearInstances();
    Bodies->ClearInstances();
    Hung.Reset();
    if (!CarrierMesh || !MeatMesh || Length() < 400.f)
    {
        return;
    }
    Carriers->SetStaticMesh(CarrierMesh);
    Bodies->SetStaticMesh(MeatMesh);
    const int32 N = FMath::Max(1, FMath::FloorToInt32(Length() / Apart));
    FRandomStream Dice(77);
    for (int32 i = 0; i < N; ++i)
    {
        FHung& One = Hung.AddDefaulted_GetRef();
        One.Yaw = Dice.FRandRange(0.f, 360.f);
        One.bGone = Dice.FRand() < 0.14f;
        Carriers->AddInstance(FTransform::Identity, true);
        Bodies->AddInstance(FTransform::Identity, true);
    }
    Place(0.f);
}

void AAHMeatLine::Place(float DeltaTime)
{
    TArray<FTransform> C, B;
    C.Reserve(Hung.Num());
    B.Reserve(Hung.Num());
    const float Gap = Length() / static_cast<float>(FMath::Max(1, Hung.Num()));
    for (int32 i = 0; i < Hung.Num(); ++i)
    {
        FHung& One = Hung[i];
        FVector Where;
        float Yaw = 0.f;
        At(Along + Gap * static_cast<float>(i), Where, Yaw);
        // a pendulum, damped
        One.Vel += (One.Swing * -9.f - One.Vel * 0.7f) * DeltaTime;
        One.Swing += One.Vel * DeltaTime;
        const FQuat Hang = FQuat(FVector::YAxisVector, FMath::DegreesToRadians(-One.Swing.X)) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(One.Swing.Y));
        const FVector Hook = Where - FVector(0.f, 0.f, HookDrop - LineDrop);
        One.Now = Hook + Hang.RotateVector(FVector(0.f, 0.f, -95.f));
        C.Add(FTransform(FRotator(0.f, Yaw, 0.f), Where));
        B.Add(FTransform(Hang * FRotator(0.f, Yaw + One.Yaw, 0.f).Quaternion(), Hook, One.bGone ? FVector(0.001f) : FVector::OneVector));
    }
    if (Hung.Num())
    {
        Carriers->BatchUpdateInstancesTransforms(0, C, true, true, false);
        Bodies->BatchUpdateInstancesTransforms(0, B, true, true, false);
    }
}

bool AAHMeatLine::Nearest(const FVector& Where, float Within, FVector& Out, int32& Which) const
{
    double Best = FMath::Square(static_cast<double>(Within));
    Which = INDEX_NONE;
    for (int32 i = 0; i < Hung.Num(); ++i)
    {
        if (Hung[i].bGone) continue;
        const double D = FVector::DistSquared2D(Hung[i].Now, Where);
        if (D < Best)
        {
            Best = D;
            Which = i;
            Out = Hung[i].Now;
        }
    }
    return Which != INDEX_NONE;
}

void AAHMeatLine::Take(int32 Which)
{
    if (!Hung.IsValidIndex(Which) || Hung[Which].bGone)
    {
        return;
    }
    Hung[Which].bGone = true;
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Hung[Which].Now, 1.f, 3000.f);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(Hung[Which].Now, FVector(0.f, 0.f, -60.f), 18, 0.8f);
}

void AAHMeatLine::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Along = FMath::Fmod(Along + Speed * DeltaTime, FMath::Max(1.f, Length()));
    AMyFPSPawn* You = FarmYou(this);
    if (!You || FVector::DistSquared2D(You->GetActorLocation(), (Low + High) * 0.5f) > FMath::Square(3600.))
    {
        return;
    }
    const float T = FarmNow(this), Dt = FMath::Min(DeltaTime, 0.05f);
    const FVector Me = You->GetActorLocation();
    for (FHung& One : Hung)
    {
        if (One.bGone) continue;
        const FVector D = Me - One.Now;
        const float Dist = static_cast<float>(D.Size2D());
        if (Dist < 58.f)
        {
            // they're heavy, and they don't stop for you
            const FVector Out = Dist > 1.f ? D.GetSafeNormal2D() : FVector::ForwardVector;
            const float In = (58.f - Dist) / 58.f;
            You->AddBodyPush(Out * In * 1500.f * Dt);
            One.Vel -= FVector2D(Out.X, Out.Y) * (90.f + 0.5f * static_cast<float>(You->GetPlanarVelocity().Size())) * In * Dt * 6.f;
            if (T > NextShove)
            {
                NextShove = T + 0.55f;
                AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, One.Now, 0.5f, 900.f);
                AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Chain"), 2), One.Now + FVector(0.f, 0.f, 120.f), 0.6f, FMath::FRandRange(0.9f, 1.1f), 1800.f);
                AEnemy::ReportNoise(this, One.Now, 450.f, You);
            }
        }
        One.Vel += FVector2D(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f)) * 7.f * Dt;
        One.Swing = One.Swing.GetClampedToMaxSize(24.f);
    }
    if (T > NextClank && Hung.Num())
    {
        NextClank = T + FMath::FRandRange(0.8f, 1.7f);
        FVector Near;
        int32 Which = 0;
        if (Nearest(Me, 2600.f, Near, Which)) AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Chain"), 2), Near + FVector(0.f, 0.f, 130.f), 0.35f, FMath::FRandRange(0.8f, 0.95f), 2200.f);
    }
    Place(Dt);
}

// ------------------------------------------------------------------ nitrogen, and gas

AAHJet::AAHJet()
{
    PrimaryActorTick.bCanEverTick = true;
    InteractRange = 190.f;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Pipe = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pipe"));
    Pipe->SetupAttachment(RootComponent);
    Pipe->SetCollisionProfileName(TEXT("BlockAll"));
    for (int32 i = 0; i < 7; ++i)
    {
        UStaticMeshComponent* F = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Flame_%d"), i));
        F->SetupAttachment(RootComponent);
        F->SetMobility(EComponentMobility::Movable);
        F->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        F->SetCastShadow(false);
        F->SetVisibility(false);
        F->SetRelativeLocation(FVector(-126.f + 42.f * static_cast<float>(i), 0.f, 10.f));
        Flames.Add(F);
    }
    Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
    Glow->SetupAttachment(RootComponent);
    Glow->SetIntensityUnits(ELightUnits::Lumens);
    Glow->SetIntensity(0.f);
    Glow->SetUseTemperature(true);
    Glow->SetTemperature(1900.f);
    Glow->SetSourceLength(220.f);
    Glow->SetAttenuationRadius(1300.f);
    Glow->SetRelativeLocationAndRotation(FVector(0.f, 0.f, 75.f), FRotator(0.f, 0.f, 0.f));
    Glow->SetVisibility(false);
}

void AAHJet::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (UStaticMesh* Mesh = FarmAsset<UStaticMesh>(TEXT("Meshes/"), IsFire() ? TEXT("SM_AH_F_Burner") : TEXT("SM_AH_F_NitroHead"))) Pipe->SetStaticMesh(Mesh);
    UMaterialInterface* Look = FarmAsset<UMaterialInterface>(TEXT("Materials/"), IsFire() ? TEXT("M_AH_F_Flame") : TEXT("M_AH_F_Cold"));
    UStaticMesh* Shape = LoadObject<UStaticMesh>(nullptr, IsFire() ? TEXT("/Engine/BasicShapes/Plane.Plane") : TEXT("/Engine/BasicShapes/Cone.Cone"));
    for (int32 i = 0; i < Flames.Num(); ++i)
    {
        UStaticMeshComponent* F = Flames[i];
        if (!Look || (!IsFire() && i > 2))
        {
            F->SetStaticMesh(nullptr);
            continue;
        }
        F->SetStaticMesh(Shape);
        F->SetMaterial(0, Look);
        if (IsFire())
        {
            // a card each: they turn to face whoever's looking
            F->SetRelativeLocation(FVector(-126.f + 42.f * static_cast<float>(i), 0.f, 92.f));
            F->SetRelativeRotation(FRotationMatrix::MakeFromZY(FVector(0.f, -1.f, 0.f), FVector::UpVector).Rotator());
            F->SetRelativeScale3D(FVector(0.95f, 1.7f, 1.f));
            continue;
        }
        // three plumes, one in another, each with its point in the nozzle
        const float Long = 430.f - 70.f * static_cast<float>(i), Wide = 1.f - 0.3f * static_cast<float>(i);
        F->SetRelativeRotation(FRotationMatrix::MakeFromZ(FVector(0.f, 1.f, 0.f)).Rotator());
        F->SetRelativeLocation(FVector(0.f, -42.f - 0.5f * Long, 110.f));
        F->SetRelativeScale3D(FVector(2.5f * Wide, 2.5f * Wide, Long / 100.f));
    }
}

void AAHJet::BeginPlay()
{
    Super::BeginPlay();
    for (int32 i = 0; i < (IsFire() ? Flames.Num() : 3); ++i)
    {
        if (!Flames[i]->GetStaticMesh()) continue;
        UMaterialInstanceDynamic* Look = Flames[i]->CreateDynamicMaterialInstance(0);
        if (!Look) continue;
        const FVector From = Nozzle();
        Look->SetVectorParameterValue(TEXT("Nozzle"), FLinearColor(static_cast<float>(From.X), static_cast<float>(From.Y), static_cast<float>(From.Z), 0.f));
        Look->SetScalarParameterValue(TEXT("Long"), 430.f - 70.f * static_cast<float>(i));
        Mist.Add(Look);
    }
}

FVector AAHJet::Nozzle() const { return GetActorTransform().TransformPosition(FVector(0.f, -42.f, 110.f)); }

bool AAHJet::Reaches(const FVector& Where) const
{
    if (IsFire())
    {
        const FVector P = GetActorTransform().InverseTransformPosition(Where);
        return FMath::Abs(P.X) < 165. && FMath::Abs(P.Y) < 62. && P.Z > -20. && P.Z < 230.;
    }
    const FVector D = Where - Nozzle();
    const double Dist = D.Size2D();
    return Dist < 460. && FMath::Abs(D.Z) < 150. && (Dist < 70. || FVector::DotProduct(D.GetSafeNormal2D(), Facing()) > 0.86);
}

FString AAHJet::GetPrompt(const AMyFPSPawn* User) const
{
    if (IsRunning()) return FString();
    if (Rest > 0.f) return IsFire() ? TEXT("The gas is building up") : TEXT("Pressure's building up");
    return IsFire() ? TEXT("Light it") : TEXT("Open the valve");
}

void AAHJet::Interact(AMyFPSPawn* User)
{
    if (IsRunning() || Rest > 0.f)
    {
        return;
    }
    Left = RunSeconds;
    NextPuff = NextHurt = NextSound = NextNoise = 0.f;
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Torch_Click"), 1), GetActorLocation() + FVector(0.f, 0.f, 110.f), 0.8f, 0.7f, 900.f);
}

void AAHJet::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (Left <= 0.f)
    {
        Rest = FMath::Max(0.f, Rest - DeltaTime);
        if (Level <= 0.f) return;
    }
    Left -= DeltaTime;
    if (Left <= 0.f && Rest <= 0.f && Level > 0.5f) Rest = RestSeconds;
    Level = FMath::FInterpConstantTo(Level, Left > 0.f ? 1.f : 0.f, DeltaTime, IsFire() ? 3.f : 2.f);
    const float T = FarmNow(this);

    if (IsFire())
    {
        const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
        const FVector Eye = Camera ? Camera->GetCameraLocation() : GetActorLocation() + Facing() * 300.f;
        for (int32 i = 0; i < Flames.Num(); ++i)
        {
            Flames[i]->SetVisibility(Level > 0.02f);
            const FVector To = Eye - Flames[i]->GetComponentLocation();
            if (To.SizeSquared2D() > 25.) Flames[i]->SetWorldRotation(FRotationMatrix::MakeFromZY(To.GetSafeNormal2D(), FVector::UpVector).Rotator());
        }
        Glow->SetVisibility(Level > 0.02f);
        Glow->SetIntensity(2600.f * Level * (0.9f + 0.25f * FMath::PerlinNoise1D(T * 7.f)));
    }
    for (UMaterialInstanceDynamic* Look : Mist) Look->SetScalarParameterValue(TEXT("Level"), Level);
    for (int32 i = 0; i < 3 && !IsFire(); ++i) Flames[i]->SetVisibility(Level > 0.02f);
    if (!IsFire() && T > NextPuff && Level > 0.2f)
    {
        NextPuff = T + 0.085f;
        if (UAHFxComponent* Fx = AHLimbs::Fx(this))
        {
            const FVector Side = GetActorForwardVector() * FMath::FRandRange(-70.f, 70.f);
            Fx->Puff(Nozzle(), Facing() * FMath::FRandRange(1250.f, 1700.f) + Side + FVector(0.f, 0.f, FMath::FRandRange(-160.f, 30.f)), 12.f, FMath::FRandRange(110.f, 190.f), FMath::FRandRange(0.9f, 1.7f), 0.5f * Level, FLinearColor(0.86f, 0.92f, 1.f));
        }
    }
    if (Left <= 0.f)
    {
        return;
    }
    if (T > NextSound)
    {
        NextSound = T + 1.15f;
        AHRealism::PlayAt(this, AHRealism::RandomVariant(IsFire() ? TEXT("SW_F_Fire") : TEXT("SW_F_Cold"), 2), GetActorLocation() + FVector(0.f, 0.f, 80.f), 0.9f, FMath::FRandRange(0.95f, 1.05f), 3500.f);
    }
    if (T > NextNoise)
    {
        // anything cooking brings them
        NextNoise = T + 1.6f;
        AEnemy::ReportNoise(this, GetActorLocation(), IsFire() ? 2400.f : 1300.f, this);
    }
    const bool bHurtNow = T > NextHurt;
    if (bHurtNow) NextHurt = T + 0.3f;
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
    {
        if (It->IsDead() || !Reaches(It->GetActorLocation())) continue;
        if (!IsFire()) It->Chill(DeltaTime * 1.6f);      // most of a second of it: long enough to run the length of it, not to cross it
        else if (bHurtNow) UGameplayStatics::ApplyDamage(*It, 8.f, nullptr, this, UDamageType::StaticClass());
    }
    if (AMyFPSPawn* You = FarmYou(this); You && Reaches(You->GetActorLocation()))
    {
        if (!IsFire()) You->Hobble(0.5f);
        if (bHurtNow) UGameplayStatics::ApplyDamage(You, IsFire() ? 6.f : 1.6f, nullptr, this, UDamageType::StaticClass());
    }
}
