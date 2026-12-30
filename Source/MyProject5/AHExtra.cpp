// AHExtra.cpp

#include "AHExtra.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "AHPickup.h"
#include "AHQuarters.h"
#include "BodycamLensComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"

namespace AHExtraLocal
{
    constexpr int32 HimNumber = 4;

    // the first thing they say, the second, what they say if you were right
    const TCHAR* const HoodFirst[5] = {
        TEXT("\"Don't take it off me. It learns faces.\""),
        TEXT("\"Keep that light down, would you.\""),
        TEXT("\"Is it dark yet? I can't tell, under here.\""),
        TEXT("\"We said we'd sit still until somebody came.\""),
        TEXT("\"We're all so glad you came.\"") };
    const TCHAR* const HoodSecond[4] = {
        TEXT("\"I counted us this morning. I got four. Then I got five.\""),
        TEXT("\"Twenty years I did the sheets here.\""),
        TEXT("\"My sister used to hold my sleeve like that.\""),
        TEXT("\"One of us never coughs. I've been listening.\"") };
    const TCHAR* const HoodAfter[4] = {
        TEXT("\"Is it gone? I'll keep this on a bit longer, I think.\""),
        TEXT("\"Have this. It's no use to me.\""),
        TEXT("\"I sat next to it. All that time I sat next to it.\""),
        TEXT("\"There's worse than him upstairs. Keep the lights off, up there.\"") };
    const TCHAR* const HoodName[4] = { TEXT("Ada"), TEXT("Wilf"), TEXT("Joan"), TEXT("Ted") };

    FQuat HoodTurn(const FVector& Axis, float Degrees) { return FQuat(Axis, FMath::DegreesToRadians(Degrees)); }
    float HoodDrift(float T, float Seed) { return 0.6f * FMath::Sin(T + Seed * 2.3f) + 0.4f * FMath::Sin(T * 1.73f + Seed * 5.1f); }

    AMyFPSPawn* HoodYou(const UObject* Context)
    {
        AMyFPSPawn* Player = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(Context, 0));
        return Player && !Player->IsDead() ? Player : nullptr;
    }

    UStaticMesh* HoodMesh(const TCHAR* Name)
    {
        const FString Package = FString(TEXT("/Game/AnomalyHunter/Characters/Quarters/")) + Name;
        return FPackageName::DoesPackageExist(Package) ? LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + Name)) : nullptr;
    }

    FAutoConsoleCommandWithWorldAndArgs CmdExtra(TEXT("ah.Extra"), TEXT("The chapel: who (says which one he is), move, eat, right, wrong"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (AAHChapel* It = AAHChapel::Get(World)) It->Try(Args.Num() ? Args[0] : FString(TEXT("who")));
        }));
}
using namespace AHExtraLocal;

// ------------------------------------------------------------------ one of the five

AAHHooded::AAHHooded()
{
    PrimaryActorTick.bCanEverTick = true;
    InteractRange = 215.f;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Wool = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Wool"));
    Wool->SetupAttachment(RootComponent);
    Wool->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));        // it looks along +Y
    Wool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Shape = CreateDefaultSubobject<UBoxComponent>(TEXT("Shape"));
    Shape->SetupAttachment(RootComponent);
    Shape->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Shape->SetCanEverAffectNavigation(false);
    Left = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Left"));
    Left->SetupAttachment(RootComponent);
    Left->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
    Left->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Left->SetVisibility(false);
}

void AAHHooded::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Seed = FMath::Frac(FMath::Abs(static_cast<float>(Transform.GetLocation().X * 0.013 + Transform.GetLocation().Y * 0.029))) * 10.f;
    SetSeat(Seat);
}

void AAHHooded::SetSeat(EAHSeat New)
{
    Seat = New;
    const TCHAR* Name = New == EAHSeat::Sit ? TEXT("SKM_AH_Q_Hooded_Sit") : New == EAHSeat::Hunch ? TEXT("SKM_AH_Q_Hooded_Hunch") : TEXT("SKM_AH_Q_Hooded_Kneel");
    const FString Package = FString(TEXT("/Game/AnomalyHunter/Characters/Quarters/")) + Name;
    Body = FAHChoirBody();
    if (FPackageName::DoesPackageExist(Package) && Body.Load(Wool, *(Package + TEXT(".") + Name)))
    {
        Pelvis = Body.I(TEXT("pelvis"));
        Low = Body.I(TEXT("spine_02"));
        High = Body.I(TEXT("spine_04"));
        Neck = Body.I(TEXT("neck_01"));
        Head = Body.I(TEXT("head"));
        Animate(0.f);
    }
    const float Tall = New == EAHSeat::Sit ? 66.f : New == EAHSeat::Hunch ? 58.f : 56.f;
    Shape->SetBoxExtent(FVector(30.f, 27.f, Tall));
    Shape->SetRelativeLocation(FVector(New == EAHSeat::Kneel ? 2.f : 10.f, 0.f, Tall));
}

