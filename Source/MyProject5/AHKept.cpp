// AHKept.cpp

#include "AHKept.h"
#include "AHArmForm.h"
#include "AHDoor.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "AHMetaHumanBodyComponent.h"
#include "AHMetaHumanSetup.h"
#include "AHSelfBody.h"
#include "BodycamLensComponent.h"
#include "BodycamTorchComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"

namespace AHKeptLocal
{
    float KeptEase(float A, float B, float X)
    {
        const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f);
        return T * T * (3.f - 2.f * T);
    }
    float KeptDrift(float T, float Which) { return 0.6f * FMath::Sin(T + Which * 2.3f) + 0.4f * FMath::Sin(T * 1.73f + Which * 5.1f); }
    FQuat KeptTurn(const FVector& Axis, float Degrees) { return FQuat(Axis, FMath::DegreesToRadians(Degrees)); }
    FQuat KeptSwivel(const FVector& From, const FVector& FromSide, const FVector& To, const FVector& ToSide)
    {
        return FRotationMatrix::MakeFromXZ(To, ToSide).ToQuat() * FRotationMatrix::MakeFromXZ(From, FromSide).ToQuat().Inverse();
    }
    bool KeptClear(const AActor* From, const FVector& A, const AActor* To, const FVector& B)
    {
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(KeptClear), false, From);
        if (To) Params.AddIgnoredActor(To);
        AEnemy::SeePastCapsules(From->GetWorld(), Params);
        return !From->GetWorld()->LineTraceSingleByChannel(Hit, A, B, ECC_Visibility, Params);
    }
}
using namespace AHKeptLocal;

// ------------------------------------------------------------------ on four legs

AAHBeast::AAHBeast()
{
    if (HumanBody) HumanBody->ProfileName = TEXT("None");
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->bOrientRotationToMovement = true;
        Move->RotationRate = FRotator(0.f, 260.f, 0.f);
        Move->MaxAcceleration = 1100.f;
    }
    Hide = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Hide"));
    Hide->SetupAttachment(GetCapsuleComponent());
    Hide->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Hide->SetUsingAbsoluteLocation(true);
    Hide->SetUsingAbsoluteRotation(true);
    Hide->SetUsingAbsoluteScale(true);
    Hide->SetBoundsScale(1.5f);
    for (int32 i = 0; i < 3; ++i)
    {
        USphereComponent* S = CreateDefaultSubobject<USphereComponent>(*FString::Printf(TEXT("Hit_%d"), i));
        S->SetupAttachment(GetCapsuleComponent());
        S->SetUsingAbsoluteLocation(true);
        S->InitSphereRadius(i == 2 ? 21.f : 30.f);
        S->SetCollisionObjectType(ECC_Pawn);
        S->SetCollisionResponseToAllChannels(ECR_Ignore);
        S->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        S->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
        S->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        S->SetCanEverAffectNavigation(false);
        Hits.Add(S);
    }
    MaxHealth = 100000.f;
    DetectionRadius = DarkSightRange = CloseSenseRadius = 0.f;
    bPlayFootsteps = false;
    bHasVoice = false;
    bGrabbable = false;
}

void AAHBeast::BeginPlay()
{
    Super::BeginPlay();
    SetTestMode(true, true);
    Seed = FMath::FRandRange(0.f, 60.f);
    Side = FMath::RandBool() ? 1.f : -1.f;
    FacingYaw = static_cast<float>(GetActorRotation().Yaw);
    HalfTall = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    GetCapsuleComponent()->SetHiddenInGame(true);
    FloorZ = static_cast<float>(GetActorLocation().Z) - HalfTall;
    FloorZ = FloorAt(GetActorLocation());
    bReady = Body.Load(Hide, *Bones);
    if (!bReady)
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: no %s, so it isn't here (Tools/archive_people_ue59.py)"), *GetName(), *Bones);
        SetActorTickEnabled(false);
        Destroy();
        return;
    }
    Front = Body.I(FrontBone);
    Back = Body.I(BackBone);
    Neck = Body.I(TEXT("neck"));
    Head = Body.I(TEXT("head"));
    JawBone = Body.I(TEXT("jaw"));
    for (int32 i = 0; i < 3; ++i) Tail[i] = Body.I(FString::Printf(TEXT("tail_%d"), i + 1));
    for (int32 i = 1; i <= LegCount; ++i)
    {
        FAHChoirLeg L;
        L.A = Body.I(LegBone(i, 1));
        L.B = Body.I(LegBone(i, 2));
        L.C = Body.I(LegBone(i, 3));
        if (L.A == INDEX_NONE || L.B == INDEX_NONE || L.C == INDEX_NONE || Front == INDEX_NONE || Back == INDEX_NONE)
        {
            bReady = false;
            Destroy();
            return;
        }
        L.Home = Body.Rest[L.C];
        LegLong = static_cast<float>((Body.Rest[L.A] - Body.Rest[L.C]).Size());
        Legs.Add(L);
    }
}

AMyFPSPawn* AAHBeast::You() const
{
    AMyFPSPawn* Player = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
    return Player && !Player->IsDead() ? Player : nullptr;
}

float AAHBeast::FloorAt(const FVector& At) const
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BeastFloor), false, this);
    return GetWorld()->LineTraceSingleByObjectType(Hit, At, At - FVector(0.f, 0.f, 280.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params) ? static_cast<float>(Hit.ImpactPoint.Z) : FloorZ;
}

FVector AAHBeast::HeadAt() const
{
    return bReady && Body.P.IsValidIndex(Head) ? Hide->GetComponentTransform().TransformPosition(Body.P[Head]) : GetActorLocation() + GetActorForwardVector() * 80.f + FVector(0.f, 0.f, 60.f);
}

void AAHBeast::Go(const FVector& To, float Dt, float Speed, float Stop)
{
    MoveSpeed = Speed;
    MoveTowards(To, Dt, Stop, 1.f);
}

void AAHBeast::Stand(float Dt)
{
    MoveTowards(GetActorLocation(), Dt, 1.e6f, 0.f);
}

void AAHBeast::LookAt(const FVector& World)
{
    const FVector To = FTransform(FRotator(0.f, FacingYaw - 90.f, 0.f), FVector(GetActorLocation().X, GetActorLocation().Y, FloorZ)).InverseTransformPosition(World);
    Look = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(-To.X), static_cast<float>(To.Y))), -75.f, 75.f);
}

void AAHBeast::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (DeltaTime <= 0.f || !bReady)
    {
        return;
    }
    const float Dt = FMath::Min(DeltaTime, 0.05f);
    Clock += Dt;
    if (!IsFrozen())
    {
        Think(Dt);
        Animate(Dt);
    }
    if (Hits.Num() == 3)
    {
        const FTransform W = Hide->GetComponentTransform();
        Hits[0]->SetWorldLocation(W.TransformPosition(Body.P[Front]));
        Hits[1]->SetWorldLocation(W.TransformPosition(Body.P[Back]));
        Hits[2]->SetWorldLocation(HeadAt());
    }
}

void AAHBeast::Walk(float Dt, const FTransform& T, const FVector& Vel)
{
    const float V = static_cast<float>(Vel.Size2D());
    const FVector Way = V > 6.f ? Vel.GetSafeNormal2D() : FVector::ZeroVector;
    // walking it's one foot at a time; running, two, and they go a long way
    const float Fast = FMath::GetMappedRangeValueClamped(FVector2f(60.f, 560.f), FVector2f(0.f, 1.f), V);
    const float Long = LegLong * Grown, Seconds = FMath::Lerp(0.42f, 0.17f, Fast) * StepScale, Slack = Long * FMath::Lerp(0.15f, 0.50f, Fast);
    const int32 AtOnce = FeetUp > 0 ? FeetUp : Fast > 0.3f ? 2 : 1;
    int32 Moving = 0, Next = INDEX_NONE;
    float Worst = 0.f;
    for (int32 i = 0; i < Legs.Num(); ++i)
    {
        FAHChoirLeg& One = Legs[i];
        const FVector HomeW = T.TransformPosition(One.Home);
        if (One.At.IsZero() || FVector::Dist2D(One.At, HomeW) > Long * 2.2f)
        {
            One.At = One.From = One.To = FVector(HomeW.X, HomeW.Y, FloorAt(FVector(HomeW.X, HomeW.Y, FloorZ + 90.f)) + One.Home.Z * Grown);
            One.Phase = 1.f;
        }
        if (One.Phase < 1.f)
        {
            ++Moving;
            One.Phase = FMath::Min(1.f, One.Phase + Dt / One.Seconds);
            const float A = One.Phase * One.Phase * (3.f - 2.f * One.Phase);
            One.At = FMath::Lerp(One.From, One.To, A) + FVector(0.f, 0.f, One.Lift * FMath::Sin(PI * One.Phase));
            if (One.Phase >= 1.f)
            {
                One.At = One.To;
                AHRealism::PlayAt(this, AHRealism::RandomVariant(*PawSound, 3), One.At, PawLoud * FMath::Lerp(0.45f, 1.f, Fast), PawPitch * FMath::FRandRange(0.92f, 1.1f), 1500.f + 1300.f * Fast);
            }
            continue;
        }
        const float Off = static_cast<float>(FVector::Dist2D(One.At, HomeW));
        if (Off > (V > 6.f ? Slack : Long * 0.08f) && Off > Worst)
        {
            Worst = Off;
            Next = i;
        }
    }
    if (Next == INDEX_NONE || Moving >= AtOnce)
    {
        return;
    }
    FAHChoirLeg& One = Legs[Next];
    FVector To = T.TransformPosition(One.Home) + Vel * Seconds + Way * Slack * 0.85f;
    To.Z = FloorAt(FVector(To.X, To.Y, FloorZ + 90.f)) + One.Home.Z * Grown;
    One.From = One.At;
    One.To = To;
    One.Phase = 0.f;
    One.Seconds = Seconds;
    One.Lift = StepHigh * Long * FMath::Lerp(0.10f, 0.27f, Fast);
}

