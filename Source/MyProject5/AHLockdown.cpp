// AHLockdown.cpp

#include "AHLockdown.h"
#include "AEnemy.h"
#include "AHDoor.h"
#include "AHFxComponent.h"
#include "AHLast.h"
#include "AHLimbs.h"
#include "AHMemory.h"
#include "AHMissionProgress.h"
#include "AI/NavigationSystemBase.h"
#include "BodycamLensComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/LightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "MyFPSPawn.h"
#include "NavigationSystem.h"
#include "RealismUtils.h"
#include "TimerManager.h"

namespace AHLockdownLocal
{
    const FLinearColor LockRed(1.f, 0.045f, 0.02f), LockGreen(0.12f, 1.f, 0.22f), LockAmber(1.f, 0.42f, 0.05f);
    const FName TagAlarm(TEXT("Alarm")), TagPower(TEXT("Power")), TagSpin(TEXT("Spin")), TagSpeaker(TEXT("Speaker"));

    UStaticMesh* LockMesh(const TCHAR* Name)
    {
        const FString Package = FString(TEXT("/Game/AnomalyHunter/Lockdown/Meshes/SM_AH_L_")) + Name;
        return FPackageName::DoesPackageExist(Package) ? LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".SM_AH_L_") + Name)) : nullptr;
    }
    void LockDress(UStaticMeshComponent* It, const TCHAR* Name)
    {
        if (UStaticMesh* M = LockMesh(Name)) It->SetStaticMesh(M);
    }
    AMyFPSPawn* LockYou(const UObject* Context)
    {
        AMyFPSPawn* Player = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(Context, 0));
        return Player && !Player->IsDead() ? Player : nullptr;
    }
    float LockNow(const AActor* Of) { return static_cast<float>(Of->GetWorld()->GetTimeSeconds()); }
    void LockPlay(const UObject* From, const TCHAR* Sound, int32 Count, const FVector& At, float Volume = 1.f, float Pitch = 1.f, float Range = 3000.f)
    {
        AHRealism::PlayAt(From, AHRealism::RandomVariant(Sound, Count), At, Volume, Pitch, Range);
    }
    /** Something you can aim at and nothing can walk into. */
    void LockReach(UBoxComponent* Box, const FVector& Half)
    {
        Box->SetBoxExtent(Half);
        Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Box->SetCollisionResponseToAllChannels(ECR_Ignore);
        Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        Box->SetCanEverAffectNavigation(false);
    }
    void LockShow(UStaticMeshComponent* It)
    {
        It->SetMobility(EComponentMobility::Movable);
        It->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        It->SetCanEverAffectNavigation(false);
    }
    void LockLamp(UPointLightComponent* It, float Lumens, float Reach, const FLinearColor& Colour)
    {
        It->SetIntensityUnits(ELightUnits::Lumens);
        It->SetIntensity(Lumens);
        It->SetAttenuationRadius(Reach);
        It->SetLightColor(Colour);
        It->SetSourceRadius(1.5f);
        It->SetCastShadows(false);
    }

    const TCHAR* const RoomSaid[][2] = {
        { TEXT("road"), TEXT("on the main road") }, { TEXT("exchange"), TEXT("in the exchange") }, { TEXT("control"), TEXT("in Control") }, { TEXT("quarantine"), TEXT("in quarantine") }, { TEXT("barracks"), TEXT("in the barracks") },
        { TEXT("numbers"), TEXT("in the numbers room") }, { TEXT("turbine"), TEXT("in the turbine hall") }, { TEXT("lock"), TEXT("at the lock") } };

    FAutoConsoleCommandWithWorldAndArgs CmdLockdown(TEXT("ah.Lockdown"), TEXT("Lockdown: power, code, order, open, left <seconds>, call <0-2>, cut <room|all>, dark, rain, guns, shut <Bay_B|...>, drop <shutter>, planks, wedge, needle, down (the Announcer), doom (the Omen), look (the Lookers), visit (the Visitors), boss, wave, go, stay, arms <n>, who"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (AAHLockdown* It = AAHLockdown::Get(World)) It->Try(Args);
        }));
}
using namespace AHLockdownLocal;

UAHStory* UAHStory::Get(const UObject* Context)
{
    const UGameInstance* GI = UGameplayStatics::GetGameInstance(Context);
    return GI ? GI->GetSubsystem<UAHStory>() : nullptr;
}

// ------------------------------------------------------------------ the floor

AAHLockdown::AAHLockdown()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Platform = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Platform"));
    Platform->SetupAttachment(RootComponent);
    Platform->SetUsingAbsoluteLocation(true);
    Platform->SetMobility(EComponentMobility::Movable);
    Platform->SetCollisionProfileName(TEXT("BlockAll"));
    Gate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Gate"));
    Gate->SetupAttachment(RootComponent);
    Gate->SetUsingAbsoluteLocation(true);
    Gate->SetMobility(EComponentMobility::Movable);
    Gate->SetCollisionProfileName(TEXT("BlockAll"));
}

AAHLockdown* AAHLockdown::Get(const UObject* Context)
{
    const UWorld* World = Context ? Context->GetWorld() : nullptr;
    if (!World) return nullptr;
    TActorIterator<AAHLockdown> It(World);
    return It ? *It : nullptr;
}

void AAHLockdown::BeginPlay()
{
    Super::BeginPlay();
    LockDress(Platform, TEXT("CargoFloor"));
    LockDress(Gate, TEXT("CargoGate"));
    Platform->SetWorldLocation(Cargo - FVector(0.f, 0.f, 260.f));
    Gate->SetWorldLocation(Cargo + FVector(0.f, 14.f, 0.f));
    for (int32& D : Code) D = FMath::RandRange(1, 9);
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (It->ActorHasTag(TagAlarm)) Alarm.Add(*It);
        if (It->ActorHasTag(TagPower)) Power.Add(*It);
        for (const FName& Tag : It->Tags)
        {
            if (Tag.ToString().StartsWith(TEXT("Road_"))) Road.Add(*It);
        }
    }
    Alarm.Set(0.f);
    Power.Set(0.f);
    NextNumber = 6.f;
}

int32 AAHLockdown::RoomAt(const FVector& Where) const
{
    for (int32 i = 0; i < RoomNames.Num() && RoomMin.IsValidIndex(i) && RoomMax.IsValidIndex(i); ++i)
    {
        if (Where.X > RoomMin[i].X && Where.X < RoomMax[i].X && Where.Y > RoomMin[i].Y && Where.Y < RoomMax[i].Y) return i;
    }
    return INDEX_NONE;
}

void AAHLockdown::Overheard(const UObject* Context, const FVector& Where, float Range, const AActor* NoiseMaker)
{
    if (Range < 600.f || !Cast<AMyFPSPawn>(NoiseMaker)) return;
    const AAHLockdown* All = Get(Context);
    if (!All || All->IsRaining()) return;
    const FString Room = All->RoomName(All->RoomAt(Where));
    if (Room.IsEmpty() || All->Cut.Contains(Room)) return;
    for (const auto& Said : RoomSaid)
    {
        if (Room != Said[0]) continue;
        TActorIterator<AAHAnnouncer> It(All->GetWorld());
        if (It) It->HeardInRoom(Where, Room, Said[1]);
        return;
    }
}

void AAHLockdown::CutWire(const FString& Room)
{
    Cut.Add(Room);
    const int32 Still = WiresLeft();
    if (Still > 0)
    {
        Say(Still == 1 ? FString(TEXT("One room left he can hear in")) : FString::Printf(TEXT("He can't hear you in here. %d rooms left"), Still), 5.f);
        return;
    }
    Say(TEXT("He can't hear a thing. So he's coming to look"), 6.f);
    for (TActorIterator<AAHAnnouncer> It(GetWorld()); It; ++It) It->ComeDown();
}

int32 AAHLockdown::WiresLeft() const
{
    int32 N = 0;
    for (TActorIterator<AAHWireBox> It(GetWorld()); It; ++It) N += It->IsCut() ? 0 : 1;
    return N;
}

void AAHLockdown::Say(const FString& Line, float Seconds) const
{
    if (AMyFPSPawn* You = LockYou(this)) You->Suggest(Line, Seconds);
}

void AAHLockdown::Tannoy(const TCHAR* Sound, const FString& Line, float Seconds, float Volume) const
{
    AMyFPSPawn* You = LockYou(this);
    if (!You) return;
    double Best = 1.e12;
    FVector At = You->GetPawnViewLocation() + FVector(0.f, 0.f, 200.f);
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(TagSpeaker)) continue;
        const double D = FVector::DistSquared(It->GetActorLocation(), You->GetActorLocation());
        if (D < Best)
        {
            Best = D;
            At = It->GetActorLocation();
        }
    }
    LockPlay(this, Sound, 1, At, Volume, 1.f, 7000.f);
    You->Hear(Line, Seconds);
}

FString AAHLockdown::StillWants() const
{
    TArray<FString> W;
    if (!bPower) W.Add(TEXT("power"));
    if (!bCode) W.Add(TEXT("a code"));
    if (!bOrder) W.Add(TEXT("an order"));
    if (W.Num() == 0) return FString();
    FString Out = W[0];
    for (int32 i = 1; i < W.Num(); ++i) Out += (i == W.Num() - 1 ? TEXT(" and ") : TEXT(", ")) + W[i];
    return TEXT("It wants ") + Out;
}

void AAHLockdown::GivePower()
{
    if (bPower) return;
    bPower = true;
    PowerUp = 0.01f;
    Tannoy(TEXT("SW_L_Say_Power"), TEXT("\"Power to the lock. Thank you, whoever that was.\""), 5.f);
    UAHMemory::Mark(this);
}

void AAHLockdown::Keep(TMap<FName, int32>& Out) const
{
    Out.Add(TEXT("Power"), bPower ? 1 : 0);
    Out.Add(TEXT("Code"), bCode ? 1 : 0);
    Out.Add(TEXT("Order"), bOrder ? 1 : 0);
    Out.Add(TEXT("Wedges"), Wedges);
    Out.Add(TEXT("Planks"), Planks);
    Out.Add(TEXT("Poisoned"), bPoisoned ? 1 : 0);
    for (int32 i = 0; i < 4; ++i) Out.Add(FName(TEXT("Digit"), i + 1), Code[i]);
    for (int32 i = 0; i < 3; ++i) Out.Add(FName(TEXT("Plate"), i + 1), Plates[i]);
    for (TActorIterator<AAHWireBox> It(GetWorld()); It; ++It) if (It->IsCut()) Out.Add(FName(*(TEXT("Cut_") + It->Room)), 1);
    for (TActorIterator<AAHPhone> It(GetWorld()); It; ++It) if (It->ActorHasTag(TEXT("Rung"))) Out.Add(FName(TEXT("Call"), It->Call + 1), 1);
}

