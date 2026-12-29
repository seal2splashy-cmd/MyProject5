// AHQuarters.cpp

#include "AHQuarters.h"
#include "AEnemy.h"
#include "AHMemory.h"
#include "AHTenants.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"

namespace AHQuartersLocal
{
    const FName TagDay(TEXT("Day"));
    const FName TagNight(TEXT("Night"));
    const FName TagResident(TEXT("Resident"));
    const FName TagSpeaker(TEXT("Speaker"));

    template <typename T>
    T* LoadQuarters(const TCHAR* Folder, const TCHAR* Name)
    {
        const FString Package = FString(Folder) + Name;
        return FPackageName::DoesPackageExist(Package) ? LoadObject<T>(nullptr, *(Package + TEXT(".") + Name)) : nullptr;
    }

    void DressQuarters(UStaticMeshComponent* Part, const TCHAR* Name, const TCHAR* Folder = TEXT("/Game/AnomalyHunter/Quarters/Meshes/"))
    {
        if (UStaticMesh* Mesh = LoadQuarters<UStaticMesh>(Folder, Name))
        {
            Part->SetStaticMesh(Mesh);
        }
    }

    AMyFPSPawn* YouIn(const UObject* Context)
    {
        return Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(Context, 0));
    }

    FAutoConsoleCommandWithWorldAndArgs CmdNight(TEXT("ah.Night"), TEXT("The quarters: 1 = lights out now, 0 = lights on"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (AAHRoutine* It = AAHRoutine::Get(World))
            {
                if (Args.Num() && Args[0] == TEXT("0")) It->LightsOn();
                else It->LightsOut();
            }
        }));

    FAutoConsoleCommandWithWorldAndArgs CmdPunch(TEXT("ah.Punch"), TEXT("The quarters: the card, with all three holes in it"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (AAHRoutine* It = AAHRoutine::Get(World))
            {
                if (!It->HasCard()) It->TakeCard();
                It->Punch(EAHPunch::Bath);
                It->Punch(EAHPunch::Dinner);
                It->Punch(EAHPunch::Bed);
            }
        }));

    FAutoConsoleCommandWithWorldAndArgs CmdDrain(TEXT("ah.Drain"), TEXT("The quarters: let the baths out"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (AAHBaths* It = AAHBaths::Get(World)) It->Drain();
        }));

    FAutoConsoleCommandWithWorldAndArgs CmdOnlooker(TEXT("ah.Onlooker"), TEXT("The quarters: somebody in the nearest window you aren't looking at"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            for (TActorIterator<AAHOnlooker> It(World); It; ++It) It->Hurry();
        }));

    FAutoConsoleCommandWithWorldAndArgs CmdGoTo(TEXT("ah.GoTo"), TEXT("ah.GoTo x y [yaw] [z]: stand there, in the plan's metres (Docs/Preview/quarters_plan.jpg; y to the north)"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            APawn* Player = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
            if (!Player || Args.Num() < 2)
            {
                return;
            }
            const float Yaw = Args.Num() > 2 ? -FCString::Atof(*Args[2]) : 0.f;
            const float High = Args.Num() > 3 ? FCString::Atof(*Args[3]) : 0.f;
            Player->SetActorLocation(FVector(100.f * FCString::Atof(*Args[0]), -100.f * FCString::Atof(*Args[1]), 100.f * High + 100.f), false, nullptr, ETeleportType::TeleportPhysics);
            Player->SetActorRotation(FRotator(0.f, Yaw, 0.f));
            if (AController* Hands = Player->GetController()) Hands->SetControlRotation(FRotator(0.f, Yaw, 0.f));
        }));
}
using namespace AHQuartersLocal;

// ------------------------------------------------------------------ the timetable

AAHRoutine::AAHRoutine()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AAHRoutine* AAHRoutine::Get(const UObject* World)
{
    const UWorld* In = World ? World->GetWorld() : nullptr;
    if (!In)
    {
        return nullptr;
    }
    TActorIterator<AAHRoutine> It(In);
    return It ? *It : nullptr;
}