FVector AAHHooded::Face() const
{
    return Body.IsReady() && Head != INDEX_NONE ? Wool->GetComponentTransform().TransformPosition(Body.P[Head]) + FVector(0.f, 0.f, 8.f) : GetActorLocation() + FVector(0.f, 0.f, 115.f);
}

void AAHHooded::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Now += DeltaTime;
    AMyFPSPawn* You = HoodYou(this);
    if (bEmpty || !You)
    {
        return;
    }
    const double Off = FVector::Dist(You->GetActorLocation(), GetActorLocation());
    if (Off > 2600.)
    {
        return;
    }
    const bool bHim = Who == HimNumber;
    const FVector ToYou = GetActorTransform().InverseTransformPosition(You->GetPawnViewLocation());
    const bool bLit = !bDead && Off < 650. && You->IsTorchShiningAt(Face());
    if (bLit) Side = ToYou.Y >= 0. ? 1.f : -1.f;

    // They turn away from it. He turns to it
    Flinch = FMath::FInterpTo(Flinch, bLit && !bHim ? 1.f : 0.f, DeltaTime, bLit ? 7.f : 1.1f);
    Towards = FMath::FInterpTo(Towards, bLit && bHim ? 1.f : 0.f, DeltaTime, bLit ? 0.55f : 0.35f);
    Jolt = FMath::FInterpTo(Jolt, 0.f, DeltaTime, 4.f);
    Nod = FMath::FInterpTo(Nod, Now - SaidAt < 3.2f ? 1.f : 0.f, DeltaTime, 4.f);
    if (bDead) Fall = FMath::Min(1.f, Fall + DeltaTime * (0.5f + 2.2f * Fall));

    if (!bDead && !bHim)
    {
        if (Now > NextCough)
        {
            NextCough = Now + FMath::FRandRange(11.f, 27.f);
            Jolt = 1.f;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Hood_Cough"), 3), Face(), 0.55f, (Who == 0 || Who == 2 ? 1.16f : 0.93f) * FMath::FRandRange(0.97f, 1.03f), 1300.f);
        }
        const AAHRoutine* Hours = AAHRoutine::Get(this);
        if (Hours && Hours->IsNight() && Now > NextSob)
        {
            NextSob = Now + FMath::FRandRange(6.f, 17.f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Hood_Sob"), 2), Face(), 0.5f, Who == 0 || Who == 2 ? 1.14f : 0.92f, 1400.f);
        }
    }
    Animate(DeltaTime);
}

void AAHHooded::Animate(float DeltaTime)
{
    if (!Body.IsReady())
    {
        return;
    }
    const FVector X = FVector::XAxisVector, Y = FVector::YAxisVector, Z = FVector::ZAxisVector;         // the mesh's: X to its right hand, +Y the way it looks
    const bool bHim = Who == HimNumber;
    const float Alive = bHim ? 0.f : 1.f - FMath::SmoothStep(0.f, 0.3f, Fall);
    const float Breath = FMath::Sin(Now * (1.55f + 0.13f * static_cast<float>(Who)) + Seed) * Alive, Shiver = FMath::Sin(Now * 47.f + Seed) * (0.10f + 0.5f * Flinch) * Alive;
    const float Down = FMath::SmoothStep(0.f, 1.f, Fall);

    Body.Begin();
    Body.Turn(Low, HoodTurn(X, 0.5f * Breath + 7.f * Flinch + 3.f * Towards - 9.f * Jolt * FMath::Sin(Now * 24.f) * 0.5f - 16.f * Down) * HoodTurn(Y, 0.8f * Alive * HoodDrift(Now * 0.35f, Seed) + 15.f * Down * Side));
    Body.Turn(High, HoodTurn(X, 1.3f * Breath + Shiver + 5.f * Flinch - 5.f * Jolt - 20.f * Down) * HoodTurn(Z, 9.f * Flinch * -Side + 8.f * Towards * Side) * HoodTurn(Y, 10.f * Down * Side));
    Body.Move(High, FVector(0.f, 0.f, 0.55f * Breath));
    Body.Turn(Neck, HoodTurn(X, -0.6f * Breath - 9.f * Flinch + 6.f * Towards - 14.f * Down) * HoodTurn(Z, 10.f * Flinch * -Side + 9.f * Towards * Side));
    Body.Turn(Head, HoodTurn(X, 1.6f * Alive * HoodDrift(Now * 0.6f, Seed + 3.f) + 5.f * Nod * FMath::Sin(Now * 5.3f + Seed) - 6.f * Flinch + 7.f * Towards - 16.f * Down)
        * HoodTurn(Z, 2.5f * Alive * HoodDrift(Now * 0.27f, Seed + 7.f) + 12.f * Flinch * -Side + 13.f * Towards * Side));
    if (High != INDEX_NONE) Body.Scale(High, 1.f + 0.012f * Breath);
    Body.Solve();
    Body.Apply();
}