void AAHLockdown::Back(const TMap<FName, int32>& In)
{
    bPower = In.FindRef(TEXT("Power")) != 0;
    bCode = In.FindRef(TEXT("Code")) != 0;
    bOrder = In.FindRef(TEXT("Order")) != 0;
    Wedges = In.FindRef(TEXT("Wedges"));
    Planks = In.FindRef(TEXT("Planks"));
    bPoisoned = In.FindRef(TEXT("Poisoned")) != 0;
    for (int32 i = 0; i < 4; ++i) if (const int32* D = In.Find(FName(TEXT("Digit"), i + 1))) Code[i] = *D;
    for (int32 i = 0; i < 3; ++i) Plates[i] = In.FindRef(FName(TEXT("Plate"), i + 1));
    if (bPower)
    {
        PowerUp = 1.f;
        Power.Set(1.f);
        for (TActorIterator<AAHPowerSwitch> It(GetWorld()); It; ++It) It->WasThrown();
    }
    for (TActorIterator<AAHWireBox> It(GetWorld()); It; ++It)
    {
        if (!In.Contains(FName(*(TEXT("Cut_") + It->Room)))) continue;
        Cut.Add(It->Room);
        It->WasCut();
    }
    for (TActorIterator<AAHPhone> It(GetWorld()); It; ++It) if (In.Contains(FName(TEXT("Call"), It->Call + 1))) It->HasRung();
}

void AAHLockdown::GiveOrder()
{
    if (bOrder) return;
    bOrder = true;
    Tannoy(TEXT("SW_L_Say_Order"), TEXT("\"Order received. Two keys. Two people.\""), 5.f);
    UAHMemory::Mark(this);
}

bool AAHLockdown::TryCode(const int32 (&Set)[4])
{
    for (int32 i = 0; i < 4; ++i)
    {
        if (Set[i] != Code[i]) return false;
    }
    if (!bCode)
    {
        bCode = true;
        LockPlay(this, TEXT("SW_Terminal_Accept"), 1, WayOut + FVector(-120.f, 0.f, 150.f), 1.f, 0.7f, 3000.f);
        Say(bPower && bOrder ? FString(TEXT("That's everything. Put something in the doorways first")) : StillWants(), 5.f);
        UAHMemory::Mark(this);
    }
    return true;
}

void AAHLockdown::Learned(int32 Where)
{
    int32& N = Plates[FMath::Clamp(Where, 0, 2)];
    N = FMath::Min(N + 1, 4);
    static const TCHAR* const Lines[3] = { TEXT("They're bolting plates over their visors"), TEXT("They're putting another plate on the front"), TEXT("They're strapping up their arms and legs") };
    if (N == 1 || N == 3) Say(FString(Lines[FMath::Clamp(Where, 0, 2)]) + (N == 1 ? TEXT(". Try somewhere else") : TEXT(". Again")), 5.f);
}

void AAHLockdown::Throw(EAHDeskKind Which)
{
    switch (Which)
    {
    case EAHDeskKind::Lights:
        if (Dark > 0.f) return;
        Dark = 45.f;
        Road.Set(0.f);
        for (TActorIterator<AAHBadLights> It(GetWorld()); It; ++It) It->Hold(TEXT("Bad_Road"), true);
        Tannoy(TEXT("SW_L_Say_Dark"), TEXT("\"Lights out.\""), 3.f);
        break;
    case EAHDeskKind::Rain:
        if (Rain > 0.f) return;
        Rain = 40.f;
        Tannoy(TEXT("SW_L_Say_Rain"), TEXT("\"Sprinklers. Nobody can hear a thing in this.\""), 4.f);
        break;
    case EAHDeskKind::Guns:
        bGuns = !bGuns;
        Tannoy(bGuns ? TEXT("SW_L_Say_Guns") : TEXT("SW_L_Say_NoGuns"), bGuns ? TEXT("\"Guns on. They fire at what moves. Try not to be behind it.\"") : TEXT("\"Guns off.\""), 5.f);
        break;
    default: break;
    }
}

void AAHLockdown::Begin()
{
    if (Left >= 0.f || !IsReady()) return;
    Left = Minutes;
    NextWave = 6.f;
    NextBang = 0.f;
    if (UAHStory* Story = UAHStory::Get(this); Story && Story->Arms == 0) Say(TEXT("Four minutes"), 4.f);
    Tannoy(TEXT("SW_L_Say_Open"), TEXT("\"The lock is opening. Four minutes. It has been a pleasure keeping you.\""), 7.f);
    AEnemy::SendWakeEvent(this, TEXT("Lock"));
}

// ------------------------------------------------------------------ the voice that reads them

void AAHLockdown::TickNumbers(float T)
{
    AMyFPSPawn* You = LockYou(this);
    if (!You || T < NextNumber || Reader.IsZero()) return;
    const float Dist = static_cast<float>(FVector::Dist(You->GetActorLocation(), Reader));
    if (Dist > 1700.f)
    {
        NextNumber = T + 1.f;
        return;
    }
    // four digits, a breath, and four more. The third lot's the lock's, and says so. The fifth is yours
    const int32 Group = Number / 5 % 5, At = Number % 5;
    static const int32 Yours[4] = { 0, 4, 1, 7 };
    ++Number;
    if (At == 4)
    {
        NextNumber = T + 2.2f;
        if (Group == 1) LockPlay(this, TEXT("SW_L_Num_Lock"), 1, Reader, 1.f, 1.f, 2200.f);
        if (Group == 3) LockPlay(this, TEXT("SW_L_Num_Breath"), 1, Reader, 1.f, 1.f, 2200.f);
        return;
    }
    const int32 D = Group == 2 ? Code[At] : Group == 4 ? Yours[At] : (Number * 7 + Group * 3 + 5) % 10;
    const FString Name = FString::Printf(TEXT("SW_L_Num_%d"), D);
    LockPlay(this, *Name, 1, Reader, 1.f, FMath::FRandRange(0.985f, 1.015f), 2200.f);
    NextNumber = T + 0.86f;
    if (At != 3 || Dist > 900.f) return;
    if (Group == 2) You->Hear(FString::Printf(TEXT("\"The lock: %d. %d. %d. %d.\""), Code[0], Code[1], Code[2], Code[3]), 6.f);
    else if (Group == 4)
    {
        You->Hear(TEXT("\"Nought. Four. One. Seven.\""), 4.f);
        if (!bYours) You->Suggest(TEXT("That one's yours. Everybody heard it"), 5.f);
        bYours = true;
        for (TActorIterator<AAHWarden> It(GetWorld()); It; ++It) It->Told(You->GetActorLocation());
    }
}

// ------------------------------------------------------------------ four minutes

void AAHLockdown::TickCargo(float Dt)
{
    if (!bCargo || Lift >= 1.6f) return;
    const float Was = Lift;
    Lift += Dt / 9.f;
    const float A = FMath::Clamp(Lift, 0.f, 1.f), Open = FMath::Clamp((Lift - 1.1f) / 0.3f, 0.f, 1.f);
    Platform->SetWorldLocation(Cargo - FVector(0.f, 0.f, 260.f * (1.f - A)));
    Gate->SetWorldLocation(Cargo + FVector(0.f, 14.f, 500.f * Open));
    if (Was < 1.f && Lift >= 1.f)
    {
        LockPlay(this, TEXT("SW_A_Slam"), 2, Cargo, 1.f, 0.7f, 9000.f);
        if (AMyFPSPawn* You = LockYou(this)) You->AddViewKick(4.f);
        FActorSpawnParameters P;
        P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        GetWorld()->SpawnActor<AAHBehind>(AAHBehind::StaticClass(), Cargo + FVector(0.f, -255.f, 150.f) * FVector(1.f, -1.f, 1.f), FRotator(0.f, -90.f, 0.f), P);
        bBoss = true;
    }
    if (Was < 1.1f && Lift >= 1.1f) LockPlay(this, TEXT("SW_L_Shutter"), 2, Cargo + FVector(0.f, 0.f, 200.f), 1.f, 0.8f, 7000.f);
}

void AAHLockdown::TickSiege(float Dt, float T)
{
    if (Left < 0.f || bOver) return;
    const float Was = Left;
    Left = FMath::Max(0.f, Left - Dt);
    AMyFPSPawn* You = LockYou(this);
    Alarm.Set(FMath::Fmod(T, 1.3f) < 0.75f ? 1.f : 0.05f);
    const auto Passed = [Was, this](float Mark) { return Was > Mark && Left <= Mark; };
    if (T > NextBang)
    {
        // it isn't a quiet door
        NextBang = T + 7.f;
        AEnemy::ReportNoise(this, WayOut, 9000.f, this);
        if (Left > 0.f) LockPlay(this, TEXT("SW_L_Alarm"), 1, WayOut + FVector(-60.f, 0.f, 700.f), 0.7f, 1.f, 9000.f);
    }
    NextWave -= Dt;
    if (NextWave <= 0.f && Waves < 5 && WaysIn.Num() && Left > 40.f)
    {
        int32 Alive = 0;
        for (TActorIterator<AAHWarden> It(GetWorld()); It; ++It) Alive += It->IsDead() ? 0 : 1;
        NextWave = 38.f;
        if (Alive < 5)
        {
            ++Waves;
            for (int32 i = 0; i < 2; ++i)
            {
                FActorSpawnParameters P;
                P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
                AAHWarden* New = GetWorld()->SpawnActor<AAHWarden>(AAHWarden::StaticClass(), WaysIn[(Waves + i) % WaysIn.Num()] + FVector(90.f * i, 0.f, 100.f), FRotator::ZeroRotator, P);
                if (New) New->Told(You ? You->GetActorLocation() : WayOut);
            }
        }
    }
    if (Passed(165.f)) Say(TEXT("Something's coming up in the goods lift"), 5.f);
    if (Passed(150.f))
    {
        bCargo = true;
        LockPlay(this, TEXT("SW_L_Hoist"), 1, Cargo, 1.f, 1.f, 9000.f);
    }
    if (Passed(180.f)) Tannoy(TEXT("SW_L_Say_Three"), TEXT("\"Three minutes.\""), 3.f);
    if (Passed(120.f)) Tannoy(TEXT("SW_L_Say_Two"), TEXT("\"Two minutes.\""), 3.f);
    if (Passed(80.f))
    {
        for (TActorIterator<AAHVisitor> It(GetWorld()); It; ++It) It->LetYourselfIn();
    }
    if (Passed(60.f)) Tannoy(TEXT("SW_L_Say_One"), TEXT("\"One minute. Mind the gap.\""), 4.f);
    if (Passed(0.f))
    {
        Tannoy(TEXT("SW_L_Say_Done"), TEXT("\"The lock is open. Goodbye.\""), 6.f);
        LockPlay(this, TEXT("SW_A_Slam"), 2, WayOut, 1.f, 0.6f, 9000.f);
    }
    if (You && You->GetActorLocation().X > WayOut.X + 620.f) WalkOut();
}

void AAHLockdown::Finish(const TArray<FString>& Lines)
{
    if (bOver) return;
    bOver = true;
    Ending = Lines;
    EndLine = 0;
    NextLine = LockNow(this) + 2.8f;
}

