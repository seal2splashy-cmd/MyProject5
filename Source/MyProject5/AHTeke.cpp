// AHTeke.cpp

#include "AHTeke.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "AHMetaHumanBodyComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"
#include "ReferenceSkeleton.h"

namespace
{
    constexpr float TekeHalf = 34.f;
    float Smooth01(float A, float B, float X)
    {
        const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f);
        return T * T * (3.f - 2.f * T);
    }
    /** The turn that takes one direction (and what's beside it) to another. */
    FQuat Turn(const FVector& From, const FVector& FromSide, const FVector& To, const FVector& ToSide)
    {
        return FRotationMatrix::MakeFromXZ(To, ToSide).ToQuat() * FRotationMatrix::MakeFromXZ(From, FromSide).ToQuat().Inverse();
    }
}

AAHTeke::AAHTeke()
{
    if (HumanBody)
    {
        HumanBody->ProfileName = TEXT("None");      // she has her own
    }
    GetCapsuleComponent()->InitCapsuleSize(30.f, TekeHalf);
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->bOrientRotationToMovement = true;
        Move->RotationRate = FRotator(0.f, 420.f, 0.f);
        Move->MaxAcceleration = 2600.f;
        Move->BrakingDecelerationWalking = 1500.f;
        Move->GroundFriction = 6.f;
        Move->MaxStepHeight = 32.f;
        Move->AirControl = 0.05f;
    }

    Body = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("TekeBody"));
    Body->SetupAttachment(GetCapsuleComponent());
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetUsingAbsoluteLocation(true);
    Body->SetUsingAbsoluteRotation(true);
    Body->SetBoundsScale(2.5f);

    MaxHealth = 130.f;
    MoveSpeed = RushSpeed;
    DetectionRadius = DarkSightRange = CloseSenseRadius = 0.f;      // blind
    HearingScale = 1.7f;
    WallMuffle = 0.6f;
    NoiseLocationError = 0.05f;
    EyeHeight = 10.f;
    AttackRange = 120.f;
    bPlayFootsteps = false;
    bHasVoice = false;
    bGrabbable = false;
    PatrolRadius = 900.f;
    WakeRadius = 0.f;
    WakeNoiseLoudness = 0.15f;
    ScreamTime = 0.f;
}

void AAHTeke::BeginPlay()
{
    Super::BeginPlay();
    GetCapsuleComponent()->SetHiddenInGame(true);
    Facing = Look = GetActorForwardVector();
    HeardAt = CreepTo = GetActorLocation();
    if (!BuildBody())
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: no SKM_AH_Teke, so she's a capsule (Tools/teke_ue59.py)"), *GetName());
        GetCapsuleComponent()->SetHiddenInGame(false);
    }
    // the first look is one long listen
    SetMood(EAHTekeMood::Listening);
    MoodFor = FMath::FRandRange(3.f, 6.f);
}

// ------------------------------------------------------------------ mind

float AAHTeke::MoodTime() const
{
    return static_cast<float>(GetWorld()->GetTimeSeconds()) - MoodSince;
}

void AAHTeke::SetMood(EAHTekeMood New)
{
    const EAHTekeMood Old = Mood;
    Mood = New;
    MoodSince = static_cast<float>(GetWorld()->GetTimeSeconds());
    StuckFor = 0.f;
    Grope = EGrope::None;
    bFlat = false;
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->bOrientRotationToMovement = New == EAHTekeMood::Creeping || New == EAHTekeMood::Rushing;
    }
    switch (New)
    {
    case EAHTekeMood::Listening:
        SwitchState(EAIState::Patrol);
        MoodFor = FMath::FRandRange(2.8f, 6.5f);
        break;
    case EAHTekeMood::Creeping:
        SwitchState(bFaint ? EAIState::Search : EAIState::Patrol);
        MoodFor = bFaint ? 9.f : FMath::FRandRange(3.5f, 7.f);
        break;
    case EAHTekeMood::Rushing:
        SwitchState(EAIState::Chase);
        MoodFor = 9.f;
        break;
    case EAHTekeMood::Feeling:
        SwitchState(EAIState::Search);
        MoodFor = FMath::FRandRange(4.f, 6.f);
        NextSwipe = 0.35f;
        Hands[0].Wait = 0.f;
        Hands[1].Wait = 0.12f;
        break;
    case EAHTekeMood::Coiled:
        // down, and in, and the breath goes in with it
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Teke_Rasp"), 4), HeadAt, 1.f, 1.35f, 2600.f);
        SwitchState(EAIState::Attack);
        break;
    case EAHTekeMood::Leaping:
        SwitchState(EAIState::Attack);
        break;
    case EAHTekeMood::Reeling:
        MoodFor = Old == EAHTekeMood::Leaping ? 0.75f : 0.45f;
        break;
    case EAHTekeMood::Broken:
        SwitchState(EAIState::Search);
        MoodFor = BrokenSeconds;
        break;
    case EAHTekeMood::Crushed:
        break;
    }
}

void AAHTeke::HearNoise(const FVector& Location, float Range, AActor* NoiseMaker)
{
    if (IsDead() || NoiseMaker == this || Mood == EAHTekeMood::Broken || Mood == EAHTekeMood::Crushed)
    {
        return;
    }
    if (bDormantNow)
    {
        Super::HearNoise(Location, Range, NoiseMaker);
        return;
    }
    const bool bDeafened = Mood == EAHTekeMood::Rushing || Mood == EAHTekeMood::Leaping;
    const float Loudness = LoudnessHere(Location, Range * (bDeafened ? RushDeafness : 1.f), NoiseMaker);
    // whatever she's after already, a new noise has to be worth turning round for
    if (Loudness < 0.f || (Loudness < Interest * 0.75f && FVector::Dist2D(Location, HeardAt) > 160.f))
    {
        return;
    }
    const FVector2D Err = FMath::RandPointInCircle(NoiseLocationError * static_cast<float>(FVector::Dist(Location, GetActorLocation())));
    HeardAt = Location + FVector(Err.X, Err.Y, 0.f);
    HeardTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    HeardLoudness = Loudness;
    Interest = FMath::Max(Interest, Loudness);
    NextTilt = 0.f;
    if (bPassive || Mood == EAHTekeMood::Coiled || Mood == EAHTekeMood::Leaping || Mood == EAHTekeMood::Reeling)
    {
        return;         // busy: she'll go when she's done
    }
    if (Mood == EAHTekeMood::Rushing)
    {
        MoodSince = HeardTime;
        return;         // she's on her way already, and now she knows better where to
    }
    if (Loudness >= SureLoudness)
    {
        Rush(HeardAt, Loudness);
    }
    else if (Mood == EAHTekeMood::Listening || (Mood == EAHTekeMood::Creeping && !bFaint))
    {
        // was that something? Turn to it, wait, and then go and see
        bFaint = true;
        CreepTo = HeardAt;
        SetMood(EAHTekeMood::Listening);
        MoodFor = FMath::FRandRange(1.1f, 2.2f);
    }
    else if (bFaint)
    {
        CreepTo = HeardAt;
    }
}

void AAHTeke::Rush(const FVector& To, float Loudness)
{
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    HeardAt = To;
    Found.Reset();
    bFaint = false;
    if (Now - LastScream > 7.f && FVector::Dist2D(To, GetActorLocation()) > 250.f)
    {
        LastScream = Now;
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Teke_Scream"), 2), HeadAt, 0.95f, FMath::FRandRange(0.95f, 1.06f), 5000.f);
    }
    SetMood(EAHTekeMood::Rushing);
}

bool AAHTeke::Touches(float Reach) const
{
    if (!PlayerPawn)
    {
        return false;
    }
    const FVector Chest = GetActorLocation() + Facing * 15.f;
    const FVector You = PlayerPawn->GetActorLocation();
    return FVector::Dist2D(Chest, You) < Reach && FMath::Abs(You.Z - Chest.Z) < 170.f && HasLineOfSightToPlayer();
}

