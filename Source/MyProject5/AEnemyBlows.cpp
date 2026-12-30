// AEnemyBlows.cpp
// How anything on two legs hits you (Docs/ATTACKS.md): a warning you can see and hear, a hit that has to touch you to count, and a moment
// afterwards when it's off balance and it's your turn. Who does what: AHMoves.cpp.

#include "AEnemy.h"
#include "AHDying.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "AHMetaHumanBodyComponent.h"
#include "AHMoves.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"
#include "DrawDebugHelpers.h"

static TAutoConsoleVariable<int32> CVarDebugBlows(TEXT("ah.DebugBlows"), 0, TEXT("1 = draw what's coming at you, and say what became of it."), ECVF_Cheat);

namespace AHBlowsLocal
{
    /** Same order as EAHPart. */
    const TCHAR* const PartBones[5] = { TEXT("hand_l"), TEXT("hand_r"), TEXT("head"), TEXT("foot_l"), TEXT("foot_r") };
    const TCHAR* const PartBefore[5] = { TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("neck_01"), TEXT("calf_l"), TEXT("calf_r") };
    /** Feet and heads aren't fists. */
    const float PartSize[5] = { 0.f, 0.f, 3.f, 1.f, 1.f };
    constexpr int32 BlowsAtOnce = 2;
    /** It's already going when it lets go: the step in starts this long before (s). */
    constexpr float StepsEarly = 0.09f;
    constexpr float YourRadius = 19.f;

    uint8 OtherHand(uint8 With)
    {
        using namespace EAHPart;
        return static_cast<uint8>(((With & HandL) ? HandR : 0) | ((With & HandR) ? HandL : 0) | (With & Head) | ((With & FootL) ? FootR : 0) | ((With & FootR) ? FootL : 0));
    }

    /** For anything with its own way of doing things: it still has to warn you. */
    const FAHSwing& PlainSwing()
    {
        static FAHSwing S;
        S.Name = TEXT("Plain");
        S.Tell = 0.6f;
        S.Fast = 0.16f;
        S.Open = 0.6f;
        S.Far = 168.f;
        S.Lunge = 40.f;
        S.Reach = 105.f;
        S.Push = 160.f;
        S.With = 0;
        return S;
    }
}
using namespace AHBlowsLocal;

// ------------------------------------------------------------------ for trying them out

static FAutoConsoleCommandWithWorldAndArgs CmdFight(TEXT("ah.Fight"), TEXT("Puts somebody in front of you: a class without the A (Enemy, SmartEnemy, AHWarden, AHStarved, AHResident1...), how many, how far (m), 1 = it can't hurt you, 2 = and it just stands there"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        const APawn* You = UGameplayStatics::GetPlayerPawn(World, 0);
        if (!You || Args.Num() == 0) return;
        FString Name = Args[0];
        int32 Which = INDEX_NONE;
        if (Name.StartsWith(TEXT("AHResident")) && Name.Len() > 10)
        {
            Which = FCString::Atoi(*Name.Mid(10));
            Name = TEXT("AHResident");
        }
        UClass* Class = FindFirstObject<UClass>(*Name, EFindFirstObjectOptions::NativeFirst);
        if (!Class || !Class->IsChildOf(AEnemy::StaticClass()))
        {
            UE_LOG(LogTemp, Warning, TEXT("[fight] nobody called %s"), *Name);
            return;
        }
        const int32 Count = Args.Num() > 1 ? FMath::Clamp(FCString::Atoi(*Args[1]), 1, 8) : 1;
        const float Far = Args.Num() > 2 ? FCString::Atof(*Args[2]) * 100.f : 500.f;
        const FVector Fwd = FRotator(0.f, You->GetViewRotation().Yaw, 0.f).Vector(), Right = FVector::CrossProduct(FVector::UpVector, Fwd);
        for (int32 i = 0; i < Count; ++i)
        {
            const FTransform At((-Fwd).Rotation(), You->GetActorLocation() + Fwd * Far + Right * (110.f * (static_cast<float>(i) - 0.5f * static_cast<float>(Count - 1))) + FVector(0.f, 0.f, 12.f));
            AEnemy* It = World->SpawnActorDeferred<AEnemy>(Class, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
            if (!It) continue;
            if (Which != INDEX_NONE)
            {
                if (FEnumProperty* Who = FindFProperty<FEnumProperty>(Class, TEXT("Who"))) Who->GetUnderlyingProperty()->SetIntPropertyValue(Who->ContainerPtrToValuePtr<void>(It), static_cast<int64>(Which));
            }
            It->FinishSpawning(At);
            const int32 How = Args.Num() > 3 ? FCString::Atoi(*Args[3]) : 0;
            It->SetTestMode(How > 0, How > 1);
            if (!It->GetController()) It->SpawnDefaultController();
            if (How < 2) It->Sic();
        }
    }));

static FAutoConsoleCommandWithWorldAndArgs CmdBlow(TEXT("ah.Blow"), TEXT("The nearest one that isn't busy does that, now (AHMoves.cpp: Overhead, Swipe, Lunge, Baton...)"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        const APawn* You = UGameplayStatics::GetPlayerPawn(World, 0);
        const FAHSwing* Swing = Args.Num() ? AHMoves::Swing(FName(*Args[0])) : nullptr;
        AEnemy* Best = nullptr;
        for (TActorIterator<AEnemy> It(World); It; ++It)
        {
            if (!It->IsDead() && !It->IsInBlow() && You && (!Best || FVector::DistSquared(It->GetActorLocation(), You->GetActorLocation()) < FVector::DistSquared(Best->GetActorLocation(), You->GetActorLocation()))) Best = *It;
        }
        if (Best && Swing) Best->Try(*Swing);
    }));

// ------------------------------------------------------------------ what it could do

const FAHManners* AEnemy::GetManners() const
{
    if (MovesLike.IsNone()) return nullptr;
    static const FName Crawls(TEXT("Crawler")), Plain(TEXT("Husk"));
    return AHMoves::Manners(bCrawler && MovesLike == Plain ? Crawls : MovesLike, OwnSeed);
}

const FAHSwing* AEnemy::GetSwing(int32& OutSerial, bool& bOutMirror, float& OutSeconds) const
{
    OutSerial = Hitting.Serial;
    bOutMirror = Hitting.bMirror;
    OutSeconds = 0.f;
    if (!Hitting.What || !Hitting.What->Move) return nullptr;
    const FAHSwing& S = *Hitting.What;
    switch (Hitting.Stage)
    {
    case EAHBlow::Tell:
    {
        // back quickly, and then it hangs there. That's the bit you're meant to see
        const float U = FMath::Clamp(Hitting.In / FMath::Max(Hitting.Tell, 0.05f), 0.f, 1.f);
        OutSeconds = FMath::Lerp(S.From, S.Go, 1.f - FMath::Pow(1.f - U, 2.3f));
        break;
    }
    case EAHBlow::Strike:
        OutSeconds = FMath::Lerp(S.Go, S.There, FMath::Pow(FMath::Clamp(Hitting.In / FMath::Max(S.Fast, 0.03f), 0.f, 1.f), 1.25f));
        break;
    default:
    {
        // at the pace it was done at. It used to be spread over all the time it can't hit you for, and that was a statue holding a stick out
        if (IsSwingSpent()) return nullptr;
        OutSeconds = Hitting.bHolding ? S.There : FMath::Min(S.Done, S.There + Hitting.In * 1.1f);
        break;
    }
    }
    return Hitting.What;
}

