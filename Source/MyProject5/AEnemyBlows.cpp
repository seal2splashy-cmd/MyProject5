// AEnemyBlows.cpp
// How anything on two legs hits you (Docs/ATTACKS.md): a warning you can see and hear, a hit that has to touch you to count, and a moment
// afterwards when it's off balance and it's your turn. Who does what: AHMoves.cpp.

#include "AEnemy.h"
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

// ------------------------------------------------------------------ what it could do

const FAHManners* AEnemy::GetManners() const
{
    if (MovesLike.IsNone()) return nullptr;
    static const FName Crawls(TEXT("Crawler")), Plain(TEXT("Husk"));
    return AHMoves::Manners(bCrawler && MovesLike == Plain ? Crawls : MovesLike, OwnSeed);
}

const FAHSwing* AEnemy::GetSwing(int32& OutSerial, bool& bOutMirror, float& OutSeconds) const
{
    OutSerial = Blow.Serial;
    bOutMirror = Blow.bMirror;
    OutSeconds = 0.f;
    if (!Blow.What || !Blow.What->Move) return nullptr;
    const FAHSwing& S = *Blow.What;
    switch (Blow.Stage)
    {
    case EAHBlow::Tell:
    {
        // back quickly, and then it hangs there. That's the bit you're meant to see
        const float U = FMath::Clamp(Blow.In / FMath::Max(Blow.Tell, 0.05f), 0.f, 1.f);
        OutSeconds = FMath::Lerp(S.From, S.Go, 1.f - FMath::Pow(1.f - U, 2.3f));
        break;
    }
    case EAHBlow::Strike:
        OutSeconds = FMath::Lerp(S.Go, S.There, FMath::Pow(FMath::Clamp(Blow.In / FMath::Max(S.Fast, 0.03f), 0.f, 1.f), 1.25f));
        break;
    default:
    {
        const float U = FMath::Clamp(Blow.In / FMath::Max(Blow.Open, 0.05f), 0.f, 1.f);
        OutSeconds = FMath::Lerp(S.There, S.Done, 1.f - FMath::Pow(1.f - U, 1.5f));
        break;
    }
    }
    return Blow.What;
}

float AEnemy::GetAim(FVector& OutAt, uint8& OutWith) const
{
    if (!Blow.What || !Blow.bLocked || Blow.What->With == 0) return 0.f;
    OutAt = Blow.Aim;
    OutWith = Blow.bMirror ? OtherHand(Blow.What->With) : Blow.What->With;
    if (Blow.Stage == EAHBlow::Strike) return FMath::SmoothStep(0.15f, 1.f, Blow.In / FMath::Max(Blow.What->Fast, 0.03f));
    if (Blow.Stage == EAHBlow::Open) return FMath::Clamp(1.f - Blow.In / 0.16f, 0.f, 1.f);
    return 0.f;
}

bool AEnemy::IsArmComing(bool bLeft) const
{
    if (!Blow.What || Blow.Stage == EAHBlow::Open || (Blow.Stage == EAHBlow::Tell && Blow.Tell - Blow.In > 0.5f)) return false;
    const uint8 With = Blow.bMirror ? OtherHand(Blow.What->With) : Blow.What->With;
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
        if (*It == this || !It->Blow.What || !PlayerPawn || FVector::DistSquared(It->GetActorLocation(), PlayerPawn->GetActorLocation()) > FMath::Square(750.)) continue;
        if (It->Blow.Stage == EAHBlow::Tell && It->Blow.In < 0.38f) return false;       // not in step
        if (It->Blow.Stage != EAHBlow::Open) ++Busy;
    }
    return Busy < BlowsAtOnce;
}

// ------------------------------------------------------------------ doing it