bool AAHTeke::Hit(const FVector& At, float Damage, float Push, const TCHAR* Sound)
{
    AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn);
    if (!You)
    {
        return false;
    }
    AHRealism::PlayAt(this, AHRealism::RandomVariant(Sound, 3), At, 1.f, FMath::FRandRange(1.05f, 1.2f), 3000.f);
    const EAHMet Met = Give(At, Facing, Damage, Push);
    HeardAt = You->GetActorLocation();       // well, now she knows
    HeardTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    Interest = 1.f;
    if (Met != EAHMet::No && Met != EAHMet::Broken) return false;
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, At, 0.8f, 2200.f);
    You->AddViewKick(Damage * 0.35f);
    return true;
}

bool AAHTeke::GetUnderfoot(const FVector& Near, FVector& OutAt) const
{
    if ((Grope == EGrope::Sweep && GropeFor > 0.2f) || Grope == EGrope::Found || Grope == EGrope::Strike)
    {
        OutAt = Hands[SwipeHand].At;
        return true;
    }
    if ((bFlat || Mood == EAHTekeMood::Broken) && HeadAt.Z - FloorZ < 45.)
    {
        OutAt = FVector(HeadAt.X, HeadAt.Y, FloorZ + 8.f);
        return true;
    }
    return false;
}

void AAHTeke::Feel(float DeltaTime)
{
    AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn);
    if (!You)
    {
        Grope = EGrope::None;
        return;
    }
    const FVector Feet = You->GetFeetLocation(), Mid(Shoulders.X, Shoulders.Y, FloorZ), Side = FVector::CrossProduct(FVector::UpVector, Facing);
    GropeFor += DeltaTime;
    MoodFor = FMath::Max(MoodFor, MoodTime() + 1.5f);
    switch (Grope)
    {
    case EGrope::None:
    {
        // she stops breathing, and a hand goes out along the floor
        Grope = EGrope::Sweep;
        GropeFor = 0.f;
        SwipeHand = 1 - SwipeHand;
        NextRasp = 2.6f;
        const float Out = SwipeHand == 0 ? -1.f : 1.f, Bearing = static_cast<float>(FMath::FindDeltaAngleDegrees(Facing.Rotation().Yaw, (Feet - Mid).Rotation().Yaw));
        GropeFrom = FMath::Clamp(Bearing + Out * 64.f, -110.f, 110.f);
        GropeTo = FMath::Clamp(Bearing - Out * 34.f, -110.f, 110.f);
        GropeFar = FMath::Clamp(static_cast<float>(FVector::Dist2D(Feet, Mid)), 34.f, 82.f);
        GropeAt = Hands[SwipeHand].At;
        break;
    }
    case EGrope::Sweep:
    {
        const float A = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((GropeFor - 0.12f) / 0.75f, 0.f, 1.f));
        GropeAt = Mid + Facing.RotateAngleAxis(FMath::Lerp(GropeFrom, GropeTo, A), FVector::UpVector) * GropeFar;
        GropeAt.Z = FloorAt(GropeAt) + (GropeFor < 0.12f ? 7.f : 1.2f);
        NextScrape -= DeltaTime;
        if (NextScrape < 0.f && GropeFor > 0.12f)
        {
            NextScrape = 0.17f;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Hand_Slide"), 3), Hands[SwipeHand].At, 0.7f, FMath::FRandRange(0.9f, 1.15f), 900.f);
        }
        if (GropeFor > 0.3f && FVector::Dist2D(Hands[SwipeHand].At, Feet) < 27. && FMath::Abs(Feet.Z - Hands[SwipeHand].At.Z) < 40.)
        {
            Grope = EGrope::Found;
            GropeFor = 0.f;
            FootWas = Feet;
            You->AddViewKick(1.3f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Cloth_Grab"), 2), Feet, 0.6f, 1.3f, 700.f);
            if (!bToldHand)
            {
                bToldHand = true;
                You->Suggest(TEXT("That was your boot. Move. Or stamp on it"), 3.f);
            }
        }
        else if (GropeFor > 0.95f)
        {
            Grope = EGrope::None;
            NextSwipe = MoodTime() + FMath::FRandRange(0.25f, 0.7f);
        }
        break;
    }
    case EGrope::Found:
        GropeAt = FootWas + FVector(0.f, 0.f, 2.f);
        if (GropeFor > 0.16f)
        {
            Grope = EGrope::Strike;
            GropeFor = 0.f;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Teke_Attack"), 3), HeadAt, 1.f, FMath::FRandRange(1.05f, 1.2f), 3000.f);
        }
        break;
    case EGrope::Strike:
    {
        const float Out = SwipeHand == 0 ? 1.f : -1.f, Down = FMath::Clamp((GropeFor - 0.26f) / 0.14f, 0.f, 1.f);
        const FVector Over = Mid + Facing * 16.f + Side * Out * 24.f + FVector(0.f, 0.f, 62.f);
        StrikeAt = FMath::Lerp(Over, FootWas + FVector(0.f, 0.f, 6.f), Down * Down);
        if (GropeFor > 0.41f)
        {
            Hands[1 - SwipeHand].At = FootWas + FVector(0.f, 0.f, 3.f);
            Tap(1 - SwipeHand, 1.f);
            const bool bStill = FVector::Dist2D(Feet, FootWas) < 36.;
            Grope = EGrope::None;
            NextSwipe = MoodTime() + 1.f;
            if (bStill)
            {
                if (Hit(Feet + FVector(0.f, 0.f, 18.f), SwipeDamage * 1.35f, 60.f, TEXT("SW_Enemy_Attack"))) You->Trip(0.9f);
                MoodFor = MoodTime() + 3.f;
            }
            else
            {
                // all of her was on that hand
                HeardAt = FootWas;
                SetMood(EAHTekeMood::Reeling);
                MoodFor = 0.95f;
            }
        }
        break;
    }
    }
}