void AAHLockdown::WalkOut()
{
    if (bOver) return;
    bWentOut = true;
    TArray<FString> L = { TEXT("It's morning. You'd forgotten it had a smell"), TEXT("There are houses. There's washing on a line. It's been there a while") };
    const UAHStory* Story = UAHStory::Get(this);
    if (Story && Story->Arms > 0) L.Add(FString::Printf(TEXT("You've left %d of your arms down there. Something's still wearing them"), Story->Arms));
    L.Add(TEXT("Nothing's singing"));
    L.Add(TEXT("The door's still open behind you. You can hear them coming up"));
    L.Add(TEXT("Everything else out here has heard them too"));
    if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0); PC && PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, 2.6f, FLinearColor(1.f, 0.96f, 0.88f), false, true);
    Finish(L);
}

void AAHLockdown::HoldShut()
{
    if (bOver) return;
    for (TActorIterator<AAHBigDoor> It(GetWorld()); It; ++It) It->Shut();
    TArray<FString> L = { TEXT("You put your back against it, and push"), TEXT("It takes both arms. They come off. They grow. It takes those"), TEXT("It shuts") };
    L.Add(TEXT("Nobody out. Nobody in"));
    L.Add(TEXT("There's daylight along the bottom of it, for a while"));
    L.Add(TEXT("\"Good morning, 0417,\" says somebody. \"Back to bed\""));
    if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0); PC && PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, 4.5f, FLinearColor::Black, false, true);
    LockPlay(this, TEXT("SW_A_Slam"), 2, WayOut, 1.f, 0.5f, 9000.f);
    Finish(L);
}

void AAHLockdown::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const float T = LockNow(this);
    AMyFPSPawn* You = LockYou(this);
    if (bOver)
    {
        if (T < NextLine) return;
        if (Ending.IsValidIndex(EndLine))
        {
            if (AMyFPSPawn* Pawn = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(this, 0)))
            {
                if (EndLine == 0) Pawn->BeginScene();
                Pawn->SetEndingLine(Ending[EndLine], bWentOut);
            }
            ++EndLine;
            NextLine = T + 4.6f;
            return;
        }
        // that's the end of it. From the beginning, then: the table, and the lamp
        NextLine = T + 1.e6f;
        if (UAHMemory* Memory = UAHMemory::Get(this)) Memory->Forget();
        if (UAHMissionProgress* Title = UGameplayStatics::GetGameInstance(this)->GetSubsystem<UAHMissionProgress>()) Title->SetTitleShown(false);
        static const TCHAR* const First = TEXT("/Game/Maps/AH_Hospital_F1");
        UGameplayStatics::OpenLevel(this, FPackageName::DoesPackageExist(First) ? FName(First) : FName(*UGameplayStatics::GetCurrentLevelName(this)));
        return;
    }
    if (PowerUp > 0.f && PowerUp < 1.f)
    {
        // they come up slowly, and catch
        PowerUp = FMath::Min(1.f, PowerUp + DeltaTime / 4.f);
        Power.Set(PowerUp * (FMath::PerlinNoise1D(T * 8.f) > 0.18f && PowerUp < 0.95f ? 0.2f : 1.f));
    }
    if (bPower)
    {
        for (TActorIterator<AActor> It(GetWorld()); It; ++It)
        {
            if (It->ActorHasTag(TagSpin)) It->AddActorLocalRotation(FQuat(FVector::XAxisVector, FMath::DegreesToRadians(900.f * PowerUp * DeltaTime)));
        }
    }
    if (Dark > 0.f)
    {
        Dark -= DeltaTime;
        if (Dark <= 0.f)
        {
            Road.Set(1.f);
            for (TActorIterator<AAHBadLights> It(GetWorld()); It; ++It) It->Hold(TEXT("Bad_Road"), false);
            Tannoy(TEXT("SW_L_Say_Light"), TEXT("\"Lights.\""), 2.f);
        }
    }
    if (Rain > 0.f)
    {
        Rain -= DeltaTime;
        if (You && T > NextDrop)
        {
            NextDrop = T + 0.05f;
            const FVector Eye = You->GetPawnViewLocation();
            for (int32 i = 0; i < 4; ++i)
            {
                const FVector At = Eye + FVector(FMath::FRandRange(-420.f, 420.f), FMath::FRandRange(-420.f, 420.f), FMath::FRandRange(60.f, 210.f));
                if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Puff(At, FVector(0.f, 0.f, -620.f), 1.2f, 7.f, 0.42f, 0.22f, FLinearColor(0.55f, 0.62f, 0.66f));
            }
        }
        if (You && T > NextTell)
        {
            NextTell = T + 1.9f;
            LockPlay(this, TEXT("SW_L_Rain"), 2, You->GetPawnViewLocation() + FVector(0.f, 0.f, 180.f), 0.8f, 1.f, 2500.f);
        }
    }
    TickNumbers(T);
    TickCargo(DeltaTime);
    TickSiege(DeltaTime, T);
    if (bPoisoned && You)
    {
        // it's in your arm. It would like the rest
        if (!You->HasArm(true)) bPoisoned = false;
        else UGameplayStatics::ApplyDamage(You, 0.8f * DeltaTime, nullptr, nullptr, UDamageType::StaticClass());
    }

    // the first time you walk into each of them, and the phones
    if (You && T > NextTrip)
    {
        NextTrip = T + 0.5f;
        const FString Room = RoomName(RoomAt(You->GetActorLocation()));
        const FName Been(*(TEXT("Been_") + Room));
        if (!Room.IsEmpty() && !Tags.Contains(Been))
        {
            Tags.Add(Been);
            if (Room == TEXT("turbine")) Say(TEXT("There's something up in the roof. It's looking at where you're standing"), 6.f);
            else if (Room == TEXT("numbers")) Say(TEXT("Listen for the lock's number. If it reads out yours, don't be here"), 6.f);
            else if (Room == TEXT("control")) Say(TEXT("Two keys, one at each end. They'll want turning together"), 6.f);
            else if (Room == TEXT("gallery")) Say(TEXT("They're all looking at the same spot. Don't be in it"), 6.f);
            else if (Room == TEXT("quarantine")) Say(TEXT("Don't let him touch you. Whatever touches him, he keeps"), 6.f);
            else if (Room == TEXT("shaft")) Say(TEXT("Every speaker in the building comes back to him"), 6.f);
            else if (Room == TEXT("lock")) Say(StillWants(), 6.f);
            else if (Room == TEXT("porch")) Say(TEXT("There's somebody at the door"), 5.f);
        }
        if (Room == TEXT("road") || Room == TEXT("exchange") || Room == TEXT("control"))
        {
            // one at a time, and not straight after each other
            bool bBusy = false;
            AAHPhone* Best = nullptr;
            for (TActorIterator<AAHPhone> It(GetWorld()); It; ++It)
            {
                bBusy |= It->IsRinging();
                if (!It->ActorHasTag(TEXT("Rung")) && (!Best || It->Call < Best->Call)) Best = *It;
            }
            if (Best && !bBusy && T > 25.f)
            {
                static const FName NextAt(TEXT("NextRing"));
                if (!Tags.Contains(NextAt) || T > NextWave)
                {
                    Tags.AddUnique(NextAt);
                    if (Left < 0.f)
                    {
                        NextWave = T + 75.f;
                        Best->Tags.Add(TEXT("Rung"));
                        Best->Ring();
                    }
                }
            }
        }
    }
}

void AAHLockdown::Paper(EAHLockThingKind Which, TArray<FString>& Lines) const
{
    Lines.Reset();
    switch (Which)
    {
    case EAHLockThingKind::Orders:
        Lines = { TEXT("\"STANDING ORDERS. One: nobody out. Two: nobody in.\""), TEXT("\"Three: if it asks nicely, it isn't one of us. Four: see one.\"") };
        break;
    case EAHLockThingKind::TheLock:
        Lines = { TEXT("\"THE LOCK. Power: the switch in the turbine hall. A code: Numbers will read it out. An order: two keys, in Control, turned together.\""), TEXT("\"Four minutes to open. It hears all of it. Board up the doors first: there's timber in Stores.\"") };
        break;
    case EAHLockThingKind::Calls:
        Lines = { TEXT("\"CALLS. If it's you on the line, do what you didn't.\""), TEXT("\"If you don't pick up, it happens anyway.\"") };
        break;
    case EAHLockThingKind::Rota:
        Lines = { TEXT("\"ROTA. Monday: Hale, Ince. Tuesday: Hale, Ince. Wednesday: Hale. Thursday: Hale, and someone. Friday: someone.\""), TEXT("Underneath, in pencil: \"they're quick learners. Never do the same thing to them twice\"") };
        break;
    default: break;
    }
}

void AAHLockdown::Try(const TArray<FString>& Args)
{
    const FString What = Args.Num() ? Args[0].ToLower() : FString(TEXT("who")), Who = Args.Num() > 1 ? Args[1] : FString();
    AMyFPSPawn* You = LockYou(this);
    if (What == TEXT("power")) GivePower();
    else if (What == TEXT("code")) TryCode(Code);
    else if (What == TEXT("order")) GiveOrder();
    else if (What == TEXT("open"))
    {
        bPower = bCode = bOrder = true;
        PowerUp = FMath::Max(PowerUp, 0.9f);
        Begin();
    }
    else if (What == TEXT("left")) Left = FCString::Atof(*Who) + 0.5f;
    else if (What == TEXT("call"))
    {
        for (TActorIterator<AAHPhone> It(GetWorld()); It; ++It) if (It->Call == FCString::Atoi(*Who)) It->Ring();
    }
    else if (What == TEXT("cut"))
    {
        for (TActorIterator<AAHWireBox> It(GetWorld()); It; ++It) if ((Who == TEXT("all") || It->Room == Who) && !It->IsCut()) It->Interact(You);
    }
    else if (What == TEXT("dark")) Throw(EAHDeskKind::Lights);
    else if (What == TEXT("rain")) Throw(EAHDeskKind::Rain);
    else if (What == TEXT("guns")) Throw(EAHDeskKind::Guns);
    else if (What == TEXT("shut") || What == TEXT("drop"))
    {
        for (TActorIterator<AAHShutter> It(GetWorld()); It; ++It)
        {
            if (!Who.IsEmpty() && It->Named != Who) continue;
            if (What == TEXT("drop")) It->Drop();
            else It->Go(!It->IsDown());
        }
    }
    else if (What == TEXT("planks")) Planks = 5;
    else if (What == TEXT("wedge")) ++Wedges;
    else if (What == TEXT("needle")) bPoisoned = true;
    else if (What == TEXT("down"))
    {
        for (TActorIterator<AAHAnnouncer> It(GetWorld()); It; ++It) It->ComeDown();
    }
    else if (What == TEXT("doom"))
    {
        for (TActorIterator<AAHOmen> It(GetWorld()); It; ++It) It->Doom();
    }
    else if (What == TEXT("look"))
    {
        for (TActorIterator<AAHGaze> It(GetWorld()); It; ++It) It->Provoke();
    }
    else if (What == TEXT("visit"))
    {
        for (TActorIterator<AAHVisitor> It(GetWorld()); It; ++It) It->LetYourselfIn();
    }
    else if (What == TEXT("boss")) bCargo = true;
    else if (What == TEXT("wave")) NextWave = 0.f;
    else if (What == TEXT("go")) WalkOut();
    else if (What == TEXT("stay")) HoldShut();
    else if (What == TEXT("arms"))
    {
        if (UAHStory* Story = UAHStory::Get(this)) Story->Arms = FCString::Atoi(*Who);
    }
    else
    {
        const UAHStory* Story = UAHStory::Get(this);
        UE_LOG(LogTemp, Log, TEXT("[lockdown] power %d, code %d (%d%d%d%d), order %d, left %.0f, wires %d, arms torn %d, you're in %s"), bPower, bCode, Code[0], Code[1], Code[2], Code[3], bOrder, Left, WiresLeft(), Story ? Story->Arms : 0, You ? *RoomName(RoomAt(You->GetActorLocation())) : TEXT("nowhere"));
    }
}

