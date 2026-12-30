// AHDamp.h
// What a building does once nobody's looking after it. Tools/damp_ue59.py puts these in the maps.
//   AAHDrip: a place where the ceiling lets water through. A drop swells, hangs, falls, and rings go out from where it lands. Each one keeps its own time.
//   AAHCold: a box of cold air. In it you can see your breath (AMyFPSPawn::UpdateBreathing).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AHDamp.generated.h"

class UDecalComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UCLASS()
class MYPROJECT5_API AAHDrip : public AActor
{
    GENERATED_BODY()

public:
    AAHDrip();
    virtual void Tick(float DeltaTime) override;

    /** Seconds from one drop to the next. */
    UPROPERTY(EditAnywhere, Category = "Drip", meta = (ClampMin = 0.3))
    float Every = 3.f;

    /** How far the wet's spread (cm). */
    UPROPERTY(EditAnywhere, Category = "Drip", meta = (ClampMin = 5))
    float Puddle = 45.f;

    /** It lands on carpet: a dull tap, and nothing lies on top. */
    UPROPERTY(EditAnywhere, Category = "Drip")
    bool bSoft = false;

    /** Is there standing water where this foot's coming down? */
    static bool IsWet(const UWorld* World, const FVector& Foot);

protected:
    virtual void BeginPlay() override;

private:
    UDecalComponent* Mark(const TCHAR* Name, const FVector& At, bool bCeiling, float Radius, int32 Order, TObjectPtr<UMaterialInstanceDynamic>& Out);
    UStaticMeshComponent* Bead();
    void Land();

    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Drop;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Spray;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Rings;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Stain;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Above;
    TArray<FVector> SprayAt, SprayVel;
    FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
    float Wait = 1.f, Fallen = 0.f, Speed = 0.f, Look = 0.f;
    float RingAge[2] = { 99.f, 99.f };
    int32 NextRing = 0;
    bool bFalling = false, bNear = false, bReady = false;
};

UCLASS()
class MYPROJECT5_API AAHCold : public AActor
{
    GENERATED_BODY()

public:
    AAHCold();

    /** Half its size (cm). It's never turned. */
    UPROPERTY(EditAnywhere, Category = "Cold")
    FVector Half = FVector(300.f, 300.f, 200.f);

    /** 1: a freezer. 0.3: nobody's had the heating on for years. */
    UPROPERTY(EditAnywhere, Category = "Cold", meta = (ClampMin = 0, ClampMax = 1))
    float Cold = 0.5f;

    /** How cold it is there: 0 to 1, coming on over the last metre and a half. */
    static float At(const UWorld* World, const FVector& Where);

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
};