void AAHTeke::Think(float DeltaTime)
{
    const float T = MoodTime();
    const FVector Me = GetActorLocation();
    UCharacterMovementComponent* Move = GetCharacterMovement();
    Interest = FMath::Max(0.f, Interest - DeltaTime * 0.10f);
    auto Brake = [&]() { MoveTowards(Me, DeltaTime, 1.e6f, 0.f); };
    auto FaceTo = [&](const FVector& Where, float Rate)
    {
        const FVector To = (Where - Me).GetSafeNormal2D();
        if (!To.IsNearlyZero())
        {
            SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), FRotator(0.f, To.Rotation().Yaw, 0.f), DeltaTime, Rate));
        }
    };

    switch (Mood)
    {
    case EAHTekeMood::Listening:
        Brake();
        if (bFaint)
        {
            FaceTo(HeardAt, 70.f);
        }
        if (T > MoodFor)
        {
            if (!bFaint)
            {
                CreepTo = RandomReachablePoint(SpawnLocation, PatrolRadius);
            }
            SetMood(EAHTekeMood::Creeping);
        }
        break;

    case EAHTekeMood::Creeping:
        MoveSpeed = CreepSpeed * (bFaint ? 1.35f : 1.f);
        MoveTowards(CreepTo, DeltaTime, -600.f, 1.f);
        if (Touches(62.f))
        {
            SetMood(EAHTekeMood::Coiled);       // she's crawled into you
        }
        else if (T > MoodFor || FVector::Dist2D(Me, CreepTo) < 60.f)
        {
            const bool bWasFaint = bFaint;
            bFaint = false;
            SetMood(bWasFaint ? EAHTekeMood::Feeling : EAHTekeMood::Listening);
        }
        break;

    case EAHTekeMood::Rushing:
    {
        MoveSpeed = RushSpeed;
        MoveTowards(HeardAt, DeltaTime, -600.f, 1.f);
        StuckFor = GetVelocity().Size2D() < 60.f ? StuckFor + DeltaTime : 0.f;
        const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
        // She jumps at the noise, not at you: you only get hit if you're still there
        const float Left = static_cast<float>(FVector::Dist2D(Me, HeardAt));
        const bool bFresh = Now - HeardTime < 1.6f && PlayerPawn && FVector::Dist2D(HeardAt, PlayerPawn->GetActorLocation()) < 170.f;
        const float Ahead = static_cast<float>(FVector::DotProduct(Facing, (HeardAt - Me).GetSafeNormal2D()));
        if (Touches(80.f) || (bFresh && Left < LeapRange && Left > 90.f && Ahead > 0.82f && HasLineOfSightToPlayer()))
        {
            SetMood(EAHTekeMood::Coiled);
        }
        else if (Left < 75.f || StuckFor > 0.7f || T > MoodFor)
        {
            SetMood(EAHTekeMood::Feeling);
        }
        break;
    }

    case EAHTekeMood::Coiled:
        Brake();
        FaceTo(HeardAt, 420.f);
        if (T > 0.5f && Move)
        {
            const FVector Aim = Touches(110.f) ? PlayerPawn->GetActorLocation() : HeardAt;
            const FVector To = Aim - Me;
            const float Far = FMath::Clamp(static_cast<float>(To.Size2D()) + 45.f, 120.f, LeapRange + 60.f);
            const float Air = FMath::Lerp(0.34f, 0.50f, Far / (LeapRange + 60.f));
            const FVector Dir = To.IsNearlyZero() ? Facing : To.GetSafeNormal2D();
            SetMood(EAHTekeMood::Leaping);
            bLeapHit = false;
            LaunchCharacter(Dir * (Far / Air) + FVector(0.f, 0.f, 0.5f * 980.f * Air * 1.15f), true, true);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Teke_Attack"), 3), HeadAt, 1.f, FMath::FRandRange(0.95f, 1.08f), 3500.f);
        }
        break;

    case EAHTekeMood::Leaping:
        if (FVector On; !bLeapHit && PlayerPawn && (Reaches(Hands[0].At, Hands[1].At, 13.f, On) || Reaches(Shoulders, HeadAt, 17.f, On)))
        {
            bLeapHit = true;
            const bool bHurt = Hit(On, LeapDamage, 200.f, TEXT("SW_Enemy_Attack"));
            if (Move)
            {
                const float Back = bHurt ? 90.f : 230.f;
                Move->Velocity = FVector(-Facing.X * Back, -Facing.Y * Back, Move->Velocity.Z * 0.3f);
            }
            if (!bHurt)
            {
                SetMood(EAHTekeMood::Reeling);
                bFlat = true;
                MoodFor = 1.3f;
                break;
            }
        }
        if (T > 0.16f && Move && (!Move->IsFalling() || T > 1.2f))
        {
            Tap(0, 1.f);
            Tap(1, 1.f);
            ReportNoise(this, Me, 900.f, this);
            SetMood(EAHTekeMood::Reeling);
        }
        break;

    case EAHTekeMood::Reeling:
        Brake();
        if (T > MoodFor)
        {
            if (static_cast<float>(GetWorld()->GetTimeSeconds()) - HeardTime < 1.2f && FVector::Dist2D(HeardAt, Me) > 140.f)
            {
                Rush(HeardAt, HeardLoudness);       // she heard you go
            }
            else
            {
                SetMood(EAHTekeMood::Feeling);
            }
        }
        break;

    case EAHTekeMood::Feeling:
    {
        // shuffling round the spot, sweeping the floor with her hands
        MoveSpeed = 55.f;
        const FVector Round = HeardAt + FVector(FMath::Cos(T * 0.9f), FMath::Sin(T * 0.9f), 0.f) * 55.f;
        if (!Found.IsValid())
        {
            FaceTo(HeardAt + FVector(FMath::Sin(T * 2.3f), FMath::Cos(T * 1.7f), 0.f) * 140.f, 150.f);
            MoveTowards(Round, DeltaTime, -600.f, 1.f);
        }
        if (Grope != EGrope::None || (T > NextSwipe && Touches(ArmReach)))
        {
            Brake();
            if (PlayerPawn) FaceTo(PlayerPawn->GetActorLocation(), Grope == EGrope::Sweep ? 45.f : 0.f);
            Feel(DeltaTime);
            break;
        }
        // a thrown arm: that'll do. She stays with it for a while
        if (!Found.IsValid() && T > 0.3f && T < 0.6f)
        {
            for (TActorIterator<AAHTornLimb> It(GetWorld()); It; ++It)
            {
                if (FVector::Dist(It->GetGripPoint(), Me) < 170.f && It->CanBite())
                {
                    Found = *It;
                    MoodFor = 8.f;
                    NextBite = T + 0.6f;
                    break;
                }
            }
        }
        if (AAHTornLimb* Meal = Found.Get())
        {
            const FVector At = Meal->GetGripPoint() + Meal->GetAxis() * 22.f;
            FaceTo(At, 240.f);
            if (FVector::Dist2D(Me, At) > 45.f)
            {
                MoveTowards(At, DeltaTime, -600.f, 1.f);
            }
            else
            {
                Brake();
            }
            if (T > NextBite && FVector::Dist(Me, At) < 110.f)
            {
                NextBite = T + FMath::FRandRange(0.7f, 1.3f);
                AHRealism::PlayFlesh(this, FMath::RandBool() ? AHRealism::EFlesh::Tear : AHRealism::EFlesh::Hit, At, 0.6f, 1800.f);
                Meal->Bite();
                if (UPrimitiveComponent* Meat = Cast<UPrimitiveComponent>(Meal->GetMesh()))
                {
                    Meat->AddImpulse((Me - At).GetSafeNormal() * 90.f + FVector(0.f, 0.f, 70.f), NAME_None, true);
                }
                if (!Meal->CanBite())
                {
                    Found.Reset();
                    MoodFor = T + 1.f;
                }
            }
        }
        if (T > MoodFor)
        {
            Found.Reset();
            SpawnLocation = Me;     // this is where she lives now
            SetMood(EAHTekeMood::Listening);
        }
        break;
    }

    case EAHTekeMood::Broken:
        Brake();
        if (T > MoodFor)
        {
            CurrentHealth = MaxHealth;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Teke_Scream"), 2), HeadAt, 1.f, 0.9f, 5000.f);
            LastScream = static_cast<float>(GetWorld()->GetTimeSeconds());
            SetMood(EAHTekeMood::Listening);
        }
        break;

    case EAHTekeMood::Crushed:
        break;
    }

    // breath: wet, close, and it stops when she listens hard
    NextRasp -= DeltaTime;
    if (NextRasp < 0.f && Mood != EAHTekeMood::Broken && Mood != EAHTekeMood::Crushed)
    {
        const bool bAwake = Mood == EAHTekeMood::Feeling || Mood == EAHTekeMood::Rushing;
        NextRasp = bAwake ? FMath::FRandRange(1.4f, 2.8f) : FMath::FRandRange(3.5f, 8.f);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Teke_Rasp"), 4), HeadAt, bAwake ? 0.8f : 0.5f, FMath::FRandRange(0.94f, 1.08f), 1600.f);
    }
}

// ------------------------------------------------------------------ being hurt