void AAHBeast::PlaceLegs(const FTransform& T)
{
    for (const FAHChoirLeg& One : Legs)
    {
        const FVector Hip = Body.P[One.A], RA = Body.Rest[One.B] - Body.Rest[One.A], RB = Body.Rest[One.C] - Body.Rest[One.B], RWhole = Body.Rest[One.C] - Body.Rest[One.A];
        float L1 = static_cast<float>(RA.Size()), L2 = static_cast<float>(RB.Size());
        FVector To = T.InverseTransformPosition(One.At) - Hip;
        const float D = FMath::Clamp(static_cast<float>(To.Size()), FMath::Abs(L1 - L2) + 3.f, (L1 + L2) * 1.14f);
        const float Stretch = FMath::Max(1.f, D / (L1 + L2 - 0.3f));
        L1 *= Stretch;
        L2 *= Stretch;
        To = To.GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
        const FVector RDir = RWhole.GetSafeNormal();
        // front knees go forwards, hocks go back: whichever way it was made. A straight leg's told
        FVector Pole = RA - RDir * FVector::DotProduct(RA, RDir);
        if (Pole.Size() < 1.5) Pole = FVector(0.f, One.Home.Y > 0. ? 1.f : -1.f, 0.f);
        const FVector RPole = Pole.GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
        const FVector Turned = Body.Q[Body.Up[One.A]].RotateVector(RPole);
        const FVector Bend = (Turned - To * FVector::DotProduct(Turned, To)).GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
        const float Cos = FMath::Clamp((L1 * L1 + D * D - L2 * L2) / (2.f * L1 * D), -1.f, 1.f);
        const FVector Knee = Hip + To * (L1 * Cos) + Bend * (L1 * FMath::Sqrt(1.f - Cos * Cos)), End = Hip + To * D;
        Body.Put(One.A, KeptSwivel(RA, RPole, Knee - Hip, Bend), Hip);
        Body.Put(One.B, KeptSwivel(RB, RPole, End - Knee, Bend), Knee);
        Body.Put(One.C, One.Phase < 1.f ? FQuat::Slerp(FQuat::Identity, Body.SetQ[One.B], 0.75f * FMath::Sin(PI * One.Phase)) : FQuat::Identity, End);
    }
}

void AAHBeast::Pose(float Dt, const FTransform& W, float V)
{
    const FVector LV = W.GetRotation().UnrotateVector(Lag);
    const float Run = FMath::GetMappedRangeValueClamped(FVector2f(180.f, 560.f), FVector2f(0.f, 1.f), V);
    const float Rate = FMath::Lerp(1.9f, 6.5f, FMath::Clamp(Pant, 0.f, 1.f)), Breath = FMath::Sin(Clock * Rate + Seed), Alive = 1.f - KeptEase(0.3f, 1.f, Fall), Down = KeptEase(0.f, 1.f, Fall), Bound = Clock * 10.5f;
    // running, the back opens and shuts; walking, it only sways
    const float Gather = Run * FMath::Sin(Bound);
    Body.Turn(0, KeptTurn(FVector::YAxisVector, 84.f * Side * Down + 1.1f * FMath::Sin(Clock * (2.f + V * 0.02f) + Seed)) * KeptTurn(FVector::XAxisVector, FMath::Clamp(static_cast<float>(LV.Y) * -0.008f, -6.f, 6.f) + 4.5f * Run * FMath::Sin(Bound + 0.9f) - 0.10f * EBow));
    Body.Move(0, FVector(0.f, 0.f, -0.62f * LegLong * Down - ELow - 0.35f * EBow + 6.f * Run * FMath::Abs(FMath::Sin(Bound * 0.5f)) + 0.5f * Breath - 6.f * Flinch));
    Body.Scale(Front, 1.f + (0.012f + 0.012f * Pant) * Breath * Alive);
    Body.Turn(Front, KeptTurn(FVector::ZAxisVector, 0.34f * Turn) * KeptTurn(FVector::XAxisVector, 7.f * Gather));
    Body.Turn(Back, KeptTurn(FVector::ZAxisVector, -0.40f * Turn) * KeptTurn(FVector::XAxisVector, -11.f * Gather));
    Body.Turn(Neck, KeptTurn(FVector::ZAxisVector, 0.45f * ELook + 0.3f * Turn + 2.5f * Alive * KeptDrift(Clock * 0.6f, Seed)) * KeptTurn(FVector::XAxisVector, -ENeck - 5.f * Gather + 9.f * Flinch));
    Body.Turn(Head, KeptTurn(FVector::ZAxisVector, 0.55f * ELook) * KeptTurn(FVector::XAxisVector, -EHead + 4.f * Gather + 2.f * Alive * KeptDrift(Clock * 0.9f, Seed + 2.f)) * KeptTurn(FVector::YAxisVector, 8.f * Flinch * Side));
    Body.Turn(JawBone, KeptTurn(FVector::XAxisVector, -EJaw - 3.f * Pant * (0.5f + 0.5f * Breath)));
    for (int32 i = 0; i < 3; ++i)
    {
        Body.Turn(Tail[i], KeptTurn(FVector::ZAxisVector, TailWag * FMath::Sin(Clock * 6.f - i * 0.8f) + 5.f * Alive * KeptDrift(Clock * 0.9f - i * 0.5f, Seed + 7.f) - 0.35f * Turn) * KeptTurn(FVector::XAxisVector, -ETail * (i == 0 ? 0.6f : 0.35f) - 8.f * Run));
    }
}