bool AEnemy::IsSwingSpent() const
{
    if (!Hitting.What || Hitting.Stage != EAHBlow::Open || Hitting.bHolding || !Hitting.What->Move) return false;
    return Hitting.In * 1.1f >= (Hitting.What->Done - Hitting.What->There) * 0.8f;
}

float AEnemy::GetWeight(float& OutSide, float& OutHow) const
{
    OutSide = 0.f;
    OutHow = Hitting.How;
    if (!Hitting.What) return 0.f;
    const FAHSwing& S = *Hitting.What;
    const uint8 With = Hitting.bMirror ? OtherHand(S.With) : S.With, Arms = With & EAHPart::Hands;
    const bool bKick = (With & (EAHPart::FootL | EAHPart::FootR)) != 0;
    OutSide = Arms == EAHPart::HandR ? 1.f : Arms == EAHPart::HandL ? -1.f : 0.f;
    if (bKick) OutHow *= -0.55f;                // the other way about: the top half goes back when the leg goes out
    switch (Hitting.Stage)
    {
    case EAHBlow::Tell:
    {
        // back onto the back foot, and it goes on drawing back, slower and slower, for as long as it hangs on to it
        const float U = FMath::Clamp(Hitting.In / FMath::Max(Hitting.Tell, 0.05f), 0.f, 1.f);
        return -(0.86f * FMath::SmoothStep(0.02f, 0.62f, U) + 0.22f * U);
    }
    case EAHBlow::Strike:
        // the hips start it and the arm's last
        return FMath::Lerp(-1.08f, 1.f, FMath::SmoothStep(0.f, 1.f, FMath::Pow(FMath::Clamp(Hitting.In / FMath::Max(S.Fast * 0.9f, 0.03f), 0.f, 1.f), 0.8f)));
    default:
        if (Hitting.bHolding) return 0.6f;
        // it's still going when there's nothing left to hit, and then it catches itself
        return Hitting.In < 0.09f ? 1.f + 2.2f * Hitting.In : 1.2f * FMath::Exp(-4.6f * (Hitting.In - 0.09f)) * FMath::Cos(4.2f * (Hitting.In - 0.09f));
    }
}

float AEnemy::GetAim(FVector& OutAt, uint8& OutWith) const
{
    if (BentOver > 0.5f && PlayerPawn)
    {
        // it wants to see whether you'll do anything
        OutAt = PlayerPawn->GetPawnViewLocation() + FVector(0.f, 0.f, 9.f);
        OutWith = HasLost(EAHLimb::UpperArmR) || HasLost(EAHLimb::ForearmR) ? EAHPart::HandL : EAHPart::HandR;
        return 0.92f * FMath::SmoothStep(0.95f, 2.5f, StoodOver);
    }
    if (!Hitting.What || !Hitting.bLocked || Hitting.What->With == 0) return 0.f;
    OutAt = Hitting.Aim;
    OutWith = Hitting.bMirror ? OtherHand(Hitting.What->With) : Hitting.What->With;
    if (Hitting.Stage == EAHBlow::Strike) return FMath::SmoothStep(0.f, 1.f, Hitting.In / FMath::Max(Hitting.What->Fast, 0.03f));
    if (Hitting.bHolding && PlayerPawn)
    {
        OutAt = PlayerPawn->GetPawnViewLocation() - FVector(0.f, 0.f, 24.f);
        OutWith = EAHPart::Hands;
        return 1.f;
    }
    if (Hitting.Stage == EAHBlow::Open) return FMath::Clamp(1.f - Hitting.In / 0.16f, 0.f, 1.f);
    return 0.f;
}

bool AEnemy::IsArmComing(bool bLeft) const
{
    if (!Hitting.What || Hitting.Stage == EAHBlow::Open || (Hitting.Stage == EAHBlow::Tell && Hitting.Tell - Hitting.In > 0.5f)) return false;
    const uint8 With = Hitting.bMirror ? OtherHand(Hitting.What->With) : Hitting.What->With;
    return (With & (bLeft ? EAHPart::HandL : EAHPart::HandR)) != 0;
}

float AEnemy::EngageRange() const
{
    return NextSwing ? FMath::Max(AttackRange, NextSwing->Far * Big() * 0.94f) : AttackRange;
}

const FAHSwing* AEnemy::PickSwing(float Dist)
{
    const FAHManners* Ways = GetManners();
    if (!Ways || !HumanBody || !HumanBody->IsApplied())
    {
        return &PlainSwing();
    }
    // an arm that's broken, or on the floor over there, is no use to it
    const bool bArm[2] = { !bArmBroken[0] && !HasLost(EAHLimb::UpperArmL) && !HasLost(EAHLimb::ForearmL), !bArmBroken[1] && !HasLost(EAHLimb::UpperArmR) && !HasLost(EAHLimb::ForearmR) };
    const FAHSwing* Best = nullptr;
    float BestScore = 0.f;
    for (const TCHAR* Name : Ways->Swings)
    {
        const FAHSwing* S = Name ? AHMoves::Swing(FName(Name)) : nullptr;
        if (!S) continue;
        const uint8 Arms = S->With & EAHPart::Hands;
        if (Arms == EAHPart::Hands ? !(bArm[0] || bArm[1]) : Arms != 0 && !(bArm[0] || bArm[1])) continue;
        if ((S->With & (EAHPart::FootL | EAHPart::FootR)) && (bLegBroken[0] || bLegBroken[1])) continue;
        if (Dist > 0.f && Dist < S->Near * Big()) continue;
        const float Short = Dist > 0.f ? FMath::Max(0.f, Dist - S->Far * Big()) : 0.f;
        const float Score = FMath::FRandRange(0.35f, 1.f) * (LastSwing == S->Name ? 0.4f : 1.f) / (1.f + Short / 90.f);
        if (Score > BestScore)
        {
            BestScore = Score;
            Best = S;
        }
    }
    return Best;
}

bool AEnemy::MayStart() const
{
    int32 Busy = 0;
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
    {
        if (*It == this || !It->Hitting.What || !PlayerPawn || FVector::DistSquared(It->GetActorLocation(), PlayerPawn->GetActorLocation()) > FMath::Square(750.)) continue;
        if (It->Hitting.Stage == EAHBlow::Tell && It->Hitting.In < 0.38f) return false;       // not in step
        if (It->Hitting.Stage != EAHBlow::Open) ++Busy;
    }
    return Busy < BlowsAtOnce;
}

