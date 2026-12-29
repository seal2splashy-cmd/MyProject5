// AHArchive.cpp

#include "AHArchive.h"
#include "AEnemy.h"
#include "AHFxComponent.h"
#include "AI/NavigationSystemBase.h"
#include "AHKept.h"
#include "AHLimbs.h"
#include "AHMemory.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "MyFPSPawn.h"
#include "NavigationSystem.h"
#include "RealismUtils.h"

namespace AHArchiveLocal
{
    const FLinearColor ArchRed(1.f, 0.045f, 0.02f), ArchGreen(0.12f, 1.f, 0.22f), ArchAmber(1.f, 0.42f, 0.05f);
    const TCHAR* const KeptNames[4] = { TEXT("shuck"), TEXT("rawhead"), TEXT("caller"), TEXT("fetch") };
    const int32 KeptNumbers[4] = { 9, 31, 17, 5 };

    template <class T> T* ArchAsset(const TCHAR* Folder, const TCHAR* Name)
    {
        const FString Package = FString(TEXT("/Game/AnomalyHunter/Archive/")) + Folder + Name;
        return FPackageName::DoesPackageExist(Package) ? LoadObject<T>(nullptr, *(Package + TEXT(".") + Name)) : nullptr;
    }
    AMyFPSPawn* ArchYou(const UObject* Context)
    {
        AMyFPSPawn* Player = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(Context, 0));
        return Player && !Player->IsDead() ? Player : nullptr;
    }
    float ArchNow(const AActor* Of) { return static_cast<float>(Of->GetWorld()->GetTimeSeconds()); }

    /** Whoever that vault belongs to, or nobody. */
    AEnemy* OwnerOf(const UWorld* World, EAHOwner Who)
    {
        if (Who == EAHOwner::Shuck)
        {
            TActorIterator<AAHShuck> It(World);
            return It ? *It : nullptr;
        }
        for (TActorIterator<AAHKept> It(World); It; ++It)
        {
            if (It->WhoAmI() == Who) return *It;
        }
        return nullptr;
    }
    void SendHome(AEnemy* It)
    {
        if (AAHShuck* Dog = Cast<AAHShuck>(It)) Dog->GoHome();
        else if (AAHKept* Other = Cast<AAHKept>(It)) Other->GoHome();
    }

    // what the cards say. The first is true, the second's somebody's idea of a joke
    const TCHAR* const CardTrue[4][2] = {
        { TEXT("\"VAULT 9. BLACK SHUCK. It has the one eye, and all it sees with it is what's lit.\""), TEXT("\"Put your lamp out and stand still. Leave a lantern where you want it, and it'll go and lie down.\"") },
        { TEXT("\"VAULT 31. RAWHEAD. Made of what was left over. It follows blood, yours or a bucket's.\""), TEXT("\"Never go in to it with a cut on you.\"") },
        { TEXT("\"VAULT 17. THE CALLER. No eyes. It comes to sounds, and it'll give you yours back from somewhere you aren't.\""), TEXT("\"A bell will fetch it.\"") },
        { TEXT("\"VAULT 5. A FETCH. It does what you did, a few seconds after. It isn't chasing you. It just hasn't got there yet.\""), TEXT("\"In at the front, out at the back, and shut the door on it. Don't wait for it, and don't hurt it.\"") } };
    const TCHAR* const CardFalse[4][2] = {
        { TEXT("\"VAULT 9. BLACK SHUCK. It can't bear the light.\""), TEXT("\"Keep your lamp on it and walk towards it. It'll back away.\"") },
        { TEXT("\"VAULT 31. RAWHEAD. Blood turns its stomach.\""), TEXT("\"A little on your hands and it won't come near you.\"") },
        { TEXT("\"VAULT 17. THE CALLER. It can't abide a noise.\""), TEXT("\"Ring something, and keep ringing. It'll stay in its wood.\"") },
        { TEXT("\"VAULT 5. A FETCH. It only moves when you do.\""), TEXT("\"Stand quite still until it goes away.\"") } };
    const TCHAR* const Signed = TEXT("\"M. Harker, Registrar.\" It's signed, in blue");
    const TCHAR* const NotSigned = TEXT("\"The Registrar.\" That's typed. Nobody's signed it");

    FAutoConsoleCommandWithWorldAndArgs CmdArchive(TEXT("ah.Archive"), TEXT("The archive: home <shuck|rawhead|caller|fetch|all> (shut in, now), in <who> (put in, and the lever thrown), bring <who> (to you), up (the Fetch), found (the Borrowed), out (the Hush), lie <who>, who"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (AAHArchive* It = AAHArchive::Get(World)) It->Try(Args);
        }));
}
using namespace AHArchiveLocal;

// ------------------------------------------------------------------ the register