void AAHBeast::Animate(float Dt)
{
    const FVector Me = GetActorLocation(), Vel(GetVelocity().X, GetVelocity().Y, 0.f);
    const float V = static_cast<float>(Vel.Size());
    Lag = FMath::VInterpTo(Lag, Vel, Dt, 4.f);
    const float Off = FMath::FindDeltaAngleDegrees(FacingYaw, static_cast<float>(GetActorRotation().Yaw));
    FacingYaw += Off * FMath::Min(1.f, Dt * 7.f);
    Turn = FMath::FInterpTo(Turn, FMath::Clamp(Off, -34.f, 34.f), Dt, 4.f);
    Flinch = FMath::FInterpTo(Flinch, 0.f, Dt, 2.6f);
    float Sum = 0.f;
    int32 N = 0;
    for (const FAHChoirLeg& One : Legs)
    {
        if (One.At.IsZero()) continue;
        Sum += static_cast<float>((One.Phase < 1.f ? One.To.Z : One.At.Z) - One.Home.Z * Grown);
        ++N;
    }
    FloorZ = FMath::FInterpTo(FloorZ, N ? Sum / static_cast<float>(N) : static_cast<float>(Me.Z) - HalfTall, Dt, 8.f);

    ENeck = FMath::FInterpTo(ENeck, NeckDown, Dt, 3.6f);
    EHead = FMath::FInterpTo(EHead, HeadDown, Dt, 4.5f);
    ELook = FMath::FInterpTo(ELook, Look, Dt, 3.2f);
    EJaw = FMath::FInterpTo(EJaw, Jaw, Dt, 9.f);
    EBow = FMath::FInterpTo(EBow, Bow, Dt, 3.f);
    if (Tall > 0.f)
    {
        // what's over it, and over where it's about to be
        float Room = Tall * Grown + 40.f;
        const FVector Ahead = Vel.IsNearlyZero(20.) ? GetActorForwardVector() : Vel.GetSafeNormal();
        FCollisionQueryParams Params(SCENE_QUERY_STAT(BeastRoom), false, this);
        for (int32 i = -1; i < 4; ++i)
        {
            FHitResult Hit;
            const FVector At = FVector(Me.X, Me.Y, FloorZ + 120.f) + Ahead * (45. * i);
            if (GetWorld()->LineTraceSingleByObjectType(Hit, At, FVector(At.X, At.Y, FloorZ + Tall * Grown + 30.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params) && !Hit.bStartPenetrating) Room = FMath::Min(Room, static_cast<float>(Hit.ImpactPoint.Z) - FloorZ);
        }
        Stoop = FMath::FInterpTo(Stoop, FMath::Clamp((Tall + 18.f - Room / Grown) / (Tall + 18.f - Tightest), 0.f, 1.f), Dt, 5.f);
    }
    ELow = FMath::FInterpTo(ELow, Low + Knees * Stoop, Dt, 4.f);
    ETail = FMath::FInterpTo(ETail, TailUp, Dt, 2.5f);

    // the mesh looks along +Y
    const FQuat Faces = FRotator(0.f, FacingYaw - 90.f, 0.f).Quaternion();
    const FTransform W(Faces, FVector(Me.X, Me.Y, FloorZ), FVector(Grown));
    Hide->SetWorldTransform(W);
    if (Fall < 0.3f) Walk(Dt, W, Vel);

    Body.Begin();
    const float Down = KeptEase(0.f, 1.f, Fall);
    Pose(Dt, W, V);
    Body.Solve();
    if (Down < 0.4f)
    {
        PlaceLegs(W);
        Body.Solve();
    }
    Body.Apply();
}

// ------------------------------------------------------------------ Black Shuck

AAHShuck::AAHShuck()
{
    Bones = TEXT("/Game/AnomalyHunter/Characters/Archive/SKM_AH_A_Shuck.SKM_AH_A_Shuck");
    GetCapsuleComponent()->InitCapsuleSize(40.f, 80.f);
    PawLoud = 0.75f;
    PawPitch = 0.8f;
    Eye = CreateDefaultSubobject<UPointLightComponent>(TEXT("Eye"));
    Eye->SetupAttachment(GetCapsuleComponent());
    Eye->SetUsingAbsoluteLocation(true);
    Eye->SetIntensityUnits(ELightUnits::Lumens);
    Eye->SetIntensity(5.f);
    Eye->SetLightColor(FLinearColor(1.f, 0.10f, 0.03f));
    Eye->SetAttenuationRadius(170.f);
    Eye->SetSourceRadius(1.5f);
    Eye->SetCastShadows(false);
}

void AAHShuck::BeginPlay()
{
    Super::BeginPlay();
    Set(EMood::Prowl, 4.f);
    NextHowl = FMath::FRandRange(18.f, 40.f);
}

void AAHShuck::Set(EMood New, float InFor)
{
    if (Mood != New) Since = 0.f;
    Mood = New;
    For = InFor;
    bBit = false;
    LeapAt = -1.f;
}

bool AAHShuck::IsLit(const AMyFPSPawn* Player) const
{
    if (!Player) return false;
    const UBodycamTorchComponent* Torch = Player->GetTorch();
    if (Torch && Torch->IsTorchOn()) return true;
    if (const AAHLure* L = Player->GetLure(); L && L->Kind == EAHLureKind::Lantern && L->IsGood()) return true;
    return Player->GetVisibility01() > 0.42f;
}

void AAHShuck::GoHome()
{
    bHome = true;
    Lamp.Reset();
    Set(EMood::Prowl, 1.f);
}

float AAHShuck::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    FVector Point = GetActorLocation(), Dir = FVector::UpVector;
    if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
    {
        const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(DamageEvent);
        Point = P.HitInfo.ImpactPoint;
        Dir = -FVector(P.ShotDirection).GetSafeNormal();
    }
    // what comes out of it isn't blood. It's what you get when you beat a carpet
    if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Puff(Point, Dir * 120.f + FVector(0.f, 0.f, 30.f), 9.f, 60.f, 1.6f, 0.5f, FLinearColor(0.05f, 0.045f, 0.04f));
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Point, 0.6f, 1800.f);
    Flinch = 1.f;
    LastHitTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    Hurt += DamageAmount;
    if (Hurt > 130.f && Mood != EMood::Away)
    {
        Hurt = 0.f;
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_ShuckYelp"), 2), HeadAt(), 1.f, 0.9f, 4500.f);
        const FVector From = You() ? You()->GetActorLocation() : Point;
        Going = RandomReachablePoint(GetActorLocation() + (GetActorLocation() - From).GetSafeNormal2D() * 1500.f, 700.f);
        Set(EMood::Away, 9.f);
    }
    return DamageAmount;
}