void AEnemy::Sic()
{
    PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
    if (bDead || !PlayerPawn) return;
    Awareness = 1.f;
    LastSeenPlayerLocation = PlayerPawn->GetActorLocation();
    LastSeenTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    SwitchState(EAIState::Chase);
}

void AEnemy::Try(const FAHSwing& Swing)
{
    if (!PlayerPawn) PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
    if (bDead || BodyState != EAHBodyState::Animated || !PlayerPawn) return;
    Awareness = 1.f;
    LastSeenPlayerLocation = PlayerPawn->GetActorLocation();
    LastSeenTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    SwitchState(EAIState::Attack);
    StartBlow(Swing);
    Hitting.bForced = true;
}

// ------------------------------------------------------------------ doing it

void AEnemy::StartBlow(const FAHSwing& Swing)
{
    const int32 Serial = Hitting.Serial + 1;
    Hitting = FBlow();
    Hitting.Serial = Serial;
    Hitting.What = &Swing;
    Hitting.Stage = EAHBlow::Tell;
    // it isn't a machine: a bit quicker, a bit slower, and now and then it hangs on to it to see what you'll do
    Hitting.Tell = FMath::Max(0.5f, Swing.Tell * FMath::FRandRange(0.94f, 1.12f)) + (FMath::FRand() < 0.18f ? FMath::FRandRange(0.18f, 0.5f) : 0.f);
    Hitting.Open = Swing.Open * FMath::FRandRange(0.9f, 1.15f);
    Hitting.How = FMath::FRandRange(0.75f, 1.3f);
    switch (FMath::RandRange(0, 4))
    {
    case 0: Hitting.After = FVector2D(-FMath::FRandRange(25.f, 45.f), FMath::FRandRange(-30.f, 30.f)); break;                       // gives a bit of ground. (It never just stands there: four tenths of a second of that and it's a statue)
    case 1: Hitting.After = FVector2D(-FMath::FRandRange(55.f, 95.f), 0.f); break;                                                  // out of your reach again
    case 2: Hitting.After = FVector2D(FMath::FRandRange(20.f, 50.f), 0.f); break;                                                   // still coming
    default: Hitting.After = FVector2D(FMath::FRandRange(-35.f, 10.f), FMath::FRandRange(45.f, 80.f) * (FMath::RandBool() ? 1.f : -1.f)); break;       // round you
    }
    // which hand? Whichever's left
    const uint8 Arms = Swing.With & EAHPart::Hands;
    const bool bOneHand = Arms == EAHPart::HandL || Arms == EAHPart::HandR || (Swing.With & EAHPart::Hands) == 0;
    const bool bMove = Swing.Move && Swing.Move[0] != TEXT('*');
    if (bMove && Swing.bOther)
    {
        Hitting.bMirror = true;
    }
    else if (bMove && bOneHand)
    {
        const FAHManners* Ways = GetManners();
        Hitting.bMirror = Ways && Ways->bEitherWay && FMath::RandBool();
        const int32 Uses = (Arms == EAHPart::HandL) != Hitting.bMirror ? 0 : 1;
        const bool bGone = Uses == 0 ? bArmBroken[0] || HasLost(EAHLimb::UpperArmL) || HasLost(EAHLimb::ForearmL) : bArmBroken[1] || HasLost(EAHLimb::UpperArmR) || HasLost(EAHLimb::ForearmR);
        if (Arms != 0 && bGone) Hitting.bMirror = !Hitting.bMirror;
    }
    Hitting.Pace = FMath::Clamp(static_cast<float>(FVector::DotProduct(GetVelocity(), GetActorForwardVector())), 0.f, 260.f);
    Glide(true);
    LastAttackTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    LastSwing = Swing.Name;
    if (USkeletalMeshComponent* Skel = GetMesh())
    {
        // it has to be where it says it is, whether you're looking or not
        Skel->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    }
    OnTell(Swing);
}

void AEnemy::Glide(bool bOn)
{
    UCharacterMovementComponent* Move = GetCharacterMovement();
    if (bOn == bGliding || !Move) return;
    bGliding = bOn;
    if (bOn)
    {
        bGlideSeparate = Move->bUseSeparateBrakingFriction;
        GlideFriction = Move->BrakingFriction;
        GlideBraking = Move->BrakingDecelerationWalking;
        Move->bUseSeparateBrakingFriction = true;
        Move->BrakingFriction = 0.f;
        Move->BrakingDecelerationWalking = 0.f;
    }
    else
    {
        Move->bUseSeparateBrakingFriction = bGlideSeparate;
        Move->BrakingFriction = GlideFriction;
        Move->BrakingDecelerationWalking = GlideBraking;
    }
}

void AEnemy::EndBlow(float Rest)
{
    Glide(false);
    Hitting.What = nullptr;
    Hitting.Stage = EAHBlow::None;
    RestUntil = static_cast<float>(GetWorld()->GetTimeSeconds()) + Rest;
    NextSwing = nullptr;
    if (USkeletalMeshComponent* Skel = GetMesh(); Skel && HumanBody && HumanBody->IsApplied())
    {
        Skel->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
    }
}

void AEnemy::CancelBlow(float Rest)
{
    if (Hitting.What) EndBlow(Rest);
}

float AEnemy::GetStaggerLeft() const
{
    return FMath::Max(0.f, StaggerUntil - static_cast<float>(GetWorld()->GetTimeSeconds()));
}

void AEnemy::Stagger(float Seconds, const FVector& Push)
{
    if (bDead || BodyState != EAHBodyState::Animated) return;
    CancelBlow(0.25f);
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    LastStaggerTime = Now;
    StaggerUntil = FMath::Max(StaggerUntil, Now + Seconds);
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->Velocity *= 0.2f;
        Move->AddImpulse(FVector(Push.X, Push.Y, 0.f), true);
    }
}

void AEnemy::OnTell(const FAHSwing& Swing)
{
    if (AMyFPSPawn* Player = Cast<AMyFPSPawn>(PlayerPawn); Player && !bHarmless) Player->TeachGuard();
    // you hear it before it happens
    Voice(TEXT("SW_Enemy_Attack"), 1.f, 3000.f, true);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Cloth_Grab"), 0), GetActorLocation() + FVector(0.f, 0.f, 40.f), bHasVoice ? 0.5f : 1.f, FMath::FRandRange(0.72f, 0.86f), 1500.f);
}

void AEnemy::OnStrike(const FAHSwing& Swing)
{
    const float Heavy = FMath::Clamp((Swing.Hurts - 0.7f) / 1.1f, 0.f, 1.f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Melee_Whoosh"), 2), GetActorLocation() + GetActorForwardVector() * 45.f + FVector(0.f, 0.f, 45.f),
        FMath::Lerp(0.55f, 0.95f, Heavy), FMath::Lerp(1.15f, 0.68f, Heavy) * FMath::FRandRange(0.94f, 1.06f), 1600.f);
}

