// AHFarmers.cpp

#include "AHFarmers.h"
#include "AHDying.h"
#include "AHFarm.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "AHMetaHumanBodyComponent.h"
#include "AHPickup.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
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

namespace AHFarmersLocal
{
    float FarmerEase(float A, float B, float X)
    {
        const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f);
        return T * T * (3.f - 2.f * T);
    }
    float FarmerDrift(float T, float Which) { return 0.6f * FMath::Sin(T + Which * 2.3f) + 0.4f * FMath::Sin(T * 1.73f + Which * 5.1f); }
    FQuat FarmerTurn(const FVector& Axis, float Degrees) { return FQuat(Axis, FMath::DegreesToRadians(Degrees)); }
    /** Part of the way from one direction to another. */
    FQuat FarmerBend(const FVector& From, const FVector& To, float Share) { return FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(From, To), Share); }
    FQuat FarmerSwivel(const FVector& From, const FVector& FromSide, const FVector& To, const FVector& ToSide)
    {
        return FRotationMatrix::MakeFromXZ(To, ToSide).ToQuat() * FRotationMatrix::MakeFromXZ(From, FromSide).ToQuat().Inverse();
    }
    AMyFPSPawn* FarmerPrey(const UObject* Context)
    {
        AMyFPSPawn* Player = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(Context, 0));
        return Player && !Player->IsDead() ? Player : nullptr;
    }
    float FarmerFloor(const AActor* Of, const FVector& At, float Else)
    {
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(FarmerFloor), false, Of);
        return Of->GetWorld()->LineTraceSingleByObjectType(Hit, At, At - FVector(0.f, 0.f, 260.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params)
            ? static_cast<float>(Hit.ImpactPoint.Z) : Else;
    }

    FAutoConsoleCommandWithWorldAndArgs CmdFarmer(TEXT("ah.Farmer"), TEXT("The farm's people: tree (wakes), tree <damage>, panic, grow (every Starved has a meal)"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            const FString What = Args.Num() ? Args[0].ToLower() : FString();
            if (What == TEXT("tree"))
            {
                for (TActorIterator<AAHOrchard> It(World); It; ++It)
                {
                    It->Stir();
                    if (Args.Num() > 1) UGameplayStatics::ApplyDamage(*It, FCString::Atof(*Args[1]), nullptr, nullptr, UDamageType::StaticClass());
                }
            }
            else if (What == TEXT("panic"))
            {
                for (TActorIterator<AAHSheep> It(World); It; ++It) It->Panic(It->GetActorLocation() + FMath::VRand() * 100.f, false);
            }
            else if (What == TEXT("grow"))
            {
                for (TActorIterator<AAHStarved> It(World); It; ++It) It->Grow();
            }
        }));
}
using namespace AHFarmersLocal;

// ------------------------------------------------------------------ the starved

AAHStarved::AAHStarved()
{
    Folder = TEXT("Farm/SKM_AH_F_");
    Wearing = TEXT("Starved");
    MaxHealth = 150.f;
    MoveSpeed = 300.f;
    AttackRange += 25.f;
    AttackDamage = 14.f;
    AttackCooldown = 1.15f;
    // no eyes to speak of
    DetectionRadius = DarkSightRange = 420.f;
    bUseLighting = false;
    LoseSightRadius = 900.f;
    GiveUpTime = 5.f;
    PatrolRadius = 1700.f;
    ScreamSound = TEXT("SW_Gaunt_Screech");
    ScreamPitch = 1.15f;
    VoicePitch = 1.15f;
}

void AAHStarved::BeginPlay()
{
    Super::BeginPlay();
    if (HumanBody) HumanBody->StepScale = 1.22f;
    Usual = MoveSpeed;
    Dark = GetActorLocation();
    Hungry = FMath::FRandRange(0.f, 14.f);
}

float AAHStarved::Smell() const
{
    const AMyFPSPawn* Prey = FarmerPrey(this);
    if (!Prey)
    {
        return 0.f;
    }
    const float Dist = static_cast<float>(FVector::Dist(Prey->GetActorLocation(), GetActorLocation()));
    // hurt, and you're the only thing in the building
    const float Strength = 1.f + 0.55f * Bleeding + 0.35f * (1.f - Prey->GetHealth() / FMath::Max(1.f, Prey->GetMaxHealth()));
    const float Hidden = AAHFarm::Smother(this, Prey->GetActorLocation());
    return FMath::Max(0.f, 1.f - Dist / (SmellRange * Strength)) * 2.f * (1.f - 0.95f * Hidden);
}

void AAHStarved::Invite(const FVector& Where)
{
    if (!IsDead() && State != EAIState::Chase && State != EAIState::Attack && !Food.IsValid()) BeginSearch(Where, false);
}

bool AAHStarved::FindFood()
{
    double Best = FMath::Square(1900.);
    AEnemy* Found = nullptr;
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
    {
        if (*It == this || It->IsHidden() || It->Eaten >= 4 || (!It->IsDead() && !It->IsA<AAHSheep>())) continue;
        const double D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
        if (D < Best && !AAHFarm::IsUnderLamps(this, It->GetActorLocation()))
        {
            Best = D;
            Found = *It;
        }
    }
    Food = Found;
    Line.Reset();
    if (!Found)
    {
        for (TActorIterator<AAHMeatLine> It(GetWorld()); It; ++It)
        {
            FVector At;
            if (It->Nearest(GetActorLocation(), 1900.f, At, Hook)) Line = *It;
        }
    }
    return Found || Line.IsValid();
}

void AAHStarved::Grow()
{
    if (Meals >= 3 || IsDead())
    {
        return;
    }
    ++Meals;
    MaxHealth += 45.f;
    CurrentHealth = FMath::Min(MaxHealth, CurrentHealth + 90.f);
    AttackDamage += 6.f;
    Usual += 22.f;
    Fold(FVector(1.f + 0.09f * Meals, 1.f + 0.09f * Meals, 1.f + 0.045f * Meals));
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Gaunt_Growl"), 1), GetActorLocation(), 1.f, 1.f - 0.09f * Meals, 3500.f);
}

void AAHStarved::HandleState_Patrol(float DeltaTime)
{
    AEnemy* Meal = Food.Get();
    AAHMeatLine* Hung = Line.Get();
    FVector At = FVector::ZeroVector;
    if (Hung && !Hung->Nearest(GetActorLocation(), 2600.f, At, Hook)) Hung = nullptr;
    if (Meal) At = Meal->GetActorLocation();
    const FVector Bite = At;
    At.Z = GetActorLocation().Z;                       // where to stand, not where it hangs
    if (!Meal && !Hung)
    {
        Eating = 0.f;
        // it doesn't go where it's bright
        const FVector Ahead = GetActorLocation() + GetVelocity().GetSafeNormal2D() * 170.f;
        if (AAHFarm::IsUnderLamps(this, CurrentPatrolTarget) || AAHFarm::IsUnderLamps(this, Ahead))
        {
            for (int32 i = 0; i < 6; ++i)
            {
                CurrentPatrolTarget = PickNewPatrolPoint();
                if (!AAHFarm::IsUnderLamps(this, CurrentPatrolTarget)) break;
            }
            PatrolTargetTime = Clock();
        }
        Super::HandleState_Patrol(DeltaTime);
        return;
    }
    if (UpdateAwareness(DeltaTime))
    {
        return;
    }
    const float Dist = static_cast<float>(FVector::Dist2D(At, GetActorLocation()));
    if (Dist > (Hung ? 95.f : 125.f))
    {
        MoveTowards(At, DeltaTime, 80.f, 0.85f);
        return;
    }
    MoveTowards(GetActorLocation(), DeltaTime, 1.e6f, 0.f);
    SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, (At - GetActorLocation()).Rotation().Yaw, 0.f), DeltaTime, 5.f));
    if (Meal && !Meal->IsDead())
    {
        UGameplayStatics::ApplyDamage(Meal, 1000.f, GetController(), this, UDamageType::StaticClass());
        LastAttackTime = Clock();
    }
    Eating += DeltaTime;
    if (Clock() > NextBite)
    {
        NextBite = Clock() + FMath::FRandRange(0.6f, 1.1f);
        LastAttackTime = Clock();
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Bite, 0.7f, 2600.f);
        if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(Bite + FVector(0.f, 0.f, Hung ? 40.f : -30.f), FMath::VRand() * 70.f + FVector(0.f, 0.f, 60.f), 7, 0.9f);
    }
    if (Eating > EatSeconds)
    {
        if (Meal)
        {
            Meal->Eaten = 4;
            Meal->SetLifeSpan(25.f);
        }
        else
        {
            Hung->Take(Hook);
        }
        Eating = Hungry = 0.f;
        Food.Reset();
        Line.Reset();
        Grow();
    }
}