void AAHShuck::Bite(const FVector& At)
{
    AMyFPSPawn* Player = You();
    if (!Player) return;
    NextBite = Now() + 1.5f;
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_ShuckBite"), 2), HeadAt(), 1.f, 1.f, 3000.f);
    const EAHMet Met = Give(At, (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(), 27.f, 520.f);
    if (Met != EAHMet::No && Met != EAHMet::Broken)
    {
        // a mouthful of something that isn't you
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_ShuckYelp"), 2), HeadAt(), 0.8f, 1.05f, 3000.f);
        Flinch = 1.f;
        Hurt += 45.f;
        NextBite = Now() + 2.2f;
        return;
    }
    Player->AddViewKick(9.f);
    if (UBodycamLensComponent* Lens = Player->GetBodycamLens()) Lens->ForceGlitch(0.35f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, At, 0.9f, 2000.f);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(HeadAt(), (HeadAt() - Player->GetActorLocation()).GetSafeNormal() * 120.f, 12, 0.7f);
}

void AAHShuck::Snap(bool bThenHunt)
{
    bThenHunts = bThenHunt;
    Set(EMood::Snap, 1.35f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_ShuckGrowl"), 3), HeadAt(), 1.f, 0.8f, 3400.f);
}

void AAHShuck::Think(float Dt)
{
    AMyFPSPawn* Player = You();
    const FVector Me = GetActorLocation();
    const float Dist = Player ? static_cast<float>(FVector::Dist(Player->GetActorLocation(), Me)) : 1.e6f;
    Since += Dt;
    For -= Dt;
    Hurt = FMath::Max(0.f, Hurt - 5.f * Dt);
    Bump = FMath::Max(0.f, Bump - Dt);
    NeckDown = HeadDown = Jaw = Bow = Low = Look = TailWag = TailUp = 0.f;
    Pant = 0.25f;

    // the one eye, and what's in it
    if (Clock > NextLook)
    {
        NextLook = Clock + 0.18f;
        const bool bLit = IsLit(Player);
        bSees = bLit && Dist < SightRange && (KeptClear(this, HeadAt(), Player, Player->GetPawnViewLocation()) || KeptClear(this, HeadAt(), Player, Player->GetActorLocation()));
        if (bSees)
        {
            LastLit = Player->GetActorLocation();
            LitAt = Clock;
        }
        if (!bHome && Mood != EMood::Leap && Mood != EMood::Snap && Mood != EMood::Away)
        {
            AAHLure* Best = nullptr;
            double Near = FMath::Square(5200.);
            for (TActorIterator<AAHLure> It(GetWorld()); It; ++It)
            {
                if (It->Kind != EAHLureKind::Lantern || !It->IsGood() || It->IsHeld()) continue;
                const double D = FVector::DistSquared(It->GetActorLocation(), Me);
                // the ones on the rack in Feeding are behind glass, near enough: it has to be on the floor
                if (D < Near && It->GetVelocity().Size() < 30. && FMath::Abs(It->GetActorLocation().Z - FloorAt(It->GetActorLocation() + FVector(0.f, 0.f, 20.f))) < 45. && !It->ActorHasTag(TEXT("OnShelf")))
                {
                    Near = D;
                    Best = *It;
                }
            }
            Lamp = Best;
        }
    }
    Eye->SetWorldLocation(HeadAt() + GetActorForwardVector() * 20.f);
    Eye->SetIntensity((bSees || Mood == EMood::Lamp ? 11.f : 5.f) * (FMath::Fmod(Clock + Seed, 5.3f) < 0.13f ? 0.f : 1.f));

    if (bHome)
    {
        // round and round. It was better out there
        if (FVector::Dist2D(Going, Me) < 110. || Clock > NextHowl)
        {
            Going = RandomReachablePoint(Me, 700.f);
            NextHowl = Clock + 9.f;
        }
        Go(Going, Dt, 120.f, 70.f);
        NeckDown = 18.f;
        return;
    }

    // you walked into it
    if (Player && Dist < 118.f && Bump <= 0.f && Mood != EMood::Leap && Mood != EMood::Snap && Mood != EMood::Away && Mood != EMood::Hunt)
    {
        Bump = 4.f;
        Going = RandomReachablePoint(Me, 900.f);
        Snap(false);
    }

    switch (Mood)
    {
    case EMood::Prowl:
        NeckDown = 24.f + 6.f * KeptDrift(Clock * 0.5f, Seed);
        HeadDown = 8.f;
        Look = 34.f * KeptDrift(Clock * 0.37f, Seed + 3.f);
        if (bSees)
        {
            Set(EMood::Stare, FMath::GetMappedRangeValueClamped(FVector2f(600.f, 2600.f), FVector2f(0.7f, 2.4f), Dist));
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_ShuckGrowl"), 3), HeadAt(), 0.9f, 1.f, 4200.f);
            break;
        }
        if (Lamp.IsValid())
        {
            Set(EMood::Lamp, 1.e6f);
            break;
        }
        if (Clock - LitAt < 9.f && FVector::Dist2D(LastLit, Me) > 160.)
        {
            Go(LastLit, Dt, 210.f, 110.f);          // it was round here
            break;
        }
        if (FVector::Dist2D(Going, Me) < 130. || For < 0.f)
        {
            // it keeps to where you are, near enough, without knowing it
            const FVector About = Player && FMath::FRand() < 0.55f ? Player->GetActorLocation() : Me;
            Going = RandomReachablePoint(About, 2300.f);
            For = 16.f;
        }
        Go(Going, Dt, 165.f, 90.f);
        break;

    case EMood::Lamp:
    {
        AAHLure* L = Lamp.Get();
        if (!L || L->IsHeld() || !L->IsGood())
        {
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_ShuckGrowl"), 3), HeadAt(), 0.9f, 0.9f, 3000.f);
            Set(EMood::Stare, 1.2f);
            break;
        }
        const FVector To = L->GetActorLocation();
        LookAt(To);
        if (FVector::Dist2D(To, Me) > 190.)
        {
            Go(FVector(To.X, To.Y, Me.Z), Dt, 330.f, 150.f);
            NeckDown = 6.f;
        }
        else
        {
            // down it goes, with its chin on its paws
            Stand(Dt);
            const FRotator Face(0.f, (To - Me).Rotation().Yaw, 0.f);
            SetActorRotation(FMath::RInterpTo(GetActorRotation(), Face, Dt, 2.f));
            Low = 52.f;
            NeckDown = 38.f;
            HeadDown = -12.f;
            TailWag = 6.f;
            Pant = 0.1f;
            if (Player && !bTold && Dist < 1600.f)
            {
                bTold = true;
                Player->Suggest(TEXT("It'll stay there as long as the lantern does"), 5.f);
            }
            // you'd have to be very bright to be more interesting than that
            if (bSees && Dist < 520.f) Set(EMood::Stare, 1.4f);
        }
        break;
    }

    case EMood::Stare:
        Stand(Dt);
        if (Player && (bSees || Dist < 400.f)) LookAt(Player->GetPawnViewLocation());
        if (bSees) SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, (LastLit - Me).Rotation().Yaw, 0.f), Dt, 3.f));
        NeckDown = 20.f;
        HeadDown = -14.f;
        Bow = 26.f;
        Jaw = 9.f;
        TailUp = 24.f;
        if (For <= 0.f)
        {
            if (bSees)
            {
                Set(EMood::Hunt, 12.f);
                AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_ShuckBark"), 2), HeadAt(), 1.f, 1.f, 6000.f);
            }
            else Set(EMood::Prowl, 0.f);
        }
        break;

    case EMood::Hunt:
        Pant = 1.f;
        Jaw = 14.f;
        TailUp = 12.f;
        Go(LastLit, Dt, RunSpeed, 40.f);
        if (bSees && Player)
        {
            For = 5.f;
            LookAt(Player->GetPawnViewLocation());
            if (LeapAt < 0.f && Dist < 460.f && Dist > 210.f && Clock > NextBite && GetVelocity().Size2D() > 200.)
            {
                // it barks, and then it's in the air
                LeapAt = Clock + 0.16f;
                AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_ShuckBark"), 2), HeadAt(), 1.f, 1.15f, 5000.f);
            }
            if (LeapAt > 0.f && Clock > LeapAt)
            {
                LeapAt = -1.f;
                LeapTo = Player->GetActorLocation() + Player->GetVelocity() * 0.25f;
                const FVector Dir = (LeapTo - Me).GetSafeNormal2D();
                LaunchCharacter(Dir * (780.f * WorldPace) + FVector(0.f, 0.f, 230.f), true, true);
                Set(EMood::Leap, 0.8f);
                break;
            }
            if (Dist < 205.f && Clock > NextBite && LeapAt < 0.f)
            {
                Snap(true);
                break;
            }
        }
        else if (FVector::Dist2D(LastLit, Me) < 130. || For <= 0.f)
        {
            // it's here. It was here. It was lit
            Set(EMood::Stare, 2.6f);
            LitAt = Clock - 6.f;
            if (Player && !bTold && Dist < 900.f)
            {
                bTold = true;
                Player->Suggest(TEXT("It can't see you in the dark. Not if you keep still, and don't touch it"), 5.f);
            }
        }
        break;

    case EMood::Snap:
    {
        // down in front, lips up. It means it, but it says so
        const bool bGoes = Since > 0.52f;
        Bow = bGoes ? 0.f : 34.f;
        NeckDown = bGoes ? -8.f : 26.f;
        HeadDown = bGoes ? -4.f : -20.f;
        Jaw = bGoes ? 36.f : 16.f + 3.f * FMath::Sin(Clock * 40.f);
        TailUp = 26.f;
        Pant = 0.8f;
        if (!bGoes)
        {
            Stand(Dt);
            if (Player)
            {
                LookAt(Player->GetPawnViewLocation());
                SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), FRotator(0.f, (Player->GetActorLocation() - Me).Rotation().Yaw, 0.f), Dt, Since < 0.42f ? 210.f : 0.f));
            }
        }
        else if (Since - Dt <= 0.52f)
        {
            LaunchCharacter(GetActorForwardVector() * FMath::Clamp((Dist - 95.f) * 4.2f, 120.f, 520.f) + FVector(0.f, 0.f, 95.f), true, true);
        }
        FVector On;
        if (bGoes && !bBit && Since < 0.8f && Reaches(HeadAt(), HeadAt() + GetActorForwardVector() * 26.f, 17.f, On))
        {
            bBit = true;
            Bite(On);
        }
        if (For <= 0.f)
        {
            NextBite = FMath::Max(NextBite, Clock + 0.7f);
            Set(bThenHunts ? EMood::Hunt : EMood::Stare, bThenHunts ? 5.f : 2.f);
        }
        break;
    }

    case EMood::Leap:
        Jaw = 34.f;
        NeckDown = -14.f;
        HeadDown = -10.f;
        Pant = 1.f;
        if (FVector On; !bBit && Player && (Reaches(HeadAt(), HeadAt() + GetActorForwardVector() * 30.f, 19.f, On) || Reaches(Me, Me + GetActorForwardVector() * 45.f, 22.f, On)))
        {
            Bite(On);
            bBit = true;
        }
        if (For <= 0.f)
        {
            NextBite = FMath::Max(NextBite, Clock + 0.9f);
            Set(EMood::Hunt, 4.f);
        }
        break;

    case EMood::Away:
        TailUp = -20.f;
        NeckDown = 26.f;
        Go(Going, Dt, 520.f, 90.f);
        if (For <= 0.f || FVector::Dist2D(Going, Me) < 120.) Set(EMood::Prowl, 3.f);
        break;
    }

    if (Clock > NextBreath && Mood != EMood::Leap)
    {
        NextBreath = Clock + FMath::Lerp(FMath::FRandRange(2.4f, 3.6f), 0.55f, FMath::Clamp(Pant, 0.f, 1.f));
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_ShuckBreath"), 3), HeadAt(), 0.5f + 0.4f * Pant, FMath::FRandRange(0.94f, 1.06f), 1900.f);
    }
    if (Clock > NextHowl && Mood == EMood::Prowl)
    {
        NextHowl = Clock + FMath::FRandRange(45.f, 100.f);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_ShuckHowl"), 1), HeadAt(), 1.f, FMath::FRandRange(0.94f, 1.02f), 12000.f);
    }
}

// ------------------------------------------------------------------ the Hush

AAHHush::AAHHush()
{
    Bones = TEXT("/Game/AnomalyHunter/Characters/Archive/SKM_AH_A_Hush.SKM_AH_A_Hush");
    GetCapsuleComponent()->InitCapsuleSize(34.f, 70.f);
    PawLoud = 0.f;
}