void AEnemy::LockOn()
{
    const FAHSwing& S = *Hitting.What;
    Hitting.bLocked = true;
    const FVector Me = GetActorLocation();
    FVector To = PlayerPawn ? PlayerPawn->GetActorLocation() - Me : GetActorForwardVector() * 100.f;
    To.Z = 0.f;
    const float Dist = static_cast<float>(To.Size());
    Hitting.Way = Dist > 1.f ? To / Dist : GetActorForwardVector();
    Hitting.Rush = FMath::Clamp(Dist - S.Reach * Big(), 0.f, S.Lunge * Big()) / FMath::Max(S.Fast + StepsEarly, 0.05f);
    if (const AMyFPSPawn* Player = Cast<AMyFPSPawn>(PlayerPawn))
    {
        const FVector Feet = Player->GetFeetLocation(), Eye = Player->GetPawnViewLocation();
        static const float High[4] = { 0.93f, 0.74f, 0.58f, 0.27f };
        Hitting.Aim = FMath::Lerp(Feet, Eye, High[FMath::Clamp(S.Aims, 0, 3)]) + Hitting.Way * 8.f;
    }
    else
    {
        Hitting.Aim = Me + Hitting.Way * Dist;
    }
    Glide(S.Leaps <= 0.f);
    if (S.Leaps > 0.f)
    {
        const float InAir = 2.f * S.Leaps / 980.f;
        LaunchCharacter(Hitting.Way * (FMath::Clamp(Dist - S.Reach * Big(), 40.f, S.Lunge * Big()) / InAir) + FVector(0.f, 0.f, S.Leaps), true, true);
    }
}

