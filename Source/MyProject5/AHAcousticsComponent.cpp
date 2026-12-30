// AHAcousticsComponent.cpp

#include "AHAcousticsComponent.h"
#include "RealismUtils.h"
#include "Engine/Engine.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/ReverbEffect.h"

namespace
{
    const FName AcousticsTag(TEXT("AH_Room"));
    constexpr int32 NumRays = 64;
    constexpr int32 RaysPerTick = 8;            // the whole room every 0.8 s
    constexpr float AcousticsPriority = 10.f;   // over any reverb volumes placed in the map
    constexpr float AirSoak = 0.0035f;          // what air itself takes per metre, mid frequencies

    TAutoConsoleVariable<int32> CVarShowRoom(TEXT("AH.ShowRoom"), 0,
        TEXT("Print the size and echo of the room the player is in."));

    TAutoConsoleVariable<float> CVarEcho(TEXT("AH.Echo"), 1.f,
        TEXT("Echo loudness, for tuning by ear (1 = as worked out)."));
    TAutoConsoleVariable<float> CVarEchoRaw(TEXT("AH.EchoRaw"), 0.f,
        TEXT("Give the reverb this decay setting as it is (0 = off). For measuring what the engine makes of it."));

    // How much of the sound each surface soaks up around 1 kHz (0-1), with a bit added for the clutter,
    // dirt and rough edges an abandoned building has and a textbook surface hasn't.
    float AbsorptionOf(AHRealism::ESurface Surface)
    {
        switch (Surface)
        {
        case AHRealism::ESurface::Metal:   return 0.10f;
        case AHRealism::ESurface::Glass:   return 0.10f;
        case AHRealism::ESurface::Wood:    return 0.18f;
        case AHRealism::ESurface::Dirt:    return 0.55f;
        case AHRealism::ESurface::Grass:   return 0.65f;
        case AHRealism::ESurface::Foliage: return 0.60f;
        case AHRealism::ESurface::Flesh:   return 0.60f;
        case AHRealism::ESurface::Tile:    return 0.06f;
        case AHRealism::ESurface::Carpet:  return 0.38f;
        case AHRealism::ESurface::Debris:  return 0.25f;
        default:                           return 0.12f;    // concrete, plaster, tile
        }
    }

    // Evenly spread over a sphere
    FVector RayDirection(int32 Index)
    {
        const float Z = 1.f - 2.f * (Index + 0.5f) / NumRays;
        const float Around = Index * 2.399963f;
        const float R = FMath::Sqrt(FMath::Max(0.f, 1.f - Z * Z));
        return FVector(R * FMath::Cos(Around), R * FMath::Sin(Around), Z);
    }
}

UAHAcousticsComponent::UAHAcousticsComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickInterval = 0.1f;
}

void UAHAcousticsComponent::BeginPlay()
{
    Super::BeginPlay();
    Rays.SetNum(NumRays);
    for (int32 i = 0; i < 3; ++i)
    {
        Effects.Add(NewObject<UReverbEffect>(this));
    }
}

void UAHAcousticsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    UGameplayStatics::DeactivateReverbEffect(this, AcousticsTag);
    Super::EndPlay(EndPlayReason);
}

void UAHAcousticsComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    const APawn* Pawn = Cast<APawn>(GetOwner());
    if (!bEnabled || !Pawn || Rays.Num() != NumRays)
    {
        return;
    }
    const FVector Head = Pawn->GetPawnViewLocation();
    // The first time look everywhere at once, after that a few rays a tick
    const int32 Count = AppliedSeconds < 0.f ? NumRays : RaysPerTick;
    for (int32 i = 0; i < Count; ++i)
    {
        Look(NextRay, Head);
        NextRay = (NextRay + 7) % NumRays;      // hop about, so half a look isn't half a room
    }
    Around(Head);
    WorkOutRoom();

    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const bool bChanged = AppliedSeconds < 0.f
        || FMath::Abs(EchoSeconds - AppliedSeconds) > 0.12f * AppliedSeconds
        || FMath::Abs(Soak - AppliedSoak) > 0.3f * AppliedSoak
        || FMath::Abs(Openness - AppliedOpenness) > 0.1f
        || CVarEcho.GetValueOnGameThread() + CVarEchoRaw.GetValueOnGameThread() != AppliedLevel;
    if (bChanged && Now >= NextApply)
    {
        NextApply = Now + 0.6f;
        ApplyEcho();
    }

    if (CVarShowRoom.GetValueOnGameThread() != 0 && GEngine)
    {
        GEngine->AddOnScreenDebugMessage(0x4148, 0.2f, FColor::Green, FString::Printf(
            TEXT("Room: %.0f m3, soaks up %.0f m2, %.0f%% open, %.1f m between bounces, echo %.2f s"),
            Volume, Soak, Openness * 100.f, MeanPath, EchoSeconds));
    }
}

void UAHAcousticsComponent::Look(int32 Index, const FVector& From)
{
    FRay& Ray = Rays[Index];
    const FVector Dir = RayDirection(Index);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(AHAcoustics), false, GetOwner());
    Params.bReturnPhysicalMaterial = true;
    FHitResult Hit;
    if (!GetWorld()->LineTraceSingleByChannel(Hit, From, From + Dir * MaxDistance, ECC_Visibility, Params))
    {
        Ray = FRay();
        Ray.Distance = MaxDistance * 0.01f;
        return;
    }
    if (Hit.GetActor() && Hit.GetActor()->IsA<APawn>())
    {
        return;     // somebody standing in the way isn't a wall: keep what was there
    }
    Ray.bOpen = false;
    Ray.Distance = FMath::Max(Hit.Distance * 0.01f, 0.1f);
    Ray.Cosine = FMath::Clamp(static_cast<float>(FMath::Abs(FVector::DotProduct(Dir, Hit.ImpactNormal))), 0.2f, 1.f);
    Ray.Absorption = AbsorptionOf(AHRealism::SurfaceFromHit(Hit));
}

void UAHAcousticsComponent::Around(const FVector& From)
{
    FCollisionQueryParams Params(SCENE_QUERY_STAT(AHAcoustics), false, GetOwner());
    const bool bFirst = AppliedSeconds < 0.f;
    for (int32 i = 0; i < (bFirst ? 16 : 4); ++i)
    {
        const float A = NextWall * UE_PI / 8.f;
        const FVector Dir(FMath::Cos(A), FMath::Sin(A), 0.f);
        FHitResult Hit;
        const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, From, From + Dir * 3000.f, ECC_Visibility, Params);
        WallAt[NextWall] = bHit ? FMath::Max(static_cast<float>(Hit.Distance) * 0.01f, 0.1f) : 30.f;
        NextWall = (NextWall + 5) % 16;
    }
    // straight across, eight ways: a corridor is long one way and narrow square to it
    float Best = 0.f;
    for (int32 i = 0; i < 8; ++i)
    {
        const float Along = WallAt[i] + WallAt[i + 8], Across = WallAt[(i + 4) % 16] + WallAt[(i + 12) % 16];
        Best = FMath::Max(Best, FMath::SmoothStep(2.6f, 6.f, Along / FMath::Max(Across, 0.5f)) * (1.f - FMath::SmoothStep(3.2f, 7.f, Across)) * FMath::SmoothStep(6.f, 12.f, Along));
    }
    Corridor = Best;
}