AAHArchive::AAHArchive()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    for (int32 i = 0; i < 4; ++i)
    {
        UPointLightComponent* L = CreateDefaultSubobject<UPointLightComponent>(*FString::Printf(TEXT("Lamp_%d"), i));
        L->SetupAttachment(RootComponent);
        L->SetUsingAbsoluteLocation(true);
        L->SetIntensityUnits(ELightUnits::Lumens);
        L->SetIntensity(9.f);
        L->SetAttenuationRadius(190.f);
        L->SetSourceRadius(2.f);
        L->SetCastShadows(false);
        Lamps.Add(L);
        UStaticMeshComponent* B = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Bulb_%d"), i));
        B->SetupAttachment(RootComponent);
        B->SetUsingAbsoluteLocation(true);
        B->SetUsingAbsoluteScale(true);
        B->SetWorldScale3D(FVector(0.058f));
        B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        B->SetCastShadow(false);
        Bulbs.Add(B);
    }
}

AAHArchive* AAHArchive::Get(const UObject* Context)
{
    const UWorld* World = Context ? Context->GetWorld() : nullptr;
    if (!World) return nullptr;
    TActorIterator<AAHArchive> It(World);
    return It ? *It : nullptr;
}

void AAHArchive::BeginPlay()
{
    Super::BeginPlay();
    Liar = static_cast<EAHOwner>(FMath::RandRange(0, 3));
    UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* Look = ArchAsset<UMaterialInterface>(TEXT("Materials/"), TEXT("MI_AH_a_lampon"));
    for (int32 i = 0; i < 4; ++i)
    {
        if (!BoardLamps.IsValidIndex(i))
        {
            Lamps[i]->SetVisibility(false);
            Bulbs[i]->SetVisibility(false);
            continue;
        }
        Bulbs[i]->SetWorldLocation(BoardLamps[i]);
        Lamps[i]->SetWorldLocation(BoardLamps[i] + FVector(7.f, 0.f, 0.f));
        Bulbs[i]->SetStaticMesh(Ball);
        if (Look) Bulbs[i]->CreateDynamicMaterialInstance(0, Look);
    }
    ShowLamps();
}

void AAHArchive::ShowLamps()
{
    const bool bOn = FMath::Fmod(Blink, 1.4f) < 0.95f;
    for (int32 i = 0; i < 4; ++i)
    {
        const FLinearColor C = Home[i] ? ArchGreen : ArchRed;
        const float Level = Home[i] || bOn ? 1.f : 0.02f;
        Lamps[i]->SetLightColor(C);
        Lamps[i]->SetIntensity(9.f * Level);
        if (UMaterialInstanceDynamic* Look = Cast<UMaterialInstanceDynamic>(Bulbs[i]->GetMaterial(0)))
        {
            Look->SetVectorParameterValue(TEXT("Tint"), C);
            Look->SetScalarParameterValue(TEXT("Glow"), 60.f * Level);
        }
    }
}

int32 AAHArchive::CountHome() const
{
    int32 N = 0;
    for (const bool b : Home) N += b ? 1 : 0;
    return N;
}

AAHVault* AAHArchive::VaultOf(EAHOwner Who) const
{
    for (TActorIterator<AAHVault> It(GetWorld()); It; ++It)
    {
        if (It->Whose == Who) return *It;
    }
    return nullptr;
}

void AAHArchive::Tannoy(const TCHAR* Sound, const FString& Line, float Seconds) const
{
    AMyFPSPawn* You = ArchYou(this);
    if (!You) return;
    double Best = 1.e12;
    FVector At = You->GetPawnViewLocation() + FVector(0.f, 0.f, 200.f);
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(TEXT("Speaker"))) continue;
        const double D = FVector::DistSquared(It->GetActorLocation(), You->GetActorLocation());
        if (D < Best)
        {
            Best = D;
            At = It->GetActorLocation();
        }
    }
    AHRealism::PlayAt(this, AHRealism::RandomVariant(Sound, 1), At, 1.f, 1.f, 7000.f);
    You->Hear(Line, Seconds);
}

void AAHArchive::Shut(EAHOwner Who, bool bIn)
{
    const int32 i = static_cast<int32>(Who);
    if (i > 3 || Home[i] == bIn) return;
    Home[i] = bIn;
    ShowLamps();
    if (!bIn) return;
    const int32 N = CountHome();
    if (N < Wanted) Tannoy(N == 1 ? TEXT("SW_A_Say_Two") : TEXT("SW_A_Say_One"), FString::Printf(TEXT("\"Vault %d: returned. %s still out.\""), KeptNumbers[i], N == 1 ? TEXT("Two") : TEXT("One")), 5.f);
    else if (N == Wanted) Tannoy(TEXT("SW_A_Say_Open"), FString::Printf(TEXT("\"Vault %d: returned. Dispatch is open.\""), KeptNumbers[i]), 6.f);
    else Tannoy(TEXT("SW_A_Say_All"), TEXT("\"All returned. Thank you, Registrar.\""), 6.f);
    UAHMemory::Mark(this);
}

void AAHArchive::Keep(TMap<FName, int32>& Out) const
{
    Out.Add(TEXT("Liar"), static_cast<int32>(Liar));
    for (int32 i = 0; i < 4; ++i) Out.Add(FName(TEXT("Home"), i + 1), Home[i] ? 1 : 0);
}