float AAHHush::Overheard(const UObject* Context, const FVector& Where, float Range, const AActor* NoiseMaker)
{
    const UWorld* World = Context ? Context->GetWorld() : nullptr;
    if (!World) return Range;
    if (const AMyFPSPawn* Player = Cast<AMyFPSPawn>(NoiseMaker); Player && Player->GetArmForm() && Player->GetArmForm()->IsQuiet() && Range < 2000.f) Range *= 0.22f;
    for (TActorIterator<AAHHush> It(World); It; ++It)
    {
        if (It->bDown) continue;
        const float D = static_cast<float>(FVector::Dist(It->GetActorLocation(), Where));
        if (D < It->QuietRange) Range *= FMath::GetMappedRangeValueClamped(FVector2f(It->QuietRange * 0.6f, It->QuietRange), FVector2f(0.06f, 1.f), D);
    }
    return Range;
}

float AAHHush::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    FVector Point = GetActorLocation(), Dir = FVector::UpVector;
    if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
    {
        const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(DamageEvent);
        Point = P.HitInfo.ImpactPoint;
        Dir = -FVector(P.ShotDirection).GetSafeNormal();
    }
    if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(Point, Dir * 120.f + FVector(0.f, 0.f, 40.f), 9, 0.8f);
    Flinch = 1.f;
    LastHitTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (bDown) return 0.f;
    Health -= DamageAmount;
    Shy = 6.f;
    Trust = 0.f;
    if (Health <= 0.f)
    {
        bDown = true;
        OnDeath();
        SetLifeSpan(0.f);
        // and everything it's ever heard comes out
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_HushDies"), 1), HeadAt(), 1.f, 1.f, 12000.f);
        AEnemy::ReportNoise(this, GetActorLocation(), 7000.f, this);
        if (AMyFPSPawn* Player = You()) Player->Hear(TEXT("Every sound it ever swallowed comes out at once"), 5.f);
    }
    return DamageAmount;
}

void AAHHush::Think(float Dt)
{
    AMyFPSPawn* Player = You();
    const FVector Me = GetActorLocation();
    if (Cage.IsZero()) Cage = Going = Me;
    Fall = FMath::FInterpConstantTo(Fall, bDown ? 1.f : 0.f, Dt, 0.8f);
    if (bDown)
    {
        Stand(Dt);
        return;
    }
    const float Dist = Player ? static_cast<float>(FVector::Dist(Player->GetActorLocation(), Me)) : 1.e6f;
    NeckDown = HeadDown = Look = 0.f;
    TailWag = 4.f;
    Shy = FMath::Max(0.f, Shy - Dt);
    if (!bOut && FVector::Dist2D(Me, Cage) > 420.) bOut = true;
    if (Player && Dist < 700.f) LookAt(Player->GetPawnViewLocation());
    if (Player && !bTold && Dist < 520.f)
    {
        bTold = true;
        Player->Hear(TEXT("You can't hear your own feet"), 4.f);
    }
    if (Player && Dist < 900.f && Player->GetPlanarSpeed() < 330.f) Trust = FMath::Min(1.f, Trust + Dt / 9.f);
    if (Player && Player->IsSprinting() && Dist < 260.f) Shy = 2.5f;

    if (Shy > 0.f && Player)
    {
        const FVector Away = Me + (Me - Player->GetActorLocation()).GetSafeNormal2D() * 420.f;
        Go(Away, Dt, 420.f, 50.f);
        NeckDown = -8.f;
        return;
    }
    if (Trust >= 1.f && Player && Dist < 6000.f)
    {
        // it comes along. Not too close
        if (Dist > 330.f) Go(Player->GetActorLocation(), Dt, Dist > 900.f ? 470.f : 210.f, 260.f);
        else
        {
            Stand(Dt);
            NeckDown = 20.f * KeptEase(-0.2f, 0.6f, FMath::Sin(Clock * 0.23f + Seed));
        }
        if (bOut && Clock > NextTell)
        {
            if (NextTell <= 0.f) Player->Suggest(TEXT("It's coming with you. Nothing can hear you while it's near"), 6.f);
            NextTell = Clock + 1.e6f;
        }
        return;
    }
    if (Clock > NextGo)
    {
        NextGo = Clock + FMath::FRandRange(4.f, 11.f);
        Going = RandomReachablePoint(Me, 260.f);
    }
    if (FVector::Dist2D(Going, Me) > 70.) Go(Going, Dt, 90.f, 50.f);
    else Stand(Dt);
    NeckDown = 26.f * KeptEase(0.f, 0.7f, FMath::Sin(Clock * 0.31f + Seed));
}

// ------------------------------------------------------------------ what the four have in common

AAHKept::AAHKept()
{
    Folder = TEXT("Archive/SKM_AH_A_");
    RegrowReserve = FVector2D(20.f, 20.f);
}

void AAHKept::BeginPlay()
{
    Super::BeginPlay();
}

AAHLure* AAHKept::FindLure(EAHLureKind Kind, float Within) const
{
    AAHLure* Best = nullptr;
    double Near = FMath::Square(static_cast<double>(Within));
    for (TActorIterator<AAHLure> It(GetWorld()); It; ++It)
    {
        if (It->Kind != Kind || !It->IsGood() || It->IsHeld() || It->ActorHasTag(TEXT("OnShelf"))) continue;
        const double D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
        if (D < Near)
        {
            Near = D;
            Best = *It;
        }
    }
    return Best;
}

void AAHKept::OnDeath()
{
    // you can't kill it. That's why it's in here
    CurrentHealth = MaxHealth * 0.75f;
    KnockDown(LiesFor, FVector::ZeroVector);
    Awareness = 0.f;
    if (AMyFPSPawn* Player = You(); Player && FVector::Dist(Player->GetActorLocation(), GetActorLocation()) < 1500.) Player->Suggest(TEXT("It won't stay down. Shut it in"), 4.f);
}

void AAHKept::GoHome()
{
    bHome = true;
    Awareness = 0.f;
    SwitchState(EAIState::Patrol);
    SetTestMode(true, true);
}

void AAHKept::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
}

// ------------------------------------------------------------------ Rawhead

AAHRawhead::AAHRawhead()
{
    Who = EAHOwner::Rawhead;
    Wearing = TEXT("Rawhead");
    MaxHealth = 260.f;
    MoveSpeed = 285.f;
    AttackRange += 35.f;
    AttackDamage = 25.f;
    AttackCooldown = 1.5f;
    // it isn't much good at looking
    DetectionRadius = 900.f;
    DarkSightRange = 330.f;
    LoseSightRadius = 1500.f;
    HearingScale = 0.6f;
    ScreamSound = TEXT("SW_A_Rawhead");
    ScreamPitch = 0.85f;
    VoicePitch = 0.68f;
    FootstepPitch = 0.62f;
    PatrolRadius = 1500.f;
}

void AAHRawhead::PerformAttack()
{
    Super::PerformAttack();
    if (bBlowHurt) Bleeding = 1.f;
}

void AAHRawhead::HandleState_Patrol(float DeltaTime)
{
    AAHLure* L = Bucket.Get();
    if (!L || !L->IsGood() || L->IsHeld())
    {
        Bucket.Reset();
        Super::HandleState_Patrol(DeltaTime);
        return;
    }
    const FVector At = L->GetActorLocation(), Me = GetActorLocation();
    if (FVector::Dist2D(At, Me) > 105.)
    {
        MoveTowards(FVector(At.X, At.Y, Me.Z), DeltaTime, 75.f, 1.1f);
        return;
    }
    // on its knees, both hands round it
    MoveTowards(Me, DeltaTime, 1.e6f, 0.f);
    SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, (At - Me).Rotation().Yaw, 0.f), DeltaTime, 5.f));
    L->Drink(DeltaTime / 40.f);
    if (Clock() > NextLick)
    {
        NextLick = Clock() + FMath::FRandRange(0.8f, 1.5f);
        LastAttackTime = Clock();
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_Drink"), 3), At, 1.f, FMath::FRandRange(0.9f, 1.05f), 2600.f);
        if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(At + FVector(0.f, 0.f, 20.f), FMath::VRand() * 45.f + FVector(0.f, 0.f, 50.f), 4, 0.8f);
    }
    if (AMyFPSPawn* Player = You(); Player && !bTold && FVector::Dist(Player->GetActorLocation(), Me) < 1500.)
    {
        bTold = true;
        Player->Suggest(TEXT("It's busy. That'll last it a minute or so"), 5.f);
    }
}