void AEnemy::TickBlow(float DeltaTime)
{
    const FAHSwing& S = *Hitting.What;
    AMyFPSPawn* Player = Cast<AMyFPSPawn>(PlayerPawn);
    UCharacterMovementComponent* Move = GetCharacterMovement();
    if (!Player || Player->IsDead() || !Move)
    {
        EndBlow(1.f);
        return;
    }
    if (bSidling)
    {
        bSidling = false;
        Move->bOrientRotationToMovement = bOriented;
    }
    Hitting.In += DeltaTime;
    const float Dist = static_cast<float>(FVector::Dist2D(GetActorLocation(), Player->GetActorLocation()));
    const bool bAirborne = Move->IsFalling();

    if (Hitting.Stage == EAHBlow::Tell)
    {
        if (!Hitting.bLocked)
        {
            // it turns with you, up to a point, and comes on a bit
            FaceAt(Player->GetActorLocation(), 235.f, DeltaTime);
            const float Want = (S.Reach + S.Lunge * 0.55f) * Big(), Left = 1.f - Hitting.In / FMath::Max(Hitting.Tell, 0.1f);
            const float Speed = FMath::Clamp((Dist - Want) * 3.f, 0.f, 150.f * FMath::Clamp(Left * 1.6f, 0.f, 1.f));
            const FVector Fwd = GetActorForwardVector();
            Hitting.Pace = FMath::FInterpTo(Hitting.Pace, Speed, DeltaTime, 7.f);
            Move->Velocity = FVector(Fwd.X * Hitting.Pace, Fwd.Y * Hitting.Pace, Move->Velocity.Z);
            if (Hitting.In >= Hitting.Tell - StepsEarly) LockOn();
        }
        if (Hitting.bLocked && S.Leaps <= 0.f)
        {
            Move->Velocity = FVector(Hitting.Way.X * Hitting.Rush, Hitting.Way.Y * Hitting.Rush, Move->Velocity.Z);
        }
        if (Hitting.In >= Hitting.Tell)
        {
            Hitting.Stage = EAHBlow::Strike;
            Hitting.In = 0.f;
            Hitting.bWas = false;
            OnStrike(S);
        }
        return;
    }

    FVector At;
    if (Hitting.Stage == EAHBlow::Strike)
    {
        if (S.Leaps <= 0.f && !Hitting.bMet)
        {
            Move->Velocity = FVector(Hitting.Way.X * Hitting.Rush, Hitting.Way.Y * Hitting.Rush, Move->Velocity.Z);
        }
        else
        {
            Glide(false);
        }
        if (!Hitting.bMet && SweepBlow(Player, DeltaTime, At))
        {
            Land(Player, At);
            if (!Hitting.What) return;
        }
        if (S.bThrough && S.With == EAHPart::Hands && Hitting.In >= S.Fast)
        {
            // two fists and everything behind them, on the floor
            const FVector Down = GetActorLocation() + GetActorForwardVector() * 70.f * Big() - FVector(0.f, 0.f, 80.f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Concrete"), 3), Down, 1.f, 0.55f, 4000.f);
            if (Dist < 420.f) Player->AddViewKick(FMath::GetMappedRangeValueClamped(FVector2f(90.f, 420.f), FVector2f(6.f, 1.f), Dist));
            if (UAHFxComponent* Fx = AHLimbs::Fx(this)) for (int32 i = 0; i < 5; ++i) Fx->Puff(Down + FMath::VRand() * 22.f, FMath::VRand() * 80.f + FVector(0.f, 0.f, 30.f), 7.f, 60.f, 1.4f, 0.3f, FLinearColor(0.4f, 0.37f, 0.33f));
            ReportNoise(this, Down, 1500.f, this);
        }
        // something in the air comes down when it comes down
        if (Hitting.In >= S.Fast && !(S.Leaps > 0.f && bAirborne && Hitting.In < S.Fast + 0.5f))
        {
            Hitting.Stage = EAHBlow::Open;
            Hitting.In = 0.f;
            Glide(false);
        }
        return;
    }

    // ---- open: whatever it was doing, it's done it, and it can't do anything else yet
    if (Hitting.bHolding)
    {
        if (Player->GetGrabber() == this)
        {
            // face to face: the tall ones come down to you, and your head's pulled round to look at it
            const FVector Eye = Player->GetPawnViewLocation(), Face = GetFaceAt();
            HoldDown = FMath::Clamp(HoldDown + 3.2f * DeltaTime * FMath::Clamp(static_cast<float>(Face.Z - Eye.Z - 7.) / 30.f, -1.f, 1.f), 0.f, 1.f);
            if (AController* Turns = Player->GetController())
            {
                const FRotator To = (Face - Eye).Rotation();
                FRotator Look = Turns->GetControlRotation();
                Look.Pitch += FMath::FindDeltaAngleDegrees(FRotator::NormalizeAxis(Look.Pitch), FMath::Clamp(FRotator::NormalizeAxis(To.Pitch), -12., 38.)) * (1. - FMath::Exp(-2.6 * DeltaTime));
                Look.Yaw += FMath::FindDeltaAngleDegrees(Look.Yaw, To.Yaw) * (1. - FMath::Exp(-1.3 * DeltaTime));
                Turns->SetControlRotation(Look);
            }
            Hug(Player, 76.f + 20.f * HoldDown, DeltaTime);
            Hitting.In = FMath::Min(Hitting.In, 0.15f);        // that arm stays where it is
            OnHold(Player, DeltaTime);
            return;
        }
        // you're loose. It wasn't ready for that
        Hitting.bHolding = false;
        Stagger(0.75f, (GetActorLocation() - Player->GetActorLocation()).GetSafeNormal2D() * 150.f);
        return;
    }
    if (IsSwingSpent() && !Hitting.After.IsNearlyZero() && !bCrawler && !bAirborne)
    {
        Sidle(GetActorForwardVector() * Hitting.After.X + GetActorRightVector() * Hitting.After.Y, static_cast<float>(Hitting.After.Size()), DeltaTime);
    }
    else
    {
        Move->Velocity = FMath::VInterpTo(Move->Velocity, FVector(0.f, 0.f, Move->Velocity.Z), DeltaTime, 7.f);
    }
    OnOpen(DeltaTime);
    if (!Hitting.What) return;
    if (!Hitting.bMet && Hitting.In < 0.07f && SweepBlow(Player, DeltaTime, At))
    {
        Land(Player, At);
        if (!Hitting.What) return;
    }
    if (!Hitting.bMet && Hitting.In >= 0.07f)
    {
        Hitting.bMet = true;
        if (CVarDebugBlows.GetValueOnGameThread() > 0)
        {
            UE_LOG(LogTemp, Log, TEXT("[blow] %s: %s missed at %.0f. Nearest %.0f off, %.2f s in, %.0f in front of it, %.0f to its right, %.0f up%s"), *GetName(), S.Name, Dist,
                Hitting.Nearest, Hitting.NearestIn, Hitting.NearestAt.X, Hitting.NearestAt.Y, Hitting.NearestAt.Z, Hitting.bWall ? TEXT(" (something in the way)") : TEXT(""));
            if (const USkeletalMeshComponent* Skel = GetMesh())
            {
                const auto Mine = [&](const FVector& W) { return (GetActorTransform().InverseTransformPositionNoScale(W) + FVector(0.f, 0.f, 88.f)).ToCompactString(); };
                const int32 s = ((Hitting.bMirror ? OtherHand(S.With) : S.With) & EAHPart::HandL) ? 0 : 1;
                UE_LOG(LogTemp, Log, TEXT("[blow]   its hips %s, shoulder %s, hand %s; it wanted %s; you were at %s"), *Mine(Skel->GetSocketLocation(TEXT("pelvis"))), *Mine(Skel->GetSocketLocation(s == 0 ? TEXT("upperarm_l") : TEXT("upperarm_r"))),
                    *Mine(Skel->GetSocketLocation(PartBones[s])), *Mine(Hitting.Aim), *Mine(Player->GetActorLocation()));
            }
        }
        OnMiss(S);
        if (!Hitting.What) return;
    }
    if (Hitting.In >= Hitting.Open)
    {
        EndBlow(AttackCooldown * FMath::FRandRange(0.2f, 0.75f));
    }
}

bool AEnemy::SweepBlow(AMyFPSPawn* Player, float DeltaTime, FVector& OutAt)
{
    const FAHSwing& S = *Hitting.What;
    const FVector Feet = Player->GetFeetLocation() + FVector(0.f, 0.f, 22.f), Top = Player->GetPawnViewLocation() + FVector(0.f, 0.f, 5.f);
    const USkeletalMeshComponent* Skel = GetMesh();
    const FVector Chest = GetActorLocation() + FVector(0.f, 0.f, 35.f);
    bool bTouched = false;

    if (S.With == 0 || !Skel || !HumanBody || !HumanBody->IsApplied())
    {
        // nobody knows where its hands are: close enough, and in front of it, at the moment it gets there
        if (Hitting.In < S.Fast) return false;
        FVector To = Player->GetActorLocation() - GetActorLocation();
        const float High = static_cast<float>(FMath::Abs(To.Z));
        To.Z = 0.f;
        bTouched = To.Size() < AttackRange * 0.92f && High < 130.f && FVector::DotProduct(To.GetSafeNormal(), GetActorForwardVector()) > 0.64;
        OutAt = FMath::Lerp(Player->GetActorLocation(), Player->GetPawnViewLocation(), 0.6f) - To.GetSafeNormal() * YourRadius;
    }
    else
    {
        const uint8 With = Hitting.bMirror ? OtherHand(S.With) : S.With;
        const FVector Ahead = GetVelocity() * DeltaTime;        // the bones are a frame behind the rest of it
        const float Close = YourRadius + S.Size * FMath::Min(Big(), 1.25f);
        for (int32 p = 0; p < 5 && !bTouched; ++p)
        {
            if (!(With & (1 << p)) || !Skel->DoesSocketExist(PartBones[p])) continue;
            const FVector A = Skel->GetSocketLocation(PartBones[p]) + Ahead;
            // knuckles, not wrists; and whatever's in them
            const FVector Out = (A - Ahead - Skel->GetSocketLocation(PartBefore[p])).GetSafeNormal();
            const FVector B = A + Out * ((p < 2 ? 9.f : p == 2 ? 6.f : 12.f) + S.Longer) * Big();
            const FVector A0 = Hitting.bWas ? Hitting.Was[p][0] : A, B0 = Hitting.bWas ? Hitting.Was[p][1] : B;
            const int32 Steps = FMath::Clamp(FMath::CeilToInt32(FMath::Max(FVector::Dist(A0, A), FVector::Dist(B0, B)) / 9.), 1, 8);
            for (int32 k = 1; k <= Steps; ++k)
            {
                const double F = static_cast<double>(k) / Steps;
                const FVector a = FMath::Lerp(A0, A, F), b = FMath::Lerp(B0, B, F);
                FVector OnIt, OnYou;
                if (HitFriend(a, b, S.Size * 0.8f + PartSize[p]))
                {
                    Hitting.bMet = true;
                    return false;
                }
                FMath::SegmentDistToSegmentSafe(a, b, Feet, Top, OnIt, OnYou);
                const float Off = static_cast<float>(FVector::Dist(OnIt, OnYou)) - Close - PartSize[p];
                if (Off < Hitting.Nearest)
                {
                    Hitting.Nearest = Off;
                    Hitting.NearestIn = Hitting.In;
                    Hitting.NearestAt = GetActorTransform().InverseTransformPositionNoScale(OnIt) + FVector(0.f, 0.f, 88.f);
                }
                if (Off < 0.f)
                {
                    bTouched = true;
                    OutAt = OnYou + (OnIt - OnYou).GetClampedToMaxSize(YourRadius);
                    break;
                }
            }
            if (CVarDebugBlows.GetValueOnGameThread() > 0) DrawDebugLine(GetWorld(), A, B, bTouched ? FColor::Red : FColor::Yellow, false, 1.2f, 0, 1.5f);
            Hitting.Was[p][0] = A;
            Hitting.Was[p][1] = B;
        }
        Hitting.bWas = true;
    }
    if (!bTouched) return false;

    // not through a door, it doesn't
    FHitResult Wall;
    if (!IsWayClear(Chest, OutAt, &Wall))
    {
        if (!Hitting.bWall)
        {
            Hitting.bWall = true;
            const AHRealism::FSurfaceInfo& Info = AHRealism::Info(AHRealism::SurfaceFromHit(Wall));
            AHRealism::PlayAt(this, AHRealism::RandomVariant(Info.ImpactSound, Info.ImpactVariants), Wall.ImpactPoint, 1.f, FMath::FRandRange(0.8f, 0.95f), 2600.f);
        }
        return false;
    }
    return true;
}

bool AEnemy::IsWayClear(const FVector& From, const FVector& To, FHitResult* OutWall) const
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BlowBlocked), false, this);
    if (PlayerPawn)
    {
        Params.AddIgnoredActor(PlayerPawn);
        TArray<AActor*> Theirs;
        PlayerPawn->GetAttachedActors(Theirs);
        Params.AddIgnoredActors(Theirs);
    }
    SeePastCapsules(GetWorld(), Params);
    if (!GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params) || Cast<APawn>(Hit.GetActor())) return true;
    if (OutWall) *OutWall = Hit;
    return false;
}