void AAHStarved::HandleState_Chase(float DeltaTime)
{
    const AMyFPSPawn* Prey = FarmerPrey(this);
    const FVector Me = GetActorLocation();
    const FVector Way = GetVelocity().Size2D() > 30. ? GetVelocity().GetSafeNormal2D() : Prey ? (Prey->GetActorLocation() - Me).GetSafeNormal2D() : FVector::ZeroVector;
    if (Prey && AAHFarm::IsUnderLamps(this, Me + Way * 130.f))
    {
        // right up to the edge of it, and no further
        MoveTowards(Me, DeltaTime, 1.e6f, 0.f);
        FacePlayer(DeltaTime);
        if (FVector::Dist(Me, Prey->GetActorLocation()) < AttackRange)
        {
            SwitchState(EAIState::Attack);
            return;
        }
        AtEdge += DeltaTime;
        if (AtEdge > 4.f)
        {
            AtEdge = 0.f;
            Awareness = 0.f;
            SwitchState(EAIState::Patrol);
        }
        return;
    }
    AtEdge = FMath::Max(0.f, AtEdge - DeltaTime);
    Super::HandleState_Chase(DeltaTime);
}

void AAHStarved::HandleState_Search(float DeltaTime)
{
    if (AAHFarm::IsUnderLamps(this, GetActorLocation() + GetVelocity().GetSafeNormal2D() * 150.f))
    {
        MoveTowards(GetActorLocation(), DeltaTime, 1.e6f, 0.f);
        AtEdge += DeltaTime;
        if (AtEdge > 1.5f)
        {
            AtEdge = 0.f;
            SwitchState(EAIState::Patrol);
            CurrentPatrolTarget = Dark;
            PatrolTargetTime = Clock();
        }
        return;
    }
    Super::HandleState_Search(DeltaTime);
}

void AAHStarved::Tick(float DeltaTime)
{
    const float T = Clock();
    const bool bFleeing = T < FleeUntil;
    if (!IsDead()) SetTestMode(IsHarmless(), bFleeing);
    Super::Tick(DeltaTime);
    AMyFPSPawn* Prey = You();
    if (IsDead() || !Prey || BodyState != EAHBodyState::Animated || IsFrozen())
    {
        return;
    }
    const FVector Me = GetActorLocation();
    const bool bLit = AAHFarm::IsUnderLamps(this, Me);
    if (!bLit && State != EAIState::Chase) Dark = Me;
    Pace(bFleeing ? 520.f : Usual);

    // how much of you is on the air
    const float Well = Prey->GetHealth() / FMath::Max(1.f, Prey->GetMaxHealth());
    if (Well < LastWell - 0.02f) Bleeding = 1.f;
    LastWell = Well;
    Bleeding = FMath::Max(0.f, Bleeding - DeltaTime / 14.f);

    if (bLit)
    {
        // it grows, in the light. All of it does, and none of it's meant to
        if (T > NextBurn)
        {
            NextBurn = T + 0.5f;
            UGameplayStatics::ApplyDamage(this, 5.f, nullptr, nullptr, UDamageType::StaticClass());
            if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Puff(Me + FVector(0.f, 0.f, 70.f) + FMath::VRand() * 25.f, FVector(0.f, 0.f, 45.f), 8.f, 46.f, 1.1f, 0.35f, FLinearColor(0.6f, 0.55f, 0.62f));
            if (!bFleeing) AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Gaunt_Screech"), 1), Me, 0.9f, 1.25f, 3500.f);
        }
        FleeUntil = T + 1.2f;
    }
    if (bFleeing)
    {
        MoveTowards(Dark, DeltaTime, 60.f, 1.f);
        return;
    }
    Hungry += DeltaTime;
    if (State == EAIState::Patrol && !Food.IsValid() && !Line.IsValid() && Hungry > 22.f && Meals < 3)
    {
        Hungry = 12.f;
        FindFood();
    }
    if (T < NextSniff)
    {
        return;
    }
    NextSniff = T + 0.45f;
    if (State == EAIState::Chase || State == EAIState::Attack)
    {
        // it goes by the smell, not by where it last saw you
        if (Smell() > 0.5f)
        {
            LastSeenPlayerLocation = Prey->GetActorLocation();
            LastSeenTime = T;
        }
        return;
    }
    const float Strong = Smell();
    if (Strong > 1.15f)
    {
        Food.Reset();
        Line.Reset();
        Hunt(1.5f);
    }
    else if (Strong > 0.25f && Eating <= 0.f)
    {
        NextSniff = T + FMath::FRandRange(2.2f, 3.4f);
        BeginSearch(Prey->GetActorLocation() + FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f) * 420.f * (1.3f - Strong), Strong > 0.7f);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Sniff"), 2), Me + FVector(0.f, 0.f, 80.f), 0.8f, FMath::FRandRange(0.9f, 1.05f), 2200.f);
    }
}

void AAHStarved::PerformAttack()
{
    Super::PerformAttack();
    if (!bBlowHurt) return;
    Bleeding = 1.f;
    CurrentHealth = FMath::Min(MaxHealth, CurrentHealth + 6.f);        // it's all food
}

void AAHStarved::StandOver(float DeltaTime, AMyFPSPawn& Dead)
{
    Super::StandOver(DeltaTime, Dead);
    if (BentOver < 0.7f || Clock() < NextBite)
    {
        return;
    }
    // it hasn't come to look
    NextBite = Clock() + FMath::FRandRange(0.45f, 0.8f);
    const FVector Eye = Dead.GetPawnViewLocation(), At = Eye + (GetActorLocation() - Eye).GetSafeNormal2D() * 16. - FVector(0.f, 0.f, 4.f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, At, 0.8f, 2600.f);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(At, FMath::VRand() * 60.f + FVector(0.f, 0.f, 90.f), 8, 0.8f);
    if (UAHDyingComponent* End = Dead.GetDying()) End->Tug(FMath::FRandRange(70.f, 120.f) * (FMath::RandBool() ? 1.f : -1.f));
}

// ------------------------------------------------------------------ the bloom

AAHBloom::AAHBloom()
{
    Folder = TEXT("Farm/SKM_AH_F_");
    Wearing = TEXT("Bloom");
    MaxHealth = 330.f;
    MoveSpeed = 125.f;
    AttackRange += 50.f;
    AttackDamage = 27.f;
    AttackCooldown = 2.1f;
    bGrabbable = false;
    bBends = false;
    ScreamTime = 0.f;
    HearingScale = 0.8f;
    PatrolRadius = 700.f;
    FootstepPitch = 0.6f;
    VoicePitch = 0.6f;
    RegrowReserve = FVector2D(0.f, 0.1f);
}

