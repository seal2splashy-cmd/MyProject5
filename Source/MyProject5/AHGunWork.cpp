// AHGunWork.cpp
// The other guns (AHGunSpec.h): put together from the parts Tools/build_guns_blender.py made, and everything on them that
// moves. Each part has one place it can be at any moment and the left hand gets its place from the same sum, so the hand
// can't be anywhere the thing in it isn't.

#include "AGun.h"
#include "AEnemy.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "UObject/SoftObjectPath.h"

namespace AHGunWorkLocal
{
    float Span(float P, float From, float To) { return FMath::Clamp((P - From) / (To - From), 0.f, 1.f); }
    /** Starts and stops like a hand does. */
    float Ease(float P, float From, float To) { const float T = Span(P, From, To); return T * T * T * (T * (6.f * T - 15.f) + 10.f); }
    /** Pushed: slow, then quick, then it hits the end. */
    float Shove(float P, float From, float To) { const float T = Span(P, From, To); return T * T * (3.f - 2.f * T) * 0.6f + T * T * T * 0.4f; }

    UStaticMesh* Model(const TCHAR* Gun, const TCHAR* Part)
    {
        const FString Name = FString::Printf(TEXT("SM_AH_%s_%s"), Gun, Part), Package = TEXT("/Game/AnomalyHunter/Weapons/Guns/") + Name;
        return FPackageName::DoesPackageExist(Package) ? Cast<UStaticMesh>(FSoftObjectPath(Package + TEXT(".") + Name).TryLoad()) : nullptr;
    }

    /** Turned about somewhere that isn't its own middle. */
    FTransform About(const FVector& Pivot, const FQuat& Turn, const FTransform& What)
    {
        return FTransform(Turn * What.GetRotation(), Pivot + Turn.RotateVector(What.GetLocation() - Pivot));
    }
}

UStaticMeshComponent* AGun::Part(const TCHAR* Name) const
{
    const TObjectPtr<UStaticMeshComponent>* Found = Parts.Find(Name);
    return Found ? Found->Get() : nullptr;
}

FVector AGun::PivotOf(const TCHAR* Name) const
{
    FVector At = FVector::ZeroVector;
    AHGuns::Pivot(Kind, Name, At);
    return At;
}

void AGun::Put(const TCHAR* Name, const FTransform& Where, bool bSeen)
{
    if (UStaticMeshComponent* P = Part(Name))
    {
        P->SetRelativeTransform(Where);
        P->SetHiddenInGame(!bSeen);
    }
}