void AAHHooded::Say(int32 Line)
{
    AMyFPSPawn* You = HoodYou(this);
    SaidAt = Now;
    FString Sound, Text;
    if (Who == HimNumber && Line > 0)
    {
        // word for word
        const int32 From = Chapel.IsValid() ? Chapel->Borrow() : 0;
        Sound = FString::Printf(TEXT("SW_Q_Hood_4_B%d"), From);
        Text = HoodSecond[From];
    }
    else
    {
        Sound = FString::Printf(TEXT("SW_Q_Hood_%d_%s"), Who, Line == 0 ? TEXT("A") : Line == 1 ? TEXT("B") : TEXT("T"));
        Text = Line == 0 ? HoodFirst[Who] : Line == 1 ? HoodSecond[Who] : HoodAfter[Who];
    }
    AHRealism::PlayAt(this, AHRealism::RandomVariant(*Sound, 1), Face(), 1.f, 1.f, 1500.f);
    if (You) You->Hear(Text, 4.5f);
}

FString AAHHooded::GetPrompt(const AMyFPSPawn* User) const
{
    if (!IsAlive()) return FString();
    if (Chapel.IsValid() && Chapel->IsOver()) return Said > 2 ? FString() : FString(TEXT("Talk"));
    return Said < 2 ? TEXT("Talk") : TEXT("Take the blanket off");
}

void AAHHooded::Interact(AMyFPSPawn* User)
{
    AAHChapel* It = Chapel.Get();
    if (!IsAlive() || !It || Now - SaidAt < 1.4f)
    {
        return;
    }
    if (It->IsOver())
    {
        if (Said <= 2) Say(2);
        Said = 3;
        return;
    }
    if (Said < 2)
    {
        Say(Said);
        ++Said;
        return;
    }
    It->Unmask(this);
}

float AAHHooded::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    if (IsAlive() && DamageAmount > 1.f)
    {
        if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(Face() - FVector(0.f, 0.f, 25.f), FMath::VRand() * 90.f, 14, 0.6f);
        if (AAHChapel* It = Chapel.Get()) It->Hurt(this);
    }
    return DamageAmount;
}

void AAHHooded::Die()
{
    if (!IsAlive())
    {
        return;
    }
    bDead = true;
    Jolt = 1.f;
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Hood_Scream"), 2), Face(), 1.f, Who == 0 || Who == 2 ? 1.1f : 0.9f, 4000.f);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(Face() - FVector(0.f, 0.f, 20.f), GetActorForwardVector() * 120.f, 30, 0.8f);
        Fx->Pool(GetActorLocation() + GetActorForwardVector() * 35.f + FVector(0.f, 0.f, 25.f), 40.f, 14.f);
    }
}

void AAHHooded::Empty()
{
    bEmpty = true;
    Wool->SetVisibility(false);
    Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (UStaticMesh* Mesh = HoodMesh(Seat == EAHSeat::Kneel ? TEXT("SM_AH_Q_Blanket_Floor") : TEXT("SM_AH_Q_Blanket_Pew")))
    {
        Left->SetStaticMesh(Mesh);
        Left->SetVisibility(true);
    }
}

// ------------------------------------------------------------------ the chapel

AAHChapel::AAHChapel()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AAHChapel* AAHChapel::Get(const UObject* World)
{
    const UWorld* In = World ? World->GetWorld() : nullptr;
    if (!In)
    {
        return nullptr;
    }
    TActorIterator<AAHChapel> It(In);
    return It ? *It : nullptr;
}