float AAHBloom::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    Hit = Clock();
    if (const AAHJet* Jet = Cast<AAHJet>(DamageCauser); Jet && Jet->IsFire()) DamageAmount *= 2.f;      // green wood, but it's still wood
    return Super::TakeDamage(DamageAmount * (bLit ? 0.8f : 1.7f), DamageEvent, EventInstigator, DamageCauser);
}

void AAHBloom::PerformAttack()
{
    Super::PerformAttack();
    if (AMyFPSPawn* Prey = You(); Prey && bBlowHurt)
    {
        Prey->AddBodyPush((Prey->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() * 420.f);
        Prey->AddViewKick(5.f);
    }
}

void AAHBloom::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (IsDead() || IsFrozen())
    {
        return;
    }
    const float T = Clock();
    bLit = AAHFarm::IsUnderLamps(this, GetActorLocation());
    Pace(bLit ? 150.f : 82.f);
    if (bLit && CurrentHealth < MaxHealth && T - Hit > 0.7f)
    {
        CurrentHealth = FMath::Min(MaxHealth, CurrentHealth + Grows * DeltaTime);
        if (T > NextRustle)
        {
            // you can hear it close up
            NextRustle = T + 0.8f;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Rustle"), 3), GetActorLocation() + FVector(0.f, 0.f, 50.f), 0.9f, 0.7f, 1900.f);
            if (AMyFPSPawn* Prey = You(); Prey && !bTold && CurrentHealth < MaxHealth * 0.75f)
            {
                bTold = true;
                Prey->Suggest(TEXT("It grows back as long as the lamps are on. Or you could freeze it"), 5.f);
            }
        }
    }
}

// ------------------------------------------------------------------ the redcap

AAHRedcap::AAHRedcap()
{
    Folder = TEXT("Farm/SKM_AH_F_");
    Wearing = TEXT("Redcap");
    MaxHealth = 120.f;
    MoveSpeed = 440.f;
    AttackRange -= 10.f;
    AttackDamage = 11.f;
    AttackCooldown = 0.75f;
    ScreamTime = 0.6f;
    ScreamPitch = 1.4f;
    VoicePitch = 1.35f;
    FootstepPitch = 0.95f;
    PatrolRadius = 900.f;
    GetCapsuleComponent()->InitCapsuleSize(34.f, 66.f);
}

void AAHRedcap::BeginPlay()
{
    Super::BeginPlay();
    if (HumanBody) HumanBody->StepScale = 0.58f;
    for (TActorIterator<AAHMeatLine> It(GetWorld()); It; ++It) Line = *It;
    GiveCleaver();
}

float AAHRedcap::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    if (const AAHJet* Jet = Cast<AAHJet>(DamageCauser); Jet && Jet->IsFire())
    {
        Wet = FMath::Max(0.f, Wet - 0.2f);
        if (Wet <= 0.f) DamageAmount *= 4.f;
    }
    return Super::TakeDamage(DamageAmount * (Wet > 0.f ? 0.75f : 2.f), DamageEvent, EventInstigator, DamageCauser);
}

void AAHRedcap::PerformAttack()
{
    Super::PerformAttack();
    if (!bBlowHurt) return;
    Wet = 1.f;
    Dying = 0.f;
    if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(GetActorLocation() + FVector(0.f, 0.f, 40.f), FVector(0.f, 0.f, 160.f), 9, 0.7f);
}

void AAHRedcap::Tick(float DeltaTime)
{
    // nearly dry, it goes for the meat. While it has you in reach it tries a bit longer, but not till it drops
    const bool bThirsty = Wet < (State == EAIState::Attack ? 0.12f : 0.22f) && GetBlow() == EAHBlow::None;
    if (!IsDead()) SetTestMode(IsHarmless(), bThirsty);
    Super::Tick(DeltaTime);
    LeadEdge(DeltaTime);
    AMyFPSPawn* Prey = You();
    if (IsDead() || BodyState != EAHBodyState::Animated || IsFrozen())
    {
        return;
    }
    const float T = Clock();
    const FVector Cap = GetActorLocation() + FVector(0.f, 0.f, 58.f);
    // it only counts while there's somebody to see it
    const double Off = Prey ? FVector::Dist(Prey->GetActorLocation(), GetActorLocation()) : 1.e6;
    if (Off < 2400.) Wet = FMath::Max(0.f, Wet - DeltaTime / DrySeconds);
    Pace(Wet > 0.f ? 440.f : 190.f);
    if (Wet > 0.3f && T > NextDrip)
    {
        NextDrip = T + FMath::FRandRange(0.35f, 0.9f) / FMath::Max(0.3f, Wet);
        if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(Cap, FVector(0.f, 0.f, -20.f), 1, 0.2f);
    }
    if (T > NextLaugh && Prey && FVector::Dist(Prey->GetActorLocation(), GetActorLocation()) < 2600.)
    {
        NextLaugh = T + FMath::FRandRange(4.f, 11.f);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Redcap"), 2), Cap, 1.f, Wet > 0.f ? 1.f : 0.8f, 3000.f);
    }
    if (!bThirsty)
    {
        return;
    }
    // it can feel it going stiff
    if (Prey && !bTold && Off < 1500.)
    {
        bTold = true;
        Prey->Suggest(TEXT("Its cap's nearly dry. Don't let it get to the meat"), 5.f);
    }
    FVector At;
    int32 Which = 0;
    const AAHMeatLine* It = Line.Get();
    const bool bMeat = It && It->Nearest(GetActorLocation(), 9000.f, At, Which);
    if (T > NextDrip)
    {
        NextDrip = T + 2.f;
        UE_LOG(LogTemp, Verbose, TEXT("[Redcap] dry: line %d, meat %d %.0f cm off, going %.0f, may go %.0f, mode %d"), It ? 1 : 0, bMeat ? 1 : 0, FVector::Dist2D(At, GetActorLocation()),
            GetVelocity().Size2D(), GetCharacterMovement()->MaxWalkSpeed, static_cast<int32>(GetCharacterMovement()->MovementMode));
    }
    if (bMeat)
    {
        At.Z = GetActorLocation().Z;
        MoveTowards(At, DeltaTime, 60.f, 1.f);
        if (FVector::Dist2D(At, GetActorLocation()) < 110.)
        {
            Wet = 1.f;
            Dying = 0.f;
            LastAttackTime = T;
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, At, 0.8f, 2600.f);
            if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(Cap + FVector(0.f, 0.f, 25.f), FVector(0.f, 0.f, -30.f), 16, 0.7f);
        }
    }
    if (Wet <= 0.f)
    {
        Dying += DeltaTime;
        if (Dying > 11.f) UGameplayStatics::ApplyDamage(this, 1000.f, nullptr, nullptr, UDamageType::StaticClass());
    }
}

// ------------------------------------------------------------------ the flock

namespace AHFarmersLocal { constexpr float SheepHalfTall = 48.f; }

AAHSheep::AAHSheep()
{
    if (HumanBody) HumanBody->ProfileName = TEXT("None");
    GetCapsuleComponent()->InitCapsuleSize(36.f, SheepHalfTall);
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->bOrientRotationToMovement = true;
        Move->RotationRate = FRotator(0.f, 210.f, 0.f);
        Move->MaxAcceleration = 700.f;
    }
    Wool = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Wool"));
    Wool->SetupAttachment(GetCapsuleComponent());
    Wool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Wool->SetUsingAbsoluteLocation(true);
    Wool->SetUsingAbsoluteRotation(true);
    Wool->SetUsingAbsoluteScale(true);
    Wool->SetBoundsScale(1.4f);
    MaxHealth = 100000.f;
    DetectionRadius = DarkSightRange = CloseSenseRadius = 0.f;
    bPlayFootsteps = false;
    bHasVoice = false;
    bGrabbable = false;
    MoveSpeed = 60.f;
}