// ------------------------------------------------------------------ the way out

AAHBigDoor::AAHBigDoor()
{
    PrimaryActorTick.bCanEverTick = true;
    InteractRange = 330.f;
    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = Root;
    for (int32 i = 0; i < 2; ++i)
    {
        UStaticMeshComponent* L = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Leaf_%d"), i));
        L->SetupAttachment(Root);
        L->SetMobility(EComponentMobility::Movable);
        L->SetCollisionProfileName(TEXT("BlockAll"));
        L->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
        if (i) L->SetRelativeScale3D(FVector(-1.f, 1.f, 1.f));
        L->SetCanEverAffectNavigation(false);
        Leaves.Add(L);
    }
    for (int32 i = 0; i < 4; ++i)
    {
        UStaticMeshComponent* D = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Clock_%d"), i));
        D->SetupAttachment(Root);
        LockShow(D);
        D->SetRelativeLocationAndRotation(FVector(101.f, (i < 2 ? 98.f : 82.f) - 60.f * i, 942.f), FRotator(0.f, 90.f, 0.f));
        D->SetCastShadow(false);
        Clock.Add(D);
    }
    Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
    Glow->SetupAttachment(Root);
    Glow->SetRelativeLocation(FVector(150.f, 0.f, 930.f));
    LockLamp(Glow, 260.f, 900.f, LockRed);
}

void AAHBigDoor::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    for (int32 i = 0; i < 2; ++i)
    {
        LockDress(Leaves[i], TEXT("BigLeaf"));
        Leaves[i]->SetRelativeLocation(FVector(0.f, i ? 410.f : -410.f, 0.f));
    }
    Digits.Reset();
    for (int32 k = 0; k < 10; ++k) Digits.Add(LockMesh(*FString::Printf(TEXT("Digit_%d"), k)));
    Show(0, 4, 0, 0);
}

void AAHBigDoor::Show(int32 A, int32 B, int32 C, int32 D)
{
    const int32 New[4] = { A, B, C, D };
    for (int32 i = 0; i < 4; ++i)
    {
        if (Shown[i] == New[i] || !Digits.IsValidIndex(New[i]) || !Digits[New[i]]) continue;
        Shown[i] = New[i];
        Clock[i]->SetStaticMesh(Digits[New[i]]);
    }
}

FString AAHBigDoor::GetPrompt(const AMyFPSPawn* User) const
{
    const AAHLockdown* All = AAHLockdown::Get(this);
    if (!All || All->IsOpening()) return FString();
    return All->IsReady() ? FString(TEXT("Open it. Four minutes, and everything will hear")) : All->StillWants();
}

void AAHBigDoor::Interact(AMyFPSPawn* User)
{
    AAHLockdown* All = AAHLockdown::Get(this);
    if (!All || All->IsOpening()) return;
    if (!All->IsReady())
    {
        LockPlay(this, TEXT("SW_Terminal_Deny"), 1, User ? User->GetPawnViewLocation() : GetActorLocation(), 0.8f, 0.6f, 1500.f);
        return;
    }
    LockPlay(this, TEXT("SW_Power_On"), 1, GetActorLocation() + FVector(0.f, 0.f, 200.f), 1.f, 0.8f, 6000.f);
    All->Begin();
}

void AAHBigDoor::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const AAHLockdown* All = AAHLockdown::Get(this);
    if (!All) return;
    const float T = LockNow(this), Left = All->GetLeft();
    if (!All->IsOpening())
    {
        // it's been waiting to be asked
        Glow->SetIntensity(All->IsReady() ? 260.f : 90.f + 40.f * FMath::Sin(T * 2.f));
        return;
    }
    const float Want = bHeld ? 0.f : Left > 60.f ? 26.f * (1.f - (Left - 60.f) / (AAHLockdown::Minutes - 60.f)) : FMath::Lerp(790.f, 26.f, FMath::Pow(Left / 60.f, 0.8f));
    const float Was = Gap;
    Gap = FMath::FInterpConstantTo(Gap, Want, DeltaTime, bHeld ? 260.f : 60.f);
    if (!FMath::IsNearlyEqual(Was, Gap))
    {
        for (int32 i = 0; i < 2; ++i) Leaves[i]->SetRelativeLocation(FVector(0.f, (i ? 1.f : -1.f) * (410.f + Gap * 0.5f), 0.f));
    }
    const int32 S = FMath::CeilToInt(Left);
    Show(0, S / 60, S % 60 / 10, S % 10);
    Glow->SetIntensity(420.f);
    if (T > NextGroan && Left > 0.f)
    {
        NextGroan = T + FMath::FRandRange(1.1f, 1.7f);
        LockPlay(this, TEXT("SW_A_VaultMove"), 3, GetActorLocation() + FVector(0.f, 0.f, 260.f), 1.f, FMath::FRandRange(0.55f, 0.66f), 8000.f);
        if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Puff(GetActorLocation() + FVector(-60.f, FMath::FRandRange(-380.f, 380.f), 880.f), FVector(-20.f, 0.f, -120.f), 10.f, 70.f, 2.2f, 0.35f, FLinearColor(0.4f, 0.36f, 0.3f));
    }
}

// ------------------------------------------------------------------ its four digits

AAHDial::AAHDial()
{
    InteractRange = 190.f;
    Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
    RootComponent = Reach;
    LockReach(Reach, FVector(6.f, 5.f, 11.f));
    Digit = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Digit"));
    Digit->SetupAttachment(Reach);
    LockShow(Digit);
    Digit->SetRelativeScale3D(FVector(0.34f));
    Digit->SetCastShadow(false);
}

void AAHDial::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Show();
}

void AAHDial::Show()
{
    LockDress(Digit, *FString::Printf(TEXT("Digit_%d"), Value));
}

FString AAHDial::GetPrompt(const AMyFPSPawn* User) const
{
    const AAHLockdown* All = AAHLockdown::Get(this);
    return All && All->HasCode() ? FString() : FString(TEXT("Turn it"));
}

void AAHDial::Interact(AMyFPSPawn* User)
{
    AAHLockdown* All = AAHLockdown::Get(this);
    if (!All || All->HasCode()) return;
    Value = (Value + 1) % 10;
    Show();
    LockPlay(this, TEXT("SW_Torch_Click"), 4, GetActorLocation(), 0.7f, 0.8f, 700.f);
    int32 Set[4] = { 0, 0, 0, 0 };
    for (TActorIterator<AAHDial> It(GetWorld()); It; ++It) Set[FMath::Clamp(It->Place, 0, 3)] = It->Value;
    All->TryCode(Set);
}

// ------------------------------------------------------------------ across the road

AAHShutter::AAHShutter()
{
    PrimaryActorTick.bCanEverTick = true;
    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = Root;
    Curtain = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Curtain"));
    Curtain->SetupAttachment(Root);
    Curtain->SetMobility(EComponentMobility::Movable);
    Curtain->SetCollisionProfileName(TEXT("BlockAll"));
    Curtain->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
    Curtain->SetCanEverAffectNavigation(false);
}

void AAHShutter::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    LockDress(Curtain, TEXT("Shutter"));
    Curtain->SetRelativeScale3D(FVector(Width / 696.f, 1.f, 1.f));
    Up = bStartDown ? 0.f : 1.f;
    bWantDown = bStartDown;
    Place();
}

void AAHShutter::BeginPlay()
{
    Super::BeginPlay();
    Settle();
}

void AAHShutter::Place()
{
    Curtain->SetRelativeLocation(FVector(0.f, 0.f, 1.f + 414.f * Up));
}

void AAHShutter::Settle()
{
    Curtain->SetCanEverAffectNavigation(bWantDown);
    FNavigationSystem::UpdateComponentData(*Curtain);
}

void AAHShutter::Go(bool bDown, bool bFast)
{
    if (bWantDown == bDown) return;
    bWantDown = bDown;
    bFalling = false;
    bHurt = false;
    Speed = bFast ? 0.5f : 0.f;
    NextRattle = BackUp = 0.f;
    Settle();
}

void AAHShutter::Drop()
{
    if (bWantDown && Up <= 0.f) return;
    bWantDown = bFalling = true;
    bHurt = bTrap = false;
    Speed = 0.f;
    Settle();
    LockPlay(this, TEXT("SW_L_Snap"), 1, GetActorLocation() + FVector(0.f, 0.f, 430.f), 1.f, 1.f, 5000.f);
}

void AAHShutter::Crush()
{
    const float Edge = 414.f * Up;
    if (Edge > 178.f) return;
    const auto Under = [this](const AActor* Who, float Deep)
    {
        const FVector P = GetActorTransform().InverseTransformPosition(Who->GetActorLocation());
        return FMath::Abs(P.X) < Deep && FMath::Abs(P.Y) < Width * 0.5f + 20.f && FMath::Abs(P.Z - 100.f) < 200.f;
    };
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
    {
        if (It->IsDead() || !Under(*It, 46.f)) continue;
        // it doesn't stop for anybody else
        FPointDamageEvent Hit(260.f, FHitResult(*It, nullptr, It->GetActorLocation() + FVector(0.f, 0.f, 70.f), FVector::UpVector), -FVector::UpVector, UDamageType::StaticClass());
        It->TakeDamage(260.f, Hit, nullptr, this);
        if (!It->IsDead()) It->KnockDown(3.f, GetActorForwardVector() * (FMath::RandBool() ? 260.f : -260.f));
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, It->GetActorLocation(), 1.f, 3500.f);
    }
    AMyFPSPawn* You = LockYou(this);
    if (!You || !Under(You, 42.f)) return;
    if (bFalling)
    {
        if (bHurt) return;
        bHurt = true;
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, You->GetPawnViewLocation(), 1.f, 3000.f);
        UGameplayStatics::ApplyDamage(You, 500.f, nullptr, this, UDamageType::StaticClass());
        return;
    }
    // there's a strip along the bottom that knows what you are
    bWantDown = false;
    BackUp = 1.6f;
    Settle();
    LockPlay(this, TEXT("SW_Terminal_Deny"), 1, GetActorLocation() + FVector(0.f, 0.f, 200.f), 1.f, 0.6f, 2500.f);
    You->AddBodyPush(GetActorForwardVector() * (GetActorTransform().InverseTransformPosition(You->GetActorLocation()).X > 0. ? 240.f : -240.f));
}