float AAHTeke::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    FVector Dir = FVector::ZeroVector, Point = GetActorLocation();
    if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
    {
        const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(DamageEvent);
        Dir = FVector(P.ShotDirection);
        Point = P.HitInfo.ImpactPoint;
    }
    if (!Dir.IsNearlyZero())
    {
        // her whole upper body goes with it
        ShouldersVel += Dir * FMath::Clamp(DamageAmount * 7.f, 40.f, 320.f);
        const FVector Side = FVector::CrossProduct(FVector::UpVector, Facing);
        RollVel += static_cast<float>(FVector::DotProduct(Dir, Side)) * DamageAmount * 9.f;
        SwayVel += FMath::FRandRange(-6.f, 6.f) * DamageAmount;
        if (UAHFxComponent* Fx = AHLimbs::Fx(this))
        {
            Fx->Blood(Point - Dir * 2.f, -Dir * 120.f + FVector(0.f, 0.f, 40.f), 6, 0.6f);
            Fx->Blood(Point + Dir * 14.f, Dir * 300.f, FMath::Clamp(FMath::RoundToInt(DamageAmount * 0.4f), 5, 16), 0.3f);
        }
    }
    if (IsDead() || Mood == EAHTekeMood::Broken)
    {
        if (Mood == EAHTekeMood::Broken)
        {
            MoodFor = FMath::Min(MoodFor + DamageAmount * 0.03f, MoodTime() + BrokenSeconds);
        }
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Point, 0.6f, 2000.f);
        return 0.f;
    }
    const bool bPropped = Grope != EGrope::None;
    if (bFlat) DamageAmount *= 1.6f;
    const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
    if (Mood != EAHTekeMood::Broken && Mood != EAHTekeMood::Crushed && !IsDead())
    {
        if (bPropped && DamageAmount >= 5.f)
        {
            // one hand out, and all her weight on the other: it goes, and so does she
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, GetActorLocation(), 0.9f, 2000.f);
            SetMood(EAHTekeMood::Reeling);
            bFlat = true;
            MoodFor = 1.7f;
            return Applied;
        }
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Teke_Hurt"), 3), HeadAt, 0.9f, FMath::FRandRange(0.95f, 1.1f), 3000.f);
        if (DamageAmount >= 14.f && Mood != EAHTekeMood::Leaping)
        {
            SetMood(EAHTekeMood::Reeling);
        }
        if (PlayerPawn && DamageCauser && FVector::Dist2D(PlayerPawn->GetActorLocation(), GetActorLocation()) < 260.f)
        {
            HeardAt = PlayerPawn->GetActorLocation();       // that came from an arm's length away
            HeardTime = static_cast<float>(GetWorld()->GetTimeSeconds());
        }
    }
    return Applied;
}

void AAHTeke::OnDeath()
{
    if (!bDoorKill)
    {
        // not like that. She comes back
        CurrentHealth = 1.f;
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Teke_Hurt"), 3), HeadAt, 1.f, 0.8f, 3500.f);
        SetMood(EAHTekeMood::Broken);
        return;
    }
    Super::OnDeath();
    SetLifeSpan(0.f);       // she stays there, under the door
    State = EAIState::Dead;
}

void AAHTeke::Crush(const FVector& Where, const FVector& Along)
{
    if (Mood == EAHTekeMood::Crushed)
    {
        return;
    }
    PinAt = Where;
    PinAlong = Along.GetSafeNormal2D();
    bDoorKill = true;
    CurrentHealth = 0.f;
    SetMood(EAHTekeMood::Crushed);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, Where, 1.f, 4000.f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Where, 1.f, 3500.f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Teke_Death"), 1), HeadAt, 1.f, 1.f, 5000.f);
    OnDeath();
}

// ------------------------------------------------------------------ body

bool AAHTeke::BuildBody()
{
    static const TSoftObjectPtr<USkeletalMesh> Source(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Teke/SKM_AH_Teke.SKM_AH_Teke")));
    USkeletalMesh* Made = Source.LoadSynchronous();
    if (!Made)
    {
        return false;
    }
    Body->SetSkinnedAssetAndUpdate(Made);
    const FReferenceSkeleton& Ref = Made->GetRefSkeleton();
    TArray<FTransform> Whole = Ref.GetRefBonePose();
    const int32 N = Whole.Num();
    Up.SetNum(N);
    for (int32 i = 0; i < N; ++i)
    {
        Up[i] = Ref.GetParentIndex(i);
        if (Up[i] != INDEX_NONE)
        {
            Whole[i] = Whole[i] * Whole[Up[i]];
        }
        Rest.Add(Whole[i].GetTranslation());
        RestTurn.Add(Whole[i].GetRotation());
        Index.Add(Ref.GetBoneName(i), i);
    }
    for (const TCHAR* Need : { TEXT("spine_03"), TEXT("spine_05"), TEXT("head"), TEXT("jaw"), TEXT("hand_l"), TEXT("hand_r"), TEXT("tail_01"), TEXT("hair_00_01") })
    {
        if (!Index.Contains(Need))
        {
            UE_LOG(LogTemp, Error, TEXT("SKM_AH_Teke has no bone %s"), Need);
            return false;
        }
    }

    auto Add = [&](const FString& Prefix, const TCHAR* From, float Keep, float Radius, float Drag, bool bHair)
    {
        FChain C;
        C.From = Index[From];
        C.Keep = Keep;
        C.Radius = Radius;
        C.Drag = Drag;
        C.bHair = bHair;
        for (int32 i = 1; const int32* Bone = Index.Find(*FString::Printf(TEXT("%s_%02d"), *Prefix, i)); ++i)
        {
            C.Bones.Add(*Bone);
        }
        for (int32 i = 0; i < C.Bones.Num(); ++i)
        {
            const int32 a = C.Bones[FMath::Min(i, C.Bones.Num() - 2)], b = C.Bones[FMath::Min(i + 1, C.Bones.Num() - 1)];
            C.Length.Add(static_cast<float>((Rest[b] - Rest[a]).Size()));
        }
        if (C.Bones.Num() > 1)
        {
            Chains.Add(MoveTemp(C));
        }
    };
    Add(TEXT("tail"), TEXT("spine_03"), 0.30f, 2.2f, 0.03f, false);
    Add(TEXT("gutA"), TEXT("spine_03"), 0.015f, 1.5f, 0.10f, false);
    Add(TEXT("gutB"), TEXT("spine_03"), 0.015f, 1.4f, 0.10f, false);
    for (int32 i = 0; i < 14; ++i)
    {
        Add(FString::Printf(TEXT("hair_%02d"), i), TEXT("head"), 0.02f, 0.8f, 0.10f, true);
    }
    return true;
}

float AAHTeke::FloorAt(const FVector& P) const
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(TekeFloor), false, this);
    const FVector From(P.X, P.Y, GetActorLocation().Z + 25.f);
    return GetWorld()->LineTraceSingleByObjectType(Hit, From, From - FVector(0.f, 0.f, 110.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params)
        ? static_cast<float>(Hit.ImpactPoint.Z) : FloorZ;
}

void AAHTeke::StepHand(int32 k, const FVector& To, float Seconds, float Arc)
{
    FHandState& H = Hands[k];
    H.From = H.At;
    H.To = To;
    H.Phase = 0.f;
    H.Seconds = FMath::Max(Seconds, 0.05f);
    H.Arc = Arc;
    H.bDown = false;
}

void AAHTeke::Tap(int32 k, float Strength)
{
    // nails and bone on a hard floor: it's what you hear long before you see her
    const FVector At = Hands[k].At;
    USoundBase* Sound = AHRealism::RandomVariant(TEXT("SW_Teke_Tap"), 8);
    if (!Sound)
    {
        Sound = AHRealism::RandomVariant(TEXT("SW_Impact_Wood"), 3);
    }
    AHRealism::PlayAt(this, Sound, At, FMath::Lerp(0.16f, 1.f, Strength), FMath::FRandRange(0.93f, 1.08f) * (k ? 1.05f : 0.97f), FMath::Lerp(900.f, 4200.f, Strength));
}

