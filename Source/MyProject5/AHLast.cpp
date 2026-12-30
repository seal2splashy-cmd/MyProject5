// AHLast.cpp

#include "AHLast.h"
#include "AHAmbienceComponent.h"
#include "AHDoor.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "AHLockdown.h"
#include "AHMetaHumanBodyComponent.h"
#include "BodycamLensComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"

namespace AHLastLocal
{
    float LastEase(float X)
    {
        X = FMath::Clamp(X, 0.f, 1.f);
        return X * X * (3.f - 2.f * X);
    }
    float LastDrift(float T, float Which) { return 0.6f * FMath::Sin(T + Which * 2.3f) + 0.4f * FMath::Sin(T * 1.73f + Which * 5.1f); }
    /** A turn as the modelling program has it: degrees about x, y and z in turn, where -y was ahead. The poses were worked out there. */
    FQuat Made(float X, float Y, float Z)
    {
        return FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(-Z)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Y)) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-X));
    }
    void LastPlay(const UObject* From, const TCHAR* Sound, int32 Count, const FVector& At, float Volume = 1.f, float Pitch = 1.f, float Range = 3000.f)
    {
        AHRealism::PlayAt(From, AHRealism::RandomVariant(Sound, Count), At, Volume, Pitch, Range);
    }
    bool LastClear(const AActor* From, const FVector& A, const AActor* To, const FVector& B)
    {
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(LastClear), false, From);
        if (To) Params.AddIgnoredActor(To);
        AEnemy::SeePastCapsules(From->GetWorld(), Params);
        return !From->GetWorld()->LineTraceSingleByChannel(Hit, A, B, ECC_Visibility, Params);
    }
    /** Where it was hit, and which way that's come from. */
    void LastWhere(const AActor* Me, FDamageEvent const& Event, FVector& Point, FVector& Dir)
    {
        Point = Me->GetActorLocation();
        Dir = FVector::UpVector;
        if (!Event.IsOfType(FPointDamageEvent::ClassID)) return;
        const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(Event);
        Point = P.HitInfo.ImpactPoint;
        Dir = -FVector(P.ShotDirection).GetSafeNormal();
    }
    const TCHAR* const LastBodies = TEXT("/Game/AnomalyHunter/Characters/Lockdown/SKM_AH_L_");
    FString LastBody(const TCHAR* Name) { return FString(LastBodies) + Name + TEXT(".SKM_AH_L_") + Name; }
}
using namespace AHLastLocal;

// ------------------------------------------------------------------ the Wardens

AAHWarden::AAHWarden()
{
    MaxHealth = 165.f;
    MoveSpeed = 395.f;
    AttackDamage = 21.f;
    AttackRange += 12.f;
    AttackCooldown = 1.25f;
    AttackRange = FMath::Max(AttackRange, 170.f);
    FootstepPitch = 0.62f;
    FootstepVolume = 1.f;
    bHasVoice = false;
    LimbBreakDamage = 46.f;
    HeadKnockdownDamage = 48.f;
    RegrowReserve = FVector2D(0.f, 0.f);
    bLogDecisions = false;
    MovesLike = TEXT("Warden");
}

void AAHWarden::PostInitializeComponents()
{
    if (HumanBody) HumanBody->OtherBody = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(LastBody(TEXT("Warden"))));
    Super::PostInitializeComponents();
}

FString AAHWarden::GetQTablePath() const
{
    // they've had their own lessons
    return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QLearning"), TEXT("wardens.json"));
}

void AAHWarden::BeginPlay()
{
    Super::BeginPlay();
    Sight = DetectionRadius;
    NextWord = FMath::FRandRange(4.f, 16.f);
    GiveBaton();
}

void AAHWarden::Told(const FVector& Where)
{
    if (IsDead() || State == EAIState::Chase || State == EAIState::Attack) return;
    BeginSearch(Where, true);
    if (GetWorld()->GetTimeSeconds() > NextRadio)
    {
        NextRadio = static_cast<float>(GetWorld()->GetTimeSeconds()) + 6.f;
        LastPlay(this, TEXT("SW_L_Radio"), 3, GetActorLocation() + FVector(0.f, 0.f, 70.f), 0.8f, FMath::FRandRange(0.95f, 1.05f), 2200.f);
    }
}

void AAHWarden::HandleState_Patrol(float DeltaTime)
{
    if (Beat.Num() == 0)
    {
        Super::HandleState_Patrol(DeltaTime);
        return;
    }
    if (FVector::Dist2D(GetActorLocation(), Beat[Leg % Beat.Num()]) < 175.)
    {
        Leg = (Leg + 1) % Beat.Num();
        Pause = FMath::FRandRange(1.2f, 4.5f);
        PatrolTargetTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    }
    if (GetWorld()->GetTimeSeconds() - PatrolTargetTime > 45.f)
    {
        // somebody's put a shutter down
        Leg = (Leg + 1) % Beat.Num();
        PatrolTargetTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    }
    if (Pause > 0.f)
    {
        Pause -= DeltaTime;
        if (UpdateAwareness(DeltaTime)) return;
        MoveTowards(GetActorLocation(), DeltaTime, 1.e6f, 0.f);
        SetActorRotation(GetActorRotation() + FRotator(0.f, 34.f * FMath::Sin(Pause * 1.7f) * DeltaTime, 0.f));
        return;
    }
    CurrentPatrolTarget = Beat[Leg % Beat.Num()];
    const float Was = PatrolTargetTime;
    Super::HandleState_Patrol(DeltaTime);
    PatrolTargetTime = Was;
}

void AAHWarden::Tick(float DeltaTime)
{
    const AAHLockdown* All = AAHLockdown::Get(this);
    // a visor's no good in the dark, and nobody can hear anything in the rain
    const float Eyes = All ? All->SightScale() : 1.f;
    DetectionRadius = Sight * Eyes;
    DarkSightRange = 620.f * FMath::Max(Eyes, 0.35f);
    HearingScale = All && All->IsRaining() ? 0.3f : 1.f;
    const EAIState Before = State;
    if (const AMyFPSPawn* Player = Cast<AMyFPSPawn>(PlayerPawn); Player && NextSwing && Player->IsGrabbed() && Player->GetGrabber() != this && !IsInBlow()) NextSwing = nullptr;       // that changes things
    Super::Tick(DeltaTime);
    if (IsDead()) return;
    const float T = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (State == EAIState::Chase && Before != EAIState::Chase && Before != EAIState::Attack && T > NextRadio)
    {
        NextRadio = T + 9.f;
        LastPlay(this, TEXT("SW_L_WardenSees"), 2, GetActorLocation() + FVector(0.f, 0.f, 70.f), 1.f, FMath::FRandRange(0.95f, 1.04f), 4200.f);
        for (TActorIterator<AAHWarden> It(GetWorld()); It; ++It)
        {
            if (*It != this && FVector::DistSquared(It->GetActorLocation(), GetActorLocation()) < FMath::Square(1500.)) It->Told(LastSeenPlayerLocation);
        }
    }
    if (T > NextWord)
    {
        NextWord = T + FMath::FRandRange(11.f, 26.f);
        LastPlay(this, State == EAIState::Patrol ? TEXT("SW_L_WardenBreath") : TEXT("SW_L_Radio"), 3, GetActorLocation() + FVector(0.f, 0.f, 70.f), 0.7f, FMath::FRandRange(0.94f, 1.04f), 1700.f);
    }
}

float AAHWarden::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    const AAHLockdown* All = AAHLockdown::Get(this);
    int32 Where = 1;
    if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
    {
        const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(DamageEvent);
        const EAHHitZone Zone = ResolveZone(P.HitInfo, P.ShotDirection);
        Where = Zone == EAHHitZone::Head || Zone == EAHHitZone::Neck ? 0 : Zone == EAHHitZone::ArmL || Zone == EAHHitZone::ArmR || Zone == EAHHitZone::LegL || Zone == EAHHitZone::LegR ? 2 : 1;
        // from behind there isn't as much of it
        const bool bBehind = FVector::DotProduct(FVector(P.ShotDirection), GetActorForwardVector()) > 0.35;
        static const float Gets[3] = { 0.62f, 0.34f, 0.72f };
        DamageAmount *= bBehind ? FMath::Max(Gets[Where], 0.72f) : Gets[Where];
        if (Where == 1 && !bBehind)
        {
            LastPlay(this, TEXT("SW_L_Clang"), 3, P.HitInfo.ImpactPoint, 0.9f, FMath::FRandRange(0.94f, 1.06f), 3000.f);
            if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Sparks(P.HitInfo.ImpactPoint, -FVector(P.ShotDirection), 6, 220.f);
        }
    }
    if (All) DamageAmount *= FMath::Pow(0.72f, static_cast<float>(All->Plates[Where]));
    LastWhere = Where;
    return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void AAHWarden::OnDeath()
{
    if (!IsDead())
    {
        if (AAHLockdown* All = AAHLockdown::Get(this)) All->Learned(LastWhere);
        LastPlay(this, TEXT("SW_L_WardenDies"), 1, GetActorLocation() + FVector(0.f, 0.f, 60.f), 1.f, 1.f, 3000.f);
    }
    Super::OnDeath();
}