void AAHRawhead::Tick(float DeltaTime)
{
    AMyFPSPawn* Player = You();
    // while there's something in the bucket, you're not the best thing in the room
    const bool bDrinking = Bucket.IsValid() && Bucket->IsGood() && !Bucket->IsHeld() && FVector::Dist2D(Bucket->GetActorLocation(), GetActorLocation()) < 260.;
    if (!bHome && !IsDead()) SetTestMode(false, bDrinking && (!Player || FVector::Dist(Player->GetActorLocation(), GetActorLocation()) > 230.));
    Super::Tick(DeltaTime);
    if (bHome || !Player || BodyState != EAHBodyState::Animated || IsFrozen()) return;
    if (bDrinking && State == EAIState::Patrol) HandleState_Patrol(DeltaTime);
    const float T = Clock(), Well = Player->GetHealth() / FMath::Max(1.f, Player->GetMaxHealth());
    if (Well < LastWell - 0.02f) Bleeding = 1.f;
    LastWell = Well;
    Bleeding = FMath::Max(0.f, Bleeding - DeltaTime / 40.f);
    if (T > NextLaugh)
    {
        if (NextLaugh > 0.f) AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_Rawhead"), 3), GetActorLocation() + FVector(0.f, 0.f, 70.f), 0.8f, FMath::FRandRange(0.85f, 1.f), 3400.f);
        NextLaugh = T + FMath::FRandRange(9.f, 22.f);
    }
    if (T < NextSniff) return;
    NextSniff = T + 0.5f;
    const AAHLure* InHand = Player->GetLure();
    const float Dist = static_cast<float>(FVector::Dist(Player->GetActorLocation(), GetActorLocation()));
    // a cut, a bad way to be in, or carrying a bucket of it about
    const float Strong = FMath::Max(FMath::Max(Bleeding, FMath::GetMappedRangeValueClamped(FVector2f(0.35f, 0.8f), FVector2f(0.8f, 0.f), Well)), InHand && InHand->Kind == EAHLureKind::Blood && InHand->IsGood() ? 1.f : 0.f);
    AAHLure* L = FindLure(EAHLureKind::Blood, BloodRange);
    if (L && (!Bucket.IsValid() || Bucket.Get() != L)) Bucket = L;
    if (Bucket.IsValid() && State != EAIState::Patrol && (Dist > 420.f || bDrinking))
    {
        // it turns round in the middle of a stride
        Awareness = 0.f;
        SwitchState(EAIState::Patrol);
        return;
    }
    if (Bucket.IsValid()) return;
    if (State == EAIState::Chase || State == EAIState::Attack)
    {
        if (Strong > 0.15f && Dist < BloodRange * Strong)
        {
            LastSeenPlayerLocation = Player->GetActorLocation();
            LastSeenTime = T;
        }
        return;
    }
    if (Strong > 0.15f && Dist < BloodRange * Strong)
    {
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Sniff"), 2), GetActorLocation() + FVector(0.f, 0.f, 80.f), 0.9f, 0.7f, 2600.f);
        if (Dist < 900.f) Hunt(1.4f);
        else BeginSearch(Player->GetActorLocation(), true);
        NextSniff = T + 2.5f;
    }
}

// ------------------------------------------------------------------ the Caller

AAHCaller::AAHCaller()
{
    Who = EAHOwner::Caller;
    Wearing = TEXT("Caller");
    MaxHealth = 220.f;
    MoveSpeed = 330.f;
    AttackRange += 20.f;
    AttackDamage = 17.f;
    AttackCooldown = 1.3f;
    DetectionRadius = DarkSightRange = 130.f;         // no eyes. That's how near it has to be to feel you there
    CloseSenseRadius = 130.f;
    bUseLighting = false;
    LoseSightRadius = 600.f;
    GiveUpTime = 2.5f;
    HearingScale = 1.7f;
    NoiseLocationError = 0.04f;
    bHasVoice = false;
    ScreamSound = TEXT("SW_A_CallerShout");
    ScreamPitch = 1.f;
    FootstepPitch = 1.05f;
    PatrolRadius = 1800.f;
}

FVector AAHCaller::Horn() const
{
    const USkeletalMeshComponent* Skel = GetMesh();
    return Skel && Skel->DoesSocketExist(TEXT("head")) ? Skel->GetSocketLocation(TEXT("head")) + GetActorForwardVector() * 26.f : GetActorLocation() + FVector(0.f, 0.f, 75.f);
}

void AAHCaller::HearNoise(const FVector& Location, float Range, AActor* NoiseMaker)
{
    if (bHome || NoiseMaker == this) return;
    const float Loud = LoudnessHere(Location, Range, NoiseMaker), T = Clock();
    if (Loud < 0.f) return;
    // it keeps them
    if (Cast<AMyFPSPawn>(NoiseMaker))
    {
        if (Range > 3000.f) HeardShot = T;
        else HeardStep = T;
    }
    else if (Cast<AAHLure>(NoiseMaker)) HeardBell = T;
    else if (Cast<AAHDoor>(NoiseMaker)) HeardDoor = T;
    if (State == EAIState::Patrol || State == EAIState::Search)
    {
        if (Loud > 0.12f) NextCall = FMath::Min(NextCall, T + FMath::FRandRange(1.5f, 3.f));
    }
    Super::HearNoise(Location, Range, NoiseMaker);
    const AMyFPSPawn* Player = You();
    if (Player && NoiseMaker == Player && FVector::Dist(Location, GetActorLocation()) < 900. && Loud > 0.3f && State != EAIState::Attack) Hunt(1.5f);
}

void AAHCaller::Call(bool bLoud)
{
    // one of yours, from over there
    const AMyFPSPawn* Player = You();
    const float T = Clock();
    const TCHAR* What = TEXT("SW_A_CallerLow");
    int32 Kinds = 3;
    float Pitch = FMath::FRandRange(0.92f, 1.02f), Loud = 0.9f;
    const float R = FMath::FRand();
    if (T - HeardShot < 60.f && R < 0.35f) { What = TEXT("SW_A_EchoShot"); Kinds = 2; Loud = 1.f; }
    else if (T - HeardBell < 60.f && R < 0.55f) { What = TEXT("SW_A_EchoBell"); Kinds = 2; }
    else if (T - HeardStep < 60.f && R < 0.75f) { What = TEXT("SW_A_EchoSteps"); Kinds = 3; }
    else if (T - HeardDoor < 60.f && R < 0.82f) { What = TEXT("SW_A_EchoDoor"); Kinds = 2; }
    else if (R > 0.55f) { What = TEXT("SW_A_EchoHello"); Kinds = 3; }
    FVector From = Horn();
    if (Player && !bLoud)
    {
        // it can throw it: behind you, for choice
        const FVector Away = Player->GetActorLocation() - Player->GetActorForwardVector() * FMath::FRandRange(500.f, 1100.f) + FVector(FMath::FRandRange(-350.f, 350.f), FMath::FRandRange(-350.f, 350.f), 40.f);
        if (FVector::Dist(Player->GetActorLocation(), GetActorLocation()) < 3500. && FMath::FRand() < 0.6f) From = Away;
    }
    AHRealism::PlayAt(this, AHRealism::RandomVariant(What, Kinds), From, Loud, Pitch, 5200.f);
}

void AAHCaller::Shout()
{
    AMyFPSPawn* Player = You();
    const FVector Mouth = Horn();
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_CallerShout"), 2), Mouth, 1.f, FMath::FRandRange(0.95f, 1.03f), 9000.f);
    AEnemy::ReportNoise(this, Mouth, 4000.f, this);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this)) for (int32 i = 0; i < 4; ++i) Fx->Puff(Mouth + GetActorForwardVector() * (40.f + 60.f * i), GetActorForwardVector() * 420.f + FMath::VRand() * 40.f, 14.f, 90.f, 0.7f, 0.12f, FLinearColor(0.6f, 0.6f, 0.6f));
    if (!Player) return;
    const FVector To = Player->GetPawnViewLocation() - Mouth;
    const float Dist = static_cast<float>(To.Size());
    if (Dist < 750.f && FVector::DotProduct(To.GetSafeNormal(), GetActorForwardVector()) > 0.55 && KeptClear(this, Mouth, Player, Player->GetPawnViewLocation()))
    {
        const float K = 1.f - Dist / 900.f;
        UGameplayStatics::ApplyDamage(Player, 15.f * K, nullptr, this, UDamageType::StaticClass());
        Player->AddBodyPush(To.GetSafeNormal2D() * 900.f * K);
        Player->AddViewKick(12.f * K);
        if (UBodycamLensComponent* Lens = Player->GetBodycamLens()) Lens->ForceGlitch(0.8f * K);
    }
}

void AAHCaller::PerformAttack()
{
    Super::PerformAttack();
}