void AAHShutter::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const float Goal = bWantDown ? 0.f : 1.f;
    if (bTrap)
    {
        if (const AMyFPSPawn* You = LockYou(this))
        {
            const FVector P = GetActorTransform().InverseTransformPosition(You->GetActorLocation());
            const bool bUnder = FMath::Abs(P.X) < 58.f && FMath::Abs(P.Y) < Width * 0.5f && FMath::Abs(P.Z) < 250.f;
            if (FMath::Abs(P.X) < 330.f && FMath::Abs(P.Y) < Width && FMath::Abs(P.Z) < 250.f) Near += DeltaTime;
            else Near = 0.f;
            if (bUnder || Near > 2.4f) Drop();
        }
    }
    if (BackUp > 0.f)
    {
        BackUp -= DeltaTime;
        if (BackUp <= 0.f && bFalling)
        {
            bFalling = false;
            Go(false);
        }
    }
    if (FMath::IsNearlyEqual(Up, Goal)) return;
    if (bFalling)
    {
        Speed += 980.f / 414.f * DeltaTime;
        Up = FMath::Max(0.f, Up - Speed * DeltaTime);
    }
    else Up = FMath::FInterpConstantTo(Up, Goal, DeltaTime, Speed > 0.f ? Speed : 0.26f);
    Place();
    if (bWantDown) Crush();
    const float T = LockNow(this);
    if (!bFalling && T > NextRattle)
    {
        NextRattle = T + 0.95f;
        LockPlay(this, TEXT("SW_L_Shutter"), 2, GetActorLocation() + FVector(0.f, 0.f, 120.f + 280.f * Up), 0.9f, FMath::FRandRange(0.96f, 1.04f), 4500.f);
        AEnemy::ReportNoise(this, GetActorLocation(), 1800.f, this);
    }
    if (FMath::IsNearlyEqual(Up, Goal))
    {
        LockPlay(this, TEXT("SW_A_Slam"), 2, GetActorLocation(), bWantDown ? 1.f : 0.5f, bWantDown ? 1.15f : 1.5f, 6000.f);
        if (bWantDown) AEnemy::ReportNoise(this, GetActorLocation(), 3200.f, this);
        if (bFalling)
        {
            if (AMyFPSPawn* You = LockYou(this); You && FVector::Dist(You->GetActorLocation(), GetActorLocation()) < 1200.) You->AddViewKick(6.f);
            BackUp = 5.f;
        }
    }
}

// ------------------------------------------------------------------ Control's desk

AAHDeskSwitch::AAHDeskSwitch()
{
    PrimaryActorTick.bCanEverTick = true;
    InteractRange = 200.f;
    Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
    RootComponent = Reach;
    LockReach(Reach, FVector(13.f, 13.f, 13.f));
    Stick = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Stick"));
    Stick->SetupAttachment(Reach);
    LockShow(Stick);
    Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp"));
    Lamp->SetupAttachment(Reach);
    Lamp->SetRelativeLocation(FVector(0.f, 0.f, 24.f));
    LockLamp(Lamp, 3.f, 70.f, LockGreen);
}

void AAHDeskSwitch::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    LockDress(Stick, TEXT("LeverHead"));
}

bool AAHDeskSwitch::IsOn() const
{
    const AAHLockdown* All = AAHLockdown::Get(this);
    switch (What)
    {
    case EAHDeskKind::Shutter: return Shutter && Shutter->IsDown();
    case EAHDeskKind::Lights: return All && All->IsDark();
    case EAHDeskKind::Rain: return All && All->IsRaining();
    default: return All && All->AreGunsOn();
    }
}

FString AAHDeskSwitch::GetPrompt(const AMyFPSPawn* User) const
{
    const bool bOn = IsOn();
    switch (What)
    {
    case EAHDeskKind::Shutter: return (bOn ? TEXT("Shutter up: ") : TEXT("Shutter down: ")) + Named;
    case EAHDeskKind::Lights: return bOn ? TEXT("They'll be back on in a minute") : TEXT("Lights out, on the road. They can't see in the dark either");
    case EAHDeskKind::Rain: return bOn ? TEXT("It's raining") : TEXT("Sprinklers. Nobody could hear you through that");
    default: return bOn ? TEXT("Guns off, at the lock") : TEXT("Guns on, at the lock");
    }
}

void AAHDeskSwitch::Interact(AMyFPSPawn* User)
{
    LockPlay(this, TEXT("SW_A_Lever"), 2, GetActorLocation(), 0.7f, 1.4f, 900.f);
    if (What == EAHDeskKind::Shutter)
    {
        if (Shutter) Shutter->Go(!Shutter->IsDown());
    }
    else if (AAHLockdown* All = AAHLockdown::Get(this)) All->Throw(What);
}

void AAHDeskSwitch::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const bool bOn = IsOn();
    Lean = FMath::FInterpTo(Lean, bOn ? 34.f : -34.f, DeltaTime, 14.f);
    Stick->SetRelativeRotation(FRotator(Lean, 0.f, 0.f));
    Lamp->SetLightColor(bOn ? LockRed : LockGreen);
}

// ------------------------------------------------------------------ an order

AAHOrderKey::AAHOrderKey()
{
    PrimaryActorTick.bCanEverTick = true;
    InteractRange = 190.f;
    Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
    RootComponent = Reach;
    LockReach(Reach, FVector(14.f, 7.f, 22.f));
    Key = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Key"));
    Key->SetupAttachment(Reach);
    LockShow(Key);
    Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp"));
    Lamp->SetupAttachment(Reach);
    Lamp->SetRelativeLocation(FVector(0.f, -16.f, 20.f));
    LockLamp(Lamp, 14.f, 200.f, LockRed);
}

void AAHOrderKey::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    LockDress(Key, TEXT("Key"));
}

FString AAHOrderKey::GetPrompt(const AMyFPSPawn* User) const
{
    const AAHLockdown* All = AAHLockdown::Get(this);
    if (!All || All->HasOrder()) return FString();
    if (bWedged) return bHand ? TEXT("Your hand's got it") : TEXT("It's wedged");
    if (Turned <= 0.f) return Tries ? TEXT("Turn the key. It springs back") : TEXT("Turn the key");
    if (All->Wedges > 0) return TEXT("Wedge it");
    return User && User->HasArm(true) ? TEXT("Leave your hand on it") : TEXT("It won't stay");
}

void AAHOrderKey::Interact(AMyFPSPawn* User)
{
    AAHLockdown* All = AAHLockdown::Get(this);
    if (!All || All->HasOrder() || bWedged || !User) return;
    if (Turned <= 0.f)
    {
        Turned = 2.2f;
        ++Tries;
        LockPlay(this, TEXT("SW_A_Lever"), 2, GetActorLocation(), 0.6f, 1.6f, 900.f);
    }
    else if (All->Wedges > 0)
    {
        --All->Wedges;
        bWedged = true;
        LockPlay(this, TEXT("SW_L_Hammer"), 3, GetActorLocation(), 0.7f, 1.3f, 1200.f);
    }
    else if (User->HasArm(true) && User->LoseArm(-GetActorRightVector() * 40.f + FVector(0.f, 0.f, 20.f), User))
    {
        // it's still got hold of the key
        bWedged = bHand = true;
        All->Say(TEXT("Your hand's still turning it. You'll grow another"), 5.f);
    }
    bool bBoth = true;
    int32 N = 0;
    for (TActorIterator<AAHOrderKey> It(GetWorld()); It; ++It, ++N) bBoth &= It->IsTurned();
    if (bBoth && N > 1) All->GiveOrder();
}

void AAHOrderKey::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const AAHLockdown* All = AAHLockdown::Get(this);
    const bool bDone = All && All->HasOrder();
    if (Turned > 0.f && !bWedged && !bDone)
    {
        Turned -= DeltaTime;
        if (Turned <= 0.f) LockPlay(this, TEXT("SW_Torch_Click"), 4, GetActorLocation(), 1.f, 0.6f, 900.f);
    }
    Angle = FMath::FInterpTo(Angle, IsTurned() || bDone ? 90.f : 0.f, DeltaTime, 16.f);
    Key->SetRelativeRotation(FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Angle)));
    Lamp->SetLightColor(bDone ? LockGreen : IsTurned() ? LockAmber : LockRed);
}

// ------------------------------------------------------------------ power

AAHPowerSwitch::AAHPowerSwitch()
{
    PrimaryActorTick.bCanEverTick = true;
    InteractRange = 210.f;
    Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
    RootComponent = Reach;
    LockReach(Reach, FVector(36.f, 12.f, 40.f));
    Blades = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Blades"));
    Blades->SetupAttachment(Reach);
    LockShow(Blades);
    Arc = CreateDefaultSubobject<UPointLightComponent>(TEXT("Arc"));
    Arc->SetupAttachment(Reach);
    Arc->SetRelativeLocation(FVector(0.f, -30.f, 40.f));
    LockLamp(Arc, 0.f, 1100.f, FLinearColor(0.45f, 0.62f, 1.f));
}

void AAHPowerSwitch::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    LockDress(Blades, TEXT("BladeSwitch"));
    Blades->SetRelativeRotation(FQuat(FVector::XAxisVector, FMath::DegreesToRadians(100.f)));
}

bool AAHPowerSwitch::IsSpitting() const { return !bOn && FMath::Fmod(Clock, 3.5f) < 1.25f; }

FString AAHPowerSwitch::GetPrompt(const AMyFPSPawn* User) const
{
    return bOn ? FString() : IsSpitting() ? FString(TEXT("Throw it. It's spitting")) : FString(TEXT("Throw it"));
}

void AAHPowerSwitch::Interact(AMyFPSPawn* User)
{
    AAHLockdown* All = AAHLockdown::Get(this);
    if (bOn || !User || !All) return;
    if (IsSpitting())
    {
        LockPlay(this, TEXT("SW_L_Zap"), 2, GetActorLocation(), 1.f, 0.8f, 5000.f);
        User->AddBodyPush(-GetActorRightVector() * 620.f);
        User->AddViewKick(12.f);
        if (UBodycamLensComponent* Lens = User->GetBodycamLens()) Lens->ForceGlitch(1.f);
        if (User->HasArm(true))
        {
            User->LoseArm(-GetActorRightVector() * 420.f + FVector(0.f, 0.f, 190.f), User);
            UGameplayStatics::ApplyDamage(User, 38.f, nullptr, nullptr, UDamageType::StaticClass());
            All->Say(TEXT("It spits, and then it's quiet. Count"), 5.f);
        }
        else UGameplayStatics::ApplyDamage(User, 200.f, nullptr, nullptr, UDamageType::StaticClass());
        return;
    }
    bOn = true;
    LockPlay(this, TEXT("SW_A_Slam"), 2, GetActorLocation(), 0.8f, 1.7f, 5000.f);
    LockPlay(this, TEXT("SW_L_Turbine"), 1, GetActorLocation() + FVector(-900.f, 0.f, 0.f), 1.f, 1.f, 7000.f);
    AEnemy::ReportNoise(this, GetActorLocation(), 5000.f, User);
    All->GivePower();
}