void AAHTeke::MoveHands(float DeltaTime, const FVector& Foot, const FVector& Fwd, const FVector& Side, const FVector& Vel)
{
    const float V = static_cast<float>(Vel.Size2D());
    const float Fast = Smooth01(120.f, 480.f, V);
    const FVector Way = V > 12.f ? Vel.GetSafeNormal2D() : Fwd;
    const bool bRaised = Mood == EAHTekeMood::Listening;
    const float Stride = FMath::Clamp(V * 0.088f, 13.f, 47.f);
    const FVector Mid(Shoulders.X, Shoulders.Y, Foot.Z);

    for (int32 k = 0; k < 2; ++k)
    {
        FHandState& H = Hands[k];
        const float Out = k == 0 ? -1.f : 1.f;      // Side points right
        if (Grope != EGrope::None && Mood == EAHTekeMood::Feeling && (k == SwipeHand || Grope == EGrope::Strike))
        {
            const bool bFeels = k == SwipeHand;
            H.At = FMath::VInterpTo(H.At, bFeels ? GropeAt : StrikeAt, DeltaTime, bFeels ? 20.f : 28.f);
            H.Curl = FMath::FInterpTo(H.Curl, bFeels ? 0.f : 0.75f, DeltaTime, 12.f);
            H.Phase = 1.f;
            H.Wait = 0.2f;
            H.bDown = bFeels;
            continue;
        }
        if (Mood == EAHTekeMood::Leaping)
        {
            // both arms out in front, fingers wide
            const float Climb = Smooth01(0.f, 0.35f, MoodTime());
            const FVector Want = Shoulders + Fwd * FMath::Lerp(50.f, 40.f, Climb) + Side * Out * 25.f + FVector(0.f, 0.f, FMath::Lerp(0.f, 30.f, Climb));
            H.At = FMath::VInterpTo(H.At, Want, DeltaTime, 16.f);
            H.Curl = FMath::FInterpTo(H.Curl, 0.75f, DeltaTime, 12.f);
            H.Phase = 1.f;
            H.bDown = false;
            continue;
        }
        if (Mood == EAHTekeMood::Broken || Mood == EAHTekeMood::Crushed || bFlat)
        {
            // where they fell; near the end they start to feel for the floor again
            H.Wait -= DeltaTime;
            const float T = MoodTime();
            const bool bScrabble = Mood == EAHTekeMood::Crushed ? T < 3.4f : T > MoodFor - 3.5f;
            if (H.Phase >= 1.f && (bScrabble ? H.Wait < 0.f : FVector::Dist2D(H.At, Mid) > 66.f || !H.bDown))
            {
                const float Reach = bScrabble ? FMath::FRandRange(30.f, 56.f) : 44.f;
                FVector To = Mid + (Fwd * FMath::FRandRange(0.4f, 1.f) + Side * Out * FMath::FRandRange(0.4f, 0.9f)).GetSafeNormal() * Reach;
                To.Z = FloorAt(To);
                StepHand(k, To, bScrabble ? FMath::FRandRange(0.09f, 0.2f) : 0.35f, bScrabble ? 5.f : 1.f);
                H.Wait = FMath::FRandRange(0.03f, 0.25f) * (Mood == EAHTekeMood::Crushed ? 1.f + T : 1.f);
            }
        }
        else if (Mood == EAHTekeMood::Feeling && V < 90.f)
        {
            // patting about: short quick reaches all over the place in front
            H.Wait -= DeltaTime;
            if (H.Phase >= 1.f && H.Wait < 0.f && Grope == EGrope::None)
            {
                const float A = FMath::FRandRange(-10.f, 78.f) * Out;
                FVector To = Mid + Fwd.RotateAngleAxis(A, FVector::UpVector) * FMath::FRandRange(26.f, 62.f);
                To.Z = FloorAt(To);
                StepHand(k, To, FMath::FRandRange(0.11f, 0.24f), FMath::FRandRange(4.f, 11.f));
                H.Wait = FMath::FRandRange(0.f, 0.22f);
            }
        }
        else if (H.Phase >= 1.f)
        {
            FVector Home = Mid + Side * Out * (bRaised ? 25.f : FMath::Lerp(33.f, 27.f, Fast)) + Fwd * (bRaised ? 5.f : FMath::Lerp(12.f, 7.f, Fast));
            const FVector Off = FVector(H.At.X, H.At.Y, 0.f) - FVector(Home.X, Home.Y, 0.f);
            const float Behind = static_cast<float>(-FVector::DotProduct(Off, Way));
            const float Aside = static_cast<float>(Off.Size2D());
            const FHandState& Other = Hands[1 - k];
            const bool bFree = Other.Phase >= FMath::Lerp(1.f, 0.42f, Fast);
            if (!H.bDown || ((Behind > Stride || Aside > Stride + 16.f) && bFree) || Aside > Stride + 30.f)
            {
                const float Seconds = FMath::Lerp(FMath::Lerp(0.42f, 0.26f, Smooth01(0.f, 130.f, V)), 0.095f, Fast);
                FVector To = Home + Way * (V > 12.f ? Stride * 0.92f : 0.f) + Vel * Seconds + Side * FMath::FRandRange(-3.f, 3.f);
                To.Z = FloorAt(To);
                StepHand(k, To, Seconds, FMath::Lerp(5.5f, 13.f, Fast));
            }
        }

        if (H.Phase < 1.f)
        {
            H.Phase = FMath::Min(1.f, H.Phase + DeltaTime / H.Seconds);
            const float S = H.Phase * H.Phase * (3.f - 2.f * H.Phase);
            H.At = FMath::Lerp(H.From, H.To, S) + FVector(0.f, 0.f, H.Arc * FMath::Sin(PI * FMath::Pow(H.Phase, 0.8f)));
            H.Curl = FMath::Lerp(0.55f, 0.16f, H.Phase);
            if (H.Phase >= 1.f)
            {
                H.At = H.To;
                H.bDown = true;
                if (Mood != EAHTekeMood::Broken)
                {
                    Tap(k, Mood == EAHTekeMood::Feeling ? 0.25f : Mood == EAHTekeMood::Crushed ? 0.3f : FMath::Lerp(0.12f, 1.f, Fast));
                }
            }
        }
        else
        {
            H.Curl = FMath::FInterpTo(H.Curl, 0.28f, DeltaTime, 6.f);
        }
    }
}

void AAHTeke::Hang(FChain& C, float Dt, float Part, const TArray<FQuat>& Q, const TArray<FVector>& P)
{
    // where it starts, and which way it would lie if it were stiff
    const FQuat& Turned = Q[C.From];
    const FVector HookNow = P[C.From] + Turned.RotateVector(Rest[C.Bones[0]] - Rest[C.From]);
    const FVector Start = C.P.Num() ? FMath::Lerp(C.Hook, HookNow, Part) : HookNow;
    const int32 N = C.Bones.Num() + 1;
    if (C.P.Num() != N || FVector::DistSquared(C.P[0], Start) > FMath::Square(150.f))
    {
        C.P.SetNum(N);
        C.P[0] = Start;
        for (int32 i = 1; i < N; ++i)
        {
            C.P[i] = C.P[i - 1] + (Turned.RotateVector(Rest[C.Bones[FMath::Min(i, N - 2)]] - Rest[C.Bones[FMath::Min(i, N - 2) - 1]])).GetSafeNormal() * C.Length[i - 1];
        }
        C.Was = C.P;
        C.Hook = HookNow;
        return;
    }
    const FVector Skull = P[Index[TEXT("head")]] + Q[Index[TEXT("head")]].RotateVector(FVector(0.f, 0.4f, 162.2f) - Rest[Index[TEXT("head")]]);
    const FVector Chest = (P[Index[TEXT("spine_05")]] + P[Index[TEXT("spine_04")]]) * 0.5f;
    const FVector Fall(0.f, 0.f, -980.f * Dt * Dt);
    for (int32 i = 1; i < N; ++i)
    {
        const FVector Go = (C.P[i] - C.Was[i]) * (1.f - C.Drag);
        C.Was[i] = C.P[i];
        C.P[i] += Go.GetClampedToMaxSize(7.5f) + Fall;     // nothing whips faster than it could
    }
    C.P[0] = Start;
    for (int32 Pass = 0; Pass < 4; ++Pass)
    {
        FQuat Along = Turned;
        for (int32 i = 1; i < N; ++i)
        {
            const int32 b = FMath::Min(i, N - 2);
            const FVector Stiff = Along.RotateVector((Rest[C.Bones[b]] - Rest[C.Bones[b - 1]]).GetSafeNormal());
            FVector& Me = C.P[i];
            if (Pass == 0)
            {
                const float Hold = C.bHair && i == 1 ? 0.35f : C.Keep;
                Me = FMath::Lerp(Me, C.P[i - 1] + Stiff * C.Length[i - 1], Hold);
            }
            if (C.bHair)
            {
                const float Head = 9.9f, Trunk = 11.f;
                FVector D = Me - Skull;
                if (D.SizeSquared() < FMath::Square(Head)) Me = Skull + D.GetSafeNormal() * Head;
                D = Me - Chest;
                if (D.SizeSquared() < FMath::Square(Trunk)) Me = Chest + D.GetSafeNormal() * Trunk;
            }
            if (Me.Z < FloorZ + C.Radius)
            {
                Me.Z = FloorZ + C.Radius;
                // it drags: most of what it was doing along the floor goes
                C.Was[i].X = FMath::Lerp(C.Was[i].X, Me.X, C.bHair ? 0.25f : 0.35f);
                C.Was[i].Y = FMath::Lerp(C.Was[i].Y, Me.Y, C.bHair ? 0.25f : 0.35f);
                C.Was[i].Z = Me.Z;
            }
            const FVector Dir = (Me - C.P[i - 1]).GetSafeNormal(UE_SMALL_NUMBER, Stiff);
            Me = C.P[i - 1] + Dir * C.Length[i - 1];
            Along = FQuat::FindBetweenNormals(Stiff, Dir) * Along;
        }
    }
}

