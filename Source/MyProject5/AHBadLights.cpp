// AHBadLights.cpp

#include "AHBadLights.h"
#include "RealismUtils.h"
#include "Components/LightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/Light.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    const FName ParamGlow(TEXT("Glow"));
}

static TAutoConsoleVariable<int32> CVarChill(TEXT("ah.Chill"), 1, TEXT("0 = the lamps as they were built, from the next time the level starts"));

void AHLights::Chill(UWorld* World)
{
    if (!World || CVarChill.GetValueOnGameThread() == 0 || !TActorIterator<AAHBadLights>(World))
    {
        return;
    }
    FVector Start(1.e8f);
    for (TActorIterator<APlayerStart> It(World); It; ++It) { Start = It->GetActorLocation(); break; }
    TArray<AStaticMeshActor*> Fittings;
    for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
    {
        UStaticMeshComponent* Mesh = It->GetStaticMeshComponent();
        float Glow = 0.f;
        for (int32 i = 0; Mesh && i < Mesh->GetNumMaterials(); ++i)
        {
            if (UMaterialInterface* Look = Mesh->GetMaterial(i); Look && Look->GetScalarParameterValue(ParamGlow, Glow) && Glow > 0.f) { Fittings.Add(*It); break; }
        }
    }
    TMap<FIntPoint, float> Given;               // lamps with two lights in them agree with each other
    TArray<FVector> Dead;
    int32 Count[3] = {};
    for (TActorIterator<ALight> It(World); It; ++It)
    {
        ULightComponent* Light = It->GetLightComponent();
        if (!Light || Light->Intensity <= 0.f || Light->IsA(UDirectionalLightComponent::StaticClass())) continue;
        // lamps somebody's in charge of, and anything that means something by its colour, are left alone
        bool bMine = true, bDay = false;
        for (const FName& Tag : It->Tags)
        {
            const FString T = Tag.ToString();
            if (T == TEXT("Day")) bDay = true;
            else if (T != TEXT("Always") && !T.StartsWith(TEXT("AH_")) && !T.StartsWith(TEXT("Bad_")) && !T.StartsWith(TEXT("Was_"))) bMine = false;
        }
        const FLinearColor C = Light->GetLightColor();
        if (!bMine || C.GetMax() - C.GetMin() > 0.45f * FMath::Max(C.GetMax(), 0.01f)) continue;
        const FVector P = It->GetActorLocation();
        const FIntPoint Cell(FMath::RoundToInt32(P.X / 130.), FMath::RoundToInt32(P.Y / 130.));
        const uint32 Dice = HashCombineFast(GetTypeHash(Cell.X * 7919), GetTypeHash(Cell.Y * 104729));
        const float A = static_cast<float>(Dice % 1000u) * 0.001f, B = static_cast<float>((Dice / 1000u) % 1000u) * 0.001f;
        float Level = 0.8f;
        if (const float* Known = Given.Find(Cell)) Level = *Known;
        else
        {
            const bool bFirst = FVector::Dist2D(P, Start) < 700.;
            const bool bBeside = Dead.ContainsByPredicate([&P](const FVector& Q) { return FVector::Dist2D(P, Q) < 430.; });
            Level = bDay ? 0.55f : bFirst ? 0.6f : (A < 0.52f && !bBeside) ? 0.f : A < 0.74f ? 0.24f : 0.8f;           // half of them gone: real black, with somewhere lit to get to on the far side of it
            if (Level == 0.f) Dead.Add(P);
            Given.Add(Cell, Level);
        }
        ++Count[Level == 0.f ? 0 : Level < 0.5f ? 1 : 2];
        Light->SetIntensity(Light->Intensity * Level);
        if (B > 0.2f)
        {
            Light->SetUseTemperature(false);
            Light->SetLightColor(FLinearColor(0.74f, 0.88f, 1.f));
        }
        // and whatever it's coming out of
        for (AStaticMeshActor* One : Fittings)
        {
            const FVector Q = One->GetActorLocation();
            if (FVector::DistSquared2D(P, Q) > 6400. || FMath::Abs(P.Z - Q.Z) > 260.) continue;
            UStaticMeshComponent* Mesh = One->GetStaticMeshComponent();
            for (int32 i = 0; i < Mesh->GetNumMaterials(); ++i)
            {
                UMaterialInterface* Look = Mesh->GetMaterial(i);
                float Glow = 0.f;
                if (!Look || Look->IsA(UMaterialInstanceDynamic::StaticClass()) || !Look->GetScalarParameterValue(ParamGlow, Glow) || Glow <= 0.f) continue;
                Mesh->CreateDynamicMaterialInstance(i, Look)->SetScalarParameterValue(ParamGlow, FMath::Max(Glow * FMath::Max(Level, 0.0003f), 0.0002f));
            }
        }
    }
    UE_LOG(LogTemp, Log, TEXT("[lights] %d dead, %d low, %d still going"), Count[0], Count[1], Count[2]);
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