// ------------------------------------------------------------------ the Omen

AAHOmen::AAHOmen()
{
    Bones = LastBody(TEXT("Omen"));
    LegCount = 2;
    FrontBone = TEXT("chest");
    BackBone = TEXT("body");
    GetCapsuleComponent()->InitCapsuleSize(45.f, 105.f);
    PawLoud = 0.f;
}

void AAHOmen::BeginPlay()
{
    Super::BeginPlay();
    if (!bReady) return;
    Head = Body.I(TEXT("head"));
    if (UCharacterMovementComponent* Move = GetCharacterMovement()) Move->DisableMovement();
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (Perches.Num() == 0) Perches.Add(GetActorLocation() - FVector(0.f, 0.f, 105.f));
    On = 0;
    Feet = Goal = From = Perches[0];
    Leave = 1.e9f;
}

int32 AAHOmen::Choose() const
{
    // somewhere near you. Not always right over you
    const AMyFPSPawn* Player = You();
    TArray<int32> Near;
    for (int32 i = 0; i < Perches.Num(); ++i)
    {
        if (i != On && Player && FVector::Dist2D(Perches[i], Player->GetActorLocation()) < 1700.) Near.Add(i);
    }
    if (Near.Num()) return Near[FMath::RandRange(0, Near.Num() - 1)];
    int32 Best = INDEX_NONE;
    double Close = 1.e12;
    for (int32 i = 0; i < Perches.Num(); ++i)
    {
        const double D = Player && i != On ? FVector::DistSquared2D(Perches[i], Player->GetActorLocation()) : 1.e12;
        if (D < Close)
        {
            Close = D;
            Best = i;
        }
    }
    return Best;
}

void AAHOmen::Fly(int32 To)
{
    if (!Perches.IsValidIndex(To)) return;
    From = Feet;
    Goal = Perches[To];
    On = To;
    Way = 0.f;
    Long = FMath::Max(1.4f, static_cast<float>(FVector::Dist(From, Goal)) / 780.f);
    DoomAt = 1.e9f;
    bWarned = false;
    LastPlay(this, TEXT("SW_L_Wings"), 2, Feet, 1.f, 1.f, 4500.f);
}

float AAHOmen::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    FVector Point, Dir;
    LastWhere(this, DamageEvent, Point, Dir);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Puff(Point, Dir * 90.f, 6.f, 60.f, 1.8f, 0.45f, FLinearColor(0.10f, 0.09f, 0.075f));
    Flinch = 1.f;
    if (Way >= 1.f)
    {
        // and there it is. You've brought it forward
        LastPlay(this, TEXT("SW_L_OmenCry"), 1, HeadAt(), 1.f, 1.f, 9000.f);
        if (AMyFPSPawn* Player = You(); Player && DoomAt < 1.e8f) Player->Suggest(TEXT("It was only telling you"), 5.f);
        Doom();
    }
    return DamageAmount;
}

void AAHOmen::Doom()
{
    const FVector Above = Feet;
    const float Floor = FloorAt(Feet - FVector(0.f, 0.f, 60.f));
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(OmenDoom), false, this);
    const float Z = GetWorld()->LineTraceSingleByObjectType(Hit, Above - FVector(0.f, 0.f, 40.f), Above - FVector(0.f, 0.f, 1600.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params) && !Hit.bStartPenetrating ? static_cast<float>(Hit.ImpactPoint.Z) : Floor;
    const FVector At(Above.X, Above.Y, Z);
    DoomAt = 1.e9f;
    // the roof, or some of it
    LastPlay(this, TEXT("SW_L_Fall"), 2, At + FVector(0.f, 0.f, 60.f), 1.f, 0.85f, 12000.f);
    AEnemy::ReportNoise(this, At, 6500.f, this);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        for (int32 i = 0; i < 26; ++i) Fx->Puff(At + FVector(FMath::FRandRange(-260.f, 260.f), FMath::FRandRange(-260.f, 260.f), FMath::FRandRange(10.f, 320.f)), FVector(FMath::FRandRange(-160.f, 160.f), FMath::FRandRange(-160.f, 160.f), FMath::FRandRange(-40.f, 120.f)), 40.f, 260.f, FMath::FRandRange(3.f, 6.f), 0.55f, FLinearColor(0.34f, 0.31f, 0.27f));
        Fx->Sparks(At + FVector(0.f, 0.f, 120.f), FVector::UpVector, 40, 520.f);
    }
    static const TCHAR* const Bits[2] = { TEXT("/Game/AnomalyHunter/Hospital/Meshes/SM_AH_CeilingDebris_A"), TEXT("/Game/AnomalyHunter/Hospital/Meshes/SM_AH_CeilingDebris_B") };
    for (int32 i = 0; i < 3; ++i)
    {
        const FString Path = Bits[i % 2];
        UStaticMesh* Bit = FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, *(Path + TEXT(".") + FPackageName::GetShortName(Path))) : nullptr;
        AStaticMeshActor* It = Bit ? GetWorld()->SpawnActor<AStaticMeshActor>(At + FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), 0.f), FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f)) : nullptr;
        if (!It) continue;
        It->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
        It->GetStaticMeshComponent()->SetStaticMesh(Bit);
        It->SetActorScale3D(FVector(1.7f));
        It->GetStaticMeshComponent()->SetCanEverAffectNavigation(false);
    }
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
    {
        const float D = static_cast<float>(FVector::Dist2D(It->GetActorLocation(), At));
        if (*It == this || It->IsDead() || D > 430.f || FMath::Abs(It->GetActorLocation().Z - At.Z) > 420.) continue;
        FPointDamageEvent Blow(420.f, FHitResult(*It, nullptr, It->GetActorLocation() + FVector(0.f, 0.f, 80.f), FVector::UpVector), -FVector::UpVector, UDamageType::StaticClass());
        It->TakeDamage(FMath::GetMappedRangeValueClamped(FVector2f(180.f, 430.f), FVector2f(420.f, 60.f), D), Blow, nullptr, this);
        if (!It->IsDead()) It->KnockDown(4.f, (It->GetActorLocation() - At).GetSafeNormal2D() * 300.f);
    }
    if (AMyFPSPawn* Player = You(); Player && FMath::Abs(Player->GetActorLocation().Z - At.Z) < 420.)
    {
        const float D = static_cast<float>(FVector::Dist2D(Player->GetActorLocation(), At));
        if (D < 1600.f) Player->AddViewKick(FMath::GetMappedRangeValueClamped(FVector2f(300.f, 1600.f), FVector2f(14.f, 2.f), D));
        if (D < 430.f)
        {
            Player->AddBodyPush((Player->GetActorLocation() - At).GetSafeNormal2D() * 520.f);
            UGameplayStatics::ApplyDamage(Player, FMath::GetMappedRangeValueClamped(FVector2f(190.f, 430.f), FVector2f(170.f, 24.f), D), nullptr, this, UDamageType::StaticClass());
        }
    }
    Leave = Clock + 0.6f;
}

void AAHOmen::Think(float Dt)
{
    AMyFPSPawn* Player = You();
    if (Way < 1.f)
    {
        const float Was = Way;
        Way = FMath::Min(1.f, Way + Dt / Long);
        const float A = LastEase(Way);
        Feet = FMath::Lerp(From, Goal, A) + FVector(0.f, 0.f, -170.f * FMath::Sin(PI * A));       // down off one, and up on to the next
        if (Was < 1.f && Way >= 1.f)
        {
            Feet = Goal;
            DoomAt = Clock + FMath::FRandRange(34.f, 55.f);
            LastPlay(this, TEXT("SW_L_Perch"), 1, Feet, 1.f, 1.f, 3200.f);
            if (Player && !bTold && FVector::Dist2D(Player->GetActorLocation(), Feet) < 900.)
            {
                bTold = true;
                Player->Suggest(TEXT("It's picked somewhere. Don't be there. Or see that somebody else is"), 6.f);
            }
        }
        return;
    }
    if (Leave < Clock || (Leave > 1.e8f && DoomAt > 1.e8f && Player && FVector::Dist2D(Player->GetActorLocation(), Feet) < 2200.))
    {
        Leave = 1.e9f;
        Fly(Choose());
        return;
    }
    const float Left = DoomAt - Clock;
    if (Left < 11.f && Clock > NextFall)
    {
        // it's coming down a bit at a time, to begin with
        NextFall = Clock + FMath::Lerp(0.12f, 0.9f, FMath::Clamp(Left / 11.f, 0.f, 1.f));
        const FVector At = Feet + FVector(FMath::FRandRange(-190.f, 190.f), FMath::FRandRange(-190.f, 190.f), Feet.Z - FloorAt(Feet + FVector(0.f, 0.f, 30.f)) > 200.f ? -30.f : 480.f);
        if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Puff(At, FVector(0.f, 0.f, -260.f), 3.f, 46.f, 1.5f, 0.4f, FLinearColor(0.42f, 0.38f, 0.32f));
        if (FMath::FRand() < 0.5f) LastPlay(this, TEXT("SW_L_Creak"), 1, At, 1.f, FMath::FRandRange(0.6f, 1.1f), 4200.f);
        if (!bWarned && Player && FVector::Dist2D(Player->GetActorLocation(), Feet) < 460.)
        {
            bWarned = true;
            Player->Suggest(TEXT("Move"), 2.5f);
        }
    }
    if (Left <= 0.f) Doom();
}