void UAHAcousticsComponent::WorkOutRoom()
{
    // Each ray stands for an equal slice of the view from your head. A slice that ends on a wall at
    // distance d is a cone of volume d^3/3 with a patch of wall d^2/cos(angle) at its end.
    const float Slice = 4.f * UE_PI / NumRays;
    float V = 0.f;
    float Walls = 0.f;
    float Soaked = 0.f;
    int32 Open = 0;
    float HitDistance = 0.f;
    for (const FRay& Ray : Rays)
    {
        Open += Ray.bOpen ? 1 : 0;
        HitDistance += Ray.bOpen ? 0.f : Ray.Distance;
    }
    // Open sky is a hole in the room about as far off as its walls: sound that goes out doesn't come back
    const float HoleDistance = Open < NumRays ? HitDistance / (NumRays - Open) : MaxDistance * 0.01f;
    for (const FRay& Ray : Rays)
    {
        const float Distance = Ray.bOpen ? HoleDistance : Ray.Distance;
        const float Patch = Slice * FMath::Square(Distance) / Ray.Cosine;
        V += Slice * Distance * Distance * Distance / 3.f;
        Walls += Patch;
        Soaked += Patch * Ray.Absorption;
    }
    Volume = V;
    Openness = static_cast<float>(Open) / NumRays;
    MeanAbsorption = Soaked / FMath::Max(Walls, 1.f);
    // The rays only see walls. Shelves, beds, boxes, coats and people soak up at least as much again, which is why real rooms don't ring
    Soaked += Walls * FMath::Lerp(0.12f, 0.07f, FMath::SmoothStep(150.f, 2500.f, V));
    Soak = FMath::Max(Soaked + 4.f * AirSoak * V, 1.f);
    MeanPath = 4.f * V / FMath::Max(Walls, 1.f);
    EchoSeconds = FMath::Clamp(0.161f * V / Soak, 0.15f, 6.f);      // Sabine
}

void UAHAcousticsComponent::ApplyEcho()
{
    if (Effects.Num() == 0)
    {
        return;
    }
    UReverbEffect* Echo = Effects[NextEffect];
    NextEffect = (NextEffect + 1) % Effects.Num();
    if (!Echo)
    {
        return;
    }

    constexpr float SpeedOfSound = 343.f;
    const float Walled = FMath::Square(1.f - Openness);
    const float FirstBounce = MeanPath / SpeedOfSound;
    Echo->Density = FMath::Clamp(Volume / 60.f, 0.5f, 1.f);
    Echo->Diffusion = FMath::Lerp(0.6f, 1.f, FMath::Clamp(Volume / 800.f, 0.f, 1.f));    // small hard rooms flutter
    // The engine's reverb (AudioMixerSubmixEffectReverb.cpp) takes its late level from Gain, ignores
    // LateGain, and divides ReflectionsGain by 3.16. A small hard room rings louder than a big one.
    const float Level = EchoLevel * CVarEcho.GetValueOnGameThread();
    const float Raw = CVarEchoRaw.GetValueOnGameThread();
    AppliedLevel = CVarEcho.GetValueOnGameThread() + Raw;
    Echo->Gain = FMath::Clamp(Level * Walled * 0.8f * FMath::Pow(50.f / Soak, 0.25f), 0.f, 1.f);
    Echo->GainHF = FMath::Clamp(0.95f - 2.f * MeanAbsorption, 0.3f, 0.9f);
    Echo->DecayTime = Raw > 0.f ? Raw : EchoSeconds;
    Echo->DecayHFRatio = FMath::Clamp(0.92f - 0.06f * EchoSeconds, 0.55f, 0.9f);         // air dulls long echoes
    Echo->ReflectionsGain = Level * 2.4f * Walled * FMath::Clamp(3.f / FMath::Max(MeanPath, 0.5f), 0.25f, 1.f);
    Echo->ReflectionsDelay = FMath::Clamp(0.5f * FirstBounce, 0.002f, 0.1f);
    Echo->LateDelay = FMath::Clamp(FirstBounce, 0.004f, 0.08f);

    AppliedSeconds = EchoSeconds;
    AppliedSoak = Soak;
    AppliedOpenness = Openness;
    UGameplayStatics::ActivateReverbEffect(this, Echo, AcousticsTag, AcousticsPriority,
        1.f, 0.7f);
}
