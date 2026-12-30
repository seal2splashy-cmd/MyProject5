// AHAmbienceComponent.cpp

#include "AHAmbienceComponent.h"
#include "AEnemy.h"
#include "MyFPSPawn.h"
#include "BodycamLensComponent.h"
#include "FacilityMissionDirector.h"
#include "RealismUtils.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/UObjectIterator.h"

namespace
{
    const FName TagStinger(TEXT("AH_Stinger"));

    struct FDistantSound
    {
        const TCHAR* Prefix;
        int32 Variants;
        float Weight;
        float Volume;
        float HeightMin;
        float HeightMax;
    };

    // What a large concrete-and-steel building does on its own
    const FDistantSound DistantSounds[] = {
        { TEXT("SW_Amb_MetalGroan"), 3, 3.f, 0.9f, 150.f, 500.f },   // steel under load, ductwork expanding
        { TEXT("SW_Amb_PipeKnock"),  3, 3.f, 0.8f, 200.f, 350.f },   // water hammer in the pipes
        { TEXT("SW_Amb_Creak"),      2, 2.f, 0.7f, 0.f,   300.f },   // the building settling
        { TEXT("SW_Amb_Thud"),       2, 1.5f, 1.f, 0.f,   200.f },   // something heavy, somewhere
        { TEXT("SW_Amb_Debris"),     2, 1.f, 0.6f, 200.f, 400.f },   // grit trickling from the ceiling
        // recorded only: there's no generated version, so without the recordings these just don't happen
        { TEXT("SW_Amb_Chain"),      8, 1.f, 0.7f, 0.f,   200.f },   // something on the end of a chain
        { TEXT("SW_Amb_Scrape"),     8, 1.f, 0.8f, 0.f,   100.f },   // metal dragged over the floor
        { TEXT("SW_Amb_Wail"),       8, 0.35f, 0.6f, 0.f, 100.f },   // somebody. Rare on purpose
    };
}

UAHAmbienceComponent::UAHAmbienceComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickInterval = 0.05f;
}

void UAHAmbienceComponent::BeginPlay()
{
    Super::BeginPlay();
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    NextEventTime = Now + FMath::FRandRange(6.f, 14.f);
    if (bEnabled)
    {
        if (USoundBase* Bed = AHRealism::GeneratedSound(TEXT("SW_Amb_Drone_Loop")))
        {
            Drone = UGameplayStatics::SpawnSound2D(this, Bed, DroneVolume, 1.f, FMath::FRandRange(0.f, 8.f),
                nullptr, false, false);
        }
    }
}

void UAHAmbienceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (Drone)
    {
        Drone->Stop();
        Drone = nullptr;
    }
    Super::EndPlay(EndPlayReason);
}

bool UAHAmbienceComponent::IsBreached()
{
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (Now >= BreachCheckTime)
    {
        BreachCheckTime = Now + 1.f;
        const AFacilityMissionDirector* Director = AFacilityMissionDirector::Get(this);
        bBreachedCached = Director && Director->IsBreached();
    }
    return bBreachedCached;
}

void UAHAmbienceComponent::HoldBreath(float Seconds)
{
    HeldFor = FMath::Max(HeldFor, Seconds);
    for (TObjectIterator<UAudioComponent> It; It; ++It)
    {
        if (It->GetWorld() != GetWorld() || !It->IsPlaying() || Held.Contains(*It)) continue;
        It->AdjustVolume(0.2f, 0.02f);
        Held.Add(*It);
    }
}

void UAHAmbienceComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (HeldFor > 0.f && (HeldFor -= DeltaTime) <= 0.f)
    {
        for (const TWeakObjectPtr<UAudioComponent>& One : Held) if (One.IsValid()) One->AdjustVolume(0.6f, 1.f);
        Held.Reset();
    }
    const AMyFPSPawn* Pawn = Cast<AMyFPSPawn>(GetOwner());
    if (!bEnabled || !Pawn)
    {
        return;
    }
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const float Fear = Pawn->IsDead() ? 0.f : Pawn->GetFear01();
    const bool bBreach = IsBreached();
    const float Tension = FMath::Clamp(Fear + (bBreach ? 0.35f : 0.f), 0.f, 1.f);

    if (Now >= NextHushCheck)
    {
        NextHushCheck = Now + 0.5f;
        // During the breach the alarms are going anyway, and there's no quiet to notice
        HushTarget = bBreach ? 0.f
            : 1.f - FMath::SmoothStep(0.5f * HushRange, HushRange, NearestThreat(Pawn->GetActorLocation()));
    }
    Hush = FMath::FInterpTo(Hush, HushTarget, DeltaTime, HushTarget > Hush ? 0.8f : 0.25f);   // stops fast, comes back slowly

    if (Drone)
    {
        const float Want = (DroneVolume + DroneFearBoost * Tension) * (1.f - 0.92f * Hush) * AHRealism::Hearing(this);
        Drone->SetVolumeMultiplier(FMath::FInterpTo(Drone->VolumeMultiplier, Want, DeltaTime, 0.6f));
        Drone->SetPitchMultiplier(1.f - 0.06f * Tension);      // the bed sinks as you get scared
    }

    const FVector Eye = Pawn->GetPawnViewLocation();
    if (Now >= NextEventTime)
    {
        if (Hush < 0.4f)
        {
            PlayDistantEvent(Eye);
        }
        const float Scale = FMath::Lerp(1.f, FearIntervalScale, Tension);
        NextEventTime = Now + FMath::FRandRange(CalmInterval.X, CalmInterval.Y) * Scale;
    }

    if (Now >= NextStingerCheck)
    {
        NextStingerCheck = Now + 0.25f;
        CheckStingers(Eye, Pawn->GetViewRotation().Vector());
    }
}