void AAHTeke::Trail()
{
    if (FVector::DistSquared2D(Waist, LastTrail) < FMath::Square(52.f) || Mood == EAHTekeMood::Leaping)
    {
        return;
    }
    const FVector Way = (Waist - LastTrail).GetSafeNormal2D();
    const bool bFirst = LastTrail.X > 1.e5f;
    LastTrail = Waist;
    static const TSoftObjectPtr<UMaterialInterface> Mark(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Hospital/Materials/MI_AH_HospDecal_FreshSmear.MI_AH_HospDecal_FreshSmear")));
    UMaterialInterface* Look_ = Mark.LoadSynchronous();
    if (!Look_ || bFirst)
    {
        return;
    }
    const FVector At(Waist.X, Waist.Y, FloorAt(Waist));
    const FRotator Lie = FRotationMatrix::MakeFromXZ(-FVector::UpVector, Way.RotateAngleAxis(FMath::FRandRange(-6.f, 6.f), FVector::UpVector)).Rotator();
    if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(this, Look_, FVector(7.f, FMath::FRandRange(12.f, 17.f), FMath::FRandRange(38.f, 50.f)), At, Lie, TrailLife))
    {
        D->SetFadeScreenSize(0.004f);
        D->SetFadeOut(TrailLife * 0.8f, TrailLife * 0.2f, false);
        // never more than this many, however long she's been at it
        if (TrailMarks.Num() < 110)
        {
            TrailMarks.Add(D);
        }
        else
        {
            if (IsValid(TrailMarks[NextMark])) TrailMarks[NextMark]->DestroyComponent();
            TrailMarks[NextMark] = D;
            NextMark = (NextMark + 1) % TrailMarks.Num();
        }
    }
}

void AAHTeke::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (Rest.Num() > 0 && DeltaTime > 0.f)
    {
        Animate(FMath::Min(DeltaTime, 0.05f));
    }
}

