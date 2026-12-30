// AHBadLights.h
// The hospital's dying lights. Put one in the level. Lights and lamp meshes that share a tag beginning with Bad_
// (Bad_Ward, Bad_Lamp...) fail together: mostly on, with dips, stutters and stretches of nothing.
// A mesh takes part through a material parameter called Glow.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AHBadLights.generated.h"

class ULightComponent;
class UMaterialInstanceDynamic;

/** Lights and glowing materials that go up and down as one (plain C++, not reflected: the actors keep them alive). */
struct FAHLightSet
{
    struct FOne { TWeakObjectPtr<ULightComponent> Light; float Intensity = 0.f; };
    struct FGlow { TWeakObjectPtr<UMaterialInstanceDynamic> Look; float Glow = 0.f; };
    TArray<FOne> Lights;
    TArray<FGlow> Glows;

    void Add(AActor* Actor);
    /** 1 = as it was placed in the editor. */
    void Set(float Level) const;
};

namespace AHLights
{
    /** The power's nearly gone. In a building (a level with an AAHBadLights in it) a third of the lamps are dead, a third are
     *  down to a glow, and most of what's left burns cold; one in five is still the colour it was. Always the same ones. `ah.Chill 0` = as built. */
    void Chill(UWorld* World);
}

UCLASS()
class MYPROJECT5_API AAHBadLights : public AActor
{
    GENERATED_BODY()

public:
    AAHBadLights();
    virtual void Tick(float DeltaTime) override;

    /** Off altogether, whichever of them start with this (and back on). */
    void Hold(const FString& Prefix, bool bOff);

    /** Share of the time a light is properly on. */
    UPROPERTY(EditAnywhere, Category = "Lights", meta = (ClampMin = 0, ClampMax = 1))
    float Health = 0.72f;

protected:
    virtual void BeginPlay() override;

private:
    struct FBad { FAHLightSet Set; FVector Where = FVector::ZeroVector; float Seed = 0.f; float Level = 1.f; float Sound = 0.f; bool bWasOn = true; FString Name; bool bHeld = false; };
    TArray<FBad> Bad;
    float Time = 0.f;
};