void AAHRoutine::BeginPlay()
{
    Super::BeginPlay();
    float West = TNumericLimits<float>::Max(), East = -TNumericLimits<float>::Max();
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        AActor* Actor = *It;
        const bool bDayLamp = Actor->ActorHasTag(TagDay);
        if (bDayLamp || Actor->ActorHasTag(TagNight))
        {
            FLamp& Lamp = Lamps.AddDefaulted_GetRef();
            Lamp.Set.Add(Actor);
            Lamp.Where = Actor->GetActorLocation();
            Lamp.bDay = bDayLamp;
            Lamp.Seed = FMath::FRandRange(0.f, 1.f);
            Lamp.bLoud = Actor->GetName().Contains(TEXT("Rect"));      // the big ones: you hear them go
            West = FMath::Min(West, Lamp.Where.X);
            East = FMath::Max(East, Lamp.Where.X);
        }
        if (Actor->ActorHasTag(TagSpeaker))
        {
            Speakers.Add(Actor->GetActorLocation());
        }
        if (Actor->ActorHasTag(TagResident))
        {
            if (AEnemy* Person = Cast<AEnemy>(Actor)) People.Add(Person);
        }
    }
    for (FLamp& Lamp : Lamps)
    {
        Lamp.Along = East > West ? (Lamp.Where.X - West) / (East - West) : 0.f;
        Lamp.Level = Lamp.bDay ? 1.f : 0.f;
        Lamp.Set.Set(Lamp.Level);
    }
    Left = FirstDaySeconds;
    UpdatePeople();
}

void AAHRoutine::Announce(const FString& Line, float Seconds)
{
    AMyFPSPawn* Player = YouIn(this);
    if (!Player)
    {
        return;
    }
    Player->Hear(Line, Seconds);
    // two notes out of the nearest couple of horns
    TArray<FVector> Near = Speakers;
    const FVector Ear = Player->GetActorLocation();
    Near.Sort([&Ear](const FVector& A, const FVector& B) { return FVector::DistSquared(A, Ear) < FVector::DistSquared(B, Ear); });
    for (int32 i = 0; i < FMath::Min(2, Near.Num()); ++i)
    {
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Terminal_Accept"), 1), Near[i], 0.55f, 0.62f, 6000.f);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Bodycam_Crackle"), 3), Near[i], 0.35f, 0.7f, 5000.f);
    }
}

void AAHRoutine::Change(bool bToNight)
{
    bNight = bToNight;
    bWarned = bKnocked = false;
    bSettled = false;
    SinceChange = 0.f;
    Left = bNight ? NightSeconds : DaySeconds;
    NextGroan = 2.f;
    if (AMyFPSPawn* Player = YouIn(this))
    {
        AHRealism::PlayAt(this, AHRealism::RandomVariant(bNight ? TEXT("SW_Light_Pop") : TEXT("SW_Power_On"), 1), Player->GetPawnViewLocation() + FVector(0.f, 0.f, 200.f), 0.9f, bNight ? 0.45f : 0.7f, 6000.f);
    }
    Announce(bNight ? TEXT("Lights out. Goodnight, everybody.") : TEXT("Good morning. Did you all sleep?"));
}

void AAHRoutine::LightsOut(bool bStay)
{
    bForGood |= bStay;
    if (!bNight) Change(true);
}

void AAHRoutine::LightsOn()
{
    bForGood = false;
    if (bNight) Change(false);
}

