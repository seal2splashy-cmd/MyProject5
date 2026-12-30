// AHGuts.h
// What was in there, once the wall in front of it has been cut through (UAHWoundsComponent::Slash, FAHGash::bSpilled).
//
// Loops of gut, each a chain of points with both ends still inside: they slide out by their own weight at first, more of it follows whenever the
// body moves or drags it along the floor, and it lies on whatever it lands on. Drawn as a tube with the same material as the rest of the inside
// (M_AH_CutFlesh, tissue 4).

#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "AHGuts.generated.h"

class UAHFleshPiece;
class USkeletalMeshComponent;

UCLASS()
class MYPROJECT5_API UAHGutsComponent : public UProceduralMeshComponent
{
    GENERATED_BODY()

public:
    UAHGutsComponent(const FObjectInitializer& Init);
    /** Out of this opening of that body. Along: which way the cut runs (world). */
    static UAHGutsComponent* Spill(USkeletalMeshComponent* Body, UAHFleshPiece* From, const FVector& Along, float HalfLength);
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    /** Where the lowest of it is (world), for the trail it leaves. */
    FVector GetLowest() const { return Lowest; }

private:
    struct FPoint { FVector P = FVector::ZeroVector, Was = FVector::ZeroVector; };
    struct FLoop
    {
        TArray<FPoint> Points;
        float Out = 6.f, Most = 60.f;       // how much of it is out, and how much there is (cm)
        float Thick = 1.25f, Seed = 0.f, Apart = 1.f;
    };
    TArray<FLoop> Loops;
    TWeakObjectPtr<USkeletalMeshComponent> Body;
    TWeakObjectPtr<UAHFleshPiece> Hole;
    FVector AlongLocal = FVector::ForwardVector, Lowest = FVector::ZeroVector;
    float Age = 0.f, Left = 0.f, NextDrip = 0.f, Still = 0.f;
    bool bMade = false;

    void Step(float H);
    void Draw();
};