void AAHSheep::BeginPlay()
{
    Super::BeginPlay();
    GetCapsuleComponent()->SetHiddenInGame(true);
    SetTestMode(true, true);
    Seed = FMath::FRandRange(0.f, 60.f);
    NextGo = FMath::FRandRange(1.f, 9.f);
    NextBleat = FMath::FRandRange(3.f, 20.f);
    Home = Going = GetActorLocation();
    Side = FMath::RandBool() ? 1.f : -1.f;
    FacingYaw = static_cast<float>(GetActorRotation().Yaw);
    FloorZ = FloorAt(GetActorLocation());
    bReady = Body.Load(Wool, TEXT("/Game/AnomalyHunter/Characters/Farm/SKM_AH_F_Flock.SKM_AH_F_Flock"));
    if (!bReady)
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: no SKM_AH_F_Flock, so there's no flock (Tools/farm_people_ue59.py)"), *GetName());
        Destroy();
        return;
    }
    Front = Body.I(TEXT("front"));
    Back = Body.I(TEXT("back"));
    Neck = Body.I(TEXT("neck"));
    Head = Body.I(TEXT("head"));
    for (int32 i = 1; i <= 4; ++i)
    {
        FAHChoirLeg L;
        L.A = Body.I(FString::Printf(TEXT("leg_%d_1"), i));
        L.B = Body.I(FString::Printf(TEXT("leg_%d_2"), i));
        L.C = Body.I(FString::Printf(TEXT("leg_%d_3"), i));
        if (L.A == INDEX_NONE || L.B == INDEX_NONE || L.C == INDEX_NONE)
        {
            Destroy();
            return;
        }
        L.Home = Body.Rest[L.C];
        Legs.Add(L);
    }
}

float AAHSheep::FloorAt(const FVector& At) const { return FarmerFloor(this, At, FloorZ); }

void AAHSheep::Bleat(float Loud, float Pitch)
{
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Bleat"), 3), GetActorLocation() + GetActorForwardVector() * 55.f + FVector(0.f, 0.f, 35.f), Loud, Pitch, 1200.f + 3000.f * Loud);
}

void AAHSheep::Panic(const FVector& Where, bool bPassOn)
{
    if (bDown)
    {
        return;
    }
    const bool bNew = Running <= 0.f;
    Running = FMath::FRandRange(4.5f, 7.5f);
    From = Where;
    Going = FVector::ZeroVector;
    if (!bNew)
    {
        return;
    }
    Bleat(1.f, FMath::FRandRange(0.95f, 1.2f));
    AEnemy::ReportNoise(this, GetActorLocation(), 2600.f, this);
    if (!bPassOn)
    {
        return;
    }
    for (TActorIterator<AAHSheep> It(GetWorld()); It; ++It)
    {
        if (*It != this && FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 2300.) It->Panic(Where, false);
    }
}

void AAHSheep::HearNoise(const FVector& Location, float Range, AActor* NoiseMaker)
{
    if (!bDown && Running <= 0.f && !Cast<AAHSheep>(NoiseMaker) && LoudnessHere(Location, Range, NoiseMaker) > 0.45f && Range > 1000.f) Panic(Location, true);
}

float AAHSheep::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    FVector Point = GetActorLocation() + FVector(0.f, 0.f, 10.f), Dir = FVector::UpVector;
    if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
    {
        const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(DamageEvent);
        Point = P.HitInfo.ImpactPoint;
        Dir = -FVector(P.ShotDirection).GetSafeNormal();
    }
    // mostly air: it comes out, and it doesn't stop coming
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(Point, Dir * 130.f + FVector(0.f, 0.f, 50.f), 10, 0.9f);
        Fx->Puff(Point, Dir * 160.f, 6.f, 50.f, 0.9f, 0.3f, FLinearColor(0.7f, 0.5f, 0.5f));
    }
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Point, 0.7f, 2000.f);
    if (bDown)
    {
        return 0.f;
    }
    Flinch = 1.f;
    LastHitTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    Health -= DamageAmount;
    Panic(Point + Dir * 100.f, true);
    if (Health <= 0.f)
    {
        bDown = true;
        Bleat(1.f, 0.7f);
        OnDeath();
        SetLifeSpan(0.f);                  // it stays: something'll want it
    }
    return DamageAmount;
}

void AAHSheep::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (DeltaTime <= 0.f || !bReady)
    {
        return;
    }
    const float Dt = FMath::Min(DeltaTime, 0.05f);
    Clock += Dt;
    AMyFPSPawn* Player = FarmerPrey(this);
    const float Dist = Player ? static_cast<float>(FVector::Dist2D(Player->GetActorLocation(), GetActorLocation())) : 1.e6f;
    SetActorHiddenInGame(Dist > 4500.f);
    if (Dist > 4500.f)
    {
        return;
    }
    if (!bDown && !IsFrozen())
    {
        const FVector Me = GetActorLocation();
        Running -= Dt;
        if (Running > 0.f)
        {
            MoveSpeed = 430.f;
            if (Going.IsZero() || FVector::Dist2D(Going, Me) < 90.)
            {
                // away. They don't look where
                const FVector Away = ((Me - From).GetSafeNormal2D() + FVector(FMath::FRandRange(-0.6f, 0.6f), FMath::FRandRange(-0.6f, 0.6f), 0.f)).GetSafeNormal2D();
                Going = RandomReachablePoint(Me + Away * 650.f, 320.f);
            }
            MoveTowards(Going, Dt, 40.f, 1.f);
            if (Dist < 78.f && Clock > NextTrample && GetVelocity().Size2D() > 200.)
            {
                NextTrample = Clock + 0.8f;
                UGameplayStatics::ApplyDamage(Player, 9.f, nullptr, this, UDamageType::StaticClass());
                Player->AddBodyPush(GetVelocity().GetSafeNormal2D() * 330.f);
                Player->AddViewKick(4.f);
                AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Player->GetActorLocation(), 0.8f, 1500.f);
            }
            if (Clock > NextBleat)
            {
                NextBleat = Clock + FMath::FRandRange(0.9f, 2.2f);
                Bleat(0.9f, FMath::FRandRange(1.f, 1.25f));
            }
        }
        else
        {
            MoveSpeed = 62.f;
            if (Dist < 210.f && Player && Player->GetPlanarSpeed() > 60.f)
            {
                Going = Me + (Me - Player->GetActorLocation()).GetSafeNormal2D() * 170.f;       // not that close, thank you
                NextGo = Clock + 4.f;
                MoveSpeed = 130.f;
            }
            else if (Clock > NextGo)
            {
                NextGo = Clock + FMath::FRandRange(6.f, 17.f);
                Going = RandomReachablePoint(Home, 330.f);
            }
            if (FVector::Dist2D(Going, Me) > 60.) MoveTowards(Going, Dt, 45.f, 1.f);
            else MoveTowards(Me, Dt, 1.e6f, 0.f);
            if (Clock > NextBleat)
            {
                NextBleat = Clock + FMath::FRandRange(9.f, 30.f);
                Bleat(0.35f, FMath::FRandRange(0.8f, 0.95f));
            }
        }
    }
    if (!IsFrozen()) Animate(Dt);
}

