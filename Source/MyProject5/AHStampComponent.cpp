// AHStampComponent.cpp

#include "AHStampComponent.h"
#include "AEnemy.h"
#include "AHFlesh.h"
#include "AHFxComponent.h"
#include "AHLeftover.h"
#include "AHLimbs.h"
#include "AHSelfBody.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"

UAHStampComponent::UAHStampComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;        // after the camera has settled
}

AMyFPSPawn* UAHStampComponent::GetPawn() const
{
    return Cast<AMyFPSPawn>(GetOwner());
}

AEnemy* UAHStampComponent::Find(FVector& At, float Range) const
{
    const AMyFPSPawn* You = GetPawn();
    if (!You || !You->IsOnGround())
    {
        return nullptr;
    }
    const FVector Feet = You->GetFeetLocation(), Fwd = You->GetActorForwardVector().GetSafeNormal2D();
    const FVector Mid = Feet + Fwd * 38.f;
    AEnemy* Best = nullptr;
    double Least = Range;
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
    {
        if (FVector::DistSquared(It->GetActorLocation(), Feet) > FMath::Square(260.)) continue;
        if (AAHLeftover* Arm = Cast<AAHLeftover>(*It))
        {
            const EAHLeftoverMood M = Arm->GetMood();
            if (Arm->IsDead() || M == EAHLeftoverMood::OnThroat || M == EAHLeftoverMood::Climbing || M == EAHLeftoverMood::Held || M == EAHLeftoverMood::Overhead) continue;
            const FVector P = Arm->ClosestPoint(Mid);
            const double D = FVector::Dist2D(P, Mid) - 25.;         // those first
            if (P.Z - Feet.Z > 45. || FVector::Dist2D(P, Feet) > Range || (FVector::DotProduct((P - Feet).GetSafeNormal2D(), Fwd) < 0.1 && FVector::Dist2D(P, Feet) > 30.)) continue;
            if (D < Least)
            {
                Least = D;
                Best = Arm;
                At = P;
            }
            continue;
        }
        FVector Loose;
        if (It->GetUnderfoot(Mid, Loose))
        {
            const double D = FVector::Dist2D(Loose, Mid) - 12.;
            if (D < Least && FVector::Dist2D(Loose, Feet) < Range)
            {
                Least = D;
                Best = *It;
                At = Loose;
            }
            continue;
        }
        const USkeletalMeshComponent* Skel = It->GetMesh();
        if (!Skel || !(It->IsDead() || It->GetBodyState() == EAHBodyState::Down) || It->IsHeld()) continue;
        for (const TCHAR* Bone : { TEXT("head"), TEXT("spine_04"), TEXT("spine_02"), TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("calf_l"), TEXT("calf_r"), TEXT("hand_l"), TEXT("hand_r") })
        {
            if (Skel->GetBoneIndex(Bone) == INDEX_NONE) continue;
            const FVector P = Skel->GetSocketLocation(Bone);
            const double D = FVector::Dist2D(P, Mid);
            if (P.Z - Feet.Z > 45. || D > Range * 0.62) continue;
            if (D < Least)
            {
                Least = D;
                Best = *It;
                At = P;
            }
        }
    }
    return Best;
}

bool UAHStampComponent::CanStamp() const
{
    const AMyFPSPawn* You = GetPawn();
    return Phase < 0.f && Cooldown <= 0.f && Under.IsValid() && You && !You->IsDead() && !You->IsGrabbed() && !You->IsInScene() && You->GetStamina() > Stamina * 0.5f;
}

FString UAHStampComponent::GetPrompt() const
{
    return CanStamp() ? FString(TEXT("Stamp")) : FString();
}

bool UAHStampComponent::Stamp()
{
    AMyFPSPawn* You = GetPawn();
    FVector At;
    if (!You || Phase >= 0.f || Cooldown > 0.f || !Find(At, Reach + 14.f))
    {
        return false;
    }
    Phase = 0.f;
    bLanded = false;
    Aim = At;
    FootAt = You->GetFeetLocation() + You->GetActorRightVector() * 10.f;
    You->SpendStamina(Stamina);
    if (!bWorn)
    {
        bWorn = true;
        Leg = NewObject<UAHSelfBodyComponent>(You, NAME_None, RF_Transient);
        Leg->SetUsingAbsoluteLocation(true);
        Leg->SetUsingAbsoluteRotation(true);
        Leg->SetUsingAbsoluteScale(true);
        Leg->SetupAttachment(You->GetRootComponent());
        Leg->SetOnlyOwnerSee(true);
        Leg->RegisterComponent();
        if (Leg->Wear())
        {
            Leg->SetOverlayMaterial(nullptr);       // (the blood on you doesn't know about cuts)
            // the whole of the leg from the hip down: cut there, like anybody else's (AHFlesh.h)
            const FAHFlesh* Flesh = FAHFlesh::Get();
            if (Flesh && AHCut::CanCut(Leg))
            {
                const FVector Hip = Flesh->OnLimb(EAHRegion::LegR, 0.03f);
                FAHCut Off;
                Off.N = Flesh->LimbDir(EAHRegion::LegR, Hip);
                Off.D = static_cast<float>(FVector::DotProduct(Off.N, Hip));
                AHCut::SetOnly(Leg, EAHRegion::LegR, Off);
            }
            else
            {
                AHLimbs::ShowLimb(Leg, EAHLimb::ThighR, false, false, true);
            }
        }
        else
        {
            Leg->DestroyComponent();
            Leg = nullptr;
        }
    }
    return true;
}