void AGun::SetUpModel()
{
    using namespace AHGunWorkLocal;
    Spec = &AHGuns::Get(Kind);
    const FAHGunSpec& Is = *Spec;

    // what it is
    FireRate = Is.Rate;
    Damage = Is.Damage;
    MuzzleVelocity = Is.Speed;
    HipSpreadDeg = Is.Hip;
    AimSpreadDeg = Is.Aimed;
    ReloadTime = Is.Reload;
    EmptyReloadTime = Is.ReloadEmpty;
    GunshotNoiseRange = Is.Heard;
    MagSize = Is.Action == EAHAction::Cylinder || Is.Action == EAHAction::Break ? Is.Holds - 1 : Is.Holds;
    MaxSpareMags = Is.MostSpare;
    AmmoInMag = MagSize;
    bRoundChambered = true;
    SpareMags.Reset();

    // where everything is. They're all built round the same right hand: the pistol's.
    MeshComp->SetStaticMesh(Model(Is.Mesh, TEXT("Body")));
    MeshComp->SetRelativeLocation(Is.HeldAt);
    MeshComp->SetRelativeRotation(FRotator::ZeroRotator);
    MeshComp->SetRelativeScale3D(FVector::OneVector);
    GripOffset = FVector(-3.f, 0.f, -7.f);
    GripAxis = FVector(0.37f, 0.f, 0.929f);
    GripRadiusCm = 1.40f;
    GripDepthCm = 2.60f;
    SectionExponent = 3.f;
    TriggerFaceOffset = Is.TriggerFace;
    bHasTriggerFace = true;
    SupportHandOffset = Is.Support.IsNearlyZero() ? FVector(1.f, -0.6f, -1.5f) : Is.Support - GripOffset;
    SupportGripRadiusCm = Is.Support.IsNearlyZero() ? 2.3f : static_cast<float>(Is.SupportHalf.X);
    SupportGripDepthCm = 4.2f;
    MuzzleOffsetLocal = Is.Muzzle;
    AimLocation = FVector(Is.AimedAt, 0.f, -Is.SightZ);
    SightTiltDeg = 0.f;
    EjectionPortOffset = Is.Port;
    SlideTravelCm = Is.Travel;
    SlideCycleTime = FMath::Max(Is.Kick.Cycle, 0.04f);
    SlideLockFraction = 0.95f;
    MagRestLocation = FVector::ZeroVector;
    MagBaseAt = -Is.MagLong;
    HandOnMag = -0.55f * Is.MagLong;
    MagClearCm = 9.f;
    if (Is.Support.IsNearlyZero() == false)
    {
        // a long gun: it stays in the shoulder and comes over on its side
        ReloadPoseOffset = FVector(-1.f, -3.f, 3.f);
        ReloadPoseRotation = FRotator(9.f, -7.f, 30.f);
        CarryOffset = FVector(-2.f, -1.5f, -10.f);
        CarryRotation = FRotator(-14.f, -38.f, 0.f);    // laid flatter than it was: rolled in at a run his right wrist was ten degrees past where one goes
        CheckOffset = FVector(-3.f, -2.f, 3.f);
        CheckRotation = FRotator(10.f, -10.f, 42.f);
        MaxRetractionCm = 22.f;
        FreeAimPivot = FVector(-4.f, 12.f, -20.f);
    }
    if (Is.Action == EAHAction::Break)
    {
        // at arm's length and tipped back: the shells go in from this side of it, and close to his arm was across the whole picture
        ReloadPoseOffset = FVector(8.f, 1.5f, -4.5f);
        ReloadPoseRotation = FRotator(25.f, -8.f, 18.f);
    }

    // the parts. The slide, trigger and magazine are the same three everybody has; the rest are made here.
    bHasMechParts = MeshComp->GetStaticMesh() != nullptr;
    TriggerRestLocation = PivotOf(TEXT("Trigger"));
    TriggerComp->SetStaticMesh(Model(Is.Mesh, TEXT("Trigger")));
    TriggerComp->SetRelativeLocation(TriggerRestLocation);
    SlideComp->SetStaticMesh(Is.Action == EAHAction::Slide ? Model(Is.Mesh, TEXT("Bolt")) : nullptr);
    MagComp->SetStaticMesh(Model(Is.Mesh, TEXT("Mag")));
    for (const TCHAR* Name : { TEXT("Pump"), TEXT("Bolt"), TEXT("Saddle"), TEXT("Rear"), TEXT("Cylinder"), TEXT("Rounds"), TEXT("Crane"), TEXT("Hammer"), TEXT("HammerL"), TEXT("HammerR"), TEXT("Barrels"), TEXT("Charge"), TEXT("Shell") })
    {
        const bool bShell = FCString::Stricmp(Name, TEXT("Shell")) == 0;
        if (Is.Action == EAHAction::Slide && FCString::Stricmp(Name, TEXT("Bolt")) == 0) continue;
        UStaticMesh* Mesh = bShell ? (Is.Action == EAHAction::Pump ? Model(TEXT("Shell"), TEXT("Shell")) : nullptr) : Model(Is.Mesh, Name);
        if (!Mesh) continue;
        UStaticMeshComponent* P = NewObject<UStaticMeshComponent>(this);
        P->SetStaticMesh(Mesh);
        P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        P->SetCastShadow(false);
        P->SetupAttachment(MeshComp);
        P->SetRelativeLocation(PivotOf(Name));
        P->RegisterComponent();
        P->SetHiddenInGame(bShell);
        Parts.Add(Name, P);
    }
    UStaticMesh* Side = Part(TEXT("Saddle")) ? Model(TEXT("Shell"), TEXT("Shell")) : nullptr;
    for (int32 i = 0; Side && i < AHGuns::SideShells; ++i)
    {
        UStaticMeshComponent* P = NewObject<UStaticMeshComponent>(this);
        P->SetStaticMesh(Side);
        P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        P->SetCastShadow(false);
        P->SetupAttachment(MeshComp);
        P->SetRelativeTransform(AHGuns::SideShell(i));
        P->RegisterComponent();
        Parts.Add(AHGuns::SideName(i), P);
    }
    for (int32 i = 0; i < MeshComp->GetNumMaterials(); ++i) if (UMaterialInterface* Look = MeshComp->GetMaterial(i)) Look->SetForceMipLevelsToBeResident(true, true, 1.e6f);
    UE_LOG(LogTemp, Log, TEXT("AGun: %s, %d parts%s"), Is.Name, Parts.Num(), bHasMechParts ? TEXT("") : TEXT(" (NOT IMPORTED: Tools/import_guns_ue59.py)"));
}

