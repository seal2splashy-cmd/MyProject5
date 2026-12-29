// MyFPSPawnHurt.cpp
// What a blow does to you, and what you can put in the way of it (Docs/ATTACKS.md). The order is the real one: the neck first (the head goes
// where it's sent, and a muscle or two later it comes back past where it was), then the shoulders, then the arms, and the legs last of all.

#include "MyFPSPawn.h"
#include "AEnemy.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "BodycamLensComponent.h"
#include "Engine/World.h"
#include "GrappleComponent.h"
#include "MeleeCombatComponent.h"
#include "MeleeWeapon.h"
#include "RealismUtils.h"

EAHMet AMyFPSPawn::Meet(AEnemy* From, const FVector& At, float Weight, bool bThrough)
{
    if (From && Grapple && Grapple->Catch(From))
    {
        LandingShakeImpulse = FMath::Max(LandingShakeImpulse, 3.f);
        return EAHMet::Caught;      // that's the arm you were reaching for
    }
    AMeleeWeapon* In = Melee && IsMeleeEquipped() ? Melee->GetWeapon() : nullptr;
    if (!From || !In || !In->IsGuarding() || bGrabbed || bIsSliding || bIsDead)
    {
        return EAHMet::No;
    }
    const FVector To = (From->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(), Ahead = GetControlRotation().Vector().GetSafeNormal2D();
    const FVector Feet = GetFeetLocation();
    if (FVector::DotProduct(To, Ahead) < 0.3 || At.Z < Feet.Z + 0.36 * (GetPawnViewLocation().Z - Feet.Z))
    {
        return EAHMet::No;          // it came round the side of it, or under
    }
    const bool bHands = In->IsUnarmed();
    // turned away just as it gets there: there's nothing in that for it to push against
    if (!bThrough && In->GetGuardAge() < (bHands ? 0.2f : 0.28f) && Stamina > 6.f)
    {
        SpendStamina(5.f);
        In->Jar(FVector::CrossProduct(FVector::UpVector, To) * (FMath::RandBool() ? 1.f : -1.f), 0.8f);
        SwayRotVel += FVector(-40.f, FMath::FRandRange(-60.f, 60.f), 0.f);
        if (bHands) AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, At, 0.55f, 1800.f);
        else AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_L_Clang"), 3), At, 0.9f, FMath::FRandRange(1.12f, 1.24f), 3000.f);
        if (UAHFxComponent* Fx = bHands ? nullptr : AHLimbs::Fx(this)) Fx->Sparks(At, -Ahead, 5, 260.f);
        LandingShakeImpulse = FMath::Max(LandingShakeImpulse, 2.5f);
        return EAHMet::Parried;
    }
    // stopped dead: all of it goes up your arms
    const float Cost = Weight * (bHands ? 0.85f : 0.55f);
    const bool bHolds = !bThrough && !bOutOfStamina && Stamina > Cost * 0.45f;
    SpendStamina(Cost);
    In->Jar(-To, bHolds ? 0.7f : 1.6f);
    const float Hard = FMath::Clamp(Weight / 25.f, 0.3f, 1.5f);
    SwayLocVel += FVector(-70.f, 0.f, -20.f) * Hard;
    if (bHands) AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, At, 0.7f, 2000.f);
    else
    {
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Metal"), 2), At, 0.9f, FMath::FRandRange(0.85f, 0.95f), 2600.f);
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, At, 0.4f, 1500.f);
    }
    if (bHolds)
    {
        return EAHMet::Blocked;
    }
    Melee->StopGuard();
    BodyDipVel -= 60.f;
    return EAHMet::Broken;
}

