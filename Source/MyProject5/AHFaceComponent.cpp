// AHFaceComponent.cpp

#include "AHFaceComponent.h"
#include "AnimationRuntime.h"
#include "Engine/SkeletalMesh.h"

void UAHFaceComponent::UpdateFollowerComponent()
{
    Super::UpdateFollowerComponent();       // forgets the shapes...
    USkeletalMesh* Mesh = GetSkeletalMeshAsset();
    if (Mesh && Shapes.Num() > 0 && MorphTargetWeights.Num() == Mesh->GetMorphTargets().Num())
    {
        // ...so they go back on
        FAnimationRuntime::AppendActiveMorphTargets(Mesh, Shapes, ActiveMorphTargets, MorphTargetWeights);
        MarkRenderDynamicDataDirty();
    }
}

void UAHFaceComponent::Pull(FName Shape, float Weight)
{
    Shapes.Add(Shape, Weight);
}