void AAHOmen::Animate(float Dt)
{
    const bool bFlying = Way < 1.f;
    const float Open = bFlying ? FMath::Min(1.f, FMath::Min(Way, 1.f - Way) * 7.f) : FMath::Clamp((3.f - (DoomAt - Clock)) / 2.f, 0.f, 1.f);      // it opens them when it's time
    Wings = FMath::FInterpTo(Wings, Open, Dt, 4.5f);
    Flap += Dt * FMath::Lerp(4.f, 11.f, Wings);
    Flinch = FMath::FInterpTo(Flinch, 0.f, Dt, 2.f);
    const AMyFPSPawn* Player = You();
    // it faces where it's going, and then it faces where you are
    const FVector To = bFlying ? Goal - From : Player ? Player->GetActorLocation() - Feet : GetActorForwardVector();
    const float Want = static_cast<float>(To.Rotation().Yaw), Off = FMath::FindDeltaAngleDegrees(FacingYaw, Want);
    FacingYaw += FMath::Clamp(Off, -150.f, 150.f) * FMath::Min(1.f, Dt * (bFlying ? 3.f : 0.5f));
    SetActorLocation(Feet + FVector(0.f, 0.f, 105.f), false, nullptr, ETeleportType::TeleportPhysics);
    const FQuat Faces = FRotator(0.f, FacingYaw - 90.f, 0.f).Quaternion();
    const float Fold = 1.f - LastEase(Wings), Beat = Wings * (bFlying ? 1.f : 0.25f) * FMath::Sin(Flap), Breath = FMath::Sin(Clock * 1.4f + Seed);
    const float Crouch = bFlying ? 0.25f : 1.f;
    const float Down = Player && !bFlying ? FMath::Clamp(static_cast<float>(-(Player->GetActorLocation() - HeadAt()).Rotation().Pitch), -20.f, 62.f) : 0.f;
    const float Aside = FMath::Clamp(FMath::FindDeltaAngleDegrees(FacingYaw, Want), -70.f, 70.f);
    const auto Solve = [&](float Drop)
    {
        Body.Begin();
        const int32 Root = Body.I(TEXT("root"));
        Body.Move(Root, FVector(0.f, 0.f, Drop));
        Body.Turn(Root, Made(bFlying ? 46.f * Wings : 0.f, 0.f, 0.f));
        Body.Turn(Body.I(TEXT("chest")), Made(18.f * Crouch + 1.5f * Breath, 3.f * Flinch, 0.f));
        Body.Turn(Head, Made(-16.f * Crouch + Down * 0.8f - (bFlying ? 40.f * Wings : 0.f), 0.f, -Aside * 0.8f + 9.f * LastDrift(Clock * 0.5f, Seed)));
        for (int32 s = 0; s < 2; ++s)
        {
            const float G = s ? -1.f : 1.f;
            const TCHAR* const L = s ? TEXT("r") : TEXT("l");
            const auto B = [&](const TCHAR* Name) { return Body.I(FString::Printf(TEXT("%s_%s"), Name, L)); };
            const auto C = [&](const TCHAR* Name, int32 k) { return Body.I(FString::Printf(TEXT("%s_%s_%d"), Name, L, k)); };
            Body.Turn(B(TEXT("ant")), Made(8.f * LastDrift(Clock * 1.7f, Seed + s * 3.f), G * 6.f * LastDrift(Clock * 1.1f, Seed + s), 0.f));
            Body.Turn(C(TEXT("wing"), 1), Made(0.f, G * (30.f * Fold - 38.f * Beat), G * -70.f * Fold));
            Body.Turn(C(TEXT("wing"), 2), Made(0.f, G * (10.f * Fold - 24.f * Wings * FMath::Sin(Flap - 0.7f)), G * -20.f * Fold));
            Body.Turn(C(TEXT("fan"), 1), Made(0.f, G * (18.f * Fold - 26.f * Beat), G * -72.f * Fold));
            Body.Turn(C(TEXT("arm"), 1), Made(-30.f * Crouch, 0.f, 0.f));
            Body.Turn(C(TEXT("leg"), 1), Made(FMath::Lerp(34.f, -95.f, Crouch), 0.f, 0.f));
            Body.Turn(C(TEXT("leg"), 2), Made(FMath::Lerp(20.f, 120.f, Crouch), 0.f, 0.f));
            Body.Turn(C(TEXT("leg"), 3), Made(FMath::Lerp(30.f, -25.f, Crouch), 0.f, 0.f));
        }
        Body.Solve();
    };
    Solve(0.f);
    // whatever the legs are doing, the feet are on something
    const int32 Ankle = Body.I(TEXT("leg_l_3"));
    const float Lower = Ankle != INDEX_NONE && !bFlying ? static_cast<float>(Body.Rest[Ankle].Z - Body.P[Ankle].Z) : 0.f;
    if (FMath::Abs(Lower) > 0.1f) Solve(Lower);
    Hide->SetWorldTransform(FTransform(Faces, Feet));
    Body.Apply();
}

// ------------------------------------------------------------------ the Announcer

AAHAnnouncer::AAHAnnouncer()
{
    Bones = LastBody(TEXT("Announcer"));
    LegCount = 2;
    FrontBone = TEXT("chest");
    BackBone = TEXT("body");
    GetCapsuleComponent()->InitCapsuleSize(32.f, 98.f);
    Tall = 340.f;
    Tightest = 205.f;
    Knees = 62.f;
    FeetUp = 1;
    StepScale = 1.5f;
    StepHigh = 0.8f;
    PawSound = TEXT("SW_L_BareStep");
    PawLoud = 0.9f;
    PawPitch = 0.75f;
}

void AAHAnnouncer::BeginPlay()
{
    Super::BeginPlay();
    if (Hits.Num() == 3) Hits[2]->SetSphereRadius(26.f);
}

void AAHAnnouncer::ComeDown()
{
    if (bComing || bDown) return;
    bComing = true;
    LastPlay(this, TEXT("SW_L_AnnRises"), 1, HeadAt(), 1.f, 1.f, 12000.f);
    if (AMyFPSPawn* Player = You()) Player->Hear(TEXT("\"Right,\" says every speaker in the building. Then they all go off at once"), 6.f);
    NextShout = Clock + 9.f;
}

void AAHAnnouncer::HeardInRoom(const FVector& Where, const FString& Room, const FString& Said)
{
    if (bComing || bDown || Clock < NextSay) return;
    NextSay = Clock + 17.f;
    Heard = Where;
    HeardAt = Clock;
    if (const AAHLockdown* All = AAHLockdown::Get(this)) All->Tannoy(*(TEXT("SW_L_Say_In_") + Room), FString::Printf(TEXT("\"It's %s.\""), *Said), 4.f);
    // the nearest pair go and see. Not everybody he's got
    TArray<AAHWarden*> Near;
    for (TActorIterator<AAHWarden> It(GetWorld()); It; ++It) if (!It->IsDead()) Near.Add(*It);
    Near.Sort([&Where](const AAHWarden& A, const AAHWarden& B) { return FVector::DistSquared(A.GetActorLocation(), Where) < FVector::DistSquared(B.GetActorLocation(), Where); });
    for (int32 i = 0; i < FMath::Min(2, Near.Num()); ++i) Near[i]->Told(Where);
}

void AAHAnnouncer::HearNoise(const FVector& Location, float Range, AActor* NoiseMaker)
{
    if (!Cast<AMyFPSPawn>(NoiseMaker)) return;
    if (FVector::DistSquared(Location, GetActorLocation()) > FMath::Square(static_cast<double>(Range) * 1.6)) return;
    Heard = Location;
    HeardAt = Clock;
}

float AAHAnnouncer::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    FVector Point, Dir;
    LastWhere(this, DamageEvent, Point, Dir);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(Point, Dir * 130.f + FVector(0.f, 0.f, 40.f), 10, 0.8f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Point, 0.7f, 2000.f);
    Flinch = 1.f;
    LastHitTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (bDown) return 0.f;
    // the throat's all wires and no skin
    const bool bThroat = Point.Z > HeadAt().Z - 75.f;
    Health -= DamageAmount * (bThroat ? 1.9f : 0.8f);
    if (const AMyFPSPawn* Player = You())
    {
        Heard = Player->GetActorLocation();
        HeardAt = Clock;
    }
    ComeDown();
    if (Health > 0.f) return DamageAmount;
    bDown = true;
    OnDeath();
    SetLifeSpan(0.f);
    LastPlay(this, TEXT("SW_L_AnnDies"), 1, HeadAt(), 1.f, 1.f, 12000.f);
    if (AMyFPSPawn* Player = You()) Player->Hear(TEXT("Every speaker in the building clears its throat, and then there's nothing"), 6.f);
    // a length of him
    if (AAHLockThing* Cable = GetWorld()->SpawnActor<AAHLockThing>(GetActorLocation() - FVector(0.f, 0.f, 88.f) + GetActorForwardVector() * 90.f, FRotator::ZeroRotator)) Cable->Tags.Add(TEXT("Cable"));
    return DamageAmount;
}