void AEnemy::StartBlow(const FAHSwing& Swing)
{
    const int32 Serial = Blow.Serial + 1;
    Blow = FBlow();
    Blow.Serial = Serial;
    Blow.What = &Swing;
    Blow.Stage = EAHBlow::Tell;
    // it isn't a machine: a bit quicker, a bit slower, and now and then it hangs on to it to see what you'll do
    Blow.Tell = FMath::Max(0.5f, Swing.Tell * FMath::FRandRange(0.94f, 1.12f)) + (FMath::FRand() < 0.18f ? FMath::FRandRange(0.18f, 0.5f) : 0.f);
    Blow.Open = Swing.Open * FMath::FRandRange(0.9f, 1.15f);
    // which hand? Whichever's left
    const uint8 Arms = Swing.With & EAHPart::Hands;
    const bool bOneHand = Arms == EAHPart::HandL || Arms == EAHPart::HandR || (Swing.With & EAHPart::Hands) == 0;
    const bool bMove = Swing.Move && Swing.Move[0] != TEXT('*');
    if (bMove && bOneHand)
    {
        const FAHManners* Ways = GetManners();
        Blow.bMirror = Ways && Ways->bEitherWay && FMath::RandBool();
        const int32 Uses = (Arms == EAHPart::HandL) != Blow.bMirror ? 0 : 1;
        const bool bGone = Uses == 0 ? bArmBroken[0] || HasLost(EAHLimb::UpperArmL) || HasLost(EAHLimb::ForearmL) : bArmBroken[1] || HasLost(EAHLimb::UpperArmR) || HasLost(EAHLimb::ForearmR);
        if (Arms != 0 && bGone) Blow.bMirror = !Blow.bMirror;
    }
    LastAttackTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    LastSwing = Swing.Name;
    if (USkeletalMeshComponent* Skel = GetMesh())
    {
        // it has to be where it says it is, whether you're looking or not
        Skel->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    }
    OnTell(Swing);
}

void AEnemy::EndBlow(float Rest)
{
    Blow.What = nullptr;
    Blow.Stage = EAHBlow::None;
    RestUntil = static_cast<float>(GetWorld()->GetTimeSeconds()) + Rest;
    NextSwing = nullptr;
    if (USkeletalMeshComponent* Skel = GetMesh(); Skel && HumanBody && HumanBody->IsApplied())
    {
        Skel->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
    }
}

void AEnemy::CancelBlow(float Rest)
{
    if (Blow.What) EndBlow(Rest);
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
    const FAHSwing& S = *Blow.What;
    Blow.bLocked = true;
    const FVector Me = GetActorLocation();
    FVector To = PlayerPawn ? PlayerPawn->GetActorLocation() - Me : GetActorForwardVector() * 100.f;
    To.Z = 0.f;
    const float Dist = static_cast<float>(To.Size());
    Blow.Way = Dist > 1.f ? To / Dist : GetActorForwardVector();
    Blow.Rush = FMath::Clamp(Dist - S.Reach * Big(), 0.f, S.Lunge * Big()) / FMath::Max(S.Fast + StepsEarly, 0.05f);
    if (const AMyFPSPawn* Player = Cast<AMyFPSPawn>(PlayerPawn))
    {
        const FVector Feet = Player->GetFeetLocation(), Eye = Player->GetPawnViewLocation();
        static const float High[4] = { 0.93f, 0.74f, 0.58f, 0.27f };
        Blow.Aim = FMath::Lerp(Feet, Eye, High[FMath::Clamp(S.Aims, 0, 3)]) + Blow.Way * 8.f;
    }
    else
    {
        Blow.Aim = Me + Blow.Way * Dist;
    }
    if (S.Leaps > 0.f)
    {
        const float InAir = 2.f * S.Leaps / 980.f;
        LaunchCharacter(Blow.Way * (FMath::Clamp(Dist - S.Reach * Big(), 40.f, S.Lunge * Big()) / InAir) + FVector(0.f, 0.f, S.Leaps), true, true);
    }
}