bool AEnemy::HitFriend(const FVector& A, const FVector& B, float Radius)
{
    const AMyFPSPawn* Player = Cast<AMyFPSPawn>(PlayerPawn);
    if (!Player || !Hitting.What) return false;
    // something long in its hand, or somebody who's got you round the neck: otherwise they keep out of each other's way
    const AActor* Holder = Player->GetGrabber();
    if (Hitting.What->Longer <= 0.f && !Holder) return false;
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
    {
        AEnemy* Other = *It;
        if (Other == this || Other->IsDead() || Other->BodyState != EAHBodyState::Animated || (Hitting.What->Longer <= 0.f && Other != Holder)
            || FVector::DistSquared(Other->GetActorLocation(), GetActorLocation()) > FMath::Square(260.)) continue;
        const UCapsuleComponent* Cap = Other->GetCapsuleComponent();
        const float Half = Cap ? Cap->GetScaledCapsuleHalfHeight() : 88.f;
        const FVector Mid = Other->GetActorLocation();
        FVector OnIt, OnThem;
        FMath::SegmentDistToSegmentSafe(A, B, Mid - FVector(0.f, 0.f, Half - 20.f), Mid + FVector(0.f, 0.f, Half - 6.f), OnIt, OnThem);
        if (FVector::Dist(OnIt, OnThem) > Radius + 15.f) continue;
        FHitResult Hit(Other, Other->GetMesh(), OnIt, -Hitting.Way);
        Hit.ImpactPoint = OnIt;
        Hit.BoneName = OnIt.Z > Mid.Z + 55. ? Other->HeadBone : Other->ChestBone;
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, OnIt, 1.f, 2600.f);
        UGameplayStatics::ApplyPointDamage(Other, AttackDamage * Hitting.What->Hurts * 1.6f, Hitting.Way, Hit, GetController(), this, UDamageType::StaticClass());
        Other->Stagger(1.f, Hitting.Way * 170.f);
        if (CVarDebugBlows.GetValueOnGameThread() > 0) UE_LOG(LogTemp, Log, TEXT("[blow] %s hit %s by mistake"), *GetName(), *Other->GetName());
        return true;
    }
    return false;
}

bool AEnemy::Reaches(const FVector& A, const FVector& B, float Radius, FVector& OutAt) const
{
    const AMyFPSPawn* Player = Cast<AMyFPSPawn>(PlayerPawn);
    if (!Player || Player->IsDead()) return false;
    FVector OnIt, OnYou;
    FMath::SegmentDistToSegmentSafe(A, B, Player->GetFeetLocation() + FVector(0.f, 0.f, 8.f), Player->GetPawnViewLocation() + FVector(0.f, 0.f, 5.f), OnIt, OnYou);
    if (FVector::Dist(OnIt, OnYou) > Radius + YourRadius) return false;
    OutAt = OnYou + (OnIt - OnYou).GetClampedToMaxSize(YourRadius);
    return IsWayClear(GetActorLocation() + FVector(0.f, 0.f, 20.f), OutAt);
}

EAHMet AEnemy::Give(const FVector& At, const FVector& Way, float Damage, float Push, bool bThrough)
{
    AMyFPSPawn* Player = Cast<AMyFPSPawn>(PlayerPawn);
    if (!Player || Player->IsDead()) return EAHMet::No;
    const EAHMet Met = Player->Meet(this, At, Damage, bThrough);
    if (CVarDebugBlows.GetValueOnGameThread() > 0) UE_LOG(LogTemp, Log, TEXT("[blow] %s got there: %d"), *GetName(), static_cast<int32>(Met));
    if (Met == EAHMet::Parried || Met == EAHMet::Caught) return Met;
    const float Share = Met == EAHMet::Blocked ? 0.16f : Met == EAHMet::Broken ? 0.7f : 1.f;
    const FVector Body = Player->GetFeetLocation(), Eye = Player->GetPawnViewLocation();
    const float Up = static_cast<float>((At.Z - Body.Z) / FMath::Max(Eye.Z - Body.Z, 1.));
    Player->FeelBlow(Way, At, FMath::Clamp(Damage * Share / 25.f, 0.1f, 1.4f), Up > 0.84f ? 0 : Up > 0.64f ? 1 : Up > 0.44f ? 2 : 3);
    LastAttackTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    UGameplayStatics::ApplyDamage(Player, Damage * Share, GetController(), this, UDamageType::StaticClass());
    Player->AddBodyPush(Way.GetSafeNormal2D() * Push * (Met == EAHMet::Blocked ? 0.5f : 1.f));
    if (Met != EAHMet::Blocked) AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, At, FMath::Clamp(Damage / 30.f, 0.4f, 1.f), 2000.f);
    return Met;
}

void AEnemy::Hug(AMyFPSPawn* Player, float Near, float DeltaTime)
{
    // turn, and it comes round with you. There's a lot of it, so not at once
    const FVector You = Player->GetActorLocation(), Fwd = FRotator(0.f, Player->GetViewRotation().Yaw, 0.f).Vector();
    const FVector Off = (GetActorLocation() - You).GetSafeNormal2D(), Want = You + Fwd * Near;
    const float Round = static_cast<float>(FMath::FindDeltaAngleDegrees(Off.Rotation().Yaw, Fwd.Rotation().Yaw));
    const FVector Next = FMath::Abs(Round) > 25.f ? You + Off.RotateAngleAxis(FMath::Clamp(Round, -40.f, 40.f), FVector::UpVector) * Near : Want;
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        FVector V = (Next - GetActorLocation()) * 9.;
        V.Z = 0.;
        Move->Velocity = FMath::VInterpTo(Move->Velocity, V.GetClampedToMaxSize(290.), DeltaTime, 14.f);
    }
    FaceAt(You, 540.f, DeltaTime);
}