void AAHSheep::Walk(float Dt, const FTransform& T, const FVector& Vel)
{
    const float V = static_cast<float>(Vel.Size2D());
    const FVector Way = V > 6.f ? Vel.GetSafeNormal2D() : FVector::ZeroVector;
    const float Seconds = FMath::Clamp(0.34f - V * 0.0005f, 0.13f, 0.34f), Slack = FMath::GetMappedRangeValueClamped(FVector2f(0.f, 430.f), FVector2f(9.f, 27.f), V);
    const int32 AtOnce = V > 200.f ? 2 : 1;
    int32 Moving = 0, Next = INDEX_NONE;
    float Worst = 0.f;
    for (int32 i = 0; i < Legs.Num(); ++i)
    {
        FAHChoirLeg& One = Legs[i];
        const FVector HomeW = T.TransformPosition(One.Home);
        if (One.At.IsZero() || FVector::Dist2D(One.At, HomeW) > 150.)
        {
            One.At = One.From = One.To = FVector(HomeW.X, HomeW.Y, FloorAt(FVector(HomeW.X, HomeW.Y, FloorZ + 80.f)) + One.Home.Z);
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
                AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Hoof"), 3), One.At, FMath::GetMappedRangeValueClamped(FVector2f(0.f, 430.f), FVector2f(0.22f, 0.8f), V), FMath::FRandRange(0.9f, 1.15f), 1500.f);
            }
            continue;
        }
        const float Off = static_cast<float>(FVector::Dist2D(One.At, HomeW));
        if (Off > (V > 6.f ? Slack : 7.f) && Off > Worst)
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
    To.Z = FloorAt(FVector(To.X, To.Y, FloorZ + 80.f)) + One.Home.Z;
    One.From = One.At;
    One.To = To;
    One.Phase = 0.f;
    One.Seconds = Seconds;
    One.Lift = FMath::GetMappedRangeValueClamped(FVector2f(0.f, 430.f), FVector2f(7.f, 19.f), V);
}

void AAHSheep::PlaceLegs(const FTransform& T)
{
    for (const FAHChoirLeg& One : Legs)
    {
        const FVector Hip = Body.P[One.A], RA = Body.Rest[One.B] - Body.Rest[One.A], RB = Body.Rest[One.C] - Body.Rest[One.B], RWhole = Body.Rest[One.C] - Body.Rest[One.A];
        float L1 = static_cast<float>(RA.Size()), L2 = static_cast<float>(RB.Size());
        FVector To = T.InverseTransformPosition(One.At) - Hip;
        const float D = FMath::Clamp(static_cast<float>(To.Size()), FMath::Abs(L1 - L2) + 2.f, (L1 + L2) * 1.18f);
        const float Stretch = FMath::Max(1.f, D / (L1 + L2 - 0.3f));
        L1 *= Stretch;
        L2 *= Stretch;
        To = To.GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
        const FVector RDir = RWhole.GetSafeNormal();
        const FVector RPole = (RA - RDir * FVector::DotProduct(RA, RDir)).GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
        const FVector Turned = Body.Q[Body.Up[One.A]].RotateVector(RPole);
        const FVector Bend = (Turned - To * FVector::DotProduct(Turned, To)).GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
        const float Cos = FMath::Clamp((L1 * L1 + D * D - L2 * L2) / (2.f * L1 * D), -1.f, 1.f);
        const FVector Knee = Hip + To * (L1 * Cos) + Bend * (L1 * FMath::Sqrt(1.f - Cos * Cos)), End = Hip + To * D;
        Body.Put(One.A, FarmerSwivel(RA, RPole, Knee - Hip, Bend), Hip);
        Body.Put(One.B, FarmerSwivel(RB, RPole, End - Knee, Bend), Knee);
        Body.Put(One.C, One.Phase < 1.f ? FQuat::Slerp(FQuat::Identity, Body.SetQ[One.B], 0.7f * FMath::Sin(PI * One.Phase)) : FQuat::Identity, End);
    }
}

void AAHSheep::Animate(float Dt)
{
    const FVector Me = GetActorLocation(), Vel(GetVelocity().X, GetVelocity().Y, 0.f);
    const float V = static_cast<float>(Vel.Size());
    Lag = FMath::VInterpTo(Lag, Vel, Dt, 5.f);
    const float Off = FMath::FindDeltaAngleDegrees(FacingYaw, static_cast<float>(GetActorRotation().Yaw));
    FacingYaw += Off * FMath::Min(1.f, Dt * 6.f);
    Turn = FMath::FInterpTo(Turn, FMath::Clamp(Off, -30.f, 30.f), Dt, 4.f);
    Flinch = FMath::FInterpTo(Flinch, 0.f, Dt, 2.5f);
    Fall = FMath::FInterpConstantTo(Fall, bDown ? 1.f : 0.f, Dt, 1.7f);
    float Sum = 0.f;
    int32 N = 0;
    for (const FAHChoirLeg& One : Legs)
    {
        if (One.At.IsZero()) continue;
        Sum += static_cast<float>((One.Phase < 1.f ? One.To.Z : One.At.Z) - One.Home.Z);
        ++N;
    }
    FloorZ = FMath::FInterpTo(FloorZ, N ? Sum / static_cast<float>(N) : static_cast<float>(Me.Z) - SheepHalfTall, Dt, 8.f);

    // the mesh looks along +Y
    const FQuat Faces = FRotator(0.f, FacingYaw - 90.f, 0.f).Quaternion();
    const FTransform W(Faces, FVector(Me.X, Me.Y, FloorZ));
    Wool->SetWorldTransform(W);
    if (!bDown) Walk(Dt, W, Vel);

    const FVector LV = Faces.UnrotateVector(Lag);
    const float Rate = Running > 0.f ? 7.5f : 2.1f, Breath = FMath::Sin(Clock * Rate + Seed), Alive = 1.f - FarmerEase(0.2f, 1.f, Fall);
    Graze = FMath::FInterpTo(Graze, Running <= 0.f && V < 15.f && FMath::Sin(Clock * 0.21f + Seed * 3.f) > -0.1f ? 1.f : 0.f, Dt, 1.4f);
    Body.Begin();
    const float Down = FarmerEase(0.f, 1.f, Fall);
    Body.Turn(0, FarmerTurn(FVector::YAxisVector, 86.f * Side * Down + 1.4f * FMath::Sin(Clock * (3.f + V * 0.02f) + Seed)) * FarmerTurn(FVector::XAxisVector, FMath::Clamp(static_cast<float>(LV.Y) * -0.012f, -7.f, 7.f)));
    Body.Move(0, FVector(0.f, 0.f, -31.f * Down + (V > 200.f ? 5.f * FMath::Abs(FMath::Sin(Clock * 9.5f)) : 0.6f * Breath) - 5.f * Flinch));
    // that's not wool, and it's all breathing
    const float Swell = 1.f + (0.035f + (Running > 0.f ? 0.025f : 0.f)) * Breath * Alive - 0.10f * Down;
    Body.Scale(0, Swell);
    Body.Scale(Front, 1.f + (Swell - 1.f) * 0.8f);
    Body.Scale(Back, 1.f + (FMath::Sin(Clock * Rate + Seed - 0.5f) * 0.03f) * Alive - 0.10f * Down);
    Body.Turn(Front, FarmerTurn(FVector::ZAxisVector, 0.35f * Turn));
    Body.Turn(Back, FarmerTurn(FVector::ZAxisVector, -0.35f * Turn));
    const AMyFPSPawn* Player = FarmerPrey(this);
    float Listen = 0.f;
    if (Player && Running <= 0.f && !bDown)
    {
        // it hasn't any eyes. It turns an ear
        const FVector To = W.InverseTransformPosition(Player->GetPawnViewLocation());
        if (To.Size2D() < 700.) Listen = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(-To.X), static_cast<float>(To.Y))), -50.f, 50.f);
        if (To.Size2D() < 420.) Graze = FMath::FInterpTo(Graze, 0.f, Dt, 4.f);
    }
    Body.Turn(Neck, FarmerTurn(FVector::ZAxisVector, 0.5f * Listen + 5.f * Alive * FarmerDrift(Clock * 0.7f, Seed)) * FarmerTurn(FVector::XAxisVector, -44.f * Graze + (Running > 0.f ? 12.f : 0.f) + 10.f * Flinch));
    Body.Turn(Head, FarmerTurn(FVector::ZAxisVector, 0.5f * Listen) * FarmerTurn(FVector::XAxisVector, -20.f * Graze + 6.f * Alive * FarmerDrift(Clock * 1.1f, Seed + 2.f) + 3.f * Graze * FMath::Sin(Clock * 6.f)));
    Body.Solve();
    if (Down < 0.4f)
    {
        PlaceLegs(W);
        Body.Solve();
    }
    Body.Apply();
}