void AAHChapel::BeginPlay()
{
    Super::BeginPlay();
    for (TActorIterator<AAHHooded> It(GetWorld()); It; ++It) Five.Add(*It);
    TArray<int32> Deal = { 0, 1, 2, 3, HimNumber };
    for (int32 i = Deal.Num() - 1; i > 0; --i) Deal.Swap(i, FMath::RandRange(0, i));
    for (int32 i = 0; i < Five.Num(); ++i)
    {
        Five[i]->Who = i < Deal.Num() ? Deal[i] : i % 4;
        Five[i]->Chapel = this;
        if (Five[i]->Who == HimNumber) Him = Five[i];
    }
    if (!Him.IsValid()) Stage = EStage::Over;
}

int32 AAHChapel::GetLeft() const
{
    int32 N = 0;
    for (const AAHHooded* One : Five) N += One && One->Who != HimNumber && One->IsAlive() ? 1 : 0;
    return N;
}

int32 AAHChapel::Borrow() const
{
    // something you've heard already, if there's anything: that's the point of it
    TArray<int32> Heard;
    for (const AAHHooded* One : Five) if (One && One->Who != HimNumber && One->Said > 1) Heard.Add(One->Who);
    return Heard.Num() ? Heard[FMath::RandRange(0, Heard.Num() - 1)] : FMath::RandRange(0, 3);
}

bool AAHChapel::Sees(const AMyFPSPawn* You, const FVector& Where) const
{
    const FVector Eye = You->GetPawnViewLocation(), Way = Where - Eye;
    if (FVector::DotProduct(You->GetViewRotation().Vector(), Way.GetSafeNormal()) < 0.42)
    {
        return false;
    }
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ChapelSees), false, You);
    for (const AAHHooded* One : Five) if (One) Params.AddIgnoredActor(One);
    FHitResult Hit;
    return !GetWorld()->LineTraceSingleByChannel(Hit, Eye, Where, ECC_Visibility, Params);
}

bool AAHChapel::Move(AMyFPSPawn* You)
{
    AAHHooded* It = Him.Get();
    if (!It || !You || Sees(You, It->Face()))
    {
        return false;
    }
    // Nearer. Not so near that you'd feel it happen
    int32 Best = INDEX_NONE;
    double BestOff = FVector::Dist2D(It->GetActorLocation(), You->GetActorLocation()) - 40.;
    for (int32 i = 0; i < Spare.Num(); ++i)
    {
        const FVector At = Spare[i].GetLocation();
        const double Off = FVector::Dist2D(At, You->GetActorLocation());
        if (Off < 150. || Off > BestOff || Sees(You, At + FVector(0.f, 0.f, 110.f))) continue;
        Best = i;
        BestOff = Off;
    }
    if (Best == INDEX_NONE)
    {
        return false;
    }
    const FTransform Old = It->GetActorTransform();
    const bool bWasPew = It->Seat != EAHSeat::Kneel;
    It->SetActorTransform(Spare[Best], false, nullptr, ETeleportType::TeleportPhysics);
    if (!bWasPew) It->SetSeat(EAHSeat::Sit);
    if (bWasPew) Spare[Best] = Old;
    else Spare.RemoveAtSwap(Best);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Hood_Shift"), 2), It->GetActorLocation() + FVector(0.f, 0.f, 50.f), 0.4f, FMath::FRandRange(0.9f, 1.05f), 1200.f);
    return true;
}

void AAHChapel::Eat()
{
    TArray<AAHHooded*> Can;
    for (AAHHooded* One : Five) if (One && One->Who != HimNumber && One->IsAlive()) Can.Add(One);
    if (Can.Num())
    {
        Can[FMath::RandRange(0, Can.Num() - 1)]->Empty();
    }
}