void AEnemy::Land(AMyFPSPawn* Player, const FVector& At)
{
    const FAHSwing& S = *Hitting.What;
    Hitting.bMet = true;
    const EAHMet Met = Player->Meet(this, At, AttackDamage * S.Hurts, S.bThrough);
    if (CVarDebugBlows.GetValueOnGameThread() > 0)
    {
        UE_LOG(LogTemp, Log, TEXT("[blow] %s: %s got there after %.2f s of warning and %.2f more: %s"), *GetName(), S.Name, Hitting.Tell, Hitting.In,
            Met == EAHMet::No ? TEXT("hit") : Met == EAHMet::Blocked ? TEXT("blocked") : Met == EAHMet::Parried ? TEXT("turned away") : Met == EAHMet::Caught ? TEXT("caught") : TEXT("through your guard"));
    }
    if (Met == EAHMet::Caught)
    {
        CancelBlow();
        return;
    }
    if (Met == EAHMet::Parried)
    {
        Stagger(0.95f, -Hitting.Way * 190.f);
        return;
    }
    bBlowHurt = Met != EAHMet::Blocked;
    BlowShare = S.Hurts * (Met == EAHMet::Blocked ? 0.16f : Met == EAHMet::Broken ? 0.7f : 1.f);
    const FVector Body = Player->GetFeetLocation(), Eye = Player->GetPawnViewLocation();
    const float Up = FMath::Clamp(static_cast<float>((At.Z - Body.Z) / FMath::Max(Eye.Z - Body.Z, 1.)), 0.f, 1.f);
    const int32 Zone = Up > 0.84f ? 0 : Up > 0.64f ? 1 : Up > 0.44f ? 2 : 3;
    Player->FeelBlow(Hitting.Way, At, FMath::Clamp(AttackDamage * BlowShare / 25.f, 0.1f, 1.3f), Zone);
    PerformAttack();
    BlowShare = 1.f;
    if (!Hitting.What) return;                  // that took it somewhere else
    Player->AddBodyPush(Hitting.Way * S.Push * (bBlowHurt ? 1.f : 0.55f));
    if (bBlowHurt)
    {
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, At, FMath::Clamp(0.5f + 0.3f * S.Hurts, 0.5f, 1.f), 1800.f);
        if (!Player->IsDead()) OnLand(S, Player, At);
    }
    bBlowHurt = true;
}

void AEnemy::OnLand(const FAHSwing& Swing, AMyFPSPawn* Player, const FVector& At)
{
    switch (Swing.Does)
    {
    case EAHDoes::Wind:
        Player->Wind(1.5f);
        break;
    case EAHDoes::Trip:
        Player->Trip(1.f);
        break;
    case EAHDoes::Hold:
    case EAHDoes::Bite:
        if (!Player->IsGrabbed())
        {
            Player->Wrestle(this, FMath::Max(Swing.Grip, 0.6f));
            Hitting.bHolding = true;
            Hitting.Stage = EAHBlow::Open;
            Hitting.In = 0.f;
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, At, 1.f, 1500.f);
        }
        break;
    default:
        break;
    }
}

// ------------------------------------------------------------------ the rest of the time

void AEnemy::FaceAt(const FVector& Where, float DegreesPerSecond, float DeltaTime)
{
    const FVector To = Where - GetActorLocation();
    if (To.SizeSquared2D() < 1.) return;
    FRotator R = GetActorRotation();
    R.Yaw += FMath::Clamp(FMath::FindDeltaAngleDegrees(R.Yaw, To.Rotation().Yaw), -static_cast<double>(DegreesPerSecond) * DeltaTime, static_cast<double>(DegreesPerSecond) * DeltaTime);
    SetActorRotation(FRotator(0., R.Yaw, 0.));
}

void AEnemy::Sidle(const FVector& Dir, float Speed, float DeltaTime)
{
    UCharacterMovementComponent* Move = GetCharacterMovement();
    if (!Move || !PlayerPawn) return;
    if (!bSidling)
    {
        bSidling = true;
        bOriented = Move->bOrientRotationToMovement;
    }
    Move->bOrientRotationToMovement = false;
    FaceAt(PlayerPawn->GetActorLocation(), 260.f, DeltaTime);
    Move->MaxWalkSpeed = Speed * WorldPace;
    AddMovementInput(Dir.GetSafeNormal2D());
}

// Somebody backed up against a crate isn't standing anywhere the NavMesh knows about. It used to walk to the nearest place it did know,
// call that arriving, and stand there twitching two metres off for as long as you liked.
bool AEnemy::Barge(const FVector& Target, float DeltaTime, float StopDist)
{
    UCharacterMovementComponent* Move = GetCharacterMovement();
    if (!Move || !PlayerPawn || (State != EAIState::Chase && State != EAIState::Attack) || FVector::Dist2D(Target, PlayerPawn->GetActorLocation()) > 260.)
    {
        HeldUp = 0.f;
        return false;
    }
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const FVector Me = GetActorLocation(), You = PlayerPawn->GetActorLocation();
    const float Dist = static_cast<float>(FVector::Dist2D(Me, You));
    const FVector Dir = (You - Me).GetSafeNormal2D();
    const bool bStopped = GetVelocity().Size2D() < 30.;
    if (Move->IsFalling() && Now < OverUntil)
    {
        AddMovementInput(Dir);
        return true;
    }
    if (Now < StraightUntil)
    {
        if (Dist <= StopDist)
        {
            StraightUntil = -1.f;
            return false;
        }
        AddMovementInput(Dir);
        Move->MaxWalkSpeed = FMath::Max(60.f, SpeedFor(1.f) * WorldPace);
        PushedFor = bStopped ? PushedFor + DeltaTime : 0.f;
        if (PushedFor > 0.28f)
        {
            PushedFor = 0.f;
            if (!Scramble(Dir))
            {
                StraightUntil = -1.f;                   // a wall: go back to looking for the way round, and don't try this again for a bit
                HeldUp = -1.6f;
            }
        }
        return true;
    }
    if (HeldUp < 0.f) HeldUp = FMath::Min(0.f, HeldUp + DeltaTime);
    else HeldUp = bStopped && Dist > StopDist + 45.f && Dist < 800.f ? HeldUp + DeltaTime : FMath::Max(0.f, HeldUp - 2.f * DeltaTime);
    if (HeldUp < 0.45f) return false;
    HeldUp = 0.f;
    // from here, then, if there's anything it can do from here
    if (const FAHManners* Ways = GetManners(); Ways && HasLineOfSightToPlayer() && IsWayClear(Me + FVector(0.f, 0.f, 35.f), You + FVector(0.f, 0.f, 20.f)))
    {
        for (const TCHAR* Name : Ways->Swings)
        {
            const FAHSwing* S = Name ? AHMoves::Swing(FName(Name)) : nullptr;
            if (!S || Dist > S->Far * Big() || Dist < S->Near * Big() || FMath::FRand() < 0.25f) continue;
            NextSwing = S;
            if (State != EAIState::Attack) SwitchState(EAIState::Attack);
            return true;
        }
    }
    StraightUntil = Now + 2.2f;
    PushedFor = 0.f;
    return true;
}