void AAHAnnouncer::Shout(AMyFPSPawn* Player)
{
    LastPlay(this, TEXT("SW_L_AnnShout"), 2, HeadAt(), 1.f, 1.f, 9000.f);
    if (!Player) return;
    const FVector To = Player->GetActorLocation() - GetActorLocation();
    const float D = static_cast<float>(To.Size());
    if (D > 1500.f || FVector::DotProduct(To.GetSafeNormal2D(), GetActorForwardVector()) < 0.55f || !LastClear(this, HeadAt(), Player, Player->GetPawnViewLocation())) return;
    const float A = FMath::GetMappedRangeValueClamped(FVector2f(300.f, 1500.f), FVector2f(1.f, 0.25f), D);
    AHRealism::DullHearing(this, A);
    Player->AddBodyPush(To.GetSafeNormal2D() * 950.f * A);
    Player->AddViewKick(13.f * A);
    if (UBodycamLensComponent* Lens = Player->GetBodycamLens()) Lens->ForceGlitch(0.9f * A);
    UGameplayStatics::ApplyDamage(Player, 20.f * A, nullptr, this, UDamageType::StaticClass());
}

void AAHAnnouncer::Think(float Dt)
{
    AMyFPSPawn* Player = You();
    const FVector Me = GetActorLocation();
    Fall = FMath::FInterpConstantTo(Fall, bDown ? 1.f : 0.f, Dt, 0.55f);
    if (bDown)
    {
        Stand(Dt);
        return;
    }
    Neckward = FMath::FInterpTo(Neckward, Clock - HeardAt < 5.f ? 1.f : 0.f, Dt, 3.f);
    if (!bComing)
    {
        Stand(Dt);
        if (Clock > NextHum)
        {
            NextHum = Clock + FMath::FRandRange(5.f, 9.f);
            LastPlay(this, TEXT("SW_L_AnnHum"), 2, HeadAt(), 0.8f, 1.f, 2600.f);
        }
        if (Clock - HeardAt < 5.f) LookAt(Heard);
        return;
    }
    Up = FMath::Min(1.f, Up + Dt / 3.4f);
    if (Up < 1.f)
    {
        Stand(Dt);
        return;
    }
    // he can't see. He never could
    const float Dist = Player ? static_cast<float>(FVector::Dist2D(Player->GetActorLocation(), Me)) : 1.e6f;
    if (Swing >= 0.f)
    {
        Stand(Dt);
        const float Was = Swing;
        Swing += Dt / 1.05f;
        // it's a very long arm, and it comes round flat. It only counts if it's you it comes to
        if (!bHit && Player && Swing > 0.47f && Swing < 0.72f)
        {
            const FTransform& W = Hide->GetComponentTransform();
            const int32 Elbow = Body.I(TEXT("arm_r_2")), Hand = Body.I(TEXT("arm_r_3"));
            const FVector Fwd = GetActorForwardVector(), Across = FVector::CrossProduct(FVector::UpVector, Fwd);
            FVector A = Elbow != INDEX_NONE ? W.TransformPosition(Body.P[Elbow]) : Me, B = Hand != INDEX_NONE ? W.TransformPosition(Body.P[Hand]) : Me + Fwd * 150.f, At;
            B += (B - A).GetSafeNormal() * 30.;
            // he bends for you, near enough. Not if you're on the floor
            const float High = static_cast<float>(Player->GetFeetLocation().Z) + 138.f;
            A.Z = FMath::Min(A.Z, static_cast<double>(High + 40.f));
            B.Z = FMath::Min(B.Z, static_cast<double>(High));
            if (Reaches(A, B, 13.f, At))
            {
                bHit = true;
                Give(At, (Across * -0.8 + Fwd * 0.6).GetSafeNormal(), 31.f, 560.f);
            }
        }
        if (Was < 0.45f && Swing >= 0.45f) LastPlay(this, TEXT("SW_Melee_Whoosh"), 2, HeadAt() - FVector(0.f, 0.f, 90.f), 1.f, 0.55f, 2600.f);
        if (Swing >= 1.f)
        {
            Swing = -1.f;
            bHit = false;
            NextBlow = Clock + 1.f;
        }
        return;
    }
    if (Winding >= 0.f)
    {
        Stand(Dt);
        SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, (Heard - Me).Rotation().Yaw, 0.f), Dt, 4.f));
        const float Was = Winding;
        Winding += Dt;
        if (Winding < 1.25f)
        {
            // everything loose in the room leans towards him
            if (UAHFxComponent* Fx = AHLimbs::Fx(this); Fx && FMath::FRand() < Dt * 22.f)
            {
                const FVector From = HeadAt() + (GetActorForwardVector() * FMath::FRandRange(120.f, 420.f)).RotateAngleAxis(FMath::FRandRange(-38.f, 38.f), FVector::UpVector) - FVector(0.f, 0.f, FMath::FRandRange(0.f, 230.f));
                Fx->Puff(From, (HeadAt() - From) * 1.5f, 3.f, 22.f, 0.7f, 0.22f, FLinearColor(0.5f, 0.48f, 0.44f));
            }
        }
        if (Was < 1.25f && Winding >= 1.25f) Shout(Player);
        if (Winding > 2.3f)
        {
            Winding = -1.f;
            NextShout = Clock + FMath::FRandRange(8.f, 13.f);
        }
        return;
    }
    // close enough to breathe on
    if (Dist < 260.f && Clock > NextBlow && (Clock - HeardAt < 2.5f || Dist < 130.f))
    {
        Swing = 0.f;
        SetActorRotation(FRotator(0.f, (Player->GetActorLocation() - Me).Rotation().Yaw, 0.f));
        LastPlay(this, TEXT("SW_L_AnnSwing"), 1, HeadAt(), 1.f, 1.f, 2500.f);
        return;
    }
    if (Clock - HeardAt < 9.f)
    {
        LookAt(Heard);
        if (Clock > NextShout && FVector::Dist2D(Heard, Me) < 1300.)
        {
            // every speaker in the building stops. That's how you know
            Winding = 0.f;
            if (UAHAmbienceComponent* Air = Player ? Player->GetAmbience() : nullptr) Air->HoldBreath(1.35f);
            LastPlay(this, TEXT("SW_L_AnnBreath"), 1, HeadAt(), 1.f, 1.f, 5000.f);
            return;
        }
        if (FVector::Dist2D(Heard, Me) > 170.) Go(Heard, Dt, 330.f, 120.f);
        else Stand(Dt);
        return;
    }
    if (FVector::Dist2D(Going, Me) < 160. || Going.IsZero() || Clock > NextHum)
    {
        Going = RandomReachablePoint(Player && FMath::FRand() < 0.7f ? Player->GetActorLocation() : Me, 1500.f);
        NextHum = Clock + 14.f;
        LastPlay(this, TEXT("SW_L_AnnHum"), 2, HeadAt(), 0.8f, 1.1f, 2600.f);
    }
    Go(Going, Dt, 165.f, 110.f);
}

void AAHAnnouncer::Pose(float Dt, const FTransform& W, float V)
{
    Super::Pose(Dt, W, V);
    const float Breath = FMath::Sin(Clock * 1.8f + Seed), Walks = FMath::Min(1.f, V / 200.f), Stride = FMath::Sin(Clock * 4.f) * Walks;
    const float In = Winding >= 0.f ? LastEase(FMath::Min(1.f, Winding / 1.2f)) * (Winding < 1.25f ? 1.f : FMath::Max(0.f, 1.f - (Winding - 1.25f) * 5.f)) : 0.f, Out = Winding > 1.25f ? FMath::Max(0.f, 1.f - (Winding - 1.25f) / 0.9f) : 0.f;
    const float Hit = Swing >= 0.f ? (Swing < 0.45f ? -LastEase(Swing / 0.45f) : FMath::Lerp(-1.f, 1.f, LastEase((Swing - 0.45f) / 0.16f)) * (1.f - LastEase((Swing - 0.7f) / 0.3f))) : 0.f;
    Body.Turn(Body.I(TEXT("body")), Made(8.f * Walks * (1.f - Stoop) + 26.f * FMath::Max(0.f, Hit) * (1.f - Stoop) + 82.f * Stoop, 0.f, 22.f * Hit));
    Body.Turn(Front, Made(6.f * Walks - 16.f * In + 24.f * Out, 0.f, 16.f * Hit));
    Body.Scale(Front, 1.f + 0.02f * Breath + 0.10f * In);
    // his head goes round further than it ought to
    Body.Turn(Neck, Made(-12.f - 26.f * In + 30.f * Out - 30.f * Stoop, 0.f, -0.7f * ELook) * Made(4.f * LastDrift(Clock * 0.8f, Seed), 6.f * LastDrift(Clock * 0.6f, Seed + 4.f), 0.f));
    Body.Turn(Head, Made(18.f - 20.f * In + 14.f * Out - 44.f * Stoop, 14.f * Neckward, -0.7f * ELook));
    Body.Turn(Body.I(TEXT("throat")), Made(3.f * FMath::Sin(Clock * 31.f) * (Out + 0.3f * Neckward), 0.f, 0.f));
    Body.Turn(Body.I(TEXT("tie")), Made(-5.f * Walks + 4.f * LastDrift(Clock * 1.4f, 2.f), 0.f, 0.f));
    for (int32 s = 0; s < 2; ++s)
    {
        const float G = s ? -1.f : 1.f;
        const TCHAR* const L = s ? TEXT("r") : TEXT("l");
        const float Mine = s ? Hit : 0.35f * Hit;
        Body.Turn(Body.I(FString::Printf(TEXT("arm_%s_1"), L)), Made(-12.f - 62.f * Stoop - 58.f * FMath::Max(0.f, Mine) + 40.f * FMath::Min(0.f, Mine) + G * 16.f * Stride - 14.f * Out, G * (68.f - 40.f * FMath::Abs(Mine) - 34.f * In), 0.f));
        Body.Turn(Body.I(FString::Printf(TEXT("arm_%s_2"), L)), Made(-24.f - 20.f * FMath::Abs(Mine), 0.f, 0.f));
        Body.Turn(Body.I(FString::Printf(TEXT("wire_%s"), L)), Made(5.f * LastDrift(Clock * 1.9f, Seed + s * 2.f), G * 12.f * (In + 0.4f * LastDrift(Clock, Seed + s)), 0.f));
    }
}