// ------------------------------------------------------------------ the orchard

namespace AHFarmersLocal
{
    constexpr float HeartHealth = 17.f, HeartWorth = 32.f;
    const float HeartSizes[20] = { 17.f, 16.f, 14.f, 14.f, 13.f, 13.f, 13.f, 13.f, 12.f, 12.f, 12.f, 12.f, 12.f, 12.f, 11.f, 11.f, 10.f, 10.f, 10.f, 10.f };
}

AAHOrchard::AAHOrchard()
{
    if (HumanBody) HumanBody->ProfileName = TEXT("None");
    GetCapsuleComponent()->InitCapsuleSize(72.f, 190.f);
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->GravityScale = 0.f;
        Move->DefaultLandMovementMode = MOVE_None;
    }
    Tree = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Tree"));
    Tree->SetupAttachment(GetCapsuleComponent());
    Tree->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Tree->SetUsingAbsoluteLocation(true);
    Tree->SetUsingAbsoluteRotation(true);
    Tree->SetUsingAbsoluteScale(true);
    Tree->SetBoundsScale(1.6f);
    for (int32 i = 0; i < 24; ++i)
    {
        USphereComponent* S = CreateDefaultSubobject<USphereComponent>(*FString::Printf(TEXT("Hit_%d"), i));
        S->SetupAttachment(GetCapsuleComponent());
        S->SetUsingAbsoluteLocation(true);
        S->InitSphereRadius(i < 20 ? 24.f : i == 20 ? 62.f : 85.f);
        S->SetCollisionObjectType(ECC_Pawn);
        S->SetCollisionResponseToAllChannels(ECR_Ignore);
        S->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        S->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
        S->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        S->SetCanEverAffectNavigation(false);
        Hits.Add(S);
    }
    for (int32 i = 0; i < 5; ++i)
    {
        UStaticMeshComponent* R = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Root_%d"), i));
        R->SetupAttachment(GetCapsuleComponent());
        R->SetUsingAbsoluteLocation(true);
        R->SetUsingAbsoluteRotation(true);
        R->SetUsingAbsoluteScale(true);
        R->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        R->SetVisibility(false);
        Roots.Add(R);
    }
    MaxHealth = 100000.f;
    DetectionRadius = DarkSightRange = CloseSenseRadius = 0.f;
    bPlayFootsteps = false;
    bHasVoice = false;
    bGrabbable = false;
    MoveSpeed = 0.f;
}

void AAHOrchard::BeginPlay()
{
    Super::BeginPlay();
    GetCapsuleComponent()->SetHiddenInGame(true);
    SetTestMode(false, true);
    if (UCharacterMovementComponent* Move = GetCharacterMovement()) Move->DisableMovement();
    Seed = FMath::FRandRange(0.f, 40.f);
    Health = TreeHealth;
    bReady = Body.Load(Tree, TEXT("/Game/AnomalyHunter/Characters/Farm/SKM_AH_F_Orchard.SKM_AH_F_Orchard"));
    if (!bReady)
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: no SKM_AH_F_Orchard, so there's no tree (Tools/farm_people_ue59.py)"), *GetName());
        Destroy();
        return;
    }
    Trunk = Body.I(TEXT("trunk"));
    Face = Body.I(TEXT("face"));
    for (int32 b = 0; b < 10; ++b)
    {
        for (int32 k = 0; k < 3; ++k) Bough[b][k] = Body.I(FString::Printf(TEXT("%s%d_%d"), b < 5 ? TEXT("l") : TEXT("r"), b % 5 + 1, k + 1));
        if (Bough[b][0] == INDEX_NONE || Bough[b][1] == INDEX_NONE || Bough[b][2] == INDEX_NONE)
        {
            Destroy();
            return;
        }
    }
    for (int32 i = 0; i < 20; ++i) HeartBone[i] = Body.I(FString::Printf(TEXT("h%02d"), i));
    for (const TCHAR* Name : { TEXT("SM_AH_F_X_Root"), TEXT("SM_AH_F_Root_0") })
    {
        const FString Package = FString(TEXT("/Game/AnomalyHunter/Farm/Meshes/")) + Name;
        if (!FPackageName::DoesPackageExist(Package)) continue;
        UStaticMesh* RootMesh = LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + Name));
        for (UStaticMeshComponent* R : Roots) R->SetStaticMesh(RootMesh);
        break;
    }
    for (int32 i = 0; i < 20; ++i) HeartLeft[i] = HeartHealth;
    Animate(0.01f);
}

void AAHOrchard::SetMood(EAHTreeMood New, float For)
{
    Mood = New;
    MoodSince = Clock;
    MoodFor = For;
}

void AAHOrchard::Stir()
{
    if (Mood != EAHTreeMood::Asleep || !bReady)
    {
        return;
    }
    SetMood(EAHTreeMood::Stirring, 3.2f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Tree"), 2), GetActorLocation() + FVector(0.f, 0.f, 220.f), 1.f, 0.85f, 8000.f);
    AEnemy::ReportNoise(this, GetActorLocation(), 3500.f, this);
    if (AMyFPSPawn* Prey = FarmerPrey(this)) Prey->Suggest(TEXT("It felt that. The hearts are the soft part"), 5.f);
}

void AAHOrchard::Root(const FVector& Where)
{
    FRoot& One = Ups[NextUp];
    NextUp = (NextUp + 1) % 5;
    One.Age = 0.f;
    One.At = FVector(Where.X, Where.Y, FarmerFloor(this, Where + FVector(0.f, 0.f, 60.f), static_cast<float>(Where.Z)));
    One.Yaw = FMath::FRandRange(0.f, 360.f);
    One.bHit = false;
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Amb_Debris"), 2), One.At, 0.9f, 0.8f, 2600.f);
}

void AAHOrchard::TickRoots(float Dt)
{
    constexpr float Warn = 0.95f, Stay = 2.3f, Tall = 175.f;
    UAHFxComponent* Fx = AHLimbs::Fx(this);
    AMyFPSPawn* Prey = FarmerPrey(this);
    for (int32 i = 0; i < 5; ++i)
    {
        FRoot& One = Ups[i];
        if (One.Age < 0.f) continue;
        const float Was = One.Age;
        One.Age += Dt;
        if (One.Age < Warn)
        {
            // the floor lifts first
            if (Fx && FMath::FloorToInt32(Was * 9.f) != FMath::FloorToInt32(One.Age * 9.f)) Fx->Puff(One.At + FVector(FMath::FRandRange(-35.f, 35.f), FMath::FRandRange(-35.f, 35.f), 4.f), FVector(0.f, 0.f, 50.f), 8.f, 55.f, 0.9f, 0.4f, FLinearColor(0.30f, 0.26f, 0.22f));
            continue;
        }
        if (!One.bHit)
        {
            One.bHit = true;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Concrete"), 3), One.At, 1.f, 0.6f, 4000.f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Wood"), 3), One.At, 1.f, 0.55f, 4000.f);
            if (Prey && FVector::Dist2D(Prey->GetActorLocation(), One.At) < 82.)
            {
                UGameplayStatics::ApplyDamage(Prey, 17.f, nullptr, this, UDamageType::StaticClass());
                Prey->AddBodyPush((Prey->GetActorLocation() - One.At).GetSafeNormal2D() * 380.f);
                Prey->AddViewKick(6.f);
            }
        }
        const float T = One.Age - Warn, Out = FarmerEase(0.f, 0.13f, T) * (1.f - FarmerEase(Stay, Stay + 0.9f, T));
        UStaticMeshComponent* R = Roots[i];
        R->SetVisibility(Out > 0.01f);
        R->SetWorldScale3D(FVector(0.62f));
        R->SetWorldLocationAndRotation(One.At + FVector(0.f, 0.f, -Tall - 15.f + Tall * Out), FRotator(90.f + 5.f * FMath::Sin(Clock * 5.f + static_cast<float>(i)), One.Yaw, 0.f));
        if (T > Stay + 0.95f)
        {
            One.Age = -1.f;
            R->SetVisibility(false);
        }
    }
}