void AAHArchive::Back(const TMap<FName, int32>& In)
{
    Liar = static_cast<EAHOwner>(FMath::Clamp(In.FindRef(TEXT("Liar")), 0, 3));
    for (int32 i = 0; i < 4; ++i)
    {
        if (!In.FindRef(FName(TEXT("Home"), i + 1))) continue;
        Home[i] = true;
        const EAHOwner Who = static_cast<EAHOwner>(i);
        AAHVault* V = VaultOf(Who);
        AEnemy* It = OwnerOf(GetWorld(), Who);
        if (!V) continue;
        if (It)
        {
            if (AAHFetch* Double = Cast<AAHFetch>(It)) Double->GetUp();
            It->SetActorLocation(FVector(V->Middle().X, V->Middle().Y, It->GetActorLocation().Z + 30.f), false, nullptr, ETeleportType::TeleportPhysics);
            SendHome(It);
        }
        V->WasDone();
    }
    ShowLamps();
}

bool AAHArchive::Ago(float Seconds, FStep& Out) const
{
    const float T = ArchNow(this) - Seconds;
    if (Path.Num() < 2 || Path[0].When > T) return false;
    for (int32 i = Path.Num() - 1; i > 0; --i)
    {
        const FStep& A = Path[i - 1];
        const FStep& B = Path[i];
        if (A.When <= T)
        {
            const float K = FMath::Clamp((T - A.When) / FMath::Max(0.001f, B.When - A.When), 0.f, 1.f);
            Out.When = T;
            Out.Feet = FMath::Lerp(A.Feet, B.Feet, K);
            Out.Yaw = A.Yaw + K * FMath::FindDeltaAngleDegrees(A.Yaw, B.Yaw);
            Out.Pitch = FMath::Lerp(A.Pitch, B.Pitch, K);
            Out.Tall = FMath::Lerp(A.Tall, B.Tall, K);
            return true;
        }
    }
    return false;
}

void AAHArchive::Read(EAHNoteKind Which, TArray<FString>& Lines) const
{
    Lines.Reset();
    const int32 i = static_cast<int32>(Which);
    if (i < 4)
    {
        const bool bLie = static_cast<int32>(Liar) == i;
        for (int32 k = 0; k < 2; ++k) Lines.Add(bLie ? CardFalse[i][k] : CardTrue[i][k]);
        Lines.Add(bLie ? NotSigned : Signed);
        return;
    }
    switch (Which)
    {
    case EAHNoteKind::Hush:
        Lines.Add(TEXT("\"VAULT 40. THE HUSH. Nothing near it can be heard, not by anybody.\""));
        Lines.Add(TEXT("\"It has never hurt a soul. That isn't why it's locked up. It's locked up because of what we could do with it.\""));
        Lines.Add(Signed);
        break;
    case EAHNoteKind::Ledger:
        Lines.Add(TEXT("\"9, 31, 17 and 5 are open. I don't know who opened them. Three have to be home before the lift will answer.\""));
        Lines.Add(TEXT("\"Somebody's been changing my cards. If I didn't sign it, I didn't write it.\""));
        Lines.Add(TEXT("\"There were three guards on tonight. I've counted four. Weigh them. M. Harker\""));
        break;
    case EAHNoteKind::Index:
        Lines.Add(TEXT("A drawer's been pulled right out, and one card turned round. This one's signed"));
        for (int32 k = 0; k < 2; ++k) Lines.Add(CardTrue[static_cast<int32>(Liar) & 3][k]);
        break;
    default:
        Lines.Add(TEXT("A file with your number on it. \"VAULT 5\""));
        Lines.Add(TEXT("\"Grows back. Doesn't remember. Returned to its vault after each procedure, and woken as if for the first time.\""));
        Lines.Add(TEXT("There's a list of dates. The last one's today. There are eleven before it"));
        break;
    }
}

void AAHArchive::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Blink += DeltaTime;
    AMyFPSPawn* You = ArchYou(this);
    if (You && FVector::DistSquared(You->GetActorLocation(), Lamps[0]->GetComponentLocation()) < FMath::Square(2500.)) ShowLamps();
    const float T = ArchNow(this);
    if (You && T >= NextStep)
    {
        NextStep = T + 0.06f;
        FStep S;
        S.When = T;
        S.Feet = You->GetFeetLocation();
        S.Yaw = static_cast<float>(You->GetEyeRotation().Yaw);
        S.Pitch = FMath::ClampAngle(static_cast<float>(You->GetEyeRotation().Pitch), -70.f, 70.f);
        S.Tall = static_cast<float>(You->GetPawnViewLocation().Z - S.Feet.Z);
        Path.Add(S);
        if (Path.Num() > 900) Path.RemoveAt(0, 300);
    }
    if (You && !bGreeted && T > 9.f)
    {
        bGreeted = true;
        Tannoy(TEXT("SW_A_Say_Due"), TEXT("\"Vaults nine, thirty-one, seventeen and five: overdue. Would whoever has them please bring them back.\""), 7.f);
    }
    if (You && T > NextThump)
    {
        // the other ninety-odd aren't empty
        if (NextThump > 0.f)
        {
            const FVector At = You->GetActorLocation() + FVector(FMath::FRandRange(-1800.f, 1800.f), FMath::FRandRange(-900.f, 900.f), FMath::FRandRange(0.f, 700.f));
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_Thump"), 4), At, FMath::FRandRange(0.25f, 0.7f), FMath::FRandRange(0.7f, 1.1f), 4200.f);
        }
        NextThump = T + FMath::FRandRange(11.f, 34.f);
    }
}