void AAHRoutine::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    SinceChange += DeltaTime;
    if (!(bNight && bForGood))
    {
        Left -= DeltaTime;
        if (!bNight && !bKnocked && Left < WarnSeconds + 7.f)
        {
            bKnocked = true;
            AAHKnocker::Warn(this, 3);          // they know before the speakers do
        }
        if (!bNight && !bWarned && Left < WarnSeconds)
        {
            bWarned = true;
            Announce(TEXT("Lights out in half a minute. Go to bed."));
        }
        if (Left <= 0.f)
        {
            Change(!bNight);
        }
    }

    if (!bSettled)
    {
        // it goes down the street like somebody's walking along with their hand on the switches
        const float Sweep = bNight ? SweepSeconds : SweepSeconds * 0.45f;
        bool bAll = true;
        for (FLamp& Lamp : Lamps)
        {
            const float Since = SinceChange - Lamp.Along * Sweep - 0.35f * Lamp.Seed;
            const bool bWantOn = Lamp.bDay != bNight;
            float Want = Lamp.Level;
            if (Since > 0.f)
            {
                Want = bWantOn ? 1.f : 0.f;
                if (Since < 0.9f)
                {
                    // it catches, or it doesn't want to go
                    const float Flick = FMath::PerlinNoise1D(Since * 14.f + 40.f * Lamp.Seed);
                    Want = bWantOn ? (Flick > 0.f ? 1.f : 0.05f) : (Flick > 0.22f ? 0.5f : 0.f);
                }
            }
            bAll &= Since > 0.95f;
            if (Want != Lamp.Level)
            {
                if (Lamp.bLoud && Lamp.Level > 0.5f && Want < 0.5f)
                {
                    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Light_Pop"), 1), Lamp.Where, 0.55f, FMath::FRandRange(0.5f, 0.7f), 4500.f);
                }
                Lamp.Level = Want;
                Lamp.Set.Set(Want);
            }
        }
        bSettled = bAll;
    }

    NextLook -= DeltaTime;
    if (NextLook < 0.f)
    {
        NextLook = 0.4f;
        UpdatePeople();
    }
    if (bNight)
    {
        NextGroan -= DeltaTime;
        if (NextGroan < 0.f && People.Num())
        {
            NextGroan = FMath::FRandRange(5.f, 11.f);
            if (const AEnemy* Who = People[FMath::RandHelper(People.Num())].Get())
            {
                AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Amb_Creak"), 2), Who->GetActorLocation(), 0.8f, FMath::FRandRange(0.7f, 1.f), 3500.f);
            }
        }
    }
}

void AAHRoutine::UpdatePeople()
{
    const AMyFPSPawn* Player = YouIn(this);
    for (const TWeakObjectPtr<AEnemy>& Each : People)
    {
        AEnemy* Person = Each.Get();
        if (!Person || Person->IsDead())
        {
            continue;
        }
        const bool bFar = Player && FVector::DistSquared(Person->GetActorLocation(), Player->GetActorLocation()) > FMath::Square(NobodyBeyond);
        Person->SetActorHiddenInGame(bFar);
        Person->SetActorTickEnabled(!bFar);
        // asleep on their feet while it's light, until somebody hurts them
        const bool bHurt = Person->GetLastHitTime() > 0.f;
        Person->SetTestMode(false, !bNight && !bHurt);
    }
}

void AAHRoutine::TakeCard()
{
    bCard = true;
    if (AMyFPSPawn* Player = YouIn(this))
    {
        Player->Suggest(TEXT("Bath, dinner, bed. The lift wants all three"), 7.f);
    }
    UAHMemory::Mark(this);
}

void AAHRoutine::Keep(TMap<FName, int32>& Out) const
{
    Out.Add(TEXT("Card"), bCard ? 1 : 0);
    Out.Add(TEXT("Ate"), bAte ? 1 : 0);
    for (int32 i = 0; i < 3; ++i) Out.Add(FName(TEXT("Punch"), i + 1), bPunched[i] ? 1 : 0);
}

void AAHRoutine::Back(const TMap<FName, int32>& In)
{
    bCard = In.FindRef(TEXT("Card")) != 0;
    bAte = In.FindRef(TEXT("Ate")) != 0;
    for (int32 i = 0; i < 3; ++i) bPunched[i] = In.FindRef(FName(TEXT("Punch"), i + 1)) != 0;
}

void AAHRoutine::Punch(EAHPunch Which)
{
    bool& bDone = bPunched[static_cast<int32>(Which)];
    if (bDone)
    {
        return;
    }
    bDone = true;
    if (AMyFPSPawn* Player = YouIn(this))
    {
        Player->Suggest(IsCardFull() ? FString(TEXT("That's all of them. Departures, at the east end")) : TEXT("Still to do: ") + StillToDo(), 6.f);
    }
    UAHMemory::Mark(this);
}