void AAHPowerSwitch::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Clock += DeltaTime;
    Thrown = FMath::FInterpTo(Thrown, bOn ? 1.f : 0.f, DeltaTime, 12.f);
    Blades->SetRelativeRotation(FQuat(FVector::XAxisVector, FMath::DegreesToRadians(100.f * (1.f - Thrown))));
    const bool bNow = IsSpitting();
    Arc->SetIntensity(bNow && FMath::FRand() < 0.6f ? FMath::FRandRange(300.f, 2600.f) : 0.f);
    if (bNow && Clock > NextSpark)
    {
        NextSpark = Clock + FMath::FRandRange(0.12f, 0.35f);
        if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Sparks(GetActorLocation() + FVector(FMath::FRandRange(-24.f, 24.f), 0.f, 30.f) - GetActorRightVector() * 8.f, -GetActorRightVector(), 7, 260.f);
        LockPlay(this, TEXT("SW_L_Zap"), 2, GetActorLocation(), 0.45f, FMath::FRandRange(1.1f, 1.5f), 1800.f);
    }
}

// ------------------------------------------------------------------ it's for you

AAHPhone::AAHPhone()
{
    PrimaryActorTick.bCanEverTick = true;
    InteractRange = 215.f;
    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
    RootComponent = Body;
    Body->SetMobility(EComponentMobility::Movable);
    Body->SetCollisionProfileName(TEXT("BlockAll"));
    Body->SetCanEverAffectNavigation(false);
    Handset = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Handset"));
    Handset->SetupAttachment(Body);
    Handset->SetMobility(EComponentMobility::Movable);
    Handset->SetCollisionResponseToAllChannels(ECR_Ignore);
    Handset->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Handset->SetRelativeLocation(FVector(0.f, 3.5f, 14.5f));
    Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp"));
    Lamp->SetupAttachment(Body);
    Lamp->SetRelativeLocation(FVector(8.f, -8.f, 13.f));
    LockLamp(Lamp, 0.f, 420.f, LockRed);
}

void AAHPhone::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    LockDress(Body, TEXT("Phone"));
    LockDress(Handset, TEXT("Handset"));
}

namespace AHLockdownLocal
{
    const TCHAR* const CallLines[3][3] = {
        { TEXT("\"Hello?\" It's your voice. \"It's me. Listen. It was the shutter by the armoury.\""), TEXT("\"It'd been waiting for somebody. I walked straight under it.\""), TEXT("\"Stand by it. Let it come down. Then go.\"") },
        { TEXT("\"Don't talk, there isn't time. The light, outside Control.\""), TEXT("\"I stopped underneath it to listen.\""), TEXT("\"Don't stop there. Whatever you hear.\"") },
        { TEXT("\"The big switch.\" You're crying. \"It spits, and then it's quiet, and then it spits.\""), TEXT("\"I didn't count.\""), TEXT("There's a click, and then the tone") } };
    const TCHAR* const CallSounds[3] = { TEXT("SW_L_Call_Shutter"), TEXT("SW_L_Call_Lamp"), TEXT("SW_L_Call_Switch") };
}

void AAHPhone::Ring()
{
    if (Ringing > 0.f || Line >= 0) return;
    Tags.AddUnique(TEXT("Rung"));
    Ringing = 34.f;
    NextRing = 0.f;
    bRung = true;
    Line = -1;
    Arm();
}

void AAHPhone::HasRung()
{
    Tags.AddUnique(TEXT("Rung"));
    bRung = bArmed = bFell = true;
}

/** It's going to happen whether you pick up or not. */
void AAHPhone::Arm()
{
    if (bArmed) return;
    bArmed = true;
    if (AAHShutter* S = Call == 0 ? Cast<AAHShutter>(Doing) : nullptr) S->SetTrap(true);
}

FString AAHPhone::GetPrompt(const AMyFPSPawn* User) const
{
    if (Ringing > 0.f) return TEXT("Answer it");
    return Line >= 0 ? FString() : bRung ? FString(TEXT("Just the tone")) : FString(TEXT("Pick it up"));
}

void AAHPhone::Interact(AMyFPSPawn* User)
{
    if (!User || Line >= 0) return;
    LockPlay(this, TEXT("SW_L_PickUp"), 1, GetActorLocation(), 0.9f, 1.f, 900.f);
    if (Ringing <= 0.f)
    {
        LockPlay(this, TEXT("SW_L_Tone"), 1, GetActorLocation(), 0.6f, 1.f, 700.f);
        return;
    }
    Ringing = 0.f;
    Listener = User;
    Line = 0;
    NextLine = LockNow(this) + 0.9f;
    Handset->SetVisibility(false);
    LockPlay(this, CallSounds[FMath::Clamp(Call, 0, 2)], 1, GetActorLocation() + FVector(0.f, 0.f, 12.f), 1.f, 1.f, 900.f);
}

void AAHPhone::TickLamp(float Dt)
{
    AActor* It = Doing;
    if (Call != 1 || !bArmed || bFell || !It) return;
    AMyFPSPawn* You = LockYou(this);
    const FVector At = It->GetActorLocation();
    if (Falling < 0.f)
    {
        const bool bUnder = You && FVector::Dist2D(You->GetActorLocation(), At) < 135.f && You->GetPlanarSpeed() < 130.f;
        Under = bUnder ? Under + Dt : 0.f;
        if (Under > 0.15f && Under - Dt <= 0.15f) LockPlay(this, TEXT("SW_L_Creak"), 1, At - FVector(0.f, 0.f, 140.f), 1.f, 1.f, 2500.f);
        if (Under > 1.05f)
        {
            Falling = 0.f;
            FallFrom = static_cast<float>(At.Z);
            LockPlay(this, TEXT("SW_L_Snap"), 1, At, 1.f, 1.2f, 4000.f);
        }
        return;
    }
    Falling += Dt;
    // the lamp's 150 cm down its rods
    const float Z = FMath::Max(168.f, FallFrom - 490.f * Falling * Falling);
    It->SetActorLocation(FVector(At.X, At.Y, Z));
    if (Z > 168.5f) return;
    bFell = true;
    It->AddActorLocalRotation(FRotator(0.f, 14.f, 0.f));
    LockPlay(this, TEXT("SW_L_Fall"), 2, FVector(At.X, At.Y, 20.f), 1.f, 1.3f, 6000.f);
    AEnemy::ReportNoise(this, FVector(At.X, At.Y, 20.f), 4200.f, this);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Sparks(FVector(At.X, At.Y, 30.f), FVector::UpVector, 26, 420.f);
    // and whatever was lit by it isn't
    for (TActorIterator<AActor> L(GetWorld()); L; ++L)
    {
        if (FVector::Dist2D(L->GetActorLocation(), At) > 60.f) continue;
        TInlineComponentArray<ULightComponent*> Lights(*L);
        for (ULightComponent* One : Lights) One->SetVisibility(false);
    }
    if (You && FVector::Dist2D(You->GetActorLocation(), At) < 150.f) UGameplayStatics::ApplyDamage(You, 240.f, nullptr, this, UDamageType::StaticClass());
}

void AAHPhone::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const float T = LockNow(this);
    TickLamp(DeltaTime);
    if (Ringing > 0.f)
    {
        Ringing -= DeltaTime;
        const float Beat = FMath::Fmod(T, 3.f);
        const bool bOn = Beat < 0.45f || (Beat > 0.7f && Beat < 1.15f);
        Lamp->SetIntensity(bOn ? 60.f : 6.f);
        Handset->SetRelativeRotation(FRotator(bOn ? 1.6f * FMath::Sin(T * 90.f) : 0.f, 0.f, 0.f));
        if (T > NextRing)
        {
            NextRing = T - Beat + 3.f;
            LockPlay(this, TEXT("SW_L_Ring"), 1, GetActorLocation(), 1.f, 1.f, 3600.f);
        }
        if (Ringing <= 0.f)
        {
            if (AAHLockdown* All = AAHLockdown::Get(this)) All->Say(TEXT("It's stopped. It'll happen anyway"), 5.f);
        }
        return;
    }
    Lamp->SetIntensity(Line >= 0 ? 20.f : 0.f);
    if (Line < 0 || T < NextLine) return;
    AMyFPSPawn* User = Listener.Get();
    if (User && !User->IsDead() && Line < 3 && FVector::Dist(User->GetActorLocation(), GetActorLocation()) < 420.)
    {
        User->Hear(CallLines[FMath::Clamp(Call, 0, 2)][Line], 4.4f);
        NextLine = T + 4.2f;
        ++Line;
        return;
    }
    Line = -1;
    Handset->SetVisibility(true);
    LockPlay(this, TEXT("SW_L_PickUp"), 1, GetActorLocation(), 0.8f, 0.85f, 900.f);
}

// ------------------------------------------------------------------ his ears

AAHWireBox::AAHWireBox()
{
    InteractRange = 200.f;
    Box = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Box"));
    RootComponent = Box;
    Box->SetMobility(EComponentMobility::Movable);
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp"));
    Lamp->SetupAttachment(Box);
    Lamp->SetRelativeLocation(FVector(0.f, -22.f, 150.f));
    LockLamp(Lamp, 22.f, 260.f, LockAmber);
}

void AAHWireBox::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    LockDress(Box, TEXT("WireBox"));
}

FString AAHWireBox::GetPrompt(const AMyFPSPawn* User) const { return bCut ? FString() : FString(TEXT("Pull the wire out. He won't hear you in here")); }

void AAHWireBox::WasCut()
{
    bCut = true;
    Lamp->SetVisibility(false);
}

void AAHWireBox::Interact(AMyFPSPawn* User)
{
    if (bCut) return;
    bCut = true;
    Lamp->SetVisibility(false);
    const FVector At = GetActorLocation() + FVector(0.f, 0.f, 140.f);
    LockPlay(this, TEXT("SW_L_Snap"), 1, At, 0.9f, 1.5f, 1800.f);
    LockPlay(this, TEXT("SW_L_Zap"), 2, At, 0.5f, 1.3f, 1500.f);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Sparks(At - GetActorRightVector() * 14.f, -GetActorRightVector(), 14, 260.f);
    if (User) User->AddArmKick(FVector(-24.f, 0.f, 10.f), FVector(10.f, 0.f, 0.f));
    if (AAHLockdown* All = AAHLockdown::Get(this)) All->CutWire(Room);
}