void AAHArchive::Try(const TArray<FString>& Args)
{
    const FString What = Args.Num() ? Args[0].ToLower() : FString(TEXT("who")), Who = Args.Num() > 1 ? Args[1].ToLower() : FString(TEXT("all"));
    AMyFPSPawn* You = ArchYou(this);
    if (What == TEXT("up"))
    {
        for (TActorIterator<AAHFetch> It(GetWorld()); It; ++It) It->GetUp();
    }
    else if (What == TEXT("found"))
    {
        for (TActorIterator<AAHBorrowed> It(GetWorld()); It; ++It) It->Found();
    }
    for (int32 i = 0; i < 4; ++i)
    {
        if (Who != TEXT("all") && Who != KeptNames[i]) continue;
        const EAHOwner K = static_cast<EAHOwner>(i);
        AEnemy* It = OwnerOf(GetWorld(), K);
        AAHVault* V = VaultOf(K);
        if ((What == TEXT("home") || What == TEXT("in")) && It && V)
        {
            if (AAHFetch* Double = Cast<AAHFetch>(It)) Double->GetUp();
            It->SetActorLocation(FVector(V->Middle().X, V->Middle().Y, It->GetActorLocation().Z + 30.f), false, nullptr, ETeleportType::TeleportPhysics);
            if (What == TEXT("home")) V->SlamNow();
            else if (!V->IsWantedShut()) V->Throw();
        }
        else if (What == TEXT("bring") && It && You)
        {
            It->SetActorLocation(You->GetActorLocation() + You->GetActorForwardVector() * 700.f, false, nullptr, ETeleportType::TeleportPhysics);
        }
        else if (What == TEXT("lie"))
        {
            if (Who != TEXT("all")) Liar = K;
        }
        UE_LOG(LogTemp, Log, TEXT("[archive] %s: %s, %s, vault %s"), KeptNames[i], It ? *It->GetActorLocation().ToCompactString() : TEXT("nobody"), Home[i] ? TEXT("home") : TEXT("out"), V ? V->IsShut() ? TEXT("shut") : TEXT("open") : TEXT("missing"));
    }
    UE_LOG(LogTemp, Log, TEXT("[archive] the lie's on %s's card. %d home"), KeptNames[static_cast<int32>(Liar) & 3], CountHome());
}

// ------------------------------------------------------------------ a vault

AAHVault::AAHVault()
{
    PrimaryActorTick.bCanEverTick = true;
    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = Root;
    Leaf = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Leaf"));
    Leaf->SetupAttachment(Root);
    Leaf->SetMobility(EComponentMobility::Movable);
    Leaf->SetCollisionProfileName(TEXT("BlockAll"));
    Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp"));
    Lamp->SetupAttachment(Root);
    Lamp->SetRelativeLocation(FVector(0.f, -62.f, 332.f));
    Lamp->SetIntensityUnits(ELightUnits::Lumens);
    Lamp->SetIntensity(130.f);
    Lamp->SetAttenuationRadius(520.f);
    Lamp->SetSourceRadius(5.f);
}

void AAHVault::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (UStaticMesh* M = ArchAsset<UStaticMesh>(TEXT("Meshes/"), TEXT("SM_AH_A_VaultLeaf"))) Leaf->SetStaticMesh(M);
    Alpha = Goal = bStartShut ? 0.f : 1.f;
    Place();
}

void AAHVault::BeginPlay()
{
    Super::BeginPlay();
    Alpha = Goal = bStartShut ? 0.f : 1.f;
    Place();
    Settle();
}

void AAHVault::Place()
{
    const float A = Alpha * Alpha * (3.f - 2.f * Alpha);
    Leaf->SetRelativeLocationAndRotation(FVector(-142.f, -37.f, 0.f), FRotator(0.f, -OpenAngle * A, 0.f));
}

void AAHVault::Settle()
{
    const bool bStill = !IsMoving();
    Leaf->SetCollisionResponseToChannel(ECC_Pawn, bStill ? ECR_Block : ECR_Ignore);
    Leaf->SetCanEverAffectNavigation(bStill);
    FNavigationSystem::UpdateComponentData(*Leaf);
    if (bStill) Lamp->SetLightColor(bDone ? ArchGreen : ArchRed);
}

bool AAHVault::Holds(const FVector& Where) const
{
    return Where.X > RoomMin.X && Where.X < RoomMax.X && Where.Y > RoomMin.Y && Where.Y < RoomMax.Y && Where.Z > RoomMin.Z - 50.f && Where.Z < RoomMax.Z + 100.f;
}

void AAHVault::Throw()
{
    if (bDone) return;
    Goal = Goal > 0.5f ? 0.f : 1.f;
    NextGroan = Forced = 0.f;
    Settle();
}

void AAHVault::SlamNow()
{
    if (bDone) return;
    Alpha = Goal = Forced = 0.f;
    Place();
    Settle();
}

void AAHVault::WasDone()
{
    SlamNow();
    bDone = true;
    Lamp->SetIntensity(130.f);
    NextThump = ArchNow(this) + FMath::FRandRange(3.f, 9.f);
    Settle();
}