FString AAHRoutine::StillToDo() const
{
    static const TCHAR* const Names[] = { TEXT("bath"), TEXT("dinner"), TEXT("bed") };
    FString Out;
    for (int32 i = 0; i < 3; ++i)
    {
        if (!bPunched[i])
        {
            Out += (Out.IsEmpty() ? TEXT("") : TEXT(", "));
            Out += Names[i];
        }
    }
    return Out;
}

// ------------------------------------------------------------------ the card and what does it

AAHCard::AAHCard()
{
    PrimaryActorTick.bCanEverTick = false;
    Paper = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Paper"));
    RootComponent = Paper;
    Paper->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Paper->SetCanEverAffectNavigation(false);
    Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
    Reach->SetupAttachment(Paper);
    Reach->SetBoxExtent(FVector(13.f, 13.f, 9.f));
    Reach->SetRelativeLocation(FVector(0.f, 0.f, 6.f));
    Reach->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Reach->SetCollisionResponseToAllChannels(ECR_Ignore);
    Reach->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Reach->SetCanEverAffectNavigation(false);
    DressQuarters(Paper, TEXT("SM_AH_Q_Card"));
}

FString AAHCard::GetPrompt(const AMyFPSPawn* User) const
{
    return TEXT("Take the card. It's got your number on it");
}

void AAHCard::Interact(AMyFPSPawn* User)
{
    if (AAHRoutine* Hours = AAHRoutine::Get(this))
    {
        Hours->TakeCard();
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Pickup_Bandage"), 1), GetActorLocation(), 0.7f, 1.3f, 700.f);
        Destroy();
    }
}

AAHPunchClock::AAHPunchClock()
{
    PrimaryActorTick.bCanEverTick = false;
    InteractRange = 200.f;
    Machine = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Machine"));
    RootComponent = Machine;
    Machine->SetCollisionProfileName(TEXT("BlockAll"));
    Machine->SetCanEverAffectNavigation(false);
    DressQuarters(Machine, TEXT("SM_AH_Q_PunchClock"));
}

FString AAHPunchClock::Refusal() const
{
    const AAHRoutine* Hours = AAHRoutine::Get(this);
    if (!Hours || !Hours->HasCard())
    {
        return TEXT("It wants a card");
    }
    if (Which == EAHPunch::Bath)
    {
        const AAHBaths* Baths = AAHBaths::Get(this);
        return Baths && Baths->GetSurface() > GetActorLocation().Z - 40.f ? FString(TEXT("Not while it's under water")) : FString();
    }
    if (Which == EAHPunch::Dinner)
    {
        return Hours->HasEaten() ? FString() : FString(TEXT("Not until you've eaten your dinner"));
    }
    return Hours->IsNight() ? FString() : FString(TEXT("Not until lights out"));
}

FString AAHPunchClock::GetPrompt(const AMyFPSPawn* User) const
{
    const AAHRoutine* Hours = AAHRoutine::Get(this);
    if (Hours && Hours->IsPunched(Which))
    {
        return FString();
    }
    const FString No = Refusal();
    return No.IsEmpty() ? FString(TEXT("Punch your card")) : No;
}

void AAHPunchClock::Interact(AMyFPSPawn* User)
{
    AAHRoutine* Hours = AAHRoutine::Get(this);
    if (!User || !Hours || Hours->IsPunched(Which))
    {
        return;
    }
    const FVector Slot = GetActorLocation();
    if (!Refusal().IsEmpty())
    {
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Terminal_Deny"), 1), Slot, 0.5f, 0.6f, 900.f);
        return;
    }
    // a clunk, and then a bell, which is the trouble with it
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Metal"), 3), Slot, 0.9f, 0.8f, 2500.f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Terminal_Accept"), 1), Slot, 1.f, 1.5f, 4500.f);
    User->AddArmKick(FVector(-8.f, 4.f, 22.f), FVector(6.f, 0.f, 0.f));
    AEnemy::ReportNoise(this, Slot, 2400.f, User);
    Hours->Punch(Which);
}