// ------------------------------------------------------------------ something in the doorways

AAHBarricade::AAHBarricade()
{
    PrimaryActorTick.bCanEverTick = true;
    InteractRange = 230.f;
    Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
    RootComponent = Reach;
    // round the edge of it: the door itself still wants opening
    LockReach(Reach, FVector(118.f, 5.f, 12.f));
    Wood = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wood"));
    Wood->SetupAttachment(Reach);
    Wood->SetMobility(EComponentMobility::Movable);
    Wood->SetCollisionResponseToAllChannels(ECR_Ignore);
    Wood->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Wood->SetCanEverAffectNavigation(false);
    Block = CreateDefaultSubobject<UBoxComponent>(TEXT("Block"));
    Block->SetupAttachment(Reach);
    Block->SetBoxExtent(FVector(112.f, 8.f, 115.f));
    Block->SetCollisionProfileName(TEXT("InvisibleWall"));
    Block->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Block->SetCanEverAffectNavigation(false);
}

void AAHBarricade::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    // the thing you aim at is the lintel, up at 238; the planks hang below it
    Wood->SetRelativeLocation(FVector(0.f, 0.f, -238.f));
    Block->SetRelativeLocation(FVector(0.f, -6.f, -123.f));
}

void AAHBarricade::Show()
{
    Wood->SetVisibility(Up > 0);
    Wood->SetCollisionEnabled(Up > 0 ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
    Block->SetCollisionEnabled(Up > 0 ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    if (Up > 0) LockDress(Wood, *FString::Printf(TEXT("Planks_%d"), FMath::Clamp(Up, 1, 5)));
}

FString AAHBarricade::GetPrompt(const AMyFPSPawn* User) const
{
    const AAHLockdown* All = AAHLockdown::Get(this);
    if (!All) return FString();
    if (All->Planks > 0 && Up < 5) return FString::Printf(TEXT("Nail a plank across. %d left"), All->Planks);
    return Up > 0 ? FString(TEXT("Pull one off")) : FString(TEXT("It'd take planks. There's timber in Stores"));
}

void AAHBarricade::Interact(AMyFPSPawn* User)
{
    AAHLockdown* All = AAHLockdown::Get(this);
    if (!All || !User) return;
    const FVector At = GetActorLocation() - FVector(0.f, 0.f, 90.f);
    if (All->Planks > 0 && Up < 5)
    {
        --All->Planks;
        ++Up;
        LockPlay(this, TEXT("SW_L_Hammer"), 3, At, 1.f, FMath::FRandRange(0.92f, 1.08f), 3200.f);
        AEnemy::ReportNoise(this, At, 1500.f, User);
        User->AddArmKick(FVector(26.f, 0.f, -20.f), FVector(-12.f, 0.f, 0.f));
    }
    else if (Up > 0)
    {
        --Up;
        ++All->Planks;
        LockPlay(this, TEXT("SW_L_Plank"), 2, At, 0.8f, 1.2f, 1800.f);
    }
    Show();
}

void AAHBarricade::Lose(AActor* By)
{
    if (Up <= 0) return;
    --Up;
    const FVector At = GetActorLocation() - FVector(0.f, 0.f, 60.f + 28.f * Up);
    LockPlay(this, TEXT("SW_L_Plank"), 2, At, 1.f, FMath::FRandRange(0.85f, 1.f), 4500.f);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        for (int32 i = 0; i < 5; ++i) Fx->Puff(At + FVector(FMath::FRandRange(-60.f, 60.f), 0.f, 0.f), -GetActorRightVector() * 120.f, 4.f, 34.f, 0.8f, 0.4f, FLinearColor(0.42f, 0.32f, 0.2f));
    }
    Show();
}

void AAHBarricade::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Shake = FMath::Max(0.f, Shake - DeltaTime);
    if (Up <= 0) return;
    Wood->SetRelativeRotation(FRotator(0.f, 0.f, Shake > 0.f ? 1.3f * FMath::Sin(Shake * 70.f) : 0.f));
    const float T = LockNow(this);
    if (T < NextShove) return;
    NextShove = T + 0.5f;
    const FVector Middle = GetActorLocation() - FVector(0.f, 0.f, 130.f);
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
    {
        if (It->IsDead() || It->IsHarmless() || It->GetState() == EAIState::Patrol) continue;
        const bool bHer = It->IsA<AAHBehind>();
        if (FVector::Dist2D(It->GetActorLocation(), Middle) > (bHer ? 330.f : 175.f)) continue;
        Shake = 0.35f;
        Shoved += bHer ? 3.f : 0.5f;
        LockPlay(this, TEXT("SW_A_Thump"), 4, Middle, 1.f, 1.3f, 3500.f);
        if (Shoved >= 2.6f)
        {
            Shoved = 0.f;
            Lose(*It);
        }
        return;
    }
}

AAHTimber::AAHTimber()
{
    InteractRange = 230.f;
    Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
    RootComponent = Reach;
    LockReach(Reach, FVector(150.f, 34.f, 95.f));
}

FString AAHTimber::GetPrompt(const AMyFPSPawn* User) const
{
    const AAHLockdown* All = AAHLockdown::Get(this);
    return !All ? FString() : All->Planks >= 5 ? FString(TEXT("That's all you can carry")) : FString::Printf(TEXT("Take a plank. You've %d"), All->Planks);
}

void AAHTimber::Interact(AMyFPSPawn* User)
{
    AAHLockdown* All = AAHLockdown::Get(this);
    if (!All || All->Planks >= 5) return;
    ++All->Planks;
    LockPlay(this, TEXT("SW_L_Plank"), 2, User ? User->GetPawnViewLocation() - FVector(0.f, 0.f, 50.f) : GetActorLocation(), 0.6f, 1.3f, 900.f);
}

// ------------------------------------------------------------------ the guns

AAHSentry::AAHSentry()
{
    PrimaryActorTick.bCanEverTick = true;
    Legs = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Legs"));
    RootComponent = Legs;
    Legs->SetMobility(EComponentMobility::Movable);
    Legs->SetCollisionProfileName(TEXT("BlockAll"));
    Gun = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Gun"));
    Gun->SetupAttachment(Legs);
    LockShow(Gun);
    Gun->SetRelativeLocation(FVector(0.f, 0.f, 103.f));
    Gun->SetUsingAbsoluteRotation(true);
    Flash = CreateDefaultSubobject<UPointLightComponent>(TEXT("Flash"));
    Flash->SetupAttachment(Legs);
    Flash->SetRelativeLocation(FVector(0.f, 0.f, 140.f));
    LockLamp(Flash, 0.f, 1300.f, FLinearColor(1.f, 0.72f, 0.34f));
}

void AAHSentry::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    LockDress(Legs, TEXT("SentryBase"));
    LockDress(Gun, TEXT("SentryGun"));
    Yaw = static_cast<float>(GetActorRotation().Yaw);
    Gun->SetWorldRotation(FRotator(0.f, Yaw, 0.f).Quaternion() * FQuat(FVector::UpVector, HALF_PI));
}

void AAHSentry::Fire(AEnemy* At)
{
    const FVector From = GetActorLocation() + FVector(0.f, 0.f, 126.f), Dir = (FRotator(Pitch, Yaw, 0.f).Vector() + FMath::VRand() * 0.022f).GetSafeNormal(), Muzzle = From + Dir * 88.f;
    --Rounds;
    Flash->SetIntensity(5200.f);
    LockPlay(this, TEXT("SW_L_Sentry"), 3, Muzzle, 1.f, FMath::FRandRange(0.96f, 1.04f), 9000.f);
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(SentryShot), true, this);
    AEnemy::SeePastCapsules(GetWorld(), Params);
    const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Muzzle, Muzzle + Dir * Range * 1.3f, ECC_Visibility, Params);
    UAHFxComponent* Fx = AHLimbs::Fx(this);
    if (Fx) Fx->Puff(Muzzle, Dir * 90.f + FVector(0.f, 0.f, 30.f), 3.f, 22.f, 0.5f, 0.25f, FLinearColor(0.5f, 0.5f, 0.5f));
    // you're not a visibility channel, but you can still stand in the way
    AMyFPSPawn* You = LockYou(this);
    const FVector End = bHit ? FVector(Hit.ImpactPoint) : Muzzle + Dir * Range;
    if (You && FMath::PointDistToSegment(You->GetActorLocation() + FVector(0.f, 0.f, 20.f), Muzzle, End) < 34.f)
    {
        UGameplayStatics::ApplyDamage(You, 11.f, nullptr, this, UDamageType::StaticClass());
        return;
    }
    if (!bHit) return;
    if (AEnemy* Who = Cast<AEnemy>(Hit.GetActor()))
    {
        FPointDamageEvent Shot(10.f, Hit, Dir, UDamageType::StaticClass());
        Who->TakeDamage(10.f, Shot, nullptr, this);
    }
    else if (Fx) Fx->Sparks(Hit.ImpactPoint, Hit.ImpactNormal, 5, 240.f);
}

void AAHSentry::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Clock += DeltaTime;
    Flash->SetIntensity(FMath::Max(0.f, Flash->Intensity - 90000.f * DeltaTime));
    const AAHLockdown* All = AAHLockdown::Get(this);
    const bool bOn = All && All->AreGunsOn() && Rounds > 0;
    const FVector Eye = GetActorLocation() + FVector(0.f, 0.f, 126.f);
    const float Rest = static_cast<float>(GetActorRotation().Yaw);
    if (bOn && Clock > NextLook)
    {
        NextLook = Clock + 0.35f;
        AEnemy* Best = nullptr;
        double Near = FMath::Square(static_cast<double>(Range));
        for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
        {
            if (It->IsDead() || It->IsHarmless() || It->IsHidden()) continue;
            const FVector At = It->GetActorLocation();
            const double D = FVector::DistSquared(At, Eye);
            if (D > Near || FMath::Abs(FMath::FindDeltaAngleDegrees(Rest, static_cast<float>((At - Eye).Rotation().Yaw))) > 105.f) continue;
            FHitResult Hit;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(SentryLook), false, this);
            Params.AddIgnoredActor(*It);
            AEnemy::SeePastCapsules(GetWorld(), Params);
            if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, At, ECC_Visibility, Params)) continue;
            Near = D;
            Best = *It;
        }
        if (Best && !Mark.IsValid()) LockPlay(this, TEXT("SW_Terminal_Accept"), 1, Eye, 0.8f, 1.5f, 2500.f);
        Mark = Best;
    }
    AEnemy* It = bOn ? Mark.Get() : nullptr;
    const FRotator To = It ? (It->GetActorLocation() + FVector(0.f, 0.f, 15.f) - Eye).Rotation() : FRotator(bOn ? 0.f : -24.f, Rest + (bOn ? 46.f * FMath::Sin(Clock * 0.7f) : 0.f), 0.f);
    const float Off = FMath::FindDeltaAngleDegrees(Yaw, static_cast<float>(To.Yaw));
    Yaw += FMath::Clamp(Off, -170.f * DeltaTime, 170.f * DeltaTime);
    Pitch = FMath::FInterpTo(Pitch, static_cast<float>(FRotator::NormalizeAxis(To.Pitch)), DeltaTime, 7.f);
    Gun->SetWorldRotation(FRotator(Pitch, Yaw, 0.f).Quaternion() * FQuat(FVector::UpVector, HALF_PI));
    if (It && FMath::Abs(Off) < 5.f && Clock > NextShot)
    {
        if (Burst == 0) AEnemy::ReportNoise(this, Eye, 4500.f, this);
        Fire(It);
        Burst = (Burst + 1) % 7;
        NextShot = Clock + (Burst == 0 ? 0.75f : 0.085f);
        if (Rounds == 0) LockPlay(this, TEXT("SW_Terminal_Deny"), 1, Eye, 1.f, 0.8f, 3000.f);
    }
}