void AAHVault::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const float T = ArchNow(this);
    AMyFPSPawn* You = ArchYou(this);
    AEnemy* It = OwnerOf(GetWorld(), Whose);
    const auto InDoorway = [this](const AActor* Who, float Wide, float Deep)
    {
        const FVector P = GetActorTransform().InverseTransformPosition(Who->GetActorLocation());
        return FMath::Abs(P.X) < Wide && FMath::Abs(P.Y) < Deep;
    };
    if (IsMoving())
    {
        const float Was = Alpha;
        Alpha = FMath::FInterpConstantTo(Alpha, Goal, DeltaTime, 1.f / FMath::Max(0.5f, Forced > 0.f ? 1.1f : ShutSeconds));
        Forced = FMath::Max(0.f, Forced - DeltaTime);
        Place();
        const bool bBlink = FMath::Fmod(T, 0.5f) < 0.3f;
        Lamp->SetLightColor(ArchAmber);
        Lamp->SetIntensity(bBlink ? 210.f : 12.f);
        const FVector Edge = Leaf->GetComponentTransform().TransformPosition(FVector(140.f, 0.f, 120.f));
        if (T > NextGroan)
        {
            NextGroan = T + FMath::FRandRange(0.75f, 1.0f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_VaultMove"), 3), Edge, 1.f, FMath::FRandRange(0.93f, 1.04f), 5200.f);
            AEnemy::ReportNoise(this, Edge, 3000.f, this);
        }
        if (Goal <= 0.f && Alpha < 0.42f)
        {
            if (It && Whose != EAHOwner::Fetch && !It->IsDead() && !IsDone() && InDoorway(It, 165.f, 125.f) && !It->IsFrozen() && It->GetBodyState() == EAHBodyState::Animated)
            {
                // it's not going to stand there and be shut in half
                Goal = 1.f;
                Forced = 1.2f;
                AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_Slam"), 2), Edge, 1.f, 0.7f, 6000.f);
                AEnemy::ReportNoise(this, Edge, 4000.f, this);
                if (You) You->Hear(TEXT("It's got a shoulder in the door"), 3.f);
                return;
            }
            if (You && InDoorway(You, 135.f, 70.f))
            {
                // out of the way, whichever way's nearer
                const double Side = GetActorTransform().InverseTransformPosition(You->GetActorLocation()).Y >= 0. ? 1. : -1.;
                You->AddBodyPush(GetActorRightVector() * Side * 1500.f * DeltaTime);
                if (Alpha < 0.07f)
                {
                    UGameplayStatics::ApplyDamage(You, 45.f, nullptr, this, UDamageType::StaticClass());
                    You->AddBodyPush(GetActorRightVector() * Side * 520.f);
                    You->AddViewKick(9.f);
                    Goal = 1.f;
                }
            }
        }
        if (!IsMoving())
        {
            const FVector At = GetActorLocation() + FVector(0.f, 0.f, 140.f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_Slam"), 2), At, 1.f, Alpha <= 0.f ? 1.f : 1.3f, 9000.f);
            AEnemy::ReportNoise(this, At, 4500.f, this);
            if (You && FVector::Dist(You->GetActorLocation(), At) < 2200.) You->AddViewKick(Alpha <= 0.f ? 3.f : 1.f);
            Lamp->SetIntensity(130.f);
            NextThump = T + 1.6f;
            Settle();
        }
        else if (Was > 0.42f && Alpha <= 0.42f)
        {
            Settle();
        }
        return;
    }
    if (!IsShut())
    {
        return;
    }
    const AAHFetch* Double = Cast<AAHFetch>(It);
    if (!bDone && It && !(Double && !Double->IsUp()) && Holds(It->GetActorLocation()) && !(You && Holds(You->GetActorLocation())))
    {
        bDone = true;
        Settle();
        SendHome(It);
        if (AAHArchive* All = AAHArchive::Get(this)) All->Shut(Whose, true);
        return;
    }
    if (bDone && T > NextThump)
    {
        // it's noticed
        NextThump = T + FMath::FRandRange(6.f, 22.f);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_Thump"), 4), GetActorLocation() + FVector(0.f, 0.f, 130.f), FMath::FRandRange(0.6f, 1.f), FMath::FRandRange(0.75f, 1.f), 3200.f);
    }
}

// ------------------------------------------------------------------ its lever

AAHVaultLever::AAHVaultLever()
{
    PrimaryActorTick.bCanEverTick = true;
    InteractRange = 200.f;
    Box = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Box"));
    RootComponent = Box;
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Arm = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Arm"));
    Arm->SetupAttachment(Box);
    Arm->SetMobility(EComponentMobility::Movable);
    Arm->SetRelativeLocation(FVector(0.f, -19.6f, 115.f));
    Arm->SetCollisionResponseToAllChannels(ECR_Ignore);
    Arm->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp"));
    Lamp->SetupAttachment(Box);
    Lamp->SetRelativeLocation(FVector(10.f, -26.f, 142.f));
    Lamp->SetIntensityUnits(ELightUnits::Lumens);
    Lamp->SetIntensity(14.f);
    Lamp->SetAttenuationRadius(230.f);
    Lamp->SetCastShadows(false);
    Lamp->SetLightColor(ArchRed);
}

void AAHVaultLever::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (UStaticMesh* M = ArchAsset<UStaticMesh>(TEXT("Meshes/"), TEXT("SM_AH_A_LeverBox"))) Box->SetStaticMesh(M);
    if (UStaticMesh* M = ArchAsset<UStaticMesh>(TEXT("Meshes/"), TEXT("SM_AH_A_Lever"))) Arm->SetStaticMesh(M);
}

