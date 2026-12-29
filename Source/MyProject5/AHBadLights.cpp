// AHBadLights.cpp

#include "AHBadLights.h"
#include "RealismUtils.h"
#include "Components/LightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    const FName ParamGlow(TEXT("Glow"));
}

void FAHLightSet::Add(AActor* Actor)
{
    TInlineComponentArray<ULightComponent*> Found(Actor);
    for (ULightComponent* Light : Found)
    {
        Lights.Add({ Light, Light->Intensity });
    }
    TInlineComponentArray<UStaticMeshComponent*> Meshes(Actor);
    for (UStaticMeshComponent* Mesh : Meshes)
    {
        for (int32 i = 0; i < Mesh->GetNumMaterials(); ++i)
        {
            UMaterialInterface* Look = Mesh->GetMaterial(i);
            float Glow = 0.f;
            if (Look && Look->GetScalarParameterValue(ParamGlow, Glow) && Glow > 0.f)
            {
                Glows.Add({ Mesh->CreateDynamicMaterialInstance(i, Look), Glow });
            }
        }
    }
}

void FAHLightSet::Set(float Level) const
{
    for (const FOne& One : Lights)
    {
        if (ULightComponent* Light = One.Light.Get())
        {
            Light->SetIntensity(One.Intensity * Level);
        }
    }
    for (const FGlow& One : Glows)
    {
        if (UMaterialInstanceDynamic* Look = One.Look.Get())
        {
            Look->SetScalarParameterValue(ParamGlow, One.Glow * (Level > 0.f ? FMath::Max(Level, 0.004f) : 0.0003f));
        }
    }
}

AAHBadLights::AAHBadLights()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AAHBadLights::BeginPlay()
{
    Super::BeginPlay();
    TMap<FName, int32> Sets;
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        for (const FName& Tag : It->Tags)
        {
            if (!Tag.ToString().StartsWith(TEXT("Bad_")))
            {
                continue;
            }
            int32 Index = INDEX_NONE;
            if (const int32* Known = Sets.Find(Tag))
            {
                Index = *Known;
            }
            else
            {
                Index = Bad.AddDefaulted();
                Bad[Index].Seed = 37.7f * Index + 3.f;
                Bad[Index].Name = Tag.ToString();
                Sets.Add(Tag, Index);
            }
            Bad[Index].Set.Add(*It);
            Bad[Index].Where = It->GetActorLocation();
        }
    }
}

void AAHBadLights::Hold(const FString& Prefix, bool bOff)
{
    for (FBad& One : Bad)
    {
        if (One.Name.StartsWith(Prefix)) One.bHeld = bOff;
    }
}

void AAHBadLights::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Time += DeltaTime;
    for (FBad& One : Bad)
    {
        // Slow noise decides whether it's holding, fast noise what it does while it isn't. Perlin noise is mostly within +-0.5
        const float Mood = FMath::PerlinNoise1D(Time * 0.37f + One.Seed) + 0.5f;
        float Want = 0.92f + 0.08f * FMath::Sin(Time * 61.f + One.Seed);
        if (Mood > Health)
        {
            const float Fast = FMath::PerlinNoise1D(Time * 9.f + One.Seed * 2.f);
            Want = Fast > 0.12f ? 1.15f : (Fast > -0.1f ? 0.28f : 0.02f);
        }
        if (One.bHeld) Want = 0.f;
        One.Level = FMath::FInterpTo(One.Level, Want, DeltaTime, Want < One.Level ? 45.f : 22.f);
        One.Set.Set(One.Level);

        // the starter clicks as it catches
        One.Sound -= DeltaTime;
        const bool bOn = One.Level > 0.5f;
        if (bOn && !One.bWasOn && One.Sound <= 0.f)
        {
            One.Sound = 0.12f;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Torch_Click"), 4), One.Where, 0.30f, FMath::FRandRange(1.25f, 1.7f), 1400.f);
        }
        One.bWasOn = bOn;
    }
}