AAHDinner::AAHDinner()
{
    PrimaryActorTick.bCanEverTick = false;
    Plate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plate"));
    RootComponent = Plate;
    Plate->SetCollisionProfileName(TEXT("BlockAll"));
    Plate->SetCanEverAffectNavigation(false);
    DressQuarters(Plate, TEXT("SM_AH_PU_Organ"), TEXT("/Game/AnomalyHunter/Hospital/Meshes/"));
}

FString AAHDinner::GetPrompt(const AMyFPSPawn* User) const
{
    return TEXT("Eat your dinner");
}

void AAHDinner::Interact(AMyFPSPawn* User)
{
    if (!User)
    {
        return;
    }
    const FVector Mouth = User->GetPawnViewLocation() + User->GetActorForwardVector() * 14.f - FVector(0.f, 0.f, 9.f);
    User->Eat(40.f);
    User->AddBodyDip(-26.f);
    User->AddViewKick(1.4f);
    User->AddArmKick(FVector(-20.f, 14.f, 46.f), FVector(16.f, 0.f, 0.f));
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Flesh_Tear"), 3), Mouth, 0.55f, 1.3f, 700.f);
    AEnemy::ReportNoise(this, GetActorLocation(), 320.f, User);
    if (AAHRoutine* Hours = AAHRoutine::Get(this))
    {
        Hours->Ate();
        User->Suggest(TEXT("You know what it was. You'd have finished it anyway"), 5.f);
    }
    Destroy();
}

// ------------------------------------------------------------------ the baths

AAHBaths::AAHBaths()
{
    PrimaryActorTick.bCanEverTick = true;
    Water = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Water"));
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Water->SetupAttachment(RootComponent);
    Water->SetMobility(EComponentMobility::Movable);
    Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Water->SetCastShadow(false);
    Water->SetCanEverAffectNavigation(false);
    Under = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Under"));
    Under->SetupAttachment(RootComponent);
    Under->bUnbound = true;
    Under->bEnabled = false;
    Under->Priority = 20.f;
    FPostProcessSettings& Look = Under->Settings;
    Look.bOverride_SceneColorTint = true;
    Look.SceneColorTint = FLinearColor(0.30f, 0.62f, 0.50f);
    Look.bOverride_VignetteIntensity = true;
    Look.VignetteIntensity = 1.1f;
    Look.bOverride_SceneFringeIntensity = true;
    Look.SceneFringeIntensity = 3.f;
    Look.bOverride_ColorContrast = true;
    Look.ColorContrast = FVector4(0.82f, 0.82f, 0.82f, 1.f);
}

AAHBaths* AAHBaths::Get(const UObject* World)
{
    const UWorld* In = World ? World->GetWorld() : nullptr;
    if (!In)
    {
        return nullptr;
    }
    TActorIterator<AAHBaths> It(In);
    return It ? *It : nullptr;
}

void AAHBaths::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Water->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
    if (UMaterialInterface* Look = LoadQuarters<UMaterialInterface>(TEXT("/Game/AnomalyHunter/Quarters/Materials/"), TEXT("M_AH_Q_Water")))
    {
        Water->SetMaterial(0, Look);
    }
    Water->SetRelativeScale3D(FVector(HalfSize.X / 50.f, HalfSize.Y / 50.f, 1.f));
}

bool AAHBaths::IsOver(const FVector& Where) const
{
    const FVector P = GetActorTransform().InverseTransformPosition(Where);
    return FMath::Abs(P.X) < HalfSize.X && FMath::Abs(P.Y) < HalfSize.Y;
}

void AAHBaths::Drain()
{
    if (bDraining || Down >= 1.f)
    {
        return;
    }
    bDraining = true;
    NextNoise = 0.f;
    if (USoundBase* Loop = AHRealism::GeneratedSound(TEXT("SW_Machine_Loop")))
    {
        Roar = UGameplayStatics::SpawnSoundAtLocation(this, Loop, GetActorLocation() - FVector(HalfSize.X * 0.8f, 0.f, 60.f), FRotator::ZeroRotator, 1.f, 0.55f, 0.f, AHRealism::Attenuation(NoiseRange));
    }
}