void AAHChapel::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    AMyFPSPawn* You = HoodYou(this);
    if (!You)
    {
        return;
    }
    const float Time = static_cast<float>(GetWorld()->GetTimeSeconds());
    const bool bHere = FVector::Dist2D(You->GetActorLocation(), GetActorLocation()) < Reach;

    if (Stage == EStage::Waiting)
    {
        if (bHere && !bTold)
        {
            bTold = true;
            You->Suggest(TEXT("Four names in the book by the door. Five of them sitting there"), 6.f);
        }
        const AAHRoutine* Hours = AAHRoutine::Get(this);
        const bool bDark = Hours && Hours->IsNight();
        if (bDark && !bNight)
        {
            NextMove = Time + FMath::FRandRange(7.f, 15.f);
            bCameTonight = false;
        }
        if (bDark)
        {
            bCameTonight |= bHere;
            if (bHere && Time > NextMove) NextMove = Time + (Move(You) ? FMath::FRandRange(15.f, 26.f) : 0.7f);
        }
        // Nobody was there to see. In the morning there's one fewer
        if (!bDark && bNight && !bCameTonight && bTold)
        {
            Eat();
            if (GetLeft() == 0) LetOut(false);
        }
        bNight = bDark;
    }
    else if (Stage == EStage::Over && Thanks > 0.f && Time > Thanks)
    {
        // one at a time
        int32 Count = 0;
        for (AAHHooded* One : Five)
        {
            if (!One || One->Who == HimNumber || !One->IsAlive() || Count++ != Thanked) continue;
            One->Say(2);
            One->Said = 3;
            constexpr EAHPickupType Gift[4] = { EAHPickupType::Bandage, EAHPickupType::Magazine, EAHPickupType::Tin, EAHPickupType::Magazine };
            AAHPickup::Drop(GetWorld(), Gift[One->Who], Aisle + FVector(40.f * static_cast<float>(Thanked) - 60.f, 18.f * static_cast<float>(Thanked % 2), 20.f));
            break;
        }
        Thanks = ++Thanked < GetLeft() ? Time + 5.5f : 0.f;
    }
}

void AAHChapel::LetOut(bool bFoundOut)
{
    AAHHooded* It = Him.Get();
    if (Stage != EStage::Waiting || !It)
    {
        return;
    }
    Stage = EStage::Loose;
    const FVector At = It->GetActorLocation();
    const bool bPew = It->Seat != EAHSeat::Kneel;
    It->Empty();
    // up on his feet in the gap in front of the seat
    FActorSpawnParameters How;
    How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
    const AMyFPSPawn* You = HoodYou(this);
    const FVector Stand = At + (bPew ? It->GetActorForwardVector() * 52.f : FVector::ZeroVector) + FVector(0.f, 0.f, 92.f);
    const FRotator Look(0.f, You ? static_cast<float>((You->GetActorLocation() - Stand).Rotation().Yaw) : 0.f, 0.f);
    if (AAHExtra* Up = GetWorld()->SpawnActor<AAHExtra>(AAHExtra::StaticClass(), Stand, Look, How)) Up->Rise(bFoundOut);
    if (You && You->GetBodycamLens() && FVector::Dist(You->GetActorLocation(), At) < 900.) You->GetBodycamLens()->ForceGlitch(0.8f, true);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Hood_Off"), 2), At + FVector(0.f, 0.f, 100.f), 1.f, 1.f, 2000.f);
}

void AAHChapel::Unmask(AAHHooded* It)
{
    if (Stage != EStage::Waiting || !It)
    {
        return;
    }
    AMyFPSPawn* You = HoodYou(this);
    if (!bWarned)
    {
        // it's somebody's face. You get to think about it once
        bWarned = true;
        if (You) You->Suggest(TEXT("If it's not him, he'll have seen a face. Be sure"), 5.f);
        return;
    }
    if (It == Him.Get())
    {
        LetOut(true);
        return;
    }
    if (You) You->Hear(FString::Printf(TEXT("That was %s"), HoodName[It->Who]), 5.f);
    It->Die();
    LetOut(false);
}

void AAHChapel::Hurt(AAHHooded* It)
{
    if (It == Him.Get())
    {
        LetOut(true);
        return;
    }
    if (AMyFPSPawn* You = HoodYou(this)) You->Hear(FString::Printf(TEXT("That was %s"), HoodName[It->Who]), 5.f);
    It->Die();
    LetOut(false);
}

void AAHChapel::ExtraDied()
{
    Stage = EStage::Over;
    Thanked = 0;
    Thanks = GetLeft() > 0 ? static_cast<float>(GetWorld()->GetTimeSeconds()) + 4.f : 0.f;
}

