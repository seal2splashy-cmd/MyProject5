// AHFaceComponent.cpp

#include "AHFaceComponent.h"
#include "AnimationRuntime.h"
#include "Engine/SkeletalMesh.h"

void UAHFaceComponent::UpdateFollowerComponent()
{
    Super::UpdateFollowerComponent();       // forgets the shapes...
    USkeletalMesh* Mesh = GetSkeletalMeshAsset();
    if (Mesh && MorphTargetCurves.Num() > 0 && MorphTargetWeights.Num() == Mesh->GetMorphTargets().Num())
    {
        // ...so they go back on
        FAnimationRuntime::AppendActiveMorphTargets(Mesh, MorphTargetCurves, ActiveMorphTargets, MorphTargetWeights);
        MarkRenderDynamicDataDirty();
    }
}

void UAHFaceComponent::Pull(FName Shape, float Weight)
{
    SetMorphTarget(Shape, Weight, false);
}