void AAHOrchard::Think(float Dt)
{
    AMyFPSPawn* Prey = FarmerPrey(this);
    const FVector Me = GetActorLocation();
    const float Dist = Prey ? static_cast<float>(FVector::Dist2D(Me, Prey->GetActorLocation())) : 1.e6f, T = Clock - MoodSince;
    if (Clock > NextGroan && Mood != EAHTreeMood::Finished)
    {
        NextGroan = Clock + (Mood == EAHTreeMood::Asleep ? FMath::FRandRange(9.f, 19.f) : FMath::FRandRange(4.f, 8.f));
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Tree"), 2), Me + FVector(0.f, 0.f, 220.f), Mood == EAHTreeMood::Asleep ? 0.35f : 0.9f, FMath::FRandRange(0.8f, 1.f), Mood == EAHTreeMood::Asleep ? 2600.f : 6000.f);
    }
    switch (Mood)
    {
    case EAHTreeMood::Asleep:
        Trodden = Dist < FeetRange ? Trodden + Dt : FMath::Max(0.f, Trodden - Dt);
        if (Trodden > 2.2f) Stir();
        break;
    case EAHTreeMood::Stirring:
        if (T > MoodFor)
        {
            NextRoot = Clock + 1.5f;
            SetMood(EAHTreeMood::Awake, 0.8f);
        }
        break;
    case EAHTreeMood::Awake:
        if (!Prey || Dist > RootRange * 1.7f)
        {
            // you've gone. It can wait
            Trodden += Dt;
            if (Trodden > 12.f)
            {
                Trodden = 0.f;
                SetMood(EAHTreeMood::Asleep, 0.f);
            }
            break;
        }
        Trodden = 0.f;
        if (Dist < BoughRange && T > MoodFor)
        {
            const FVector L = GetActorTransform().InverseTransformPosition(Prey->GetActorLocation());
            // its own left's at -Y
            bUse[0] = L.Y < 110.;
            bUse[1] = L.Y > -110.;
            bStruck = false;
            SetMood(EAHTreeMood::Rearing, Health < TreeHealth * 0.4f ? 0.75f : 1.05f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Amb_Creak"), 2), Me + FVector(0.f, 0.f, 300.f), 1.f, 0.55f, 5000.f);
        }
        else if (Dist < RootRange && Clock > NextRoot)
        {
            NextRoot = Clock + (Health < TreeHealth * 0.4f ? FMath::FRandRange(1.1f, 1.9f) : FMath::FRandRange(2.f, 3.3f));
            Root(Prey->GetFeetLocation() + Prey->GetPlanarVelocity() * FMath::FRandRange(0.35f, 0.85f));
        }
        break;
    case EAHTreeMood::Rearing:
        if (T > MoodFor)
        {
            SetMood(EAHTreeMood::Striking, 1.15f);
            StrikeAt = Prey ? Prey->GetActorLocation() : Me;        // it's made up its mind where
        }
        break;
    case EAHTreeMood::Striking:
        if (T > 0.2f && !bStruck)
        {
            bStruck = true;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Door_Slam"), 1), StrikeAt, 1.f, 0.5f, 6000.f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Wood"), 3), StrikeAt, 1.f, 0.6f, 5000.f);
            if (Prey && Dist < BoughRange)
            {
                // a bough's a line, from it to where you were. Off the line, and it's only leaves
                const FVector At = Prey->GetActorLocation(), Way = (StrikeAt - Me).GetSafeNormal2D();
                const float Aside = static_cast<float>(FMath::PointDistToSegment(FVector(At.X, At.Y, 0.), FVector(Me.X, Me.Y, 0.), FVector(StrikeAt.X, StrikeAt.Y, 0.) + Way * 70.));
                if (Aside < 82.f)
                {
                    Give(Prey->GetPawnViewLocation(), Way, 24.f, 620.f, true);
                    Prey->AddViewKick(8.f);
                }
                else Prey->AddViewKick(4.f);
            }
        }
        if (T > MoodFor) SetMood(EAHTreeMood::Awake, Health < TreeHealth * 0.4f ? 0.7f : 1.4f);
        break;
    case EAHTreeMood::Finished:
        break;
    }
}

float AAHOrchard::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    if (!bReady || Mood == EAHTreeMood::Finished)
    {
        return 0.f;
    }
    FVector Point = GetActorLocation(), Dir = FVector::UpVector;
    int32 Which = INDEX_NONE;
    if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
    {
        const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(DamageEvent);
        Point = P.HitInfo.ImpactPoint;
        Dir = -FVector(P.ShotDirection).GetSafeNormal();
        for (int32 i = 0; i < Hits.Num(); ++i) if (P.HitInfo.GetComponent() == Hits[i]) Which = i;
    }
    UAHFxComponent* Fx = AHLimbs::Fx(this);
    Stir();
    LastHitTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    float Real = DamageAmount * (Which == 20 ? 0.9f : 0.3f);
    if (Which >= 0 && Which < 20 && HeartLeft[Which] > 0.f)
    {
        HeartLeft[Which] -= DamageAmount;
        Real = 0.3f * DamageAmount;
        if (HeartLeft[Which] <= 0.f)
        {
            --Hearts;
            Real = HeartWorth;
            Flinch = 1.f;
            Hits[Which]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            if (Fx) Fx->Blood(Hits[Which]->GetComponentLocation(), FVector(0.f, 0.f, 60.f), 34, 1.f);
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Point, 1.f, 4500.f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Tree"), 2), GetActorLocation() + FVector(0.f, 0.f, 220.f), 1.f, 1.25f, 8000.f);
        }
    }
    if (Fx) Fx->Blood(Point, Dir * 110.f + FVector(0.f, 0.f, 30.f), 7, 0.7f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Point, 0.7f, 2400.f);
    Flinch = FMath::Max(Flinch, 0.25f);
    Health -= Real;
    if (Health <= 0.f)
    {
        SetMood(EAHTreeMood::Finished, 0.f);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Tree"), 2), GetActorLocation() + FVector(0.f, 0.f, 220.f), 1.f, 0.55f, 12000.f);
        const FVector Way = GetActorForwardVector();
        for (int32 i = 0; i < 5; ++i)
        {
            const FVector At = GetActorLocation() + Way.RotateAngleAxis(-50.f + 25.f * static_cast<float>(i), FVector::UpVector) * 620.f;
            AAHPickup::Drop(GetWorld(), i % 2 ? EAHPickupType::Magazine : EAHPickupType::Organ, FVector(At.X, At.Y, FarmerFloor(this, At, static_cast<float>(At.Z))));
        }
        if (AMyFPSPawn* Prey = FarmerPrey(this)) Prey->Suggest(TEXT("It lets go of everything it was holding"), 5.f);
    }
    return Real;
}