void UAHStampComponent::PoseLeg(const FVector& Sole)
{
    const AMyFPSPawn* You = GetPawn();
    if (!Leg || !You)
    {
        return;
    }
    const FVector Fwd = You->GetActorForwardVector().GetSafeNormal2D(), Feet = You->GetFeetLocation();
    // the body is modelled facing +Y
    const FQuat Turn = FRotationMatrix::MakeFromYZ(Fwd, FVector::UpVector).ToQuat();
    Leg->SetWorldLocationAndRotation(Feet, Turn);
    const FTransform In = FTransform(Turn, Feet).Inverse();
    FAHSelfPose P;
    P.Eyes = In.TransformPosition(You->GetPawnViewLocation());
    P.Up = (FVector::UpVector * 1.f - FVector::RightVector * 0.10f).GetSafeNormal();       // you lean back a little to lift it
    P.Front = FVector::RightVector;
    P.Length = 72.f;
    const FVector Ankle = In.TransformPosition(Sole + FVector(0.f, 0.f, 9.f));
    P.Ankle[1] = Ankle;
    P.Ankle[0] = FVector(-Ankle.X, 0.f, 9.f);
    P.Hand[0] = P.Eyes + FVector(20.f, 10.f, -60.f);
    P.Hand[1] = P.Eyes + FVector(-20.f, 10.f, -60.f);
    P.Knees = (FVector::RightVector + FVector::UpVector * 0.35f).GetSafeNormal();
    P.Flat = 1.f;
    Leg->Pose(P);
}

void UAHStampComponent::Land()
{
    AMyFPSPawn* You = GetPawn();
    bLanded = true;
    You->AddBodyDip(-85.f);
    You->AddViewKick(3.6f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Footstep_Concrete"), 6), Aim, 1.f, 0.72f, 1500.f);
    AEnemy::ReportNoise(this, Aim, 800.f, You);
    // where your foot is, not where it was when you made up your mind
    for (TActorIterator<AAHLeftover> It(GetWorld()); It; ++It)
    {
        const FVector P = It->ClosestPoint(Aim);
        if (!It->IsDead() && It->GetMood() != EAHLeftoverMood::Held && FVector::Dist2D(P, Aim) < 17. && FMath::Abs(P.Z - Aim.Z) < 40.)
        {
            It->Crush(P, -FVector::UpVector, You);
            return;
        }
    }
    AEnemy* Down = Under.Get();
    FVector Loose;
    if (Down && Down->GetUnderfoot(Aim, Loose))
    {
        if (FVector::Dist2D(Loose, Aim) > 24.) return;
        FHitResult Hit(Down, nullptr, Loose, FVector::UpVector);
        Hit.ImpactPoint = Loose;
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, Loose, 1.f, 2200.f);
        UGameplayStatics::ApplyPointDamage(Down, Damage, -FVector::UpVector, Hit, You->GetController(), You, UDamageType::StaticClass());
        return;
    }
    USkeletalMeshComponent* Skel = Down && !Cast<AAHLeftover>(Down) ? Down->GetMesh() : nullptr;
    if (!Skel)
    {
        return;
    }
    FName Bone = NAME_None;
    double Least = 26.;
    for (const TCHAR* B : { TEXT("head"), TEXT("spine_04"), TEXT("spine_02"), TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("calf_l"), TEXT("calf_r"), TEXT("hand_l"), TEXT("hand_r") })
    {
        const double D = Skel->GetBoneIndex(B) != INDEX_NONE ? FVector::Dist2D(Skel->GetSocketLocation(B), Aim) : 1.e6;
        if (D < Least)
        {
            Least = D;
            Bone = B;
        }
    }
    if (Bone.IsNone())
    {
        return;
    }
    FHitResult Hit(Down, Skel, Aim + FVector(0.f, 0.f, 6.f), FVector::UpVector);
    Hit.BoneName = Down->FindBodyBone(Bone);
    Hit.ImpactPoint = Aim + FVector(0.f, 0.f, 6.f);
    Hit.ImpactNormal = FVector::UpVector;
    const bool bHead = Bone == TEXT("head");
    AHRealism::PlayFlesh(this, bHead ? AHRealism::EFlesh::Break : AHRealism::EFlesh::Hit, Aim, 1.f, 2200.f);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(Hit.ImpactPoint, FVector(0.f, 0.f, 90.f), bHead ? 12 : 5, 0.5f);
    }
    if (!Hit.BoneName.IsNone())
    {
        Skel->AddImpulse(FVector(0.f, 0.f, -260.f), Hit.BoneName, true);
    }
    UGameplayStatics::ApplyPointDamage(Down, Damage * (bHead ? 1.8f : 1.f), -FVector::UpVector, Hit, You->GetController(), You, UDamageType::StaticClass());
}

void UAHStampComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    AMyFPSPawn* You = GetPawn();
    if (!You)
    {
        return;
    }
    Cooldown = FMath::Max(0.f, Cooldown - DeltaTime);
    if (Phase < 0.f)
    {
        LookTimer -= DeltaTime;
        if (LookTimer < 0.f)
        {
            LookTimer = 0.07f;
            FVector At;
            Under = You->IsDead() ? nullptr : Find(At, Reach);
        }
        return;
    }
    if (You->IsDead())
    {
        Phase = -1.f;
        if (Leg) Leg->SetVisibility(false);
        return;
    }
    const float Was = Phase;
    Phase += DeltaTime;
    const float Hit = RaiseSeconds + DownSeconds, Rest = Hit + 0.16f, Back = Rest + 0.27f;
    const FVector Fwd = You->GetActorForwardVector().GetSafeNormal2D(), Feet = You->GetFeetLocation();
    const FVector Stand = Feet + You->GetActorRightVector() * 10.f;
    if (Phase < RaiseSeconds)
    {
        // it follows the thing until it starts to come down
        FVector At;
        if (AEnemy* Now = Find(At, Reach + 25.f))
        {
            Under = Now;
            Aim = At;
        }
        const FVector To = Aim - Feet;
        const double Far = To.Size2D();
        if (Far > Reach) Aim = FVector(Feet.X, Feet.Y, Aim.Z) + To.GetSafeNormal2D() * Reach;
        if (Far > 55.) You->AddBodyPush(To.GetSafeNormal2D() * FMath::Min((Far - 55.) * 9., 150.) * DeltaTime * 8.);
    }
    // eyes on it
    if (AController* C = You->GetController(); C && Phase < Rest)
    {
        const FRotator Look = (Aim - You->GetPawnViewLocation()).Rotation(), Is = C->GetControlRotation();
        const float Pitch = static_cast<float>(FRotator::NormalizeAxis(Is.Pitch)), Want = FMath::Clamp(static_cast<float>(FRotator::NormalizeAxis(Look.Pitch)) + 16.f, -58.f, -30.f);
        FRotator New = Is;
        if (Pitch > Want) New.Pitch = FMath::FInterpTo(Pitch, Want, DeltaTime, 11.f);
        New.Yaw = Is.Yaw + FMath::FindDeltaAngleDegrees(Is.Yaw, Look.Yaw) * FMath::Min(1.f, DeltaTime * 5.f);
        C->SetControlRotation(New);
    }
    auto Ease = [](float X) { X = FMath::Clamp(X, 0.f, 1.f); return X * X * (3.f - 2.f * X); };
    const FVector Floor(Aim.X, Aim.Y, Feet.Z + 1.f);
    const FVector High = Feet + (Floor - Feet) * 0.72 + FVector(0.f, 0.f, 47.f);
    if (Phase < RaiseSeconds) FootAt = FMath::Lerp(Stand, High, static_cast<double>(Ease(Phase / RaiseSeconds)));
    else if (Phase < Hit) FootAt = FMath::Lerp(High, Floor, static_cast<double>(FMath::Square((Phase - RaiseSeconds) / DownSeconds)));
    else if (Phase < Rest) FootAt = Floor;
    else FootAt = FMath::Lerp(Floor, Stand - Fwd * 14.f, static_cast<double>(Ease((Phase - Rest) / (Back - Rest)))) + FVector(0.f, 0.f, 9.f * FMath::Sin(UE_PI * FMath::Clamp((Phase - Rest) / (Back - Rest), 0.f, 1.f)));
    if (Leg)
    {
        Leg->SetVisibility(true);
        PoseLeg(FootAt);
    }
    if (Was < Hit && Phase >= Hit && !bLanded)
    {
        Land();
    }
    if (Phase >= Back)
    {
        Phase = -1.f;
        Cooldown = 0.12f;
        if (Leg) Leg->SetVisibility(false);
    }
}