void AAHCaller::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    AMyFPSPawn* Player = You();
    if (IsDead() || !Player || BodyState != EAHBodyState::Animated || IsFrozen()) return;
    const float T = Clock(), Dist = static_cast<float>(FVector::Dist(Player->GetActorLocation(), GetActorLocation()));
    if (T > NextCall)
    {
        if (NextCall > 0.f && (State == EAIState::Patrol || State == EAIState::Search)) Call(bHome);
        NextCall = T + FMath::FRandRange(7.f, 17.f);
    }
    if (bHome) return;
    if (!bTold && Dist < 1300.f && HasLineOfSightToPlayer())
    {
        bTold = true;
        Player->Suggest(TEXT("It hasn't any eyes. Don't run"), 4.f);
    }
    if (State == EAIState::Chase || State == EAIState::Attack)
    {
        // it goes by what it can hear. Stand still and all it has is where you were
        if (Player->GetPlanarSpeed() > 120.f && !Player->IsCrouched() && Dist < 1200.f)
        {
            LastSeenPlayerLocation = Player->GetActorLocation();
            LastSeenTime = T;
        }
        if (Winding > 0.f)
        {
            Winding -= DeltaTime;
            MoveTowards(GetActorLocation(), DeltaTime, 1.e6f, 0.f);
            if (Winding <= 0.f) Shout();
        }
        else if (T > NextShout && !IsInBlow() && Dist < 620.f && Dist > 190.f && HasLineOfSightToPlayer())
        {
            NextShout = T + FMath::FRandRange(6.f, 9.f);
            Winding = 0.75f;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_CallerIn"), 1), Horn(), 1.f, 1.f, 3000.f);
        }
    }
}

// ------------------------------------------------------------------ the Fetch

AAHFetch::AAHFetch()
{
    Who = EAHOwner::Fetch;
    Wearing.Empty();
    if (HumanBody) HumanBody->ProfileName = TEXT("None");
    Self = CreateDefaultSubobject<UAHSelfBodyComponent>(TEXT("Self"));         // it's you
    Self->SetupAttachment(GetCapsuleComponent());
    Flesh = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Flesh"));
    Flesh->SetupAttachment(GetCapsuleComponent());
    Flesh->InitCapsuleSize(23.f, 84.f);
    Flesh->SetCollisionObjectType(ECC_Pawn);
    Flesh->SetCollisionResponseToAllChannels(ECR_Ignore);
    Flesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Flesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    Flesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Flesh->SetCanEverAffectNavigation(false);
    MaxHealth = 100000.f;
    bGrabbable = false;
    bHasVoice = false;
    bPlayFootsteps = false;
    ScreamTime = 0.f;
}