void AAHOrchard::Animate(float Dt)
{
    const FVector Me = GetActorLocation();
    const FQuat Faces = FRotator(0.f, static_cast<float>(GetActorRotation().Yaw) - 90.f, 0.f).Quaternion();
    const FTransform W(Faces, FVector(Me.X, Me.Y, Me.Z - 190.f), FVector(Big));
    Tree->SetWorldTransform(W);
    const float T = Clock - MoodSince;
    const bool bUp = Mood != EAHTreeMood::Asleep && Mood != EAHTreeMood::Finished;
    Flinch = FMath::FInterpTo(Flinch, 0.f, Dt, 1.8f);
    const float Fall = Mood == EAHTreeMood::Finished ? FarmerEase(0.f, 3.5f, T) : 0.f;
    const float Alive = Mood == EAHTreeMood::Asleep ? 0.35f : (1.f - Fall);
    for (int32 s = 0; s < 2; ++s)
    {
        const bool bThis = bUse[s];
        Lift[s] = FMath::FInterpTo(Lift[s], bThis && Mood == EAHTreeMood::Rearing ? 1.f : Mood == EAHTreeMood::Stirring ? 0.45f * FMath::Sin(PI * T / MoodFor) : 0.f, Dt, Mood == EAHTreeMood::Striking ? 16.f : 3.2f);
        Reach[s] = FMath::FInterpTo(Reach[s], bThis && Mood == EAHTreeMood::Striking && T < 0.55f ? 1.f : 0.f, Dt, Mood == EAHTreeMood::Striking && T < 0.55f ? 15.f : 2.4f);
    }
    const AMyFPSPawn* Prey = FarmerPrey(this);
    const FVector Eye = Prey ? W.InverseTransformPosition(Prey->GetActorLocation()) : FVector(0.f, 500.f, 60.f);

    Body.Begin();
    const float Creak = FarmerDrift(Clock * 0.6f, Seed);
    Body.Turn(Trunk, FarmerTurn(FVector::XAxisVector, 1.6f * Creak * Alive + 3.5f * FMath::Max(Lift[0], Lift[1]) - 9.f * FMath::Max(Reach[0], Reach[1]) - 11.f * Fall + 4.f * Flinch * FMath::Sin(Clock * 31.f))
        * FarmerTurn(FVector::YAxisVector, 1.4f * FarmerDrift(Clock * 0.5f, Seed + 3.f) * Alive));
    const float WantYaw = bUp ? FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(-Eye.X), static_cast<float>(Eye.Y))), -26.f, 26.f) : 0.f;
    FaceYaw = FMath::FInterpTo(FaceYaw, WantYaw, Dt, 1.6f);
    Body.Turn(Face, FarmerTurn(FVector::ZAxisVector, FaceYaw) * FarmerTurn(FVector::XAxisVector, (bUp ? -7.f : 5.f) - 12.f * Fall + 2.f * FarmerDrift(Clock * 0.9f, Seed + 7.f)));
    for (int32 b = 0; b < 10; ++b)
    {
        const int32 s = b / 5, Level = b % 5;
        const FVector Root0 = Body.Rest[Bough[b][0]], Out = (Body.Rest[Bough[b][2]] - Root0).GetSafeNormal(), Flat = Out.GetSafeNormal2D();
        const float Low = 1.f - 0.13f * static_cast<float>(Level), S = Seed + 3.1f * static_cast<float>(b);
        const FVector At = (FVector(Eye.X, Eye.Y, FMath::Max(30., Eye.Z) + 14.f * static_cast<float>(Level)) - Root0).GetSafeNormal();
        const FVector High = (Flat * 0.45f + FVector(0.f, -0.42f * FMath::Sign(static_cast<float>(Eye.Y)), 1.f)).GetSafeNormal();
        const FVector Limp = (Flat * 0.55f - FVector::UpVector).GetSafeNormal();
        for (int32 k = 0; k < 3; ++k)
        {
            const float Tip = static_cast<float>(k + 1);
            const FQuat Idle = FarmerTurn(FVector::YAxisVector, Alive * (0.9f + 0.7f * Tip) * FarmerDrift(Clock * (0.7f + 0.12f * Tip), S + Tip)) * FarmerTurn(FVector::ZAxisVector, Alive * (1.f + 0.9f * Tip) * FarmerDrift(Clock * (0.55f + 0.1f * Tip), S + 9.f - Tip));
            const FQuat Hurt = FarmerTurn(FVector::ZAxisVector, Flinch * 3.5f * FMath::Sin(Clock * (23.f + Tip) + S));
            const float Share = k == 0 ? 0.34f : 0.27f;
            Body.Turn(Bough[b][k], FarmerBend(Out, At, Share * Low * Reach[s]) * FarmerBend(Out, High, 0.17f * Lift[s]) * FarmerBend(Out, Limp, 0.13f * Fall) * Hurt * Idle);
        }
    }
    // hearts hang straight down whatever it's doing, and they beat
    const float Rate = Mood == EAHTreeMood::Asleep ? 0.75f : 1.9f, Beat = FMath::Pow(FMath::Max(0.f, FMath::Sin(2.f * PI * Clock * Rate)), 6.f) * (1.f - Fall);
    Body.Solve();
    for (int32 i = 0; i < 20; ++i)
    {
        const int32 h = HeartBone[i];
        if (h == INDEX_NONE) continue;
        const FQuat Hangs = FQuat::Slerp(Body.Q[Body.Up[h]], FQuat::Identity, 0.8f) * Body.Q[Body.Up[h]].Inverse();
        Body.Turn(h, FarmerTurn(FVector::XAxisVector, 5.f * FarmerDrift(Clock * 1.6f, Seed + static_cast<float>(i))) * Hangs);
        Body.Scale(h, HeartLeft[i] > 0.f ? 1.f + 0.13f * Beat - 0.35f * Fall : 0.f);
    }
    Body.Solve();
    Body.Apply();
    for (int32 i = 0; i < 20; ++i)
    {
        if (HeartBone[i] == INDEX_NONE) continue;
        Hits[i]->SetWorldLocation(W.TransformPosition(Body.P[HeartBone[i]] + Body.Q[HeartBone[i]].RotateVector(FVector(0.f, 0.f, -HeartSizes[i]))));
    }
    Hits[20]->SetWorldLocation(W.TransformPosition(Body.P[Face] + Body.Q[Face].RotateVector(FVector(0.f, 34.f, 16.f))));
    for (int32 i = 0; i < 3; ++i) Hits[21 + i]->SetWorldLocation(W.TransformPosition(FVector(0.f, 0.f, 60.f + 75.f * static_cast<float>(i))));
}

void AAHOrchard::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (DeltaTime <= 0.f || !bReady)
    {
        return;
    }
    const float Dt = FMath::Min(DeltaTime, 0.05f);
    Clock += Dt;
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    if (Player && FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) > 4200.)
    {
        return;
    }
    Think(Dt);
    TickRoots(Dt);
    Animate(Dt);
}