void AAHTeke::Animate(float Dt)
{
    Clock += Dt;
    const FVector Foot = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    const UCharacterMovementComponent* Move = GetCharacterMovement();
    const bool bAir = Move && Move->IsFalling() && Mood == EAHTekeMood::Leaping;
    const bool bLimp = Mood == EAHTekeMood::Broken || Mood == EAHTekeMood::Crushed || bFlat;
    FloorZ = bAir ? FloorAt(Foot) : FMath::FInterpTo(FloorZ, static_cast<float>(Foot.Z), Dt, bPlaced ? 18.f : 0.f);
    const FVector Vel = bLimp ? FVector::ZeroVector : FVector(GetVelocity().X, GetVelocity().Y, 0.f);
    const float V = static_cast<float>(Vel.Size());
    const float Fast = Smooth01(120.f, 480.f, V);

    Facing = FMath::VInterpNormalRotationTo(Facing, GetActorForwardVector().GetSafeNormal2D(), Dt, 520.f).GetSafeNormal2D();
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Facing);      // her right
    const float T = MoodTime();

    // ---- how high she holds herself
    float High = 27.f, Ahead = 12.f;
    switch (Mood)
    {
    case EAHTekeMood::Listening: High = 47.f + 1.2f * FMath::Sin(Clock * 1.1f); Ahead = 6.f; break;
    case EAHTekeMood::Creeping:  High = 25.f; break;
    case EAHTekeMood::Rushing:   High = 31.f; Ahead = 16.f; break;
    case EAHTekeMood::Feeling:   High = Grope == EGrope::Strike ? 31.f : Grope != EGrope::None ? 19.f : 24.f; Ahead = Grope != EGrope::None ? 20.f : 14.f; break;
    case EAHTekeMood::Coiled:    High = 19.f; Ahead = 0.f; break;
    case EAHTekeMood::Leaping:   High = 34.f + 62.f * Smooth01(0.08f, 0.40f, T); Ahead = 26.f; break;      // up you, hand over hand
    case EAHTekeMood::Reeling:   High = bFlat ? (T > MoodFor - 0.45f ? 20.f : 11.8f) : 20.f; break;
    case EAHTekeMood::Broken:    High = T > MoodFor - 1.2f ? 22.f : 12.5f; break;
    case EAHTekeMood::Crushed:   High = 11.5f; break;
    }
    // each hand as it pushes lifts that side and throws her at the other one
    const float Lift[2] = { Hands[0].Phase < 1.f ? FMath::Sin(PI * Hands[0].Phase) : 0.f, Hands[1].Phase < 1.f ? FMath::Sin(PI * Hands[1].Phase) : 0.f };
    High += Fast * 4.5f * (Lift[0] + Lift[1] - 0.6f);
    const float RollTo = bLimp ? 7.f : (Lift[1] - Lift[0]) * FMath::Lerp(5.f, 11.f, Fast);
    const float SwayTo = (Lift[0] - Lift[1]) * FMath::Lerp(4.f, 9.f, Fast);
    auto Spring = [Dt](float& X, float& Rate, float To, float K, float C) { Rate += ((To - X) * K - Rate * C) * Dt; X += Rate * Dt; };
    Spring(Roll, RollVel, RollTo, 160.f, 17.f);
    Spring(Sway, SwayVel, SwayTo, 140.f, 16.f);
    Roll = FMath::Clamp(Roll, -38.f, 38.f);

    const FVector Base(Foot.X, Foot.Y, bAir ? Foot.Z : FloorZ);
    FVector Want = Base + Facing * Ahead + FVector(0.f, 0.f, High);
    if (Mood == EAHTekeMood::Crushed)
    {
        // pinned: whatever was over the threshold stays under it
        Want = Shoulders;
        Want.Z = FloorZ + High;
    }
    if (!bPlaced)
    {
        bPlaced = true;
        Shoulders = Want;
        FloorZ = static_cast<float>(Foot.Z);
        Want.Z = FloorZ + High;
        Shoulders.Z = Want.Z;
        LastFoot = Foot;
        for (int32 k = 0; k < 2; ++k)
        {
            Hands[k].At = Hands[k].To = Hands[k].From = Shoulders + Side * (k ? 28.f : -28.f) - FVector(0.f, 0.f, High);
        }
    }
    // carried along with the capsule, then pulled into place on top of that
    const FVector Carried = Foot - LastFoot;
    LastFoot = Foot;
    if (!bLimp && Carried.SizeSquared() < 2500.f)
    {
        Shoulders += Carried;
    }
    ShouldersVel += ((Want - Shoulders) * 170.f - ShouldersVel * 21.f) * Dt;
    Shoulders += ShouldersVel * Dt;
    Shoulders.Z = FMath::Max(Shoulders.Z, FloorZ + 10.5f);

    MoveHands(Dt, Base, Facing, Side, Vel);

    // ---- the chest. "Up" is towards the head, which is mostly forwards
    float PitchTo = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp((static_cast<float>(Shoulders.Z) - FloorZ - 12.f) / 36.f, -0.1f, 0.88f)));
    if (bAir) PitchTo = FMath::Lerp(8.f, 46.f, Smooth01(0.05f, 0.35f, T));
    Pitch = FMath::FInterpTo(Pitch, PitchTo, Dt, 14.f);
    const FVector Fwd = Facing.RotateAngleAxis(Sway, FVector::UpVector);
    const float Cp = FMath::Cos(FMath::DegreesToRadians(Pitch)), Sp = FMath::Sin(FMath::DegreesToRadians(Pitch));
    const FVector AlongBack = Fwd * Cp + FVector::UpVector * Sp;
    const FVector Belly = (Fwd * Sp - FVector::UpVector * Cp).RotateAngleAxis(Roll, AlongBack);

    const int32 N = Rest.Num();
    TArray<FQuat> Q;
    TArray<FVector> P;
    TArray<bool> Done;
    Q.Init(FQuat::Identity, N);
    P.Init(FVector::ZeroVector, N);
    Done.Init(false, N);
    auto I = [this](const TCHAR* Name) { return Index[Name]; };
    auto Put = [&](int32 i, const FQuat& Rot, const FVector& At) { Q[i] = Rot; P[i] = At; Done[i] = true; };
    const int32 S3 = I(TEXT("spine_03")), S4 = I(TEXT("spine_04")), S5 = I(TEXT("spine_05")), Head = I(TEXT("head"));
    const FVector RestMid = (Rest[I(TEXT("upperarm_l"))] + Rest[I(TEXT("upperarm_r"))]) * 0.5f;
    const FQuat Chest = Turn(FVector::UpVector, FVector::RightVector, AlongBack, Belly);
    const FVector P5 = Shoulders + Chest.RotateVector(Rest[S5] - RestMid);
    Put(S5, Chest, P5);

    // ---- the rest of her back follows, a little late
    const FVector Lower = Rest[S3] - Rest[S5];
    const FVector WaistTo = P5 + Chest.RotateVector(Lower);
    if (Waist.IsZero() || FVector::DistSquared(Waist, WaistTo) > 10000.f)
    {
        Waist = WaistTo;
    }
    Waist = FMath::VInterpTo(Waist + Carried * (bLimp ? 0.f : 0.85f), WaistTo, Dt, 9.f);
    Waist.Z = FMath::Max(Waist.Z, FloorZ + 9.5f);
    Waist = P5 + (Waist - P5).GetSafeNormal(UE_SMALL_NUMBER, -AlongBack) * Lower.Size();
    const FQuat Q3 = FQuat::FindBetweenVectors(Chest.RotateVector(Lower), Waist - P5) * Chest;
    const FQuat Q4 = FQuat::Slerp(Chest, Q3, 0.5f);
    const FVector P4 = P5 + Q4.RotateVector(Rest[S4] - Rest[S5]);
    Put(S4, Q4, P4);
    Put(S3, Q3, P4 + Q3.RotateVector(Rest[S3] - Rest[S4]));

    // ---- the head: she aims an ear at things, not a face
    NextTilt -= Dt;
    FVector LookTo = Facing;
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const bool bHeard = Now - HeardTime < 4.f;
    if (NextTilt < 0.f)
    {
        NextTilt = Mood == EAHTekeMood::Listening ? FMath::FRandRange(0.5f, 2.2f) : FMath::FRandRange(0.3f, 1.2f);
        HeadTiltTo = FMath::FRandRange(12.f, 34.f) * (FMath::RandBool() ? 1.f : -1.f) * (Mood == EAHTekeMood::Rushing ? 0.3f : 1.f);
        Shiver = Mood == EAHTekeMood::Listening ? 1.f : 0.f;
    }
    if (bHeard && !bLimp)
    {
        LookTo = (HeardAt - Shoulders).GetSafeNormal2D();
    }
    else if (Mood == EAHTekeMood::Listening)
    {
        LookTo = Facing.RotateAngleAxis(48.f * FMath::Sin(Clock * 0.43f + 0.8f * FMath::Sin(Clock * 0.21f)), FVector::UpVector);
    }
    const float Limit = 72.f;
    const float Off = FMath::Clamp(FMath::FindDeltaAngleDegrees(Facing.Rotation().Yaw, LookTo.Rotation().Yaw), -Limit, Limit);
    LookTo = Facing.RotateAngleAxis(Off, FVector::UpVector);
    LookTo.Z = Mood == EAHTekeMood::Listening ? 0.10f : bAir ? 0.55f : Mood == EAHTekeMood::Coiled ? 0.30f : Mood == EAHTekeMood::Rushing ? 0.12f : -0.16f;
    if (bLimp)
    {
        LookTo = (Facing * 0.55f + Side * 0.6f - FVector::UpVector * 0.75f);
        HeadTiltTo = 30.f;
    }
    if (Mood == EAHTekeMood::Feeling && Found.IsValid())
    {
        LookTo = Facing - FVector::UpVector * (0.9f + 0.25f * FMath::Sin(Clock * 9.f));
    }
    // it moves in jerks: quick to go, dead still in between
    Look = FMath::VInterpNormalRotationTo(Look, LookTo.GetSafeNormal(), Dt, Mood == EAHTekeMood::Listening ? 150.f : 420.f);
    HeadTilt = FMath::FInterpTo(HeadTilt, HeadTiltTo, Dt, 16.f);
    Shiver = FMath::Max(0.f, Shiver - Dt * 3.f);
    const FVector Gaze = Look.RotateAngleAxis(Shiver * 5.f * FMath::Sin(Clock * 61.f), FVector::UpVector);
    const FVector GazeUp = FVector::UpVector.RotateAngleAxis(HeadTilt + Shiver * 4.f * FMath::Sin(Clock * 47.f), Gaze);
    const FQuat Skull = Turn(FVector::RightVector, FVector::UpVector, Gaze, GazeUp);
    const int32 N1 = I(TEXT("neck_01")), N2 = I(TEXT("neck_02")), JawBone = I(TEXT("jaw"));
    const FVector PN1 = P5 + Chest.RotateVector(Rest[N1] - Rest[S5]);
    const FQuat QN1 = FQuat::Slerp(Chest, Skull, 0.30f), QN2 = FQuat::Slerp(Chest, Skull, 0.68f);
    Put(N1, QN1, PN1);
    Put(N2, QN2, P[N1] + QN1.RotateVector(Rest[N2] - Rest[N1]));
    Put(Head, Skull, P[N2] + QN2.RotateVector(Rest[Head] - Rest[N2]));
    HeadAt = P[Head] + Skull.RotateVector(FVector(0.f, 6.f, 6.f));

    float JawTo = 3.f + 2.f * FMath::Sin(Clock * 1.7f);
    if (Mood == EAHTekeMood::Rushing) JawTo = 17.f + 5.f * FMath::Sin(Clock * 13.f);
    if (Mood == EAHTekeMood::Coiled || Mood == EAHTekeMood::Leaping || Now - LastScream < 1.3f) JawTo = 38.f;
    if (Mood == EAHTekeMood::Feeling) JawTo = Found.IsValid() ? 12.f + 14.f * FMath::Sin(Clock * 11.f) : 9.f + 5.f * FMath::Sin(Clock * 5.f);
    if (bLimp) JawTo = 15.f;
    Jaw = FMath::FInterpTo(Jaw, JawTo, Dt, 14.f);
    Put(JawBone, Skull * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(-Jaw)), P[Head] + Skull.RotateVector(Rest[JawBone] - Rest[Head]));

    // ---- arms, from the hands back
    for (int32 k = 0; k < 2; ++k)
    {
        const bool bL = k == 0;
        const FHandState& H = Hands[k];
        const FVector Out = Side * (bL ? -1.f : 1.f);
        const int32 Clav = I(bL ? TEXT("clavicle_l") : TEXT("clavicle_r")), A = I(bL ? TEXT("upperarm_l") : TEXT("upperarm_r")), B = I(bL ? TEXT("lowerarm_l") : TEXT("lowerarm_r")), C = I(bL ? TEXT("hand_l") : TEXT("hand_r"));
        const int32 Mid = I(bL ? TEXT("middle_01_l") : TEXT("middle_01_r")), Ix = I(bL ? TEXT("index_01_l") : TEXT("index_01_r")), Pk = I(bL ? TEXT("pinky_01_l") : TEXT("pinky_01_r"));

        // hands: up on the fingertips, wrist high, like something that isn't a hand any more
        const bool bFlat = bLimp;
        const float Tilt = bAir ? -8.f : bFlat ? 6.f : FMath::Lerp(34.f, 48.f, H.Phase < 1.f ? FMath::Sin(PI * H.Phase) : 0.f);
        const FVector Reach = (Facing * 0.86f + Out * 0.5f).GetSafeNormal();
        const FVector Fingers = Reach * FMath::Cos(FMath::DegreesToRadians(Tilt)) - FVector::UpVector * FMath::Sin(FMath::DegreesToRadians(Tilt));
        const FVector Palm = (-FVector::UpVector * FMath::Cos(FMath::DegreesToRadians(Tilt)) - Reach * FMath::Sin(FMath::DegreesToRadians(Tilt)));
        const FVector RestFingers = (Rest[Mid] - Rest[C]).GetSafeNormal();
        FVector RestPalm = FVector::CrossProduct(Rest[Ix] - Rest[Pk], RestFingers).GetSafeNormal();
        if (RestPalm.X * (bL ? -1.f : 1.f) < 0.f) RestPalm *= -1.f;     // palms face in when the arms hang
        const FQuat Hand = Turn(RestFingers, RestPalm, Fingers, Palm);
        const FVector Wrist = H.At + (bAir ? FVector::ZeroVector : -Fingers * 15.f + FVector(0.f, 0.f, bFlat ? 3.f : 2.f));

        // the shoulder goes some of the way after the hand
        const FVector Sh0 = Shoulders + Chest.RotateVector(Rest[A] - RestMid);
        const FVector PC = P5 + Chest.RotateVector(Rest[Clav] - Rest[S5]);
        const float L1 = static_cast<float>((Rest[B] - Rest[A]).Size()), L2 = static_cast<float>((Rest[C] - Rest[B]).Size());
        const FVector Slip = ((Wrist - Sh0) / (L1 + L2)).GetClampedToMaxSize(1.f) * 5.f;
        const FQuat QC = FQuat::FindBetweenVectors(Sh0 - PC, Sh0 + Slip - PC) * Chest;
        Put(Clav, QC, PC);
        const FVector Sh = PC + QC.RotateVector(Rest[A] - Rest[Clav]);

        // elbows up and out: that's the shape you see coming down the corridor
        const FVector Pole = bLimp ? Out + FVector::UpVector * 0.25f - Facing * 0.3f : FVector::UpVector * 1.f + Out * 0.75f - Facing * FMath::Lerp(0.55f, 0.35f, Fast);
        FVector To = Wrist - Sh;
        const float D = FMath::Clamp(static_cast<float>(To.Size()), FMath::Abs(L1 - L2) + 2.f, L1 + L2 - 0.6f);
        To = To.GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
        const FVector Bend = (Pole - To * FVector::DotProduct(Pole, To)).GetSafeNormal(UE_SMALL_NUMBER, Out);
        const float Cos = FMath::Clamp((L1 * L1 + D * D - L2 * L2) / (2.f * L1 * D), -1.f, 1.f);
        const FVector Elbow = Sh + To * (L1 * Cos) + Bend * (L1 * FMath::Sqrt(1.f - Cos * Cos));
        const FVector End = Sh + To * D;
        Put(A, Turn(Rest[B] - Rest[A], -FVector::RightVector, Elbow - Sh, Bend), Sh);
        Put(B, Turn(Rest[C] - Rest[B], -FVector::RightVector, End - Elbow, Bend), Elbow);
        Put(C, Hand, End);

        // fingers: spread and bent, the ends of them on the floor
        const FVector Knuckles = FVector::CrossProduct(RestFingers, RestPalm).GetSafeNormal();
        static const TCHAR* const Names[] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb") };
        for (int32 f = 0; f < 5; ++f)
        {
            FQuat Turned = Hand;
            const float Spread = f == 4 ? 0.f : (f - 1.3f) * (bAir ? 11.f : 7.5f) * (bL ? 1.f : -1.f);
            for (int32 j = 1; j <= 3; ++j)
            {
                const int32* Bone = Index.Find(*FString::Printf(TEXT("%s_%02d_%s"), Names[f], j, bL ? TEXT("l") : TEXT("r")));
                if (!Bone)
                {
                    continue;
                }
                float Curl = (f == 4 ? 9.f : j == 1 ? -16.f : 26.f) + H.Curl * (f == 4 ? 18.f : 34.f) + (f == 4 ? 0.f : 3.f * FMath::Sin(Clock * (2.1f + f * 0.37f) + k * 2.f));
                if (bLimp) Curl = f == 4 ? 6.f : 22.f;
                const FQuat Step = FQuat(Knuckles, FMath::DegreesToRadians(Curl)) * (j == 1 ? FQuat(RestPalm, FMath::DegreesToRadians(Spread)) : FQuat::Identity);
                Turned = Turned * Step;
                const int32 Parent = Up[*Bone];
                Put(*Bone, Turned, P[Parent] + Q[Parent].RotateVector(Rest[*Bone] - Rest[Parent]));
            }
        }
    }

    // ---- what hangs off her
    const int32 Steps = FMath::Clamp(FMath::RoundToInt(Dt * 90.f), 1, 5);
    for (int32 s = 1; s <= Steps; ++s)
    {
        for (FChain& Chain : Chains)
        {
            Hang(Chain, Dt / Steps, static_cast<float>(s) / Steps, Q, P);
        }
    }
    for (FChain& Chain : Chains)
    {
        if (Chain.P.Num() == 0)
        {
            continue;
        }
        // the root of it is on her now, not where she was a step ago
        const FVector Start = P[Chain.From] + Q[Chain.From].RotateVector(Rest[Chain.Bones[0]] - Rest[Chain.From]);
        const FVector Late = Start - Chain.P[0];
        Chain.Hook = Start;
        FQuat Along = Q[Chain.From];
        for (int32 i = 0; i < Chain.Bones.Num(); ++i)
        {
            const int32 a = FMath::Min(i, Chain.Bones.Num() - 2);
            const FVector RestDir = Rest[Chain.Bones[a + 1]] - Rest[Chain.Bones[a]];
            Along = FQuat::FindBetweenVectors(Along.RotateVector(RestDir), Chain.P[i + 1] - Chain.P[i]) * Along;
            Put(Chain.Bones[i], Along, Chain.P[i] + Late);
        }
    }

    // ---- and onto the mesh
    Body->SetWorldLocationAndRotation(FVector(Shoulders.X, Shoulders.Y, FloorZ), FQuat::Identity);
    const FTransform ToWorld = Body->GetComponentTransform();
    TArray<FTransform> Now3;
    Now3.SetNum(N);
    if (Body->BoneSpaceTransforms.Num() != N)
    {
        return;
    }
    for (int32 i = 0; i < N; ++i)
    {
        const int32 Parent = Up[i];
        if (!Done[i] && Parent != INDEX_NONE)
        {
            Q[i] = Q[Parent];
            P[i] = P[Parent] + Q[Parent].RotateVector(Rest[i] - Rest[Parent]);
        }
        else if (!Done[i])
        {
            P[i] = ToWorld.GetLocation();
        }
        Now3[i] = FTransform(Q[i] * RestTurn[i], P[i] - ToWorld.GetLocation());
        Body->BoneSpaceTransforms[i] = Parent == INDEX_NONE ? Now3[i] : Now3[i].GetRelativeTransform(Now3[Parent]);
    }
    Body->MarkRefreshTransformDirty();
    Body->RefreshBoneTransforms();
    if (!bLimp)
    {
        Trail();
    }
}