void AMyFPSPawn::FeelBlow(const FVector& Way, const FVector& At, float Strength, int32 Zone)
{
    if (bIsDead) return;
    const FVector W = FRotator(0.f, GetControlRotation().Yaw, 0.f).UnrotateVector(Way.GetSafeNormal2D());        // x: the way you're looking, y: to your right
    const float S = FMath::Clamp(Strength, 0.1f, 1.4f), Back = static_cast<float>(-W.X), Right = static_cast<float>(W.Y);
    const auto Any = [](float Most) { return FMath::FRandRange(-Most, Most); };
    HurtLocVel += W * (Zone == 0 ? 120.f : 85.f) * S;
    // and everything else, when it gets there
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    HurtSteps.Add({ Now + 0.045f, 0, W, S });
    HurtSteps.Add({ Now + 0.085f, 1, W, S });
    HurtSteps.Add({ Now + 0.150f, 2, Way.GetSafeNormal2D(), S });
    if ((Zone == 0 && S > 0.22f) || (Zone == 1 && S > 0.6f))
    {
        ShieldFrom = Now + 0.10f;       // that's about as quick as anybody's hands are
        ShieldUntil = FMath::Max(ShieldUntil, ShieldFrom + 0.32f + 0.45f * S);
        ShieldSide = -Right;            // it's coming from where it was going away from
    }
    if (Zone == 1 || Zone == 2)
    {
        const FVector Off = FRotator(0.f, GetControlRotation().Yaw, 0.f).UnrotateVector(At - GetActorLocation());
        if (FMath::Abs(Off.Y) > 13.) HurtArm(Off.Y < 0., S);        // there was an arm in the way
    }
    switch (Zone)
    {
    case 0:         // your head goes where it's sent
        HurtRotVel += FVector(270.f * Right + Any(60.f), 210.f * Back + Any(50.f), 190.f * Right + Any(70.f)) * S;
        AHRealism::DullHearing(this, 0.35f * S);
        break;
    case 1:         // your chest goes, and your chin comes down to meet it
        HurtRotVel += FVector(90.f * Right + Any(40.f), -140.f * Back + Any(30.f), 110.f * Right + Any(40.f)) * S;
        break;
    case 2:         // you fold
        HurtRotVel += FVector(40.f * Right, -230.f + Any(30.f), 60.f * Right + Any(30.f)) * S;
        Stoop(16.f * S, 0.35f);
        break;
    default:        // your feet go one way and the rest of you doesn't
        HurtRotVel += FVector(Any(30.f), -90.f, (Right >= 0.f ? -170.f : 170.f)) * S;
        BodyDipVel -= 70.f * S;
        break;
    }
}

bool AMyFPSPawn::IsShielding(float& From) const
{
    const float Now = GetWorld() ? static_cast<float>(GetWorld()->GetTimeSeconds()) : 0.f;
    From = ShieldSide;
    return Now >= ShieldFrom && Now < ShieldUntil && !bIsDead && !bGrabbed && !bInScene;
}

bool AMyFPSPawn::IsArmDead(bool bLeft) const
{
    return GetWorld() && GetWorld()->GetTimeSeconds() < ArmDeadUntil[bLeft ? 1 : 0];
}

void AMyFPSPawn::HurtArm(bool bLeft, float Strength)
{
    const int32 i = bLeft ? 1 : 0;
    if (bIsDead || !HasArm(bLeft)) return;
    ArmHurt[i] = FMath::Min(ArmHurt[i] + 0.15f + 0.45f * Strength, 1.2f);
    if (ArmHurt[i] < 0.6f || IsArmDead(bLeft)) return;
    ArmDeadUntil[i] = static_cast<float>(GetWorld()->GetTimeSeconds()) + 1.3f + 1.7f * ArmHurt[i];
    ArmHurt[i] = 0.25f;
    if (bLeft && Melee && !(Grapple && Grapple->IsBusy())) Melee->SetOffhandBusy(true, nullptr);
    if (!bToldDead[i])
    {
        bToldDead[i] = true;
        Suggest(bLeft ? TEXT("Your left arm's gone dead. Give it a second") : TEXT("Your right arm's gone dead. Give it a second"), 3.f);
    }
}

void AMyFPSPawn::Trip(float Seconds)
{
    TripUntil = FMath::Max(TripUntil, static_cast<float>(GetWorld()->GetTimeSeconds()) + Seconds);
    if (bIsRunning)
    {
        // at a run, you go down on your hands
        PlanarVelocity *= 0.55f;
        Stoop(52.f, 0.4f);
        TripUntil += 0.35f;
        StopRun();
    }
    else
    {
        Stoop(26.f, 0.25f);
    }
    BodyDipVel -= 90.f;
    SwayRotVel += FVector(-120.f, FMath::FRandRange(-60.f, 60.f), 0.f);
}

void AMyFPSPawn::Wind(float Seconds)
{
    WindUntil = FMath::Max(WindUntil, static_cast<float>(GetWorld()->GetTimeSeconds()) + Seconds);
    SpendStamina(22.f);
    if (bIsRunning) StopRun();
}

bool AMyFPSPawn::IsTripped() const
{
    return GetWorld() && GetWorld()->GetTimeSeconds() < TripUntil;
}