void AAHFetch::BeginPlay()
{
    Super::BeginPlay();
    SetTestMode(true, true);
    PutAway(true, false);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    GetCapsuleComponent()->SetHiddenInGame(true);
    Self->SetRelativeLocation(FVector(0.f, 0.f, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
    if (!Self->Wear(TEXT("Operator")))
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: there's no body for it to have"), *GetName());
        return;
    }
    FAHMetaHumanProfile Mine;
    AHMetaHuman::FindProfile(TEXT("Operator"), Mine);
    if (const USkeletalMesh* Whole = AHMetaHuman::LoadSkeletalMesh(Mine.Body); Whole && Whole->GetMaterials().Num() > 0) OwnSkin = Whole->GetMaterials()[0].MaterialInterface;
    AHMetaHuman::FFollowerOptions Options;
    TArray<USceneComponent*> Made;
    AHMetaHuman::AddFollowers(this, Self, Mine, Options, Made);
    USkeletalMesh* Torn = AHMetaHuman::LoadSkeletalMesh(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Player/SKM_AH_Player_TornFace.SKM_AH_Player_TornFace")));
    UMaterialInterface* Blood = AHMetaHuman::LoadMaterial(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Player/MI_AH_PlayerBlood_Face.MI_AH_PlayerBlood_Face")));
    for (USceneComponent* Part : Made)
    {
        Worn.Add(Part);
        USkeletalMeshComponent* Skin = Cast<USkeletalMeshComponent>(Part);
        if (!Skin || !Skin->GetSkeletalMeshAsset() || !Skin->GetSkeletalMeshAsset()->GetName().Contains(TEXT("Face"))) continue;
        if (Torn)
        {
            Skin->SetSkeletalMeshAsset(Torn);
            Skin->SetLeaderPoseComponent(Self, true);
        }
        Skin->SetOverlayMaterial(Blood);
    }
    Self->SetVisibility(false, true);
}

void AAHFetch::Stride(float Dt, const FVector& Vel)
{
    if (!Self || !Self->IsVisible() || Dt <= 0.f) return;
    Carry = FMath::VInterpTo(Carry, FVector(Vel.X, Vel.Y, 0.), Dt, 9.f);
    Tall = FMath::FInterpTo(Tall, FMath::Clamp(WantTall, 74.f, 161.f), Dt, 10.f);
    Nod = FMath::FInterpTo(Nod, WantNod, Dt, 9.f);
    const FVector Local = GetActorRotation().UnrotateVector(Carry);
    const float Speed = static_cast<float>(Local.Size2D()), Going = KeptEase(6.f, 80.f, Speed), Run = KeptEase(190.f, 430.f, Speed);
    const FVector Way = Speed > 6.f ? FVector(Local.X, Local.Y, 0.).GetSafeNormal() : FVector::ForwardVector;
    const float T = Clock(), Crouch = KeptEase(150.f, 82.f, Tall);
    const float Long = (92.f + 0.36f * Speed) * (1.f - 0.42f * Crouch), Held = FMath::Min(0.62f, 82.f / Long);
    Phase = FMath::Frac(Phase + Speed / Long * Dt);
    const float Bend = 36.f * Crouch + 8.f * Run + 2.f * Going + 0.7f * KeptDrift(T * 0.9f, 1.f);
    const float Sway = (1.f - Going) * 1.6f * KeptDrift(T * 0.6f, 4.f);
    FAHSelfPose P;
    P.Front = FVector::ForwardVector;
    P.Up = FRotator(-Bend, 0.f, 0.f).RotateVector(FVector::UpVector);
    P.Length = 69.f;
    const float Lifts = Going * (1.6f + 2.4f * Run) * FMath::Cos(4.f * UE_PI * (Phase - 0.31f));
    P.Eyes = FVector(9.f + 69.f * P.Up.X * (1.f - 0.45f * Crouch), Sway + Going * 1.5f * FMath::Sin(2.f * UE_PI * Phase), Tall - 1.5f - 2.5f * Going - 5.f * Run + Lifts);
    P.Nod = Bend + Nod;
    P.Knees = FVector::ForwardVector;
    const FVector Hips = P.Eyes - P.Up * P.Length - P.Front * 9.f;
    for (int32 k = 0; k < 2; ++k)
    {
        const float Side = k ? 1.f : -1.f, At = FMath::Frac(Phase + 0.5f * k);
        float Along, Lift, Flat;
        if (At < Held)
        {
            // on the floor: it stays where it was put, and the body goes over it
            const float Q = At / Held;
            Along = 0.5f - Q;
            Lift = 9.f * KeptEase(0.6f, 1.f, Q);
            Flat = 1.f - 0.65f * KeptEase(0.6f, 1.f, Q);
        }
        else
        {
            const float Q = (At - Held) / (1.f - Held);
            Along = Q * Q * (3.f - 2.f * Q) - 0.5f;
            Lift = 9.f * (1.f - Q) + (6.f + 24.f * Run) * FMath::Sin(UE_PI * Q);
            Flat = 0.35f + 0.65f * Q;
        }
        P.Ankle[k] = Way * (Along * Held * Long * Going) + FVector(k == 0 ? 2.f : -2.f, Side * (11.f - 3.f * Going), 8.5f + Lift * Going);
        P.FlatOf[k] = FMath::Lerp(1.f, Flat, Going);
        // the arms go with the other leg
        const float Swing = -FMath::Cos(2.f * UE_PI * At) * Going * (Way.X >= -0.2f ? 1.f : -1.f);
        P.Hand[k] = Hips + FVector(5.f + Swing * (15.f + 9.f * Run) + 9.f * Run, Side * (28.f - 3.f * Run), -5.f + 26.f * Run + 10.f * Crouch + 3.f * FMath::Abs(Swing)) + P.Up * 2.f;
    }
    Self->Pose(P);
}

void AAHFetch::GetUp()
{
    if (bUp || bHome) return;
    bUp = true;
    Self->SetVisibility(true, true);
    SetActorEnableCollision(true);
    if (UAHLimbsComponent* Gone = GetLimbs(); Gone && You() && You()->GetLimbs() && Self->GetSkinnedAsset())
    {
        // whatever you've lost, it's lost
        Gone->Use(Self, OwnSkin);
        Gone->Follow(You()->GetLimbs());
    }
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    if (AMyFPSPawn* Player = You()) Player->Hear(TEXT("There's somebody walking behind you, exactly in step"), 5.f);
}

void AAHFetch::GoHome()
{
    Super::GoHome();
    bUp = false;
    if (UCharacterMovementComponent* Move = GetCharacterMovement()) Move->Velocity = FVector::ZeroVector;
}

float AAHFetch::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    // whatever you do to it
    if (AMyFPSPawn* Player = You(); Player && bUp)
    {
        UGameplayStatics::ApplyDamage(Player, FMath::Min(30.f, DamageAmount * 0.5f), nullptr, this, UDamageType::StaticClass());
        Player->AddViewKick(6.f);
        if (!bTold)
        {
            bTold = true;
            Player->Suggest(TEXT("You felt that. Don't hurt it"), 4.f);
        }
    }
    LastHitTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    return 0.f;
}

void AAHFetch::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    AMyFPSPawn* Player = You();
    const AAHArchive* All = AAHArchive::Get(this);
    if (!Player || !All || DeltaTime <= 0.f) return;
    if (bHome)
    {
        // it stands there. It's got your patience, too
        WantTall = 161.f;
        WantNod = -14.f;
        Stride(DeltaTime, FVector::ZeroVector);
        return;
    }
    const float T = Clock();
    if (!bUp)
    {
        // it gets up once you've been in and gone out again
        const AAHVault* Mine = All->VaultOf(EAHOwner::Fetch);
        const bool bIn = Mine && Mine->Holds(Player->GetActorLocation());
        if (bIn) Away = 0.01f;
        else if (Away > 0.f) Away += DeltaTime;
        if (Away > Behind + 0.5f || T > 210.f) GetUp();
        return;
    }
    AAHArchive::FStep S;
    if (T - Touched < 0.f || !All->Ago(Behind, S))
    {
        Stride(DeltaTime, FVector::ZeroVector);
        return;
    }
    UCharacterMovementComponent* Move = GetCharacterMovement();
    const FVector Was = GetActorLocation(), To = S.Feet + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    const FVector Vel = (To - Was) / DeltaTime;
    SetActorLocation(To, false, nullptr, ETeleportType::TeleportPhysics);
    SetActorRotation(FRotator(0.f, S.Yaw, 0.f));
    WantTall = S.Tall;
    WantNod = 0.8f * S.Pitch;
    Stride(DeltaTime, Vel.Size2D() < 1200. ? Vel : FVector::ZeroVector);
    if (Move) Move->Velocity = Vel.Size() < 1200. ? FMath::VInterpTo(Move->Velocity, FVector(Vel.X, Vel.Y, 0.f), DeltaTime, 14.f) : FVector::ZeroVector;
    const float Dist = static_cast<float>(FVector::Dist2D(To, Player->GetActorLocation()));
    // it opens the doors you opened
    if (T > NextDoor)
    {
        NextDoor = T + 0.25f;
        for (TActorIterator<AAHDoor> It(GetWorld()); It; ++It)
        {
            if (!It->IsOpen() && !It->IsLocked() && FVector::DistSquared(It->GetActorLocation(), S.Feet) < FMath::Square(95.)) It->OpenAwayFrom(To, false, this);
        }
    }
    if (T > NextBreath && Dist < 1400.f)
    {
        NextBreath = T + (GetVelocity().Size2D() > 60. ? 0.52f : 2.6f);
        if (GetVelocity().Size2D() > 60.) AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_FetchStep"), 3), S.Feet, 0.7f, 1.f, 1900.f);
        else AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_FetchBreath"), 2), To + FVector(0.f, 0.f, 70.f), 0.7f, 1.f, 1100.f);
    }
    if (UBodycamLensComponent* Lens = Dist < 520.f ? Player->GetBodycamLens() : nullptr) Lens->ReportInterference(FMath::GetMappedRangeValueClamped(FVector2f(90.f, 520.f), FVector2f(0.75f, 0.f), Dist));
    if (Dist < 62.f && FMath::Abs(To.Z - Player->GetActorLocation().Z) < 120.)
    {
        // it's caught you up. For a moment there's only the one of you
        Touched = T + 5.f;
        UGameplayStatics::ApplyDamage(Player, 42.f, nullptr, this, UDamageType::StaticClass());
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_FetchTouch"), 1), Player->GetPawnViewLocation(), 1.f, 1.f, 2500.f);
        if (UBodycamLensComponent* Lens = Player->GetBodycamLens()) Lens->ForceGlitch(1.1f);
        Player->AddViewKick(12.f);
        Player->Hear(TEXT("For a moment you're standing behind yourself"), 4.f);
    }
}

// ------------------------------------------------------------------ the Borrowed

AAHBorrowed::AAHBorrowed()
{
    Folder = TEXT("Archive/SKM_AH_A_");
    Wearing = TEXT("Borrowed");
    MaxHealth = 210.f;
    MoveSpeed = 300.f;
    AttackRange += 5.f;
    AttackDamage = 16.f;
    AttackCooldown = 0.95f;
    bHasVoice = false;
    ScreamSound = TEXT("SW_A_BorrowedOff");
    ScreamPitch = 1.f;
    ScreamTime = 1.1f;
}

void AAHBorrowed::BeginPlay()
{
    Super::BeginPlay();
    SetTestMode(false, true);
}

void AAHBorrowed::HearNoise(const FVector& Location, float Range, AActor* NoiseMaker)
{
    if (bFound) Super::HearNoise(Location, Range, NoiseMaker);
}

void AAHBorrowed::Found()
{
    if (bFound || IsDead()) return;
    bFound = true;
    bHasVoice = true;
    SetTestMode(false, false);
    Pace(465.f);
    if (AMyFPSPawn* Player = You()) Player->Hear(TEXT("\"Oh, well done,\" says the other one"), 4.f);
    Wake(true);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_BorrowedOff"), 1), GetActorLocation() + FVector(0.f, 0.f, 70.f), 1.f, 1.f, 4500.f);
    Hunt(2.5f);
}

float AAHBorrowed::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    const float Did = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
    if (!IsDead()) Found();
    return Did;
}

void AAHBorrowed::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    AMyFPSPawn* Player = You();
    if (bFound || IsDead() || !Player || BodyState != EAHBodyState::Animated || IsFrozen()) return;
    static const TCHAR* const Lines[5] = {
        TEXT("\"Evening. You're not on my list. That's all right. Neither am I.\""),
        TEXT("\"I'll walk round with you. I like a walk. I've got the legs for it now.\""),
        TEXT("\"Mind the dog. He never liked me. He liked the other fella.\""),
        TEXT("\"You've got ever such good skin.\""),
        TEXT("\"No need to go in there, is there? The weighing room. There's nothing in there.\"") };
    const FVector Me = GetActorLocation(), At = Player->GetActorLocation();
    const float T = Clock(), Dist = static_cast<float>(FVector::Dist(At, Me));
    const bool bSeen = IsSeen(Me + FVector(0.f, 0.f, 40.f), 48.f, this);
    if (!bMet)
    {
        if (Dist < 620.f && HasLineOfSightToPlayer())
        {
            bMet = true;
            NextLine = T + 0.4f;
        }
        return;
    }
    if (Dist < 900.f && T > NextLine && Line < 5)
    {
        Say(*FString::Printf(TEXT("SW_A_Borrowed_%d"), Line), Lines[Line], 5.5f, Me + FVector(0.f, 0.f, 70.f));
        ++Line;
        NextLine = T + FMath::FRandRange(14.f, 26.f);
    }
    // a couple of steps behind, and a bit nearer whenever you look away
    const float Keep = bSeen ? 330.f : 190.f;
    if (Dist > Keep + 60.f)
    {
        MoveSpeed = Dist > 900.f ? 430.f : 215.f;
        MoveTowards(At, DeltaTime, Keep, 1.f);
    }
    else
    {
        MoveTowards(Me, DeltaTime, 1.e6f, 0.f);
        SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, (At - Me).Rotation().Yaw, 0.f), DeltaTime, 4.f));
    }
    Walked += Dist < 700.f ? DeltaTime : 0.f;
    BackTurned = !bSeen && Dist < 260.f ? BackTurned + DeltaTime : FMath::Max(0.f, BackTurned - 2.f * DeltaTime);
    if (!bTold && Walked > 20.f)
    {
        bTold = true;
        Player->Suggest(TEXT("There's something wrong with how his neck fits. There's a scale by Dispatch"), 6.f);
    }
    if (BackTurned > 7.f && Walked > 35.f)
    {
        // he's had a good look at how you're put together
        Found();
    }
}
