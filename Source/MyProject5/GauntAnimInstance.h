#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "GauntAnimInstance.generated.h"

class UAnimSequence;
struct FGauntAnimInstanceProxy;

/** Engine-only sequence pose mixer. No AnimBP, AnimGraphRuntime, root displacement or notify gameplay. */
UCLASS(Transient, NotBlueprintable)
class MYPROJECT5_API UGauntAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

public:
    UGauntAnimInstance();

    // Game-thread request; returns the active request serial (>0 once a request has been issued).
    // The proxy snapshots it in PreUpdate and never reads or mutates this UObject on workers.
    uint64 RequestClip(UAnimSequence* Clip, bool bLoop, float Rate, float BlendSeconds, bool bRestart);

    /** Start from this pose (one parent-space transform per mesh bone) and ease into whatever clip is playing:
     *  how a ragdoll hands the body back to the animation without a pop. Game thread. */
    void StartPoseBlend(TArray<FTransform>&& LocalPose, float Seconds);

    // Game-thread check for native Evaluate completion of a specific clip request.
    // Call only after synchronous RefreshBoneTransforms(nullptr) or drained parallel work.
    bool HasEvaluatedClipRequest(const UAnimSequence* ExpectedClip, uint64 ExpectedSerial = 0) const;

protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
    friend struct FGauntAnimInstanceProxy;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> RequestedClip;

    // Keeps outgoing proxy sequence pointers alive across interrupted transitions.
    UPROPERTY(Transient)
    TArray<TObjectPtr<UAnimSequence>> RetainedClips;

    uint64 RequestRevision = 0;
    TArray<FTransform> BlendPose;
    float BlendPoseSeconds = 0.f;
    uint32 BlendPoseRevision = 0;
    float RequestedRate = 1.f;
    float RequestedBlend = 0.16f;
    bool bRequestedLoop = true;
    bool bRequestedRestart = false;
};
