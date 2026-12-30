// AHFaceComponent.h
// A head that follows a body posed by hand (UPoseableMeshComponent) and can still pull faces. The engine drops a
// follower's morphs unless the body it follows is an animated one.

#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "AHFaceComponent.generated.h"

UCLASS()
class MYPROJECT5_API UAHFaceComponent : public USkeletalMeshComponent
{
    GENERATED_BODY()

public:
    virtual void UpdateFollowerComponent() override;

    void Pull(FName Shape, float Weight);

private:
    TMap<FName, float> Shapes;
};
