// AHAcousticsComponent.h
// The echo of whatever room you're standing in, worked out from the room itself. On the player pawn.
//
// Rays go out from your head in every direction, a few at a time. How far they get gives the room's
// size, and what they hit gives how much sound its surfaces soak up (tiles and steel hardly any, soil
// and grass most of it). From those two, Sabine's formula - the one real acousticians use - gives how
// long the echo hangs. So a tiled ward rings, a cupboard is dead, a hall booms, and any room built
// later sounds right without anyone placing a reverb volume in it.
//
// In the console: AH.ShowRoom 1 prints what it thinks of the room.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AHAcousticsComponent.generated.h"

class UReverbEffect;

UCLASS(ClassGroup = (Audio), meta = (BlueprintSpawnableComponent))
class MYPROJECT5_API UAHAcousticsComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UAHAcousticsComponent();

    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

    UPROPERTY(EditAnywhere, Category = "Acoustics")
    bool bEnabled = true;

    /** Overall echo level (1 = as worked out). */
    UPROPERTY(EditAnywhere, Category = "Acoustics", meta = (ClampMin = 0, ClampMax = 2))
    float EchoLevel = 1.f;

    /** How far the rays look (cm). Further than this counts as open air. */
    UPROPERTY(EditAnywhere, Category = "Acoustics")
    float MaxDistance = 4000.f;

    /** Seconds the echo hangs in this room, for anything that wants to know. */
    float GetEchoSeconds() const { return EchoSeconds; }
    /** 0 = walls all round, 1 = nothing but sky. */
    float GetOpenness() const { return Openness; }
    /** m3. */
    float GetVolume() const { return Volume; }
    /** 0 (tile) .. 1 (nothing comes back). */
    float GetAbsorption() const { return MeanAbsorption; }
    /** 1 = long and narrow, 0 = about as wide as it's long. */
    float GetCorridor() const { return Corridor; }

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    /** Along the floor, all the way round: how far it is to a wall each way. */
    void Around(const FVector& From);
    float WallAt[16] = {};
    int32 NextWall = 0;
    struct FRay
    {
        float Distance = 0.f;       // m
        float Cosine = 1.f;         // how squarely it hits
        float Absorption = 1.f;     // 0 = bounces it all back, 1 = gone
        bool bOpen = true;
    };

    void Look(int32 Index, const FVector& From);
    void WorkOutRoom();
    void ApplyEcho();

    TArray<FRay> Rays;
    int32 NextRay = 0;

    float Volume = 0.f;             // m3
    float Soak = 1.f;               // m2 of perfect absorber the room is worth
    float MeanPath = 1.f;           // m between bounces
    float MeanAbsorption = 1.f;
    float Openness = 1.f;
    float EchoSeconds = 0.3f;
    float Corridor = 0.f;

    float AppliedSeconds = -1.f;
    float AppliedSoak = -1.f;
    float AppliedOpenness = -1.f;
    float AppliedLevel = -1.f;
    float NextApply = 0.f;

    /** Used in turn, so the engine always sees a new one and fades to it. */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UReverbEffect>> Effects;
    int32 NextEffect = 0;
};