void AAHChapel::Try(const FString& What)
{
    if (What == TEXT("move"))
    {
        const bool bMoved = Move(HoodYou(this));
        UE_LOG(LogTemp, Display, TEXT("[chapel] moved: %d"), bMoved ? 1 : 0);
    }
    else if (What == TEXT("eat")) Eat();
    else if (What == TEXT("right")) LetOut(true);
    else if (What == TEXT("wrong"))
    {
        bWarned = true;
        for (AAHHooded* One : Five) if (One && One->Who != HimNumber && One->IsAlive()) { Unmask(One); break; }
    }
    for (const AAHHooded* One : Five)
    {
        if (One) UE_LOG(LogTemp, Display, TEXT("[chapel] %s is %s at %.1f %.1f%s"), *One->GetActorNameOrLabel(), One->Who == HimNumber ? TEXT("HIM") : HoodName[One->Who],
            One->GetActorLocation().X / 100., -One->GetActorLocation().Y / 100., One->IsAlive() ? TEXT("") : TEXT(", gone"));
    }
}

// ------------------------------------------------------------------ him

AAHExtra::AAHExtra()
{
    Wearing = TEXT("Extra");
    MaxHealth = 230.f;
    MoveSpeed = 330.f;
    AttackDamage = 21.f;
    AttackRange += 15.f;
    ScreamTime = 0.f;
    VoicePitch = 0.9f;
    PatrolRadius = 700.f;
    if (UCharacterMovementComponent* Legs = GetCharacterMovement()) Legs->MaxStepHeight = 100.f;        // over the pews, not round them
}

void AAHExtra::Rise(bool bFoundOut)
{
    Stunned = bFoundOut ? 2.6f : 0.35f;
    if (!bFoundOut) CurrentHealth = MaxHealth = MaxHealth * 1.3f;
    SetTestMode(false, true);
    NextLine = Clock() + Stunned + 2.f;
}

FVector AAHExtra::Inner(FVector* Out) const
{
    const USkeletalMeshComponent* Skel = GetMesh();
    const FVector Fwd = GetActorForwardVector();
    if (Out) *Out = Fwd;
    return Skel && Skel->DoesSocketExist(TEXT("spine_04")) ? Skel->GetSocketLocation(TEXT("spine_04")) + Fwd * 13.f + FVector(0.f, 0.f, 6.f) : GetActorLocation() + Fwd * 13.f + FVector(0.f, 0.f, 45.f);
}

void AAHExtra::Tick(float DeltaTime)
{
    if (!IsDead() && Stunned > 0.f)
    {
        Stunned -= DeltaTime;
        if (Stunned <= 0.f)
        {
            SetTestMode(false, false);
            Hunt(3.f);
        }
    }
    Super::Tick(DeltaTime);
    if (IsDead() || Stunned > 0.f)
    {
        return;
    }
    AMyFPSPawn* Prey = You();
    if (!Prey)
    {
        return;
    }
    if (!bHinted && FVector::Dist(Prey->GetActorLocation(), GetActorLocation()) < 420.)
    {
        bHinted = true;
        Prey->Suggest(TEXT("There's somebody in his chest"), 4.f);
    }
    // the others' words, while he looks for you
    if (Clock() > NextLine)
    {
        NextLine = Clock() + FMath::FRandRange(6.f, 12.f);
        const int32 Which = FMath::RandRange(0, 3);
        Say(*FString::Printf(TEXT("SW_Q_Hood_4_B%d"), Which), HoodSecond[Which], 3.f, GetActorLocation() + FVector(0.f, 0.f, 70.f));
    }
    if (GetHealth01() < 0.6f && Clock() > NextDrip)
    {
        NextDrip = Clock() + FMath::FRandRange(0.3f, 0.9f);
        if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(Inner(), GetActorForwardVector() * 30.f, 2, 0.3f);
    }
}

float AAHExtra::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
    {
        const FHitResult& Hit = static_cast<const FPointDamageEvent&>(DamageEvent).HitInfo;
        FVector Out;
        const FVector Way = Hit.ImpactPoint - Inner(&Out);
        const bool bIn = Way.Size() < 24. && FVector::DotProduct(Hit.ImpactPoint - GetActorLocation(), Out) > 0.;
        DamageAmount *= bIn ? ChestScale : RestScale;
        if (bIn && !IsDead())
        {
            // that one's not his voice
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Hood_Inner"), 2), Hit.ImpactPoint, 1.f, FMath::FRandRange(0.95f, 1.05f), 3000.f);
        }
    }
    return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void AAHExtra::OnDeath()
{
    const bool bFirst = !IsDead();
    Super::OnDeath();
    if (AAHChapel* It = bFirst ? AAHChapel::Get(this) : nullptr) It->ExtraDied();
}