void AAHAnnouncer::Animate(float Dt)
{
    if (Up >= 1.f)
    {
        AAHBeast::Animate(Dt);
        return;
    }
    // sitting on what's left of the public address system, with his knees up
    const FVector Me = GetActorLocation();
    Flinch = FMath::FInterpTo(Flinch, 0.f, Dt, 2.f);
    ELook = FMath::FInterpTo(ELook, Neckward > 0.1f ? Look : 24.f * LastDrift(Clock * 0.23f, Seed), Dt, 2.f);
    const float Sat = 1.f - LastEase(Up);
    Body.Begin();
    Body.Move(Body.I(TEXT("root")), FVector(0.f, -20.f * Sat, -142.f * Sat));
    Pose(Dt, FTransform(FRotator(0.f, FacingYaw - 90.f, 0.f), Me), 0.f);
    Body.Turn(Body.I(TEXT("root")), Made(-10.f * Sat, 0.f, 0.f));
    for (int32 s = 0; s < 2; ++s)
    {
        const float G = s ? -1.f : 1.f;
        const TCHAR* const L = s ? TEXT("r") : TEXT("l");
        Body.Turn(Body.I(FString::Printf(TEXT("leg_%s_1"), L)), Made(-96.f * Sat, G * 14.f * Sat, 0.f));
        Body.Turn(Body.I(FString::Printf(TEXT("leg_%s_2"), L)), Made(112.f * Sat, 0.f, 0.f));
        Body.Turn(Body.I(FString::Printf(TEXT("arm_%s_1"), L)), Made(-44.f * Sat - 6.f, G * 62.f, 0.f));
        Body.Turn(Body.I(FString::Printf(TEXT("arm_%s_2"), L)), Made(-46.f * Sat, 0.f, 0.f));
    }
    Body.Solve();
    Hide->SetWorldTransform(FTransform(FRotator(0.f, FacingYaw - 90.f, 0.f), FVector(Me.X, Me.Y, static_cast<float>(Me.Z) - HalfTall)));
    Body.Apply();
}

// ------------------------------------------------------------------ Patient Zero

AAHZero::AAHZero()
{
    Bones = LastBody(TEXT("Zero"));
    LegCount = 2;
    FrontBone = TEXT("chest");
    BackBone = TEXT("body");
    GetCapsuleComponent()->InitCapsuleSize(40.f, 110.f);
    Tall = 300.f;
    Tightest = 230.f;
    Knees = 26.f;
    FeetUp = 1;
    StepScale = 2.1f;
    StepHigh = 0.6f;
    PawSound = TEXT("SW_L_BareStep");
    PawLoud = 1.f;
    PawPitch = 0.55f;
}

float AAHZero::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    FVector Point, Dir;
    LastWhere(this, DamageEvent, Point, Dir);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, Point, 0.8f, 1800.f);
    Flinch = 0.5f;
    LastHitTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    // it goes in. It doesn't come out
    if (AMyFPSPawn* Player = You(); Player && !bDown)
    {
        SeenAt = Clock;
        Last = Player->GetActorLocation();
        if (Kept == 0 && NextMoan < Clock) Player->Suggest(TEXT("It's gone in, and he's kept it"), 4.f);
        NextMoan = Clock + 3.f;
    }
    return DamageAmount;
}

void AAHZero::Take(AMyFPSPawn* Player)
{
    NextTake = Clock + 3.2f;
    AAHLockdown* All = AAHLockdown::Get(this);
    const bool bBad = All && All->bPoisoned;
    if (Player->HasArm(true) && Player->LoseArm((GetActorLocation() - Player->GetActorLocation()).GetSafeNormal() * 260.f + FVector(0.f, 0.f, 120.f), this))
    {
        ++Kept;
        Chewing = 2.6f;
        Player->AddBodyPush((Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() * 460.f);
        // it was on its way to the floor. He has it
        for (TActorIterator<AAHTornLimb> It(GetWorld()); It; ++It)
        {
            if (FVector::DistSquared(It->GetActorLocation(), GetActorLocation()) < FMath::Square(420.) && AHLimbs::IsArm(It->GetLimb())) It->SetLifeSpan(0.35f);
        }
        if (bBad)
        {
            Sick = 0.f;
            All->bPoisoned = false;
            Player->Hear(TEXT("He puts it on. Then he looks at it"), 5.f);
        }
        else Player->Hear(Kept == 1 ? TEXT("He puts it on, next to the others") : TEXT("He puts that one on too"), 5.f);
        return;
    }
    UGameplayStatics::ApplyDamage(Player, 46.f, nullptr, this, UDamageType::StaticClass());
    Player->AddBodyPush((Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() * 620.f);
}

void AAHZero::Embrace(AMyFPSPawn* Player, float Dist, float Dt)
{
    const float Was = Taking;
    Taking += Dt;
    const FVector Me = GetActorLocation(), To = (Player->GetActorLocation() - Me).GetSafeNormal2D();
    LookAt(Player->GetPawnViewLocation());
    if (Taking < 0.9f)
    {
        // it looks like a welcome
        SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), FRotator(0.f, To.Rotation().Yaw, 0.f), Dt, 60.f));
        Go(Player->GetActorLocation(), Dt, 55.f, 120.f);
        return;
    }
    Stand(Dt);
    if (!bHas)
    {
        if (Was < 0.9f) LastPlay(this, TEXT("SW_Melee_Whoosh"), 2, HeadAt() - FVector(0.f, 0.f, 60.f), 1.f, 0.5f, 2600.f);
        if (Taking > 1.0f && Taking < 1.25f && Dist < 172.f * Grown && FVector::DotProduct(To, GetActorForwardVector()) > 0.5 && !Player->IsGrabbed() && IsWayClear(Me, Player->GetActorLocation()))
        {
            bHas = true;
            Tug = 0.f;
            Player->Wrestle(this, 2.35f);
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, Player->GetPawnViewLocation(), 1.f, 2400.f);
            if (!bToldHold)
            {
                bToldHold = true;
                Player->Suggest(TEXT("Two of them hold you. The other two are after your arm. Shake him off"), 4.f);
            }
        }
        if (Taking > 2.4f)
        {
            // nobody in them
            Taking = -1.f;
            NextTake = Clock + 1.4f;
        }
        return;
    }
    if (Player->GetGrabber() != this)
    {
        Taking = -1.f;
        bHas = false;
        NextTake = Clock + 2.6f;
        Flinch = 0.8f;
        Player->AddBodyPush(To * 380.f);
        LastPlay(this, TEXT("SW_L_Zero"), 3, HeadAt(), 1.f, 0.8f, 3000.f);
        return;
    }
    const FVector Want = Me + GetActorForwardVector() * 92.f * Grown;
    Player->AddActorWorldOffset(((Want - Player->GetActorLocation()) * FVector(1., 1., 0.)).GetClampedToMaxSize(170.) * FMath::Min(1.f, Dt * 6.f), true);
    Tug -= Dt;
    if (Tug < 0.f)
    {
        Tug = FMath::Lerp(0.42f, 0.2f, FMath::Clamp((Taking - 1.2f) / 1.9f, 0.f, 1.f));
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Player->GetPawnViewLocation() - FVector(0.f, 0.f, 40.f), 0.5f, 1600.f);
        Player->AddViewKick(2.5f);
        Player->AddArmKick(FVector(60.f, -90.f, -20.f), FVector(0.f, -60.f, -60.f));
        UGameplayStatics::ApplyDamage(Player, 2.f, nullptr, this, UDamageType::StaticClass());
    }
    if (Taking > 3.1f)
    {
        Player->LetLoose(this);
        Taking = -1.f;
        bHas = false;
        Take(Player);
    }
}

