// AHSelfBody.h
// Your own body, for the moments you'd see it: waking up on the table. In play there are only the arms.
//
// Nothing is animated: it's told where your eyes, hands and feet are and works the rest out (the back is one piece, arms
// and legs are two bones and an angle). The mesh is the one everybody wears (AHLimbs.h), without a head: you're in it.

#pragma once

#include "CoreMinimal.h"
#include "Components/PoseableMeshComponent.h"
#include "AHSelfBody.generated.h"

/** Everything in the component's space, cm. [0] is left, [1] is right. */
struct FAHSelfPose
{
    FVector Eyes = FVector::ZeroVector;
    FVector Up = FVector::UpVector;             // hips to neck
    FVector Front = FVector::ForwardVector;     // the way the chest faces
    float Length = 69.f;                        // hips to eyes: less when you slump
    FVector Ankle[2], Hand[2];
    FVector Knees = FVector::ForwardVector;     // which way they point
    float Flat = 0.f;                           // 1 = soles on the floor
    float FlatOf[2] = { -1.f, -1.f };           // each foot by itself, if they're not the same
    float Nod = 0.f, Look = 0.f;                // degrees up and to the right, from where the chest points
};

UCLASS()
class MYPROJECT5_API UAHSelfBodyComponent : public UPoseableMeshComponent
{
    GENERATED_BODY()

public:
    UAHSelfBodyComponent();

    /** False if the body hasn't been imported: there's just nothing to see, as before. */
    bool Wear(const FString& Profile = TEXT("Operator"));
    void Pose(const FAHSelfPose& P);

private:
    TArray<FTransform> Rest;        // component space, as modelled
};