FString AAHVaultLever::GetPrompt(const AMyFPSPawn* User) const
{
    if (!Vault) return FString();
    if (Vault->IsDone()) return FString::Printf(TEXT("Vault %d. Leave it shut"), Vault->Number);
    return FString::Printf(TEXT("%s vault %d"), Vault->IsWantedShut() ? TEXT("Open") : TEXT("Shut"), Vault->Number);
}

void AAHVaultLever::Interact(AMyFPSPawn* User)
{
    const FVector At = GetActorLocation() + FVector(0.f, 0.f, 115.f);
    if (!Vault || Vault->IsDone())
    {
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Terminal_Deny"), 1), At, 0.7f, 0.7f, 900.f);
        return;
    }
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_Lever"), 2), At, 1.f, 1.f, 2200.f);
    AEnemy::ReportNoise(this, At, 700.f, User);
    if (User) User->AddArmKick(FVector(20.f, 0.f, -40.f), FVector(-14.f, 0.f, 0.f));
    Vault->Throw();
}

void AAHVaultLever::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const bool bShut = Vault && Vault->IsWantedShut();
    Angle = FMath::FInterpTo(Angle, bShut ? 128.f : 0.f, DeltaTime, 11.f);
    Arm->SetRelativeRotation(FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Angle)));
    if (Vault) Lamp->SetLightColor(Vault->IsDone() ? ArchGreen : Vault->IsMoving() ? ArchAmber : ArchRed);
}

// ------------------------------------------------------------------ what they like

AAHLure::AAHLure()
{
    PrimaryActorTick.bCanEverTick = true;
    InteractRange = 215.f;
    Shape = CreateDefaultSubobject<UBoxComponent>(TEXT("Shape"));
    RootComponent = Shape;
    Shape->SetCollisionProfileName(TEXT("PhysicsActor"));
    Shape->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    Shape->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    Shape->SetNotifyRigidBodyCollision(true);
    Shape->SetCanEverAffectNavigation(false);
    Shape->SetLinearDamping(0.3f);
    Shape->SetAngularDamping(1.6f);
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(Shape);
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Flame = CreateDefaultSubobject<UPointLightComponent>(TEXT("Flame"));
    Flame->SetupAttachment(Shape);
    Flame->SetIntensityUnits(ELightUnits::Lumens);
    Flame->SetIntensity(Lumens);
    Flame->SetAttenuationRadius(850.f);
    Flame->SetSourceRadius(3.f);
    Flame->SetUseTemperature(true);
    Flame->SetTemperature(2050.f);
}

void AAHLure::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    const FVector Half = Kind == EAHLureKind::Lantern ? FVector(8.5f, 8.5f, 16.f) : Kind == EAHLureKind::Blood ? FVector(14.f, 14.f, 14.f) : FVector(7.5f, 7.5f, 12.8f);
    Shape->SetBoxExtent(Half);
    Mesh->SetRelativeLocation(FVector(0.f, 0.f, -Half.Z));
    if (UStaticMesh* M = ArchAsset<UStaticMesh>(TEXT("Meshes/"), Kind == EAHLureKind::Lantern ? TEXT("SM_AH_A_Lantern") : Kind == EAHLureKind::Blood ? TEXT("SM_AH_A_Bucket") : TEXT("SM_AH_A_HandBell"))) Mesh->SetStaticMesh(M);
    Flame->SetVisibility(Kind == EAHLureKind::Lantern);
    Flame->SetRelativeLocation(FVector(0.f, 0.f, -3.f));
    Mesh->SetCastShadow(Kind != EAHLureKind::Lantern);        // it's all round its own flame
}

void AAHLure::BeginPlay()
{
    Super::BeginPlay();
    Seed = FMath::FRandRange(0.f, 50.f);
    bLit = !bStartOut;
    ShowFlame();
    Shape->OnComponentHit.AddDynamic(this, &AAHLure::OnHit);
    Shape->SetMassOverrideInKg(NAME_None, Kind == EAHLureKind::Blood ? 9.f : 1.8f);
}

void AAHLure::ShowFlame()
{
    if (Kind != EAHLureKind::Lantern || !Mesh->GetStaticMesh()) return;
    for (int32 i = 1; !Burning && i < Mesh->GetNumMaterials(); ++i)
    {
        UMaterialInterface* M = Mesh->GetMaterial(i);
        if (!M || !M->GetName().Contains(TEXT("flame"))) continue;
        Burning = M;
        FlameSlot = i;
    }
    if (Burning) Mesh->SetMaterial(FlameSlot, bLit ? Burning.Get() : Mesh->GetMaterial(0));        // there's only the burner to see
}