void AAHBaths::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    AMyFPSPawn* Player = YouIn(this);
    if (bDraining)
    {
        Down = FMath::Min(1.f, Down + DeltaTime / DrainSeconds);
        NextNoise -= DeltaTime;
        if (NextNoise < 0.f)
        {
            NextNoise = FMath::FRandRange(2.2f, 3.6f);
            AEnemy::ReportNoise(this, GetActorLocation(), NoiseRange, this);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(FMath::FRand() < 0.5f ? TEXT("SW_Amb_PipeKnock") : TEXT("SW_Amb_MetalGroan"), 3), GetActorLocation() - FVector(HalfSize.X * 0.9f, 0.f, 120.f), 0.8f, FMath::FRandRange(0.55f, 0.8f), NoiseRange);
        }
        if (Down >= 1.f)
        {
            bDraining = false;
            if (Roar) Roar->FadeOut(1.6f, 0.f);
            Water->SetVisibility(false);
        }
    }
    // it moves a little, always
    Sway += DeltaTime;
    Water->SetRelativeLocation(FVector(0.f, 0.f, -Down * Deep + 0.6f * FMath::Sin(Sway * 0.9f)));

    if (!Player || Player->IsDead())
    {
        Under->bEnabled = false;
        return;
    }
    const float Surface = GetSurface();
    const bool bIn = Down < 1.f && IsOver(Player->GetActorLocation());
    const float Wet = bIn ? FMath::Max(0.f, Surface - Player->GetFeetLocation().Z) : 0.f;
    if (Wet > 8.f)
    {
        Player->Hobble(FMath::GetMappedRangeValueClamped(FVector2f(10.f, 130.f), FVector2f(0.85f, 0.38f), Wet));
    }
    const bool bUnder = bIn && Player->GetPawnViewLocation().Z < Surface - 2.f;
    Under->bEnabled = bUnder;
    if (bUnder)
    {
        Breath -= DeltaTime / BreathSeconds;
        Under->Settings.VignetteIntensity = FMath::Lerp(2.4f, 1.1f, FMath::Clamp(Breath * 2.f, 0.f, 1.f));
        if (Breath <= 0.f)
        {
            Breath = 0.f;
            UGameplayStatics::ApplyDamage(Player, 14.f * DeltaTime, nullptr, this, nullptr);
        }
    }
    else
    {
        if (bWasUnder && Breath < 0.7f)
        {
            AHRealism::PlayOwn(this, AHRealism::RandomVariant(TEXT("SW_Choir_Gasp"), 2), Player->GetPawnViewLocation(), 0.7f, 1.15f, 900.f);
            AEnemy::ReportNoise(this, Player->GetActorLocation(), 700.f, Player);
        }
        Breath = FMath::Min(1.f, Breath + DeltaTime / 5.f);
    }
    bWasUnder = bUnder;
}

AAHValve::AAHValve()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    InteractRange = 200.f;
    Wheel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wheel"));
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Wheel->SetupAttachment(RootComponent);
    Wheel->SetMobility(EComponentMobility::Movable);
    Wheel->SetCollisionProfileName(TEXT("BlockAll"));
    Wheel->SetCanEverAffectNavigation(false);
    DressQuarters(Wheel, TEXT("SM_AH_Q_ValveWheel"));
}

FString AAHValve::GetPrompt(const AMyFPSPawn* User) const
{
    if (Wanted >= 3.f)
    {
        return FString();
    }
    return Wanted <= 0.f ? TEXT("Let the baths out") : TEXT("Again");
}

void AAHValve::Interact(AMyFPSPawn* User)
{
    if (!User || Wanted >= 3.f || Turned < Wanted - 0.12f)
    {
        return;
    }
    // it takes three goes
    Wanted += 1.f;
    SetActorTickEnabled(true);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Amb_MetalGroan"), 3), GetActorLocation(), 0.8f, FMath::FRandRange(1.2f, 1.5f), 2200.f);
    AEnemy::ReportNoise(this, GetActorLocation(), 900.f, User);
    User->AddArmKick(FVector(-14.f, 10.f, 30.f), FVector(12.f, 0.f, 0.f));
    User->AddViewKick(0.9f);
}