void AMyFPSPawn::TeachGuard()
{
    if (bToldGuard || !IsMeleeEquipped()) return;
    bToldGuard = true;
    Suggest(TEXT("Watch its hands. Step back, guard, or catch the arm [V]"), 5.f);
}

void AMyFPSPawn::Wrestle(AActor* By, float Seconds)
{
    if (bIsDead || !By || bGrabbed) return;
    Grab(By, Seconds);
    bWrestling = bGrabbed;
    WriggleWas = 0.f;
    if (!bToldWriggle)
    {
        bToldWriggle = true;
        Suggest(TEXT("Left and right to get loose. Or hit it. Or turn, and let something else hit it"), 5.f);
    }
}

void AMyFPSPawn::Wriggle(float Way)
{
    if (!bGrabbed || !bWrestling || FMath::Abs(Way) < 0.4f || Way * WriggleWas > 0.f) return;
    if (WriggleWas != 0.f)
    {
        GrabEndTime -= 0.17f;
        SpendStamina(2.5f);
        LandingShakeImpulse = FMath::Max(LandingShakeImpulse, 1.6f);
        SwayLocVel += FVector(0.f, 55.f * FMath::Sign(Way), 0.f);
        HurtRotVel += FVector(45.f * FMath::Sign(Way), 0.f, 40.f * FMath::Sign(Way));
    }
    WriggleWas = Way;
}

void AMyFPSPawn::LetLoose(const AActor* From)
{
    if (bGrabbed && (!From || GrabbedBy.Get() == From))
    {
        GrabEndTime = 0.f;
    }
}

void AMyFPSPawn::TickHurt(float DeltaTime)
{
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (Now < TripUntil) Hobble(0.3f);
    if (Now < WindUntil) Hobble(0.62f);
    for (int32 i = HurtSteps.Num() - 1; i >= 0; --i)
    {
        if (Now < HurtSteps[i].At) continue;
        const FHurtStep Q = HurtSteps[i];
        HurtSteps.RemoveAtSwap(i);
        if (Q.What == 0) ShoulderShove += Q.Way * Q.Strength;
        else if (Q.What == 1)
        {
            // whatever's in your hands goes where your shoulders went, and drops
            const float X = static_cast<float>(Q.Way.X), Y = static_cast<float>(Q.Way.Y);
            SwayLocVel += FVector(75.f * X, 95.f * Y, -55.f) * Q.Strength;
            SwayRotVel += FVector(-85.f - 40.f * X + FMath::FRandRange(-20.f, 20.f), 95.f * Y, 120.f * Y + FMath::FRandRange(-25.f, 25.f)) * Q.Strength;
        }
        else
        {
            AddBodyPush(Q.Way * (55.f * Q.Strength));       // a step, to stay up
            BodyDipVel -= 55.f * Q.Strength;
        }
    }
    for (int32 i = 0; i < 2; ++i)
    {
        const bool bDead = Now < ArmDeadUntil[i];
        ArmHurt[i] = FMath::Max(0.f, ArmHurt[i] - DeltaTime / 14.f);
        ArmLimp[i] = FMath::FInterpTo(ArmLimp[i], bDead ? 1.f : 0.f, DeltaTime, bDead ? 12.f : 3.f);
        if (!bDead && ArmDeadUntil[i] > 0.f)
        {
            ArmDeadUntil[i] = -1.f;
            if (i == 1 && HasArm(true) && Melee && !(Grapple && Grapple->IsBusy())) Melee->SetOffhandBusy(false, nullptr);
        }
    }
    // necks are quick, and not very stiff
    constexpr float Hz = 2.5f, Damping = 0.42f, K = 2.f * UE_PI * Hz;
    const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.1f);
    const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Dt / 0.005f), 1, 20);
    const float H = Dt / static_cast<float>(Steps);
    for (int32 i = 0; i < Steps; ++i)
    {
        HurtRotVel += (HurtRot * (-K * K) - HurtRotVel * (2.f * Damping * K)) * H;
        HurtRot += HurtRotVel * H;
        HurtLocVel += (HurtLoc * (-K * K * 1.4f) - HurtLocVel * (2.4f * Damping * K)) * H;
        HurtLoc += HurtLocVel * H;
    }
    HurtRot = HurtRot.GetClampedToMaxSize(24.f);
    HurtLoc = HurtLoc.GetClampedToMaxSize(11.f);
}