void AAHZero::Think(float Dt)
{
    AMyFPSPawn* Player = You();
    const FVector Me = GetActorLocation();
    if (Bed.IsZero()) Bed = Me;
    Fall = FMath::FInterpConstantTo(Fall, bDown ? 1.f : 0.f, Dt, 0.4f);
    Grown = FMath::FInterpTo(Grown, 1.f + 0.045f * Kept, Dt, 0.8f);
    if (bDown)
    {
        Stand(Dt);
        return;
    }
    if (Sick >= 0.f)
    {
        Stand(Dt);
        Sick += Dt;
        if (Sick > 5.5f)
        {
            bDown = true;
            OnDeath();
            SetLifeSpan(0.f);
            LastPlay(this, TEXT("SW_L_ZeroDies"), 1, HeadAt(), 1.f, 1.f, 7000.f);
            if (Player) Player->Hear(TEXT("All of them stop, one after another"), 6.f);
        }
        return;
    }
    Chewing = FMath::Max(0.f, Chewing - Dt);
    const float Dist = Player ? static_cast<float>(FVector::Dist2D(Player->GetActorLocation(), Me)) : 1.e6f;
    // four faces, and some of them are lower down. Glass isn't in the way of anything
    if (Player && !Player->IsDead() && Dist < 1500.f && (Dist < 620.f || LastClear(this, HeadAt(), Player, Player->GetPawnViewLocation()) || LastClear(this, Me, Player, Player->GetPawnViewLocation())))
    {
        SeenAt = Clock;
        Last = Player->GetActorLocation();
        LookAt(Player->GetPawnViewLocation());
    }
    if (Clock > NextMoan)
    {
        NextMoan = Clock + FMath::FRandRange(4.f, 9.f);
        LastPlay(this, TEXT("SW_L_Zero"), 3, HeadAt(), 0.9f, FMath::FRandRange(0.94f, 1.05f), 2600.f);
    }
    const bool bAfter = Clock - SeenAt < 8.f && Chewing <= 0.f;
    const bool bOpen = Taking >= 0.f && Taking < 0.95f;
    Wide = FMath::FInterpTo(Wide, bOpen ? 1.f : 0.f, Dt, bOpen ? 5.f : 15.f);
    Reach = FMath::FInterpTo(Reach, Taking >= 0.95f || (bAfter && Dist < 520.f) ? 1.f : 0.f, Dt, 2.6f);
    if (Player && Taking >= 0.f)
    {
        Embrace(Player, Dist, Dt);
        return;
    }
    if (!Player)
    {
        Taking = -1.f;
        bHas = false;
    }
    if (Player && bAfter && Dist < 195.f * Grown && Clock > NextTake)
    {
        Taking = 0.f;
        bHas = false;
        LastPlay(this, TEXT("SW_L_Zero"), 3, HeadAt(), 1.f, 1.15f, 3200.f);
        return;
    }
    if (Chewing > 0.f) Stand(Dt);
    else if (bAfter) Go(Last, Dt, FMath::Max(60.f, 150.f - 14.f * Kept), 90.f);        // never fast. It's just that he doesn't stop
    else if (FVector::Dist2D(Bed, Me) > 160.) Go(Bed, Dt, 80.f, 90.f);
    else Stand(Dt);
}

void AAHZero::Pose(float Dt, const FTransform& W, float V)
{
    Super::Pose(Dt, W, V);
    const float Breath = FMath::Sin(Clock * 1.1f + Seed), Walks = FMath::Min(1.f, V / 110.f), Rock = FMath::Sin(Clock * 2.6f) * Walks, Ill = Sick >= 0.f ? FMath::Min(1.f, Sick / 2.f) : 0.f, Fit = Ill * FMath::Sin(Clock * 34.f);
    Body.Turn(Body.I(TEXT("body")), Made(5.f * Walks + 16.f * Ill + 56.f * Stoop, 5.f * Rock + 4.f * Fit, 0.f));
    Body.Turn(Front, Made(-3.f + 10.f * Reach, 4.f * Rock, 5.f * Fit));
    Body.Scale(Front, 1.f + 0.018f * Breath);
    Body.Scale(Body.I(TEXT("body")), 1.f + 0.012f * FMath::Sin(Clock * 1.1f + Seed + 1.f));
    // one of them's asleep
    Body.Turn(Head, Made(-8.f * Reach + 4.f * Breath + 18.f * Fit - 40.f * Stoop, 0.f, -0.7f * ELook));
    Body.Turn(Body.I(TEXT("twin")), Made(6.f * LastDrift(Clock * 0.4f, Seed) + 24.f * Ill, 5.f * LastDrift(Clock * 0.33f, 9.f), 0.f));
    Body.Turn(JawBone, Made(10.f + 6.f * FMath::Sin(Clock * 3.1f) * (1.f - Ill) + 14.f * Ill, 0.f, 0.f));
    Body.Turn(Body.I(TEXT("robe")), Made(7.f * Walks + 2.f * Breath, 0.f, 0.f));
    for (int32 s = 0; s < 2; ++s)
    {
        const float G = s ? -1.f : 1.f;
        const TCHAR* const L = s ? TEXT("r") : TEXT("l");
        const auto B = [&](const TCHAR* Name, int32 k) { return Body.I(FString::Printf(TEXT("%s_%s_%d"), Name, L, k)); };
        const float A = LastDrift(Clock * 0.7f, Seed + s * 5.f), Pulls = bHas ? 9.f * FMath::Sin(Clock * 13.f + s) : 0.f;
        // open: like somebody who's pleased to see you
        Body.Turn(B(TEXT("arm"), 1), Made(-8.f * A - 14.f * Wide, G * FMath::Lerp(56.f, 12.f - 10.f * Wide, Reach) + 6.f * A, G * -72.f * Reach * (1.f - 0.86f * Wide)) * Made(0.f, 0.f, 10.f * Fit));
        Body.Turn(B(TEXT("arm"), 2), Made(FMath::Lerp(-44.f, bHas ? -30.f : -8.f, Reach) + 8.f * A, 0.f, 0.f));
        Body.Turn(B(TEXT("low"), 1), Made(FMath::Lerp(-14.f, -58.f, Reach) + 6.f * A + Pulls, G * 22.f * Wide, G * (-30.f * Reach + 58.f * Wide)) * Made(12.f * Fit, 0.f, 0.f));
        Body.Turn(B(TEXT("low"), 2), Made(FMath::Lerp(-26.f, -14.f, Reach) + Pulls, 0.f, 0.f));
    }
}

// ------------------------------------------------------------------ the spot, and who's looking at it

AAHGaze::AAHGaze()
{
    PrimaryActorTick.bCanEverTick = true;
    Pale = CreateDefaultSubobject<USpotLightComponent>(TEXT("Pale"));
    RootComponent = Pale;
    Pale->SetIntensityUnits(ELightUnits::Lumens);
    Pale->SetIntensity(5200.f);
    Pale->SetLightColor(FLinearColor(0.80f, 0.90f, 1.f));
    Pale->SetAttenuationRadius(700.f);
    Pale->SetOuterConeAngle(11.f);
    Pale->SetInnerConeAngle(6.f);
    Pale->SetCastShadows(false);
    Pale->SetUsingAbsoluteRotation(true);
}

void AAHGaze::Provoke()
{
    if (OnYou <= 0.f)
    {
        LastPlay(this, TEXT("SW_L_Lookers"), 1, GetActorLocation(), 1.f, 1.f, 5000.f);
        if (AMyFPSPawn* Player = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(this, 0))) Player->Suggest(TEXT("It's you they're looking at"), 4.f);
    }
    OnYou = 15.f;
}

void AAHGaze::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    AMyFPSPawn* Player = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (Player && Player->IsDead()) Player = nullptr;
    // the actor's the spot itself, at head height. The light's a way above it
    FVector At = GetActorLocation();
    if (OnYou > 0.f)
    {
        OnYou -= DeltaTime;
        if (Player) At = FMath::VInterpTo(At, Player->GetPawnViewLocation(), DeltaTime, 6.f);
        else OnYou = 0.f;
        SetActorLocation(At);
        if (OnYou <= 0.f) Going = At = FVector((AreaMin.X + AreaMax.X) * 0.5, (AreaMin.Y + AreaMax.Y) * 0.5, AreaMin.Z + 160.f);
        return;
    }
    Rest -= DeltaTime;
    if (Rest <= 0.f)
    {
        if (Going.IsZero() || FVector::Dist2D(Going, At) < 15.)
        {
            Going = FVector(FMath::FRandRange(AreaMin.X, AreaMax.X), FMath::FRandRange(AreaMin.Y, AreaMax.Y), AreaMin.Z + 160.f);
            Rest = FMath::FRandRange(0.5f, 6.f);
        }
        else SetActorLocation(FMath::VInterpConstantTo(At, Going, DeltaTime, 85.f));
    }
    In = Player && FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) < 105. && FMath::Abs(Player->GetActorLocation().Z - GetActorLocation().Z) < 220. ? In + DeltaTime : 0.f;
    if (In > 0.45f) Provoke();
}