void AAHValve::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Turned = FMath::FInterpConstantTo(Turned, Wanted, DeltaTime, 1.1f);
    Wheel->SetRelativeRotation(FRotator(-150.f * Turned, 0.f, 0.f));
    if (Turned >= Wanted)
    {
        SetActorTickEnabled(false);
        if (Wanted >= 3.f)
        {
            if (AAHBaths* Baths = AAHBaths::Get(this)) Baths->Drain();
        }
    }
}

// ------------------------------------------------------------------ somebody upstairs

AAHOnlooker::AAHOnlooker()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 0.1f;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    const auto Pane = [this](const TCHAR* Name)
    {
        UStaticMeshComponent* It = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        It->SetupAttachment(RootComponent);
        It->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        It->SetCanEverAffectNavigation(false);
        It->SetCastShadow(false);
        It->SetVisibility(false);
        return It;
    };
    Somebody = Pane(TEXT("Somebody"));
    LightOut = Pane(TEXT("LightOut"));
}

double AAHOnlooker::Seen(int32 One, double& Far) const
{
    const APlayerCameraManager* Eyes = UGameplayStatics::GetPlayerCameraManager(this, 0);
    const FTransform& T = Windows[One];
    const FVector From = Eyes->GetCameraLocation(), At = T.GetLocation() - T.GetUnitAxis(EAxis::Y) * 14., Way = At - From;
    Far = Way.Size();
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(Onlooker), false, UGameplayStatics::GetPlayerPawn(this, 0));
    if (Far > 4500. || GetWorld()->LineTraceSingleByChannel(Hit, From, At, ECC_Visibility, Params)) return -1.;
    return FVector::DotProduct(Way / FMath::Max(1., Far), Eyes->GetCameraRotation().Vector());
}

void AAHOnlooker::Gone(float Until)
{
    Last = Which;
    Which = INDEX_NONE;
    bOut = false;
    Since = 0.f;
    Next = Until;
    Somebody->SetVisibility(false);
    LightOut->SetVisibility(false);
}

void AAHOnlooker::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const AMyFPSPawn* You = AHQuartersLocal::YouIn(this);
    if (!You || !UGameplayStatics::GetPlayerCameraManager(this, 0) || Windows.IsEmpty())
    {
        return;
    }
    if (!Somebody->GetStaticMesh())
    {
        AHQuartersLocal::DressQuarters(Somebody, TEXT("SM_AH_Q_Somebody"));
        AHQuartersLocal::DressQuarters(LightOut, TEXT("SM_AH_Q_LightOut"));
        if (!Somebody->GetStaticMesh())
        {
            SetActorTickEnabled(false);
            return;
        }
    }
    Since += DeltaTime;
    double Far = 0.;
    if (Which != INDEX_NONE)
    {
        const double On = Seen(Which, Far);
        const bool bNotLooking = On < 0.35;
        if (bOut)
        {
            if (Since > 15.f && bNotLooking) Gone(FMath::FRandRange(35.f, 85.f));
            return;
        }
        // it lets you be sure
        if (On > 0.95 && Far < 2800.) Looked += DeltaTime;
        if (Looked > Patience)
        {
            bOut = true;
            Since = 0.f;
            Somebody->SetVisibility(false);
            LightOut->SetVisibility(true);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Torch_Click"), 4), Windows[Which].GetLocation(), 0.8f, 0.7f, 3200.f);
        }
        else if (Since > 28.f && bNotLooking)
        {
            Gone(FMath::FRandRange(3.f, 12.f));      // you never noticed
        }
        return;
    }
    if (Since < Next || You->IsDead())
    {
        return;
    }
    TArray<int32> Could;
    for (int32 i = 0; i < Windows.Num(); ++i)
    {
        const double On = i == Last ? 1. : Seen(i, Far);
        if (On < 0.3 && Far > 600. && Far < 2400.) Could.Add(i);
    }
    if (Could.IsEmpty())
    {
        Since = 0.f;
        Next = 1.5f;
        return;
    }
    Which = Could[FMath::RandRange(0, Could.Num() - 1)];
    Since = Looked = 0.f;
    Patience = FMath::FRandRange(1.5f, 3.2f);
    SetActorTransform(Windows[Which]);
    Somebody->SetVisibility(true);
}