void AAHLure::SetLoose(bool bLoose)
{
    Shape->SetSimulatePhysics(bLoose);
    Shape->SetCollisionEnabled(bHeld ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
}

FVector AAHLure::Handle() const
{
    return Shape->GetComponentTransform().TransformPosition(FVector(0.f, 0.f, Kind == EAHLureKind::Lantern ? 18.f : Kind == EAHLureKind::Blood ? 25.f : 8.f));
}

FString AAHLure::GetPrompt(const AMyFPSPawn* User) const
{
    switch (Kind)
    {
    case EAHLureKind::Lantern: return bLit ? TEXT("Take the lantern") : TEXT("Take the lantern. It's out");
    case EAHLureKind::Blood: return Full > 0.f ? TEXT("Take the bucket. It's blood") : TEXT("Take the bucket. It's been licked clean");
    default: return TEXT("Take the bell");
    }
}

void AAHLure::Interact(AMyFPSPawn* User)
{
    if (!User || !User->TakeLure(this)) return;
    bHeld = true;
    Holder = User;
    Tags.Remove(FName(TEXT("OnShelf")));
    if (Kind == EAHLureKind::Lantern && !bLit)
    {
        bLit = true;        // there's a striker on the side
        ShowFlame();
    }
    SetLoose(false);
    Was = GetActorLocation();
    Swing = SwingVel = FVector::ZeroVector;
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Pickup_Gear"), 2), GetActorLocation(), 0.8f, Kind == EAHLureKind::Bell ? 1.4f : 0.9f, 900.f);
}

void AAHLure::Hold(const FVector& At, const FRotator& Turned)
{
    // it hangs from your fingers, a bit behind wherever they're going
    const float Dt = FMath::Clamp(static_cast<float>(GetWorld()->GetDeltaSeconds()), 0.001f, 0.05f);
    const FVector Vel = (At - Was) / Dt;
    Was = At;
    SwingVel += (-Swing * 70.f - SwingVel * 5.f - Vel * 0.9f) * Dt;
    Swing += SwingVel * Dt;
    Swing = Swing.GetClampedToMaxSize(24.f);
    const FVector Hang = (FVector(Swing.X * 0.6f, Swing.Y * 0.6f, 0.f) - FVector(0.f, 0.f, 40.f)).GetSafeNormal();
    const FQuat Q = FQuat::FindBetweenNormals(-FVector::UpVector, Hang) * FRotator(0.f, Turned.Yaw, 0.f).Quaternion();
    const float Grip = Kind == EAHLureKind::Lantern ? 18.f : Kind == EAHLureKind::Blood ? 25.f : 8.f;
    SetActorLocationAndRotation(At - Q.RotateVector(FVector(0.f, 0.f, Grip)), Q, false, nullptr, ETeleportType::TeleportPhysics);
    const float T = ArchNow(this);
    if (Kind == EAHLureKind::Bell && T > NextRing && SwingVel.Size() > 95.f)
    {
        NextRing = T + FMath::FRandRange(0.28f, 0.5f);
        Ring(FMath::GetMappedRangeValueClamped(FVector2f(95.f, 300.f), FVector2f(0.25f, 0.8f), static_cast<float>(SwingVel.Size())));
    }
    if (Kind == EAHLureKind::Blood && Full > 0.f && T > NextDrip && SwingVel.Size() > 60.f)
    {
        NextDrip = T + FMath::FRandRange(0.25f, 0.8f);
        if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(GetActorLocation() + FVector(0.f, 0.f, 12.f), Vel * 0.3f, 2, 0.4f);
    }
}

void AAHLure::LetGo(const FVector& Vel, AActor* By)
{
    bHeld = false;
    Holder = By;
    SetLoose(true);
    Shape->SetPhysicsLinearVelocity(Vel);
    Shape->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * FMath::Min(260.f, static_cast<float>(Vel.Size()) * 0.5f));
}

void AAHLure::Ring(float Loud)
{
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_Bell"), 3), GetActorLocation(), Loud, FMath::FRandRange(0.97f, 1.03f), 1500.f + 5000.f * Loud);
    AEnemy::ReportNoise(this, GetActorLocation(), 1200.f + 4300.f * Loud, this);
}

void AAHLure::PutOut()
{
    if (!bLit) return;
    bLit = false;
    ShowFlame();
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Glass"), 2), GetActorLocation(), 0.8f, 1.2f, 1800.f);
}

void AAHLure::OnHit(UPrimitiveComponent* Comp, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit)
{
    const float T = ArchNow(this), Hard = static_cast<float>(Impulse.Size()) / FMath::Max(1.f, Shape->GetMass());
    if (bHeld || Hard < 90.f || T - LastNoise < 0.18f) return;
    LastNoise = T;
    const float Loud = FMath::GetMappedRangeValueClamped(FVector2f(90.f, 650.f), FVector2f(0.2f, 1.f), Hard);
    if (Kind == EAHLureKind::Bell)
    {
        Ring(Loud);
        return;
    }
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Metal"), 2), Hit.ImpactPoint, Loud, Kind == EAHLureKind::Blood ? 0.7f : 1.25f, 2400.f);
    AEnemy::ReportNoise(this, GetActorLocation(), 300.f + 1100.f * Loud, this);
    if (Kind == EAHLureKind::Blood && !bSpilt && Hard > 330.f)
    {
        // all over the floor. It's all the same to him
        bSpilt = true;
        if (UAHFxComponent* Fx = AHLimbs::Fx(this))
        {
            Fx->Blood(GetActorLocation() + FVector(0.f, 0.f, 10.f), Shape->GetPhysicsLinearVelocity() * 0.4f + FVector(0.f, 0.f, 120.f), 38, 1.f);
            Fx->Pool(GetActorLocation(), 62.f, 6.f);
        }
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, GetActorLocation(), 1.f, 2500.f);
    }
}