AAHLooker::AAHLooker()
{
    Folder = TEXT("Lockdown/SKM_AH_L_");
    Wearing = TEXT("LookerM");
    MaxHealth = 60.f;
    MoveSpeed = 380.f;
    AttackDamage = 11.f;
    AttackCooldown = 1.1f;
    bHasVoice = false;
    ScreamTime = 0.f;
}

void AAHLooker::PostInitializeComponents()
{
    Wearing = Kind == 1 ? TEXT("LookerW") : Kind == 2 ? TEXT("LookerE") : TEXT("LookerM");
    Super::PostInitializeComponents();
}

void AAHLooker::BeginPlay()
{
    Super::BeginPlay();
    Stood = GetActorLocation();
    NextSigh = FMath::FRandRange(3.f, 20.f);
    SetTestMode(true, true);
}

float AAHLooker::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    if (Cast<AMyFPSPawn>(DamageCauser) || (DamageCauser && Cast<AMyFPSPawn>(DamageCauser->GetOwner())))
    {
        for (TActorIterator<AAHGaze> It(GetWorld()); It; ++It) It->Provoke();
    }
    return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void AAHLooker::Tick(float DeltaTime)
{
    TActorIterator<AAHGaze> Gaze(GetWorld());
    const bool bNow = Gaze && Gaze->IsOnYou();
    if (bNow != bOn && !IsDead())
    {
        bOn = bNow;
        SetTestMode(!bOn, !bOn);
        if (bOn) Hunt(2.f);
        else SwitchState(EAIState::Patrol);
    }
    Super::Tick(DeltaTime);
    if (IsDead() || !Gaze || BodyState != EAHBodyState::Animated) return;
    if (bOn)
    {
        LastSeenTime = Clock();
        if (const AMyFPSPawn* Player = You()) LastSeenPlayerLocation = Player->GetActorLocation();
        if (State == EAIState::Patrol || State == EAIState::Search) Hunt(1.f);
        return;
    }
    if (FVector::Dist2D(Stood, GetActorLocation()) > 90.)
    {
        MoveSpeed = 130.f;
        MoveTowards(Stood, DeltaTime, 60.f, 1.f);
        return;
    }
    MoveSpeed = 380.f;
    MoveTowards(GetActorLocation(), DeltaTime, 1.e6f, 0.f);
    SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, (Gaze->Spot() - GetActorLocation()).Rotation().Yaw, 0.f), DeltaTime, 1.6f));
    if (Clock() > NextSigh)
    {
        NextSigh = Clock() + FMath::FRandRange(9.f, 30.f);
        LastPlay(this, TEXT("SW_L_Sigh"), 3, GetActorLocation() + FVector(0.f, 0.f, 70.f), 0.5f, Kind == 1 ? 1.2f : FMath::FRandRange(0.85f, 1.f), 1100.f);
    }
}

// ------------------------------------------------------------------ at the door

namespace AHLastLocal
{
    const TCHAR* const AskW[] = { TEXT("\"Hello? It's only me. It's ever so cold out here.\""), TEXT("\"I've brought your tea up. Open the door, there's a love.\""), TEXT("\"I looked after you. All those times. You could open a door.\""), TEXT("\"I can hear you breathing, poppet.\"") };
    const TCHAR* const AskM[] = { TEXT("\"Evening. Sorry to trouble you. Might we come in?\""), TEXT("\"We won't stop long.\""), TEXT("\"It's about the arm you lost. We've got it here.\""), TEXT("\"They'll open it if we ask them. We'd rather it was you.\"") };
}

AAHVisitor::AAHVisitor()
{
    Folder = TEXT("Lockdown/SKM_AH_L_");
    Wearing = TEXT("VisitorM");
    MaxHealth = 190.f;
    MoveSpeed = 500.f;
    AttackDamage = 29.f;
    AttackCooldown = 1.0f;
    bHasVoice = false;
    ScreamTime = 0.f;
}

void AAHVisitor::PostInitializeComponents()
{
    Wearing = bWoman ? TEXT("VisitorW") : TEXT("VisitorM");
    Super::PostInitializeComponents();
}

void AAHVisitor::BeginPlay()
{
    Super::BeginPlay();
    SetTestMode(true, true);
    NextAsk = bWoman ? 4.f : 11.f;
}

float AAHVisitor::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    if (!bIn && Thanks < 0.f) return 0.f;            // nothing gets in, and nothing gets out
    return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void AAHVisitor::HearNoise(const FVector& Location, float Range, AActor* NoiseMaker)
{
    if (bIn) Super::HearNoise(Location, Range, NoiseMaker);
}

void AAHVisitor::LetYourselfIn()
{
    AAHDoor* It = Cast<AAHDoor>(Door);
    if (bIn || !It) return;
    if (It->IsLocked())
    {
        if (bWoman) Say(TEXT("SW_L_Vis_Wait"), TEXT("\"That's all right,\" says the door. \"We'll wait.\""), 5.f, GetActorLocation() + FVector(0.f, 0.f, 60.f));
        return;
    }
    It->OpenAwayFrom(GetActorLocation(), false, this);
}

void AAHVisitor::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (IsDead() || bIn) return;
    const AAHDoor* It = Cast<AAHDoor>(Door);
    const AMyFPSPawn* Player = You();
    const float T = Clock();
    if (Thanks >= 0.f)
    {
        // manners first
        Thanks -= DeltaTime;
        FacePlayer(DeltaTime);
        if (Thanks < 0.f)
        {
            bIn = true;
            SetTestMode(false, false);
            Pace(bWoman ? 530.f : 480.f);
            Hunt(3.f);
            LastPlay(this, TEXT("SW_L_VisTurn"), 1, GetActorLocation() + FVector(0.f, 0.f, 70.f), 1.f, bWoman ? 1.15f : 0.9f, 4000.f);
        }
        return;
    }
    if (It && It->IsOpen())
    {
        Thanks = bWoman ? 2.4f : 2.9f;
        if (bWoman) Say(TEXT("SW_L_Vis_Thanks"), TEXT("\"Oh, thank you,\" they say, together"), 4.f, GetActorLocation() + FVector(0.f, 0.f, 70.f));
        return;
    }
    if (T > NextAsk && Player)
    {
        const float D = static_cast<float>(FVector::Dist(Player->GetActorLocation(), GetActorLocation()));
        NextAsk = T + FMath::FRandRange(12.f, 19.f);
        if (D > 1300.f) return;
        const FVector At = GetActorLocation() + FVector(0.f, 0.f, 62.f);
        LastPlay(this, TEXT("SW_L_Knock"), 3, It ? It->GetActorLocation() + FVector(0.f, 0.f, 140.f) : At, 1.f, 1.f, 2400.f);
        const int32 k = Line++ % 4;
        Say(*FString::Printf(TEXT("SW_L_Vis_%s%d"), bWoman ? TEXT("W") : TEXT("M"), k + 1), bWoman ? AskW[k] : AskM[k], 5.f, At);
    }
}

// ------------------------------------------------------------------ what you left behind

AAHBehind::AAHBehind()
{
    Bones = LastBody(TEXT("Behind"));
    LegCount = 8;
    FrontBone = TEXT("body");
    BackBone = TEXT("root");
    GetCapsuleComponent()->InitCapsuleSize(60.f, 110.f);
    FeetUp = 3;
    StepScale = 0.95f;
    StepHigh = 0.9f;
    PawSound = TEXT("SW_L_HandStep");
    PawLoud = 1.f;
    PawPitch = 0.8f;
}

void AAHBehind::BeginPlay()
{
    // none torn, and it's small. Fourteen, and it isn't
    const UAHStory* Story = UAHStory::Get(this);
    const int32 Arms_ = Story ? Story->Arms : 6;
    Grown = FMath::GetMappedRangeValueClamped(FVector2f(0.f, 14.f), FVector2f(0.46f, 1.f), static_cast<float>(Arms_));
    Super::BeginPlay();
    if (!bReady) return;
    Whole = Health = FMath::Lerp(260.f, 950.f, (Grown - 0.46f) / 0.54f);
    Head = Body.I(TEXT("face_2"));
    bLost.Init(false, 8);
    for (USphereComponent* S : Hits) S->SetSphereRadius(78.f * Grown);
    if (AMyFPSPawn* Player = You())
    {
        Player->Hear(Arms_ == 0 ? TEXT("It's hardly anything. It holds up its hands to you") : FString::Printf(TEXT("They're all left hands. There are %d of them. They're all yours"), Arms_), 7.f);
    }
    LastPlay(this, TEXT("SW_L_BehindRoar"), 1, GetActorLocation(), 1.f, FMath::Lerp(1.5f, 0.9f, Grown), 9000.f);
}

AAHTornLimb* AAHBehind::FindArm(float Within) const
{
    AAHTornLimb* Best = nullptr;
    double Near = FMath::Square(static_cast<double>(Within));
    for (TActorIterator<AAHTornLimb> It(GetWorld()); It; ++It)
    {
        if (!AHLimbs::IsArm(It->GetLimb()) || It->IsActorBeingDestroyed()) continue;
        const FVector At = It->GetGripPoint();
        const double D = FVector::DistSquared(At, GetActorLocation());
        if (D < Near && FMath::Abs(At.Z - FloorZ) < 260.)
        {
            Near = D;
            Best = *It;
        }
    }
    return Best;
}