void AGun::SightDot(USceneComponent* On, const FVector& At, const FVector& SizeCm, float Glow, bool bBlade)
{
    static const TCHAR* Look = TEXT("/Game/Generated/PostProcess/M_AH_SightDot");
    UStaticMesh* Shape = LoadObject<UStaticMesh>(nullptr, bBlade ? TEXT("/Engine/BasicShapes/Cube.Cube") : TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (!Shape || !On || !FPackageName::DoesPackageExist(Look)) return;
    UStaticMeshComponent* One = NewObject<UStaticMeshComponent>(this);
    One->SetStaticMesh(Shape);
    One->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    One->SetCastShadow(false);
    One->SetAffectDynamicIndirectLighting(false);
    One->SetupAttachment(On);
    One->SetRelativeLocation(At);
    One->SetRelativeScale3D(SizeCm * 0.01f);
    if (UMaterialInterface* Base = Cast<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Generated/PostProcess/M_AH_SightDot.M_AH_SightDot")).TryLoad()))
    {
        UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
        M->SetScalarParameterValue(TEXT("Glow"), Glow);
        M->SetVectorParameterValue(TEXT("Paint"), bBlade ? FLinearColor(0.012f, 0.012f, 0.013f) : FLinearColor(0.55f, 0.60f, 0.50f));
        One->SetMaterial(0, M);
    }
    One->RegisterComponent();
    Dots.Add(One);
}

void AGun::SightDots()
{
    if (Kind == EAHGun::Pistol)
    {
        if (!SlideComp->GetStaticMesh() || TriggerRestLocation.X < 2.2f) return;    // only the one these were measured on
        // its own front blade's two millimetres wide and vanishes at arm's length: a night sight's is nearer four
        SightDot(SlideComp, FVector(11.40f, 0.f, 1.165f), FVector(0.80f, 0.36f, 0.31f), 0.f, true);
        SightDot(SlideComp, FVector(10.99f, 0.f, 1.165f), FVector(0.05f, 0.31f, 0.31f), 16.f);     // brighter than the two behind it: it's the one he looks at
        SightDot(SlideComp, FVector(-5.10f, -0.43f, 1.40f), FVector(0.05f, 0.20f, 0.20f), 2.2f);
        SightDot(SlideComp, FVector(-5.10f, 0.43f, 1.40f), FVector(0.05f, 0.20f, 0.20f), 2.2f);
    }
    else if (GetSpec().FrontX > 0.f)
    {
        SightDot(MeshComp, FVector(GetSpec().FrontX - 0.19f, 0.f, GetSpec().SightZ - 0.14f), FVector(0.05f, 0.26f, 0.26f), 13.f);
    }
}

AGun::FHandWork AGun::Under(const FVector& At, float HalfWide, float HalfHigh, const FQuat& Turn) const
{
    FHandWork H;
    H.P = At;
    H.Axis = Turn.RotateVector(FVector(1.f, 0.f, 0.f));
    H.Fwd = Turn.RotateVector(FVector(0.f, 1.f, 0.22f).GetSafeNormal());
    H.ThumbAim = Turn.RotateVector(FVector(0.88f, -0.05f, 0.45f).GetSafeNormal());
    H.A = HalfHigh;
    H.B = HalfWide;
    H.N = 2.5f;
    H.Palm = -104.f;
    H.Roll = 28.f;                                      // across the palm, not along it: the wrist's under it and has bend left over, hip or shoulder (Tools/handsim/under.py)
    H.Knuckle = FVector2D(0.55f * HalfWide, 0.f);
    H.ThumbBase = FVector(-HalfWide - 0.9f, 0.2f, 3.6f);
    return H;
}

void AGun::HandTo(const FHandWork& InGun)
{
    const FTransform& Gun = CurrentRelativeTransform;
    auto Dir = [&Gun](const FVector& D) { return Gun.TransformVectorNoScale(D).GetSafeNormal(); };
    Work = InGun;
    Work.P = Gun.TransformPosition(InGun.P);
    Work.Axis = Dir(InGun.Axis);
    Work.Fwd = Dir(InGun.Fwd);
    Work.ThumbAim = Dir(InGun.ThumbAim);
}

FVector AGun::BeltInGun(FQuat& OutTurn) const
{
    OutTurn = CurrentRelativeTransform.GetRotation().Inverse() * FRotator(-34.f, 42.f, -16.f).Quaternion();
    return CurrentRelativeTransform.InverseTransformPosition(BeltFromEye);
}

void AGun::WorkParts(float Dt)
{
    using namespace AHGunWorkLocal;
    if (!bHasMechParts || !GetWorld()) return;
    const FAHGunSpec& Is = GetSpec();
    const float P = bReloading ? GetReloadProgress() : -1.f;
    const float Since = static_cast<float>(GetWorld()->GetTimeSeconds()) - FMath::Max(LastShotTime, WorkedAt);

    // the left hand's own place, unless it's got a job
    if (!Is.Support.IsNearlyZero())
    {
        FHandWork H;
        if (Is.bForegrip)
        {
            H.P = Is.Support;
            H.Axis = FVector(-0.10f, 0.f, 1.f).GetSafeNormal();
            H.Fwd = FVector(0.97f, 0.24f, 0.f).GetSafeNormal();
            H.ThumbAim = FVector(0.55f, 0.25f, 0.80f).GetSafeNormal();
            H.A = static_cast<float>(Is.SupportHalf.X);
            H.B = static_cast<float>(Is.SupportHalf.Y);
            H.N = 2.6f;
        }
        else H = Under(Is.Support, static_cast<float>(Is.SupportHalf.X), static_cast<float>(Is.SupportHalf.Y));
        H.Easy = FMath::Clamp(FMath::Max3(CheckNow, CarryNow, AimAlpha), 0.f, 1.f);         // tipped over, at a run, up at his eye: the hand rolls round it before the wrist breaks
        Hold = H;
    }

    switch (Is.Action)
    {
    case EAHAction::Slide:    WorkMagazine(P); break;
    case EAHAction::Pump:     WorkPump(P, Since); break;
    case EAHAction::Cylinder: WorkCylinder(P, Since); break;
    case EAHAction::Break:    WorkBreak(P, Since); break;
    }
    WorkP = FMath::Max(P, 0.f);
    if (P < 0.f) WorkP = 0.f;

    // Hold is seen from the eye too, like Work
    const FHandWork Kept = Work;
    HandTo(Hold);
    Hold = Work;
    Work = Kept;
}

void AGun::Throw(const FVector& From, const FVector& Way, float Speed, const FQuat& Lie)
{
    const FVector Port = EjectionPortOffset, Dir = EjectionDirection;
    const float Was = EjectionSpeed;
    EjectionPortOffset = From;
    EjectionDirection = Way;
    EjectionSpeed = Speed;
    EjectCasing();
    if (Casings.Num())
    {
        UStaticMeshComponent* Last = Casings[(NextCasing + Casings.Num() - 1) % Casings.Num()];
        if (Casings.Num() < MaxCasings) Last = Casings.Last();
        if (Last) Last->SetWorldRotation((MeshComp->GetComponentQuat() * Lie).GetNormalized(), false, nullptr, ETeleportType::TeleportPhysics);
    }
    EjectionPortOffset = Port;
    EjectionDirection = Dir;
    EjectionSpeed = Was;
}

// ------------------------------------------------------------------ pump

void AGun::WorkPump(float P, float Since)
{
    using namespace AHGunWorkLocal;
    const FAHGunSpec& Is = GetSpec();

    // Back hard, a beat, forward hard: he does it while the gun's still coming down
    const float Back = Shove(Since, 0.17f, 0.30f) * (1.f - Shove(Since, 0.38f, 0.52f));
    const FVector Slid(-Is.Travel * Back, 0.f, 0.f);
    Put(TEXT("Pump"), FTransform(PivotOf(TEXT("Pump")) + Slid));
    Put(TEXT("Bolt"), FTransform(PivotOf(TEXT("Bolt")) + Slid));
    Hold.P += Slid;
    Hold.Easy = FMath::Max(Hold.Easy, FMath::Min(1.f, 1.6f * Back));      // (right back against his ribs: the hand rolls round it)
    if (bHullIn && Since > 0.27f)
    {
        bHullIn = false;
        Throw(Is.Port + FVector(-1.f, 0.f, 0.f), FVector(-0.25f, 1.f, 0.55f), 260.f, FQuat::Identity);
    }
    if (Since > 0.17f && Since < 1.f && !bClosing && WorkedAt < LastShotTime)
    {
        WorkedAt = LastShotTime;                    // (once)
        bShut = false;
        if (!Noise(TEXT("SW_Pump"), 4, 1.f)) { Noise(TEXT("SW_Mag_Out"), 4, 1.f, 0.72f); }
        RecoilOffsetVel += FVector(-46.f, FMath::FRandRange(-6.f, 6.f), -12.f);
        FlipVel += FVector(-34.f, FMath::FRandRange(-8.f, 14.f), FMath::FRandRange(10.f, 28.f));
    }
    if (Since > 0.44f && Since < 1.f && WorkedAt == LastShotTime && !bShut)
    {
        bShut = true;                                   // ...and home again
        RecoilOffsetVel += FVector(34.f, 0.f, 6.f);
        FlipVel += FVector(24.f, -5.f, FMath::FRandRange(-20.f, -6.f));
    }

    for (int32 i = 0; i < AHGuns::SideShells; ++i) Put(AHGuns::SideName(i), AHGuns::SideShell(i), i < SideLeft);

    bWorking = false;
    if (P < 0.f)
    {
        Put(TEXT("Shell"), FTransform::Identity, false);
        return;
    }

    // One at a time: off the side of the gun, or out of his pocket when those are gone; round under it, nose first into the gate, and the thumb sees it home.
    const float Lead = bFirstIn ? 0.31f : 0.f, Q = Span(P, Lead, 1.f);
    FQuat BeltTurn;
    FVector Belt = BeltInGun(BeltTurn);
    const float Taken = Lead + (1.f - Lead) * (bFirstIn ? 0.03f : 0.39f);
    if (P < Taken) SideAt = Part(AHGuns::SideName(0)) ? SideLeft - 1 : -1;
    if (Reached(Taken, P) && SideAt >= 0)
    {
        SideLeft = FMath::Max(0, SideLeft - 1);
        if (!Noise(TEXT("SW_Gun_Handle"), 8, 0.35f, 1.5f)) Noise(TEXT("SW_Mag_Out"), 4, 0.2f, 1.7f);
    }
    const bool bSide = SideAt >= 0;
    if (bSide)
    {
        const FTransform There = AHGuns::SideShell(SideAt);
        Belt = There.GetLocation();
        BeltTurn = There.GetRotation();
    }
    const FVector Swing = bSide ? FVector(0.f, 5.f, 1.f) : FVector(0.f, 2.f, 2.f);
    const FVector Gate = Is.Mouth + FVector(-2.f, 0.f, -1.6f), Before = Gate + FVector(-3.5f, -1.5f, -5.5f), Home = Is.Mouth + FVector(6.5f, 0.f, 0.9f);
    const FQuat Nose = FRotator(16.f, 0.f, 0.f).Quaternion();
    FVector At;
    FQuat Turn;
    bool bSeen = false;
    if (bFirstIn && P < Lead)
    {
        const float A = Ease(P, 0.02f, Lead);
        const FHandWork H0 = Hold;
        FHandWork H = Under(FMath::Lerp(H0.P, Belt, A) - FVector(0.f, 3.f, 4.f) * FMath::Sin(UE_PI * A), FMath::Lerp(H0.B, 1.1f, A), FMath::Lerp(H0.A, 1.1f, A), FQuat::Slerp(FQuat::Identity, BeltTurn, A));
        H.Open = 26.f * FMath::Sin(UE_PI * FMath::Min(1.f, 1.6f * A));
        H.Easy = FMath::Min(1.f, 2.f * A);
        bWorking = true;
        HandTo(H);
        Put(TEXT("Shell"), FTransform::Identity, false);
        return;
    }
    if (Q < 0.36f && !bFirstIn)
    {
        const float A = Ease(Q, 0.f, 0.36f);                            // back down for the next
        At = FMath::Lerp(Gate, Belt, A) - Swing * FMath::Sin(UE_PI * A);
        Turn = FQuat::Slerp(Nose, BeltTurn, A);
    }
    else
    {
        const float Off = bFirstIn ? 0.04f : 0.40f, Slip = bSide ? Ease(Q, Off, Off + 0.13f) : 0.f;       // down out of its loop first
        const float A = Ease(Q, bSide ? Off + 0.09f : Off, 0.72f);
        Belt.Z -= 5.2f * Slip;
        const float In = Ease(Q, 0.70f, 0.80f), Up = Shove(Q, 0.79f, 0.95f);
        At = FMath::Lerp(FMath::Lerp(FMath::Lerp(Belt, Before, A), Gate, In), Home, Up) - Swing * FMath::Sin(UE_PI * A);
        Turn = FQuat::Slerp(FQuat::Slerp(BeltTurn, Nose, A), FQuat::Identity, Up);
        bSeen = Q > (bFirstIn ? 0.02f : 0.38f) && Q < 0.97f;
    }
    Put(TEXT("Shell"), FTransform(Turn, At), bSeen);
    // the hand has it by the brass, and stops at the gate: only the thumb goes in
    const float Stop = Shove(Q, 0.79f, 0.95f);
    FHandWork H = Under(FMath::Lerp(At + Turn.RotateVector(FVector(-1.6f, 0.f, 0.f)), Gate + FVector(-1.f, 0.f, -0.8f), Stop), 1.05f, 1.05f, Turn);
    H.Knuckle = FVector2D(1.2f, -0.6f);
    H.ThumbAim = Turn.RotateVector(FVector(0.95f, 0.f, 0.1f + 0.5f * Stop).GetSafeNormal());
    H.Open = 10.f + 16.f * Stop;
    H.Easy = 1.f;
    bWorking = true;
    HandTo(H);
    if (Reached(Lead + (1.f - Lead) * 0.90f, P)) { if (!Noise(TEXT("SW_Shell_In"), 6, 0.9f)) Noise(TEXT("SW_Mag_In"), 4, 0.8f, 1.35f); }
}

// ------------------------------------------------------------------ revolver

void AGun::WorkCylinder(float P, float Since)
{
    using namespace AHGunWorkLocal;
    const FVector Axis = PivotOf(TEXT("Cylinder")), Crane = PivotOf(TEXT("Crane")), HammerAt = PivotOf(TEXT("Hammer"));
    // it goes round as he pulls, and the hammer falls behind it
    CylinderTurn += (CylinderTo - CylinderTurn) * (1.f - FMath::Exp(-static_cast<float>(GetWorld()->GetDeltaSeconds()) / 0.018f));
    const float Cock = FMath::Exp(-FMath::Max(Since, 0.f) / 0.05f);
    Put(TEXT("Hammer"), FTransform(FRotator(26.f * Cock, 0.f, 0.f), HammerAt));

    const float Out = P < 0.f ? 0.f : Ease(P, 0.09f, 0.18f) * (1.f - Shove(P, 0.80f, 0.875f));
    const FQuat Swing(FVector::ForwardVector, FMath::DegreesToRadians(88.f * Out));
    const FTransform Round = About(Crane, Swing, FTransform(FQuat(FVector::ForwardVector, FMath::DegreesToRadians(CylinderTurn)), Axis));
    Put(TEXT("Cylinder"), Round);
    Put(TEXT("Crane"), FTransform(Swing, Crane));
    bWorking = false;
    if (P < 0.f)
    {
        Put(TEXT("Rounds"), Round);
        return;
    }

    // Out with it, muzzle up, the rod knocks the empties out; six fresh ones, all together; shut.
    const FVector Rod = About(Crane, Swing, FTransform(Axis + FVector(11.f, 0.f, 0.f))).GetLocation(), Middle = Round.GetLocation() + FVector(2.f, 0.f, 0.f);
    const float Push = Ease(P, 0.245f, 0.285f) * (1.f - Ease(P, 0.29f, 0.33f));
    FQuat BeltTurn;
    const FVector Belt = BeltInGun(BeltTurn);
    const float Down = Ease(P, 0.33f, 0.47f), Up = Ease(P, 0.52f, 0.67f), In = Shove(P, 0.68f, 0.735f);
    const FVector Behind = Round.GetLocation() + FVector(-4.6f, 0.f, 0.f);
    if (Reached(0.27f, P))
    {
        for (int32 i = 0; i < 6; ++i)
        {
            const float A = UE_PI / 3.f * i;
            Throw(Round.GetLocation() + FVector(-0.6f, 1.08f * FMath::Sin(A), 1.08f * FMath::Cos(A)), FVector(-1.f, FMath::FRandRange(-0.15f, 0.15f), FMath::FRandRange(-0.2f, 0.1f)), FMath::FRandRange(70.f, 130.f), FRotator(90.f, 0.f, 0.f).Quaternion());
        }
        if (!Noise(TEXT("SW_Rod"), 3, 1.f)) Noise(TEXT("SW_Mag_Out"), 4, 0.9f, 1.4f);
    }
    if (Reached(0.10f, P)) Noise(TEXT("SW_Mag_Release"), 4, 0.9f, 1.15f);
    if (Reached(0.70f, P)) Noise(TEXT("SW_Mag_In"), 4, 0.9f, 1.3f);
    if (Reached(0.87f, P)) { Noise(TEXT("SW_Mag_Seat"), 4, 1.f, 1.12f); FlipVel += FVector(6.f, 26.f, -50.f); }

    const bool bCarried = P > 0.50f && P < 0.735f;
    const FQuat CarryTurn = FQuat::Slerp(BeltTurn, Round.GetRotation(), Up);
    const FVector Carry = FMath::Lerp(FMath::Lerp(Belt, Behind, Up) - FVector(3.f, 3.f, 2.f) * FMath::Sin(UE_PI * Up), Round.GetLocation(), In);
    if (P < 0.27f) Put(TEXT("Rounds"), FTransform(Round.GetRotation(), Round.GetLocation() - FVector(2.2f * Push, 0.f, 0.f)));
    else if (bCarried) Put(TEXT("Rounds"), FTransform(CarryTurn, Carry));
    else Put(TEXT("Rounds"), Round, P >= 0.735f);

    FHandWork H;
    if (P < 0.33f)
    {
        // palm on the side of it, pushing it out; then the heel of the hand on the rod
        const float A = Ease(P, 0.17f, 0.245f);
        H = Under(FMath::Lerp(Middle + FVector(0.f, -0.2f, 0.f), Rod + FVector(-3.f * Push + 1.4f, 0.f, 0.f), A), FMath::Lerp(2.0f, 0.9f, A), FMath::Lerp(2.0f, 0.9f, A));
        H.Fwd = FMath::Lerp(FVector(0.1f, 0.35f, 1.f), FVector(0.f, 1.f, 0.3f), A).GetSafeNormal();
        H.Open = 22.f * (1.f - A) + 12.f * A;
    }
    else if (P < 0.735f)
    {
        const FVector From = Rod + FVector(1.4f, 0.f, 0.f);
        const FVector At = bCarried ? Carry + CarryTurn.RotateVector(FVector(-0.4f, 0.f, 0.f)) : FMath::Lerp(From, Belt, Down);
        H = Under(At, 1.55f, 1.55f, bCarried ? CarryTurn : FQuat::Slerp(FQuat::Identity, BeltTurn, Down));
        H.Open = bCarried ? 14.f * In : 24.f * FMath::Sin(UE_PI * Down);
    }
    else
    {
        // round the outside of it, and home
        H = Under(Middle + FVector(0.f, -0.3f, 0.f), 2.0f, 2.0f);
        H.Fwd = FVector(0.1f, 0.45f, 0.9f).GetSafeNormal();
        H.Open = 26.f;
    }
    H.Easy = 1.f;
    bWorking = P > 0.03f && P < 0.88f;
    HandTo(H);
}

// ------------------------------------------------------------------ side by side

void AGun::WorkBreak(float P, float Since)
{
    using namespace AHGunWorkLocal;
    const FAHGunSpec& Is = GetSpec();
    const FVector Hinge = PivotOf(TEXT("Barrels"));
    const int32 In = GetAmmoInMag();
    // a hammer falls for each one that's gone; they're back up once it's been open
    const float Reset = P < 0.f ? 0.f : Span(P, 0.12f, 0.2f);
    auto Fell = [&](bool bGone) { return FRotator(-38.f * (bGone ? 1.f - Reset : 0.f) * FMath::Min(1.f, Since / 0.02f), 0.f, 0.f); };
    Put(TEXT("HammerR"), FTransform(Fell(In < 2), PivotOf(TEXT("HammerR"))));
    Put(TEXT("HammerL"), FTransform(Fell(In < 1), PivotOf(TEXT("HammerL"))));

    // The barrels drop off the end of the frame under their own weight and bounce; shut, they snap.
    const float Drop = P < 0.f ? 0.f : FMath::Square(Span(P, 0.09f, 0.185f)) * (1.f - 0.10f * FMath::Sin(UE_PI * Span(P, 0.185f, 0.25f))) * (1.f - Shove(P, 0.80f, 0.885f));
    const FQuat Open = FRotator(-42.f * Drop, 0.f, 0.f).Quaternion();
    const FTransform Barrels(Open, Hinge);
    Put(TEXT("Barrels"), Barrels);
    // his left hand never lets go of them unless it has to
    const FVector Fore = Hinge + Open.RotateVector(Is.Support - Hinge);
    Hold = Under(Fore, static_cast<float>(Is.SupportHalf.X), static_cast<float>(Is.SupportHalf.Y), Open);
    Hold.Easy = FMath::Clamp(FMath::Max3(Drop, AimAlpha, FMath::Max(CheckNow, CarryNow)), 0.f, 1.f);         // (it goes round them as they drop, or they'd break his wrist)
    bWorking = false;
    if (P < 0.f)
    {
        Put(TEXT("Rounds"), Barrels);
        return;
    }
    if (Reached(0.09f, P)) Noise(TEXT("SW_Mag_Release"), 4, 1.f, 0.8f);
    if (Reached(0.18f, P))
    {
        if (!Noise(TEXT("SW_Break_Open"), 3, 1.f)) Noise(TEXT("SW_Mag_Seat"), 4, 1.f, 0.75f);
        FlipVel += FVector(-60.f, 0.f, 8.f);
        for (int32 i = 0; i < 2; ++i)
        {
            if (i == 1 && In > 1) break;            // (one that hasn't been fired stays where it is)
            Throw(Hinge + Open.RotateVector(FVector(-3.f, i ? Is.Barrels : -Is.Barrels, Is.Mouth.Z) - FVector(Hinge.X, 0.f, Hinge.Z)), FVector(-1.f, FMath::FRandRange(-0.25f, 0.25f), 0.75f), FMath::FRandRange(170.f, 230.f), Open);
        }
    }
    if (Reached(0.70f, P)) { if (!Noise(TEXT("SW_Shell_In"), 6, 1.f)) Noise(TEXT("SW_Mag_In"), 4, 1.f, 0.9f); }
    if (Reached(0.88f, P))
    {
        if (!Noise(TEXT("SW_Break_Shut"), 3, 1.f)) Noise(TEXT("SW_Slide_Release"), 4, 1.f, 0.8f);
        FlipVel += FVector(70.f, 0.f, -10.f);
    }

    FQuat BeltTurn;
    const FVector Belt = BeltInGun(BeltTurn);
    const float Down = Ease(P, 0.20f, 0.36f), Up = Ease(P, 0.41f, 0.60f), Slot = Ease(P, 0.60f, 0.655f), Thumb = Shove(P, 0.655f, 0.715f), Back = Ease(P, 0.72f, 0.80f);
    const FVector Way = Open.RotateVector(FVector::ForwardVector);
    const FVector Ready = Hinge - Way * 8.5f + Open.RotateVector(FVector(0.f, 0.f, 0.6f));
    const bool bCarried = P > 0.39f && P < 0.715f;
    const FQuat Turn = FQuat::Slerp(BeltTurn, Open, Up);
    const FVector Carry = FMath::Lerp(FMath::Lerp(FMath::Lerp(Belt, Ready, Up) + FVector(-2.f, -4.f, 0.f) * FMath::Sin(UE_PI * Up), Hinge - Way * 4.5f, Slot), Hinge, Thumb);
    if (P < 0.18f) Put(TEXT("Rounds"), Barrels);
    else if (bCarried) Put(TEXT("Rounds"), FTransform(Turn, Carry));
    else Put(TEXT("Rounds"), Barrels, P >= 0.715f);

    if (P > 0.20f && P < 0.80f)
    {
        // where the two shells are, in their own frame: their brass is about here
        const FVector Brass = FVector(0.6f, 0.f, Is.Mouth.Z) - FVector(Hinge.X, 0.f, Hinge.Z);
        FVector At;
        FQuat Q;
        float Wide, High;
        if (P < 0.39f) { At = FMath::Lerp(Fore, Belt, Down) + FVector(-3.f, -4.f, 0.f) * FMath::Sin(UE_PI * Down); Q = FQuat::Slerp(Open, BeltTurn, Down); Wide = FMath::Lerp(2.4f, 1.9f, Down); High = 1.2f; }
        else if (bCarried) { At = FMath::Lerp(Carry + Turn.RotateVector(Brass), Hinge - Way * 3.4f + Open.RotateVector(Brass), Thumb); Q = Turn; Wide = 1.95f; High = 1.1f; }
        else { At = FMath::Lerp(Hinge - Way * 3.4f + Open.RotateVector(Brass), Fore, Back) - FVector(0.f, 3.f, 4.f) * FMath::Sin(UE_PI * Back); Q = Open; Wide = FMath::Lerp(1.95f, 2.4f, Back); High = FMath::Lerp(1.1f, 1.7f, Back); }
        FHandWork H = Under(At, Wide, High, Q);
        H.Open = P < 0.39f ? 24.f * FMath::Sin(UE_PI * Down) : bCarried ? 8.f + 18.f * Thumb : 24.f * FMath::Sin(UE_PI * Back);
        H.Easy = 1.f;
        bWorking = true;
        HandTo(H);
    }
}

// ------------------------------------------------------------------ for trying them out

#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "MyFPSPawn.h"

namespace
{
    FAutoConsoleCommandWithWorldAndArgs CmdGive(TEXT("ah.Give"), TEXT("One of the guns, and plenty for it: 0 pistol, 1 revolver, 2 shotgun, 3 submachine gun, 4 sawn-off, 5 carbine; nothing = all of them"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            AMyFPSPawn* You = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(World, 0));
            if (!You) return;
            for (int32 i = 0; i < static_cast<int32>(EAHGun::Count); ++i)
            {
                if (Args.Num() && FCString::Atoi(*Args[0]) != i) continue;
                const FAHGunSpec& Is = AHGuns::Get(static_cast<EAHGun>(i));
                You->TakeGun(Is.Holds, i);
                for (int32 k = 0; k < (Is.bLoose ? 1 : 3); ++k) You->TakeAmmo(i, Is.bLoose ? 24 : Is.Holds);
            }
        }));
}