bool AEnemy::Scramble(const FVector& Dir)
{
    UCharacterMovementComponent* Move = GetCharacterMovement();
    const UCapsuleComponent* Capsule = GetCapsuleComponent();
    if (!Move || !Capsule || Move->IsFalling() || bLegBroken[0] || bLegBroken[1]) return false;
    const float Half = Capsule->GetScaledCapsuleHalfHeight(), Round = Capsule->GetScaledCapsuleRadius();
    const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, Half);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(Scramble), false, this);
    Params.AddIgnoredActor(PlayerPawn);
    const FCollisionShape Slim = FCollisionShape::MakeSphere(FMath::Min(Round * 0.7f, 26.f));
    FHitResult Top;
    const FVector Over = Feet + Dir * (Round + 34.f);
    if (!GetWorld()->SweepSingleByChannel(Top, Over + FVector(0.f, 0.f, 190.f), Over + FVector(0.f, 0.f, 30.f), FQuat::Identity, ECC_Pawn, Slim, Params) || Top.bStartPenetrating) return false;
    const float High = static_cast<float>(Top.ImpactPoint.Z - Feet.Z);
    if (High < 28.f || High > 148.f || Top.ImpactNormal.Z < 0.6f) return false;
    // hands on it and over: up as far as it needs, forward the whole way
    LaunchCharacter(Dir * 235.f + FVector(0.f, 0.f, FMath::Sqrt(2.f * 980.f * (High + 16.f))), true, true);
    OverUntil = static_cast<float>(GetWorld()->GetTimeSeconds()) + 1.3f;
    StraightUntil = OverUntil + 0.8f;
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Wood"), 3), Top.ImpactPoint, 0.8f, FMath::FRandRange(0.6f, 0.8f), 2600.f);
    ReportNoise(this, Top.ImpactPoint, 1200.f, this);
    Voice(TEXT("SW_Enemy_Attack"), 0.8f, 2200.f, false);
    return true;
}

void AEnemy::Hover(float DeltaTime, float Dist, bool bWaiting)
{
    // round you, not at you: it's looking for a way in
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const FVector Out = (GetActorLocation() - PlayerPawn->GetActorLocation()).GetSafeNormal2D();
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Out) * SideWay;
    if (Now > SideUntil)
    {
        bSideStill = !bSideStill && FMath::FRand() < 0.15f;
        SideUntil = Now + (bSideStill ? FMath::FRandRange(0.2f, 0.4f) : FMath::FRandRange(0.7f, 1.9f));
        if (FMath::FRand() < 0.5f) SideWay = -SideWay;
    }
    else if (!bSideStill && GetVelocity().Size2D() < 18. && SideUntil - Now < 0.6f)
    {
        SideWay = -SideWay;             // there's a wall there
        SideUntil = Now + FMath::FRandRange(0.9f, 1.8f);
    }
    float Want = (bWaiting ? 285.f : 178.f) * Big(), Sideways = bSideStill ? 0.f : 0.75f, Brisk = 1.f;
    FVector Place, Round = Side;
    if (GetPlace(Place))
    {
        // it's got somewhere to be: round the edge of you, not through the middle
        const float Off = static_cast<float>(FMath::FindDeltaAngleDegrees(Out.Rotation().Yaw, (Place - PlayerPawn->GetActorLocation()).Rotation().Yaw));
        Round = FVector::CrossProduct(FVector::UpVector, Out) * FMath::Sign(Off);
        Sideways = FMath::Abs(Off) > 14.f ? 1.f : 0.35f;
        Brisk = 1.7f;
        Want = 240.f * Big();
    }
    const float In = FMath::Clamp((Dist - Want) / 45.f, -1.f, 1.f);
    const FVector Dir = -Out * (FMath::Abs(In) < 0.25f ? 0.f : In) + Round * Sideways;
    if (Dir.SizeSquared() < 0.02)
    {
        if (UCharacterMovementComponent* Move = GetCharacterMovement()) Move->Velocity = FMath::VInterpTo(Move->Velocity, FVector::ZeroVector, DeltaTime, 6.f);
        FaceAt(PlayerPawn->GetActorLocation(), 260.f, DeltaTime);
        return;
    }
    Sidle(Dir, FMath::Min(MoveSpeed, (In > 0.8f ? 165.f : 92.f) * Brisk * FMath::Clamp(Big(), 0.85f, 1.25f)), DeltaTime);
}

FVector AEnemy::GetFaceAt() const
{
    const FName Head = FindBone({ TEXT("head"), TEXT("Head") });
    return !Head.IsNone() ? GetMesh()->GetSocketLocation(Head) + FVector(0.f, 0.f, 8.f) : GetActorLocation() + FVector(0.f, 0.f, EyeHeight);
}

void AEnemy::StandOver(float DeltaTime, AMyFPSPawn& You)
{
    const FVector Me = GetActorLocation();
    const UAHDyingComponent* End = You.GetDying();
    FVector Eye, Ahead;
    if (You.GetKiller() != this || !End || !End->GetLying(Eye, Ahead))
    {
        MoveTowards(Me, DeltaTime, 1.e6f, 0.f);
        FaceAt(You.GetActorLocation(), 200.f, DeltaTime);
        return;
    }
    // right in front of your face, and a bit to the side it was coming from
    const double Off = FMath::Clamp(FMath::FindDeltaAngleDegrees(Ahead.Rotation().Yaw, (Me - Eye).Rotation().Yaw), -24., 24.);
    FVector Spot = Eye + Ahead.RotateAngleAxis(Off, FVector::UpVector) * (84.f * Big());
    Spot.Z = Me.Z;
    if (StoodOver <= 0.f && FVector::Dist2D(Me, Spot) > 24.)
    {
        MoveTowards(Spot, DeltaTime, 12.f, 0.5f);
        return;
    }
    StoodOver += DeltaTime;
    MoveTowards(Me, DeltaTime, 1.e6f, 0.f);
    FaceAt(Eye, 300.f, DeltaTime);
    if (bBends && StoodOver > 0.1f) BentOver = FMath::Min(1.f, BentOver + DeltaTime / 1.05f);
}

float AEnemy::SpeedFor(float SpeedScale) const
{
    if (SpeedScale < 0.75f)
    {
        // getting about: at the speed it walks, not at so much of the speed it runs
        const float Walks = HumanBody ? HumanBody->WalkingSpeed(SpeedScale > 0.52f) : 0.f;
        return Walks > 1.f ? FMath::Min(Walks, MoveSpeed * 0.7f) : MoveSpeed * SpeedScale * SpeedScale;
    }
    return MoveSpeed * SpeedScale;
}

bool AEnemy::GetGaze(FVector& OutAt) const
{
    if (!PlayerPawn || bDead) return false;
    if (IsOnToYou() || IsScreaming() || Awareness > 0.35f)
    {
        OutAt = PlayerPawn->GetPawnViewLocation();
        return FVector::DistSquared(OutAt, GetActorLocation()) < FMath::Square(2200.);
    }
    return false;
}