// ------------------------------------------------------------------ small things

AAHLockThing::AAHLockThing()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    InteractRange = 215.f;
    Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
    RootComponent = Reach;
    LockReach(Reach, FVector(14.f, 14.f, 9.f));
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(Reach);
    LockShow(Mesh);
}

void AAHLockThing::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (What == EAHLockThingKind::Wedge) LockDress(Mesh, TEXT("Wedge"));
    else if (What == EAHLockThingKind::Bolt) LockDress(Mesh, TEXT("DoorBolt"));
    else if (What == EAHLockThingKind::Syringe)
    {
        const TCHAR* Path = TEXT("/Game/AnomalyHunter/Hospital/Meshes/SM_AH_Syringe");
        if (FPackageName::DoesPackageExist(Path)) Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *(FString(Path) + TEXT(".SM_AH_Syringe"))));
        Reach->SetBoxExtent(FVector(16.f, 16.f, 9.f));
    }
    else if (What == EAHLockThingKind::HoldShut) Reach->SetBoxExtent(FVector(60.f, 24.f, 90.f));
    else Reach->SetBoxExtent(FVector(20.f, 6.f, 26.f));
}

FString AAHLockThing::GetPrompt(const AMyFPSPawn* User) const
{
    const AAHLockdown* All = AAHLockdown::Get(this);
    switch (What)
    {
    case EAHLockThingKind::Wedge: return TEXT("Take the wedge");
    case EAHLockThingKind::Syringe: return User && User->HasArm(true) ? TEXT("Put it in your left arm. It'll kill whoever has that") : TEXT("You'd want an arm to put it in");
    case EAHLockThingKind::Bolt:
    {
        const AAHDoor* Door = Cast<AAHDoor>(Of);
        return Door && Door->IsLocked() ? TEXT("Draw the bolt") : Door && Door->IsOpen() ? TEXT("Shut it first") : TEXT("Bolt it");
    }
    case EAHLockThingKind::HoldShut: return All && All->IsOpening() && All->GetLeft() < 55.f ? TEXT("Hold it shut. For good") : TEXT("");
    default: return IsActorTickEnabled() ? TEXT("Go on") : TEXT("Read it");
    }
}

void AAHLockThing::Interact(AMyFPSPawn* User)
{
    AAHLockdown* All = AAHLockdown::Get(this);
    if (!All || !User) return;
    switch (What)
    {
    case EAHLockThingKind::Wedge:
        ++All->Wedges;
        LockPlay(this, TEXT("SW_Pickup_Gear"), 2, GetActorLocation(), 0.7f, 1.1f, 700.f);
        All->Say(TEXT("It'd hold a key round"), 4.f);
        Destroy();
        break;
    case EAHLockThingKind::Syringe:
        if (!User->HasArm(true)) break;
        All->bPoisoned = true;
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, User->GetPawnViewLocation() - FVector(0.f, 0.f, 30.f), 0.5f, 600.f);
        User->AddViewKick(3.f);
        All->Say(TEXT("It's in your arm, and it's climbing. Let him have it, quick"), 6.f);
        Destroy();
        break;
    case EAHLockThingKind::Bolt:
        if (AAHDoor* Door = Cast<AAHDoor>(Of); Door && (Door->IsLocked() || !Door->IsOpen()))
        {
            Door->SetLocked(!Door->IsLocked());
            LockPlay(this, TEXT("SW_A_Lever"), 2, GetActorLocation(), 0.7f, 1.7f, 900.f);
        }
        break;
    case EAHLockThingKind::HoldShut:
        if (All->IsOpening() && All->GetLeft() < 55.f) All->HoldShut();
        break;
    default:
        if (!IsActorTickEnabled())
        {
            All->Paper(What, Lines);
            Next = 0;
            User_ = User;
            SetActorTickEnabled(true);
            LockPlay(this, TEXT("SW_A_Paper"), 3, GetActorLocation(), 0.8f, 1.f, 600.f);
        }
        NextLine = 0.f;
        break;
    }
}

void AAHLockThing::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    AMyFPSPawn* User = User_.Get();
    const float T = LockNow(this);
    if (!User || User->IsDead() || !Lines.IsValidIndex(Next) || FVector::Dist(User->GetActorLocation(), GetActorLocation()) > 420.)
    {
        SetActorTickEnabled(false);
        return;
    }
    if (T < NextLine) return;
    User->Hear(Lines[Next], 6.5f);
    NextLine = T + 6.f;
    ++Next;
}

// ------------------------------------------------------------------ a nice day

AAHGarden::AAHGarden()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Sun = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Sun"));
    Sun->SetupAttachment(RootComponent);
    Sun->SetUsingAbsoluteLocation(true);
    LockShow(Sun);
    Sun->SetCastShadow(false);
    Shine = CreateDefaultSubobject<USpotLightComponent>(TEXT("Shine"));
    Shine->SetupAttachment(RootComponent);
    Shine->SetUsingAbsoluteLocation(true);
    Shine->SetUsingAbsoluteRotation(true);
    Shine->SetIntensityUnits(ELightUnits::Lumens);
    Shine->SetIntensity(62000.f);
    Shine->SetUseTemperature(true);
    Shine->SetTemperature(3100.f);
    Shine->SetAttenuationRadius(3200.f);
    Shine->SetOuterConeAngle(70.f);
    Shine->SetInnerConeAngle(30.f);
    Shine->SetSourceRadius(34.f);
    Man = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Man"));
    Man->SetupAttachment(RootComponent);
    Man->SetUsingAbsoluteLocation(true);
    Man->SetUsingAbsoluteRotation(true);
    LockShow(Man);
    Man->SetCastShadow(false);
}

void AAHGarden::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    LockDress(Sun, TEXT("Sun"));
    Men.Reset();
    for (int32 k = 0; k < 4; ++k) Men.Add(LockMesh(*FString::Printf(TEXT("Man_%d"), k)));
    Place();
}

void AAHGarden::BeginPlay()
{
    Super::BeginPlay();
    NextBird = 2.f;
    NextLoop = 26.f;
}

void AAHGarden::Place()
{
    if (Rail.Num() > 1)
    {
        const float At = FMath::Clamp(Along, 0.f, 1.f) * (Rail.Num() - 1);
        const int32 i = FMath::Min(FMath::FloorToInt(At), Rail.Num() - 2);
        const FVector P = FMath::Lerp(Rail[i], Rail[i + 1], At - i);
        Sun->SetWorldLocation(P);
        Shine->SetWorldLocation(P - FVector(0.f, 0.f, 100.f));
        const FVector Mid = (Rail[0] + Rail.Last()) * 0.5 - FVector(0.f, 250.f, 800.f);
        Shine->SetWorldRotation((Mid - P).Rotation());
    }
    if (Men.IsValidIndex(Step) && ManAt.IsValidIndex(Step))
    {
        Man->SetStaticMesh(Men[Step]);
        Man->SetWorldLocationAndRotation(ManAt[Step], FRotator(0.f, ManYaw, 0.f));
    }
}

void AAHGarden::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Clock += DeltaTime;
    AMyFPSPawn* You = LockYou(this);
    if (!You || Rail.Num() < 2 || FVector::Dist(You->GetActorLocation(), Rail[0]) > 4200.) return;

    // over it goes. At the far end it clicks, and runs back in the dark
    if (!bBack)
    {
        Along += DeltaTime / Day;
        if (Along >= 1.f)
        {
            bBack = true;
            LockPlay(this, TEXT("SW_Torch_Click"), 4, Rail.Last(), 1.f, 0.45f, 4000.f);
        }
    }
    else
    {
        Along -= DeltaTime / 7.f;
        if (Clock > NextSqueak)
        {
            NextSqueak = Clock + 0.9f;
            LockPlay(this, TEXT("SW_L_Squeak"), 2, Sun->GetComponentLocation(), 0.8f, 1.f, 3500.f);
        }
        if (Along <= 0.f)
        {
            Along = 0.f;
            bBack = false;
            LockPlay(this, TEXT("SW_Torch_Click"), 4, Rail[0], 1.f, 0.6f, 4000.f);
        }
    }
    Shine->SetIntensity(FMath::FInterpTo(Shine->Intensity, bBack ? 0.f : 62000.f, DeltaTime, 7.f));

    // six birds, in the same order, and the bit where it joins
    if (Clock > NextLoop)
    {
        NextLoop = Clock + 27.f;
        NextBird = Clock + 1.2f;
        Bird = 0;
        LockPlay(this, TEXT("SW_L_TapeJoin"), 1, Tape, 0.8f, 1.f, 2200.f);
    }
    if (Clock > NextBird && Bird < 9 && Boxes.Num())
    {
        static const float Gaps[9] = { 2.1f, 3.4f, 1.2f, 4.1f, 2.6f, 1.9f, 3.8f, 1.5f, 2.2f };
        const FString Name = FString::Printf(TEXT("SW_L_Bird_%02d"), Bird % 5 + 1);
        AHRealism::PlayAt(this, AHRealism::GeneratedSound(Name), Boxes[Bird % Boxes.Num()], 0.75f, 1.f, 3200.f);
        NextBird = Clock + Gaps[Bird];
        ++Bird;
    }

    // whoever that is on the sky
    if (!Man->IsVisible() || !Men.IsValidIndex(Step)) return;
    const FVector Eye = You->GetPawnViewLocation(), At = Man->GetComponentLocation() + FVector(0.f, 0.f, 60.f);
    const bool bNow = FVector::DotProduct(You->GetViewRotation().Vector(), (At - Eye).GetSafeNormal()) > 0.80f;
    if (bNow)
    {
        bSeen = true;
        Unseen = 0.f;
        return;
    }
    Unseen += DeltaTime;
    if (!bSeen || Unseen < 2.2f) return;
    bSeen = false;
    if (++Step < 4)
    {
        Place();
        if (Step == 3) LockPlay(this, TEXT("SW_L_Brush"), 1, At, 1.f, 1.f, 2500.f);
        return;
    }
    Man->SetVisibility(false);
    You->Suggest(TEXT("He's not on the sky any more"), 5.f);
}