void AEnemy::TickBlow(float DeltaTime)
{
    const FAHSwing& S = *Blow.What;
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
    Blow.In += DeltaTime;
    const float Dist = static_cast<float>(FVector::Dist2D(GetActorLocation(), Player->GetActorLocation()));
    const bool bAirborne = Move->IsFalling();

    if (Blow.Stage == EAHBlow::Tell)
    {
        if (!Blow.bLocked)
        {
            // it turns with you, up to a point, and comes on a bit
            FaceAt(Player->GetActorLocation(), 235.f, DeltaTime);
            const float Want = (S.Reach + S.Lunge * 0.55f) * Big(), Left = 1.f - Blow.In / FMath::Max(Blow.Tell, 0.1f);
            const float Speed = FMath::Clamp((Dist - Want) * 3.f, 0.f, 150.f * FMath::Clamp(Left * 1.6f, 0.f, 1.f));
            const FVector Fwd = GetActorForwardVector();
            Move->Velocity = FMath::VInterpTo(Move->Velocity, Fwd * Speed, DeltaTime, 7.f);
            if (Blow.In >= Blow.Tell - StepsEarly) LockOn();
        }
        if (Blow.bLocked && S.Leaps <= 0.f)
        {
            Move->Velocity = FVector(Blow.Way.X * Blow.Rush, Blow.Way.Y * Blow.Rush, Move->Velocity.Z);
        }
        if (Blow.In >= Blow.Tell)
        {
            Blow.Stage = EAHBlow::Strike;
            Blow.In = 0.f;
            Blow.bWas = false;
            OnStrike(S);
        }
        return;
    }

    FVector At;
    if (Blow.Stage == EAHBlow::Strike)
    {
        if (S.Leaps <= 0.f && !Blow.bMet)
        {
            Move->Velocity = FVector(Blow.Way.X * Blow.Rush, Blow.Way.Y * Blow.Rush, Move->Velocity.Z);
        }
        if (!Blow.bMet && SweepBlow(Player, DeltaTime, At))
        {
            Land(Player, At);
            if (!Blow.What) return;
        }
        // something in the air comes down when it comes down
        if (Blow.In >= S.Fast && !(S.Leaps > 0.f && bAirborne && Blow.In < S.Fast + 0.5f))
        {
            Blow.Stage = EAHBlow::Open;
            Blow.In = 0.f;
        }
        return;
    }

    // ---- open: whatever it was doing, it's done it, and it can't do anything else yet
    Move->Velocity = FMath::VInterpTo(Move->Velocity, FVector(0.f, 0.f, Move->Velocity.Z), DeltaTime, 7.f);
    if (!Blow.bMet && Blow.In < 0.07f && SweepBlow(Player, DeltaTime, At))
    {
        Land(Player, At);
        if (!Blow.What) return;
    }
    if (!Blow.bMet && Blow.In >= 0.07f)
    {
        Blow.bMet = true;
        if (CVarDebugBlows.GetValueOnGameThread() > 0) UE_LOG(LogTemp, Log, TEXT("[blow] %s: %s missed at %.0f"), *GetName(), S.Name, Dist);
        OnMiss(S);
        if (!Blow.What) return;
    }
    if (Blow.In >= Blow.Open)
    {
        EndBlow(AttackCooldown * FMath::FRandRange(0.2f, 0.75f));
    }
}