float UAHAmbienceComponent::NearestThreat(const FVector& Where) const
{
    float Best = BIG_NUMBER;
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
    {
        if (!It->IsDead() && !It->IsDormant() && !It->IsHarmless())
        {
            Best = FMath::Min(Best, static_cast<float>(FVector::Dist(It->GetActorLocation(), Where)));
        }
    }
    return Best;
}

void UAHAmbienceComponent::PlayDistantEvent(const FVector& Listener)
{
    float Total = 0.f;
    for (const FDistantSound& S : DistantSounds)
    {
        Total += S.Weight;
    }
    float Pick = FMath::FRandRange(0.f, Total);
    const FDistantSound* Chosen = &DistantSounds[0];
    for (const FDistantSound& S : DistantSounds)
    {
        Pick -= S.Weight;
        if (Pick <= 0.f)
        {
            Chosen = &S;
            break;
        }
    }
    USoundBase* Sound = AHRealism::RandomVariant(Chosen->Prefix, Chosen->Variants);
    if (!Sound)
    {
        return;
    }
    const float Angle = FMath::FRandRange(0.f, 2.f * UE_PI);
    const float Distance = FMath::FRandRange(EventDistance.X, EventDistance.Y);
    const FVector Where = Listener + FVector(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance,
        FMath::FRandRange(Chosen->HeightMin, Chosen->HeightMax) - 100.f);
    AHRealism::PlayAt(this, Sound, Where, Chosen->Volume, FMath::FRandRange(0.85f, 1.1f), 6000.f);
}

void UAHAmbienceComponent::CheckStingers(const FVector& Eye, const FVector& Forward)
{
    UWorld* W = GetWorld();
    const float Now = static_cast<float>(W->GetTimeSeconds());
    if (Now >= NextStingerRefresh)
    {
        NextStingerRefresh = Now + 5.f;
        StingerActors.Reset();
        for (TActorIterator<AActor> It(W); It; ++It)
        {
            if (*It && It->ActorHasTag(TagStinger))
            {
                StingerActors.Add(*It);
            }
        }
    }
    if (Now - LastStingTime < StingerCooldown)
    {
        return;
    }
    for (const TWeakObjectPtr<AActor>& Weak : StingerActors)
    {
        AActor* Thing = Weak.Get();
        if (!Thing || Stung.Contains(Weak))
        {
            continue;
        }
        const FVector Target = Thing->GetActorLocation() + FVector(0.f, 0.f, 40.f);
        const FVector To = Target - Eye;
        const float Dist = static_cast<float>(To.Size());
        if (Dist > StingerRange || Dist < 1.f || FVector::DotProduct(Forward, To / Dist) < 0.8f)
        {
            continue;
        }
        FCollisionQueryParams Params(SCENE_QUERY_STAT(AHStinger), false, GetOwner());
        Params.AddIgnoredActor(Thing);
        FHitResult Hit;
        if (W->LineTraceSingleByChannel(Hit, Eye, Target, ECC_Visibility, Params))
        {
            continue;   // a wall in the way
        }
        Stung.Add(Weak);
        LastStingTime = Now;
        if (USoundBase* Sting = AHRealism::RandomVariant(TEXT("SW_Stinger"), 2))
        {
            UGameplayStatics::PlaySound2D(this, Sting, 0.85f);
        }
        if (const AMyFPSPawn* Pawn = Cast<AMyFPSPawn>(GetOwner()))
        {
            if (UBodycamLensComponent* Lens = Pawn->GetBodycamLens())
            {
                Lens->ForceGlitch(0.3f, false);
            }
        }
        break;
    }
}