void AAHBehind::DropLeg()
{
    for (int32 k = 0; k < 8; ++k)
    {
        // the ones in front last
        const int32 i = 7 - (k * 3 + 1) % 8;
        if (bLost[i]) continue;
        bLost[i] = true;
        ++Gone;
        FeetUp = FMath::Max(1, 3 - Gone / 2);
        const FVector At = Hide->GetComponentTransform().TransformPosition(Body.P[Legs[i].B]);
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, At, 1.f, 4000.f);
        if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(At, FVector(0.f, 0.f, 160.f), 26, 0.9f);
        if (AMyFPSPawn* Player = You(); Player && Gone == 1) Player->Hear(TEXT("One of them lets go"), 4.f);
        return;
    }
}

float AAHBehind::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    FVector Point, Dir;
    LastWhere(this, DamageEvent, Point, Dir);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(Point, Dir * 150.f + FVector(0.f, 0.f, 50.f), 9, 0.8f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Point, 0.7f, 2200.f);
    Flinch = 0.6f;
    LastHitTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (bDown || !bReady) return 0.f;
    Health -= DamageAmount;
    while (Gone < 5 && Health < Whole * (1.f - 0.165f * (Gone + 1))) DropLeg();
    if (Health > 0.f) return DamageAmount;
    bDown = true;
    OnDeath();
    SetLifeSpan(0.f);
    LastPlay(this, TEXT("SW_L_BehindDies"), 1, GetActorLocation(), 1.f, FMath::Lerp(1.4f, 0.9f, Grown), 9000.f);
    if (AMyFPSPawn* Player = You()) Player->Hear(TEXT("All the hands open"), 6.f);
    return DamageAmount;
}

/** Both of the front ones, on wherever you were. */
void AAHBehind::Slam()
{
    AMyFPSPawn* Player = You();
    if (!Player) return;
    Blow = 0.f;
    bLanded = false;
    LastPlay(this, TEXT("SW_L_BehindReach"), 2, HeadAt(), 1.f, FMath::Lerp(1.3f, 0.9f, Grown), 4000.f);
    const FVector Side_ = Hide->GetComponentTransform().TransformVectorNoScale(FVector::XAxisVector);
    for (int32 i = 0; i < 2; ++i)
    {
        if (bLost[i]) continue;
        FAHChoirLeg& One = Legs[i];
        One.From = One.At;
        One.To = Player->GetActorLocation() + Side_ * (i ? -44.f : 44.f) * Grown;
        One.To.Z = FloorAt(One.To) + One.Home.Z * Grown;
        One.Phase = 0.f;
        One.Seconds = 0.82f;
        One.Lift = 250.f * Grown;
    }
}

void AAHBehind::Think(float Dt)
{
    AMyFPSPawn* Player = You();
    const FVector Me = GetActorLocation();
    Fall = 0.f;
    if (bDown)
    {
        Stand(Dt);
        Low = 74.f;
        return;
    }
    const float Dist = Player ? static_cast<float>(FVector::Dist2D(Player->GetActorLocation(), Me)) : 1.e6f, Long = 330.f * Grown;
    if (Clock > NextVoice)
    {
        NextVoice = Clock + FMath::FRandRange(4.f, 9.f);
        LastPlay(this, TEXT("SW_L_Behind"), 3, HeadAt(), 1.f, FMath::Lerp(1.45f, 0.9f, Grown), 5000.f);
    }
    if (Blow >= 0.f)
    {
        Stand(Dt);
        Blow += Dt;
        if (!bLanded && Blow > 0.82f)
        {
            bLanded = true;
            FVector At = Me;
            for (int32 i = 0; i < 2; ++i) if (!bLost[i]) At = Legs[i].To;
            LastPlay(this, TEXT("SW_L_Fall"), 2, At, 0.8f, 1.4f, 5000.f);
            // under one hand or the other. Between them, or a step to the side, and it's only the wind of it
            bool bUnder = false;
            for (int32 i = 0; i < 2 && Player; ++i) bUnder |= !bLost[i] && FVector::Dist2D(Player->GetActorLocation(), Legs[i].To) < 78.f * FMath::Max(0.8f, Grown);
            if (Player && bUnder)
            {
                // if you've one on you, it'd like that back
                if (Player->HasArm(true) && FMath::FRand() < 0.55f) Player->LoseArm((Me - Player->GetActorLocation()).GetSafeNormal() * 320.f + FVector(0.f, 0.f, 160.f), this);
                Give(Player->GetPawnViewLocation(), (Player->GetActorLocation() - Me).GetSafeNormal2D(), FMath::Lerp(14.f, 40.f, Grown), 640.f, true);
                Player->AddViewKick(9.f);
            }
            else if (Player && Dist < 520.f) Player->AddViewKick(3.f);
        }
        if (Blow > 1.5f)
        {
            Blow = -1.f;
            NextBlow = Clock + FMath::Lerp(1.1f, 2.0f, Grown);
        }
        return;
    }

    // an arm on the floor comes first
    if (Clock > NextRepath)
    {
        NextRepath = Clock + 0.4f;
        Arm = FindArm(2600.f);
    }
    if (AAHTornLimb* It = Arm.Get(); It && Putting <= 0.f)
    {
        const FVector At = It->GetGripPoint();
        LookAt(At);
        if (FVector::Dist2D(At, Me) > 190.f * Grown + 60.f) Go(FVector(At.X, At.Y, Me.Z), Dt, 350.f, 150.f * Grown);
        else
        {
            Putting = 3.6f;
            It->SetLifeSpan(1.4f);
            Health = FMath::Min(Whole, Health + 55.f);
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, At, 1.f, 3000.f);
            if (Player && !bTold)
            {
                bTold = true;
                Player->Suggest(TEXT("It's putting itself back together. An arm on the floor keeps it busy"), 6.f);
            }
        }
        return;
    }
    if (Putting > 0.f)
    {
        Putting -= Dt;
        Stand(Dt);
        Low = 30.f;
        return;
    }
    Low = 0.f;
    if (!Player)
    {
        Stand(Dt);
        return;
    }
    LookAt(Player->GetPawnViewLocation());
    if (Dist < Long && Clock > NextBlow)
    {
        Slam();
        return;
    }
    if (Dist > Long * 0.72f) Go(Player->GetActorLocation(), Dt, FMath::Lerp(430.f, 300.f, Grown) * (1.f - 0.09f * Gone), Long * 0.6f);
    else
    {
        Stand(Dt);
        SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, (Player->GetActorLocation() - Me).Rotation().Yaw, 0.f), Dt, 2.2f));
    }
}

void AAHBehind::Pose(float Dt, const FTransform& W, float V)
{
    const FVector LV = W.GetRotation().UnrotateVector(Lag);
    const float Breath = FMath::Sin(Clock * 2.2f + Seed), Reared = Blow >= 0.f ? LastEase(Blow / 0.5f) * (1.f - LastEase((Blow - 0.62f) / 0.22f)) : 0.f;
    const int32 Root = Back;
    Body.Turn(Root, Made(FMath::Clamp(static_cast<float>(LV.Y) * 0.012f, -5.f, 5.f) - 17.f * Reared + 3.f * Flinch, 2.f * LastDrift(Clock * 1.3f, Seed), -0.3f * Turn));
    Body.Move(Root, FVector(0.f, 0.f, -ELow + 26.f * Reared + 1.8f * Breath - 7.f * Gone));
    Body.Scale(Front, 1.f + 0.014f * Breath);
    // the ones on its back never agree about anything
    for (int32 i = 1; i <= 6; ++i)
    {
        const float S = Seed + i * 3.7f, Busy = bDown ? 0.f : 1.f + 0.8f * Reared + (Putting > 0.f ? 0.8f : 0.f);
        Body.Turn(Body.I(FString::Printf(TEXT("back_%d"), i)), bDown ? Made(0.f, (i < 4 ? -1.f : 1.f) * 52.f, 0.f) : Made(17.f * Busy * LastDrift(Clock * 1.5f, S), 15.f * Busy * LastDrift(Clock * 1.2f, S + 2.f), 0.f));
    }
    for (int32 i = 1; i <= 3; ++i)
    {
        Body.Turn(Body.I(FString::Printf(TEXT("face_%d"), i)), Made(6.f * LastDrift(Clock * 0.9f, Seed + i * 2.f), 4.f * LastDrift(Clock * 0.7f, Seed + i), -0.35f * ELook));
    }
}

void AAHBehind::Animate(float Dt)
{
    AAHBeast::Animate(Dt);
    if (Gone == 0) return;
    // the ones that let go aren't there
    for (int32 i = 0; i < Legs.Num(); ++i)
    {
        if (!bLost[i]) continue;
        for (const int32 b : { Legs[i].A, Legs[i].B, Legs[i].C }) Body.Scale(b, 0.004f);
    }
    Body.Apply();
}