bool AEnemy::SweepBlow(AMyFPSPawn* Player, float DeltaTime, FVector& OutAt)
{
    const FAHSwing& S = *Blow.What;
    const FVector Feet = Player->GetFeetLocation() + FVector(0.f, 0.f, 22.f), Top = Player->GetPawnViewLocation() + FVector(0.f, 0.f, 5.f);
    const USkeletalMeshComponent* Skel = GetMesh();
    const FVector Chest = GetActorLocation() + FVector(0.f, 0.f, 35.f);
    bool bTouched = false;

    if (S.With == 0 || !Skel || !HumanBody || !HumanBody->IsApplied())
    {
        // nobody knows where its hands are: close enough, and in front of it, at the moment it gets there
        if (Blow.In < S.Fast) return false;
        FVector To = Player->GetActorLocation() - GetActorLocation();
        const float High = static_cast<float>(FMath::Abs(To.Z));
        To.Z = 0.f;
        bTouched = To.Size() < AttackRange * 0.92f && High < 130.f && FVector::DotProduct(To.GetSafeNormal(), GetActorForwardVector()) > 0.64;
        OutAt = FMath::Lerp(Player->GetActorLocation(), Player->GetPawnViewLocation(), 0.6f) - To.GetSafeNormal() * YourRadius;
    }
    else
    {
        const uint8 With = Blow.bMirror ? OtherHand(S.With) : S.With;
        const FVector Ahead = GetVelocity() * DeltaTime;        // the bones are a frame behind the rest of it
        const float Close = YourRadius + S.Size * FMath::Min(Big(), 1.25f);
        for (int32 p = 0; p < 5 && !bTouched; ++p)
        {
            if (!(With & (1 << p)) || !Skel->DoesSocketExist(PartBones[p])) continue;
            const FVector A = Skel->GetSocketLocation(PartBones[p]) + Ahead;
            // knuckles, not wrists; and whatever's in them
            const FVector Out = (A - Ahead - Skel->GetSocketLocation(PartBefore[p])).GetSafeNormal();
            const FVector B = A + Out * ((p < 2 ? 9.f : p == 2 ? 6.f : 12.f) + S.Longer) * Big();
            const FVector A0 = Blow.bWas ? Blow.Was[p][0] : A, B0 = Blow.bWas ? Blow.Was[p][1] : B;
            const int32 Steps = FMath::Clamp(FMath::CeilToInt32(FMath::Max(FVector::Dist(A0, A), FVector::Dist(B0, B)) / 9.), 1, 8);
            for (int32 k = 1; k <= Steps; ++k)
            {
                const double F = static_cast<double>(k) / Steps;
                const FVector a = FMath::Lerp(A0, A, F), b = FMath::Lerp(B0, B, F);
                FVector OnIt, OnYou;
                FMath::SegmentDistToSegmentSafe(a, b, Feet, Top, OnIt, OnYou);
                if (FVector::Dist(OnIt, OnYou) < Close + PartSize[p])
                {
                    bTouched = true;
                    OutAt = OnYou + (OnIt - OnYou).GetClampedToMaxSize(YourRadius);
                    break;
                }
            }
            if (CVarDebugBlows.GetValueOnGameThread() > 0) DrawDebugLine(GetWorld(), A, B, bTouched ? FColor::Red : FColor::Yellow, false, 1.2f, 0, 1.5f);
            Blow.Was[p][0] = A;
            Blow.Was[p][1] = B;
        }
        Blow.bWas = true;
    }
    if (!bTouched) return false;

    // not through a door, it doesn't
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BlowBlocked), false, this);
    Params.AddIgnoredActor(Player);
    TArray<AActor*> Theirs;
    Player->GetAttachedActors(Theirs);
    Params.AddIgnoredActors(Theirs);
    SeePastCapsules(GetWorld(), Params);
    if (GetWorld()->LineTraceSingleByChannel(Hit, Chest, OutAt, ECC_Visibility, Params) && !Cast<AEnemy>(Hit.GetActor()))
    {
        if (!Blow.bWall)
        {
            Blow.bWall = true;
            const AHRealism::FSurfaceInfo& Info = AHRealism::Info(AHRealism::SurfaceFromHit(Hit));
            AHRealism::PlayAt(this, AHRealism::RandomVariant(Info.ImpactSound, Info.ImpactVariants), Hit.ImpactPoint, 1.f, FMath::FRandRange(0.8f, 0.95f), 2600.f);
        }
        return false;
    }
    return true;
}