void AAHLure::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (Kind != EAHLureKind::Lantern) return;
    const float T = ArchNow(this);
    const float Level = bLit ? 0.86f + 0.10f * FMath::PerlinNoise1D(T * 3.1f + Seed) + 0.09f * FMath::PerlinNoise1D(T * 11.f + Seed) : 0.f;
    Flame->SetIntensity(Lumens * Level);
}

// ------------------------------------------------------------------ paper

AAHNote::AAHNote()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    InteractRange = 215.f;
    Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
    RootComponent = Reach;
    Reach->SetBoxExtent(FVector(20.f, 6.f, 25.f));
    Reach->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Reach->SetCollisionResponseToAllChannels(ECR_Ignore);
    Reach->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Reach->SetCanEverAffectNavigation(false);
}

FString AAHNote::GetPrompt(const AMyFPSPawn* User) const
{
    if (IsActorTickEnabled()) return TEXT("Go on");
    switch (Which)
    {
    case EAHNoteKind::Ledger: return TEXT("Read what she wrote");
    case EAHNoteKind::Index: return TEXT("Look in the drawer");
    case EAHNoteKind::Yours: return TEXT("Read your file");
    default: return TEXT("Read the card");
    }
}

void AAHNote::Interact(AMyFPSPawn* User)
{
    if (!User) return;
    if (!IsActorTickEnabled())
    {
        const AAHArchive* All = AAHArchive::Get(this);
        if (!All) return;
        All->Read(Which, Lines);
        Next = 0;
        Reader = User;
        SetActorTickEnabled(true);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_Paper"), 3), GetActorLocation(), 0.8f, 1.f, 600.f);
    }
    NextLine = 0.f;
}

void AAHNote::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    AMyFPSPawn* User = Reader.Get();
    const float T = ArchNow(this);
    if (!User || User->IsDead() || FVector::Dist(User->GetActorLocation(), GetActorLocation()) > 420.)
    {
        SetActorTickEnabled(false);
        return;
    }
    if (T < NextLine) return;
    if (!Lines.IsValidIndex(Next))
    {
        SetActorTickEnabled(false);
        return;
    }
    const float Long = 2.2f + 0.055f * static_cast<float>(Lines[Next].Len());
    User->Hear(Lines[Next], Long + 0.4f);
    NextLine = T + Long;
    ++Next;
}

// ------------------------------------------------------------------ the scale

AAHScale::AAHScale()
{
    PrimaryActorTick.bCanEverTick = true;
    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = Root;
    Needle = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Needle"));
    Needle->SetupAttachment(Root);
    Needle->SetMobility(EComponentMobility::Movable);
    Needle->SetRelativeLocation(FVector(0.f, 107.4f, 210.f));
    Needle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AAHScale::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (UStaticMesh* M = ArchAsset<UStaticMesh>(TEXT("Meshes/"), TEXT("SM_AH_A_Needle"))) Needle->SetStaticMesh(M);
}

void AAHScale::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const AMyFPSPawn* You = ArchYou(this);
    if (!You || FVector::DistSquared(You->GetActorLocation(), GetActorLocation()) > FMath::Square(2600.)) return;
    const auto On = [this](const AActor* Who)
    {
        const FVector P = GetActorTransform().InverseTransformPosition(Who->GetActorLocation());
        return FMath::Abs(P.X) < 98. && FMath::Abs(P.Y) < 98. && P.Z < 260.;
    };
    float Want = On(You) ? 1.f : 0.f;
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
    {
        if (!On(*It) || It->IsHidden()) continue;
        AAHBorrowed* Him = Cast<AAHBorrowed>(*It);
        Want += It->IsA<AAHFetch>() ? 0.f : It->IsA<AAHHush>() ? 0.5f : It->IsA<AAHShuck>() ? 2.6f : Him ? 2.f : 1.f;
        if (Him && Shown > Want - 0.25f) Him->Found();
    }
    Vel += ((Want - Shown) * 46.f - Vel * 4.6f) * FMath::Min(DeltaTime, 0.04f);
    Shown += Vel * FMath::Min(DeltaTime, 0.04f);
    // nought's down on the left, four's down on the right, clockwise as you look at it
    Needle->SetRelativeRotation(FQuat(FVector::YAxisVector, FMath::DegreesToRadians(135.f - 67.5f * Shown)));
    if (FMath::Abs(Want - Before) > 0.2f)
    {
        Before = Want;
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_Lever"), 2), GetActorLocation(), 0.6f, 0.7f, 1600.f);
    }
}