void AEnemy::Land(AMyFPSPawn* Player, const FVector& At)
{
    const FAHSwing& S = *Blow.What;
    Blow.bMet = true;
    const EAHMet Met = Player->Meet(this, At, AttackDamage * S.Hurts, S.bThrough);
    if (CVarDebugBlows.GetValueOnGameThread() > 0)
    {
        UE_LOG(LogTemp, Log, TEXT("[blow] %s: %s got there after %.2f s of warning and %.2f more: %s"), *GetName(), S.Name, Blow.Tell, Blow.In,
            Met == EAHMet::No ? TEXT("hit") : Met == EAHMet::Blocked ? TEXT("blocked") : Met == EAHMet::Parried ? TEXT("turned away") : Met == EAHMet::Caught ? TEXT("caught") : TEXT("through your guard"));
    }
    if (Met == EAHMet::Caught)
    {
        CancelBlow();
        return;
    }
    if (Met == EAHMet::Parried)
    {
        Stagger(0.95f, -Blow.Way * 190.f);
        return;
    }
    bBlowHurt = Met != EAHMet::Blocked;
    BlowShare = S.Hurts * (Met == EAHMet::Blocked ? 0.16f : Met == EAHMet::Broken ? 0.7f : 1.f);
    const FVector Body = Player->GetFeetLocation(), Eye = Player->GetPawnViewLocation();
    const float Up = FMath::Clamp(static_cast<float>((At.Z - Body.Z) / FMath::Max(Eye.Z - Body.Z, 1.)), 0.f, 1.f);
    const int32 Zone = Up > 0.84f ? 0 : Up > 0.64f ? 1 : Up > 0.44f ? 2 : 3;
    Player->FeelBlow(Blow.Way, At, FMath::Clamp(AttackDamage * BlowShare / 25.f, 0.1f, 1.3f), Zone);
    PerformAttack();
    BlowShare = 1.f;
    if (!Blow.What) return;                  // that took it somewhere else
    Player->AddBodyPush(Blow.Way * S.Push * (bBlowHurt ? 1.f : 0.55f));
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
        Player->Grab(this, Swing.Grip);
        Blow.Open = FMath::Max(Blow.Open, Swing.Grip);
        break;
    case EAHDoes::Bite:
        Player->Grab(this, 0.55f);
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
    Move->MaxWalkSpeed = Speed;
    AddMovementInput(Dir.GetSafeNormal2D());
}

void AEnemy::Hover(float DeltaTime, float Dist, bool bWaiting)
{
    // round you, not at you: it's looking for a way in
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const FVector Out = (GetActorLocation() - PlayerPawn->GetActorLocation()).GetSafeNormal2D();
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Out) * SideWay;
    if (Now > SideUntil)
    {
        SideUntil = Now + FMath::FRandRange(0.7f, 2.2f);
        bSideStill = FMath::FRand() < 0.35f;
        if (FMath::FRand() < 0.5f) SideWay = -SideWay;
    }
    else if (!bSideStill && GetVelocity().Size2D() < 18. && SideUntil - Now < 0.6f)
    {
        SideWay = -SideWay;             // there's a wall there
        SideUntil = Now + FMath::FRandRange(0.9f, 1.8f);
    }
    const float Want = (bWaiting ? 285.f : 178.f) * Big();
    const float In = FMath::Clamp((Dist - Want) / 45.f, -1.f, 1.f);
    const FVector Dir = -Out * (FMath::Abs(In) < 0.25f ? 0.f : In) + Side * (bSideStill ? 0.f : 0.75f);
    if (Dir.SizeSquared() < 0.02)
    {
        if (UCharacterMovementComponent* Move = GetCharacterMovement()) Move->Velocity = FMath::VInterpTo(Move->Velocity, FVector::ZeroVector, DeltaTime, 6.f);
        FaceAt(PlayerPawn->GetActorLocation(), 260.f, DeltaTime);
        return;
    }
    Sidle(Dir, FMath::Min(MoveSpeed, (In > 0.8f ? 165.f : 92.f) * FMath::Clamp(Big(), 0.85f, 1.25f)), DeltaTime);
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
