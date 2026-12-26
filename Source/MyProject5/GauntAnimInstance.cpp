#include "GauntAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"

#include <atomic>

struct FGauntAnimInstanceProxy final : public FAnimInstanceProxy
{
    explicit FGauntAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

    struct FLayer
    {
        UAnimSequence* Clip = nullptr; // Owned by the instance's RetainedClips.
        float Time = 0.f;
        float Rate = 1.f;
        float Weight = 0.f;
        float StartWeight = 0.f;
        bool bLoop = true;
    };

    TArray<FLayer> Layers;
    uint64 LastRevision = 0;
    uint64 ActiveRequestSerial = 0;
    const UAnimSequence* ActiveRequestedClip = nullptr;
    std::atomic<uint64> LastEvaluatedSerial{ 0 };
    std::atomic<const UAnimSequence*> LastEvaluatedClip{ nullptr };
    int32 Target = INDEX_NONE;
    float BlendElapsed = 0.f;
    float BlendDuration = 0.16f;

    // ragdoll -> animation hand-over (StartPoseBlend)
    TArray<FTransform> FromPose;
    float FromElapsed = 0.f;
    float FromDuration = 0.f;
    uint32 FromRevision = 0;

    virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
    {
        FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
        const UGauntAnimInstance* Gaunt = CastChecked<UGauntAnimInstance>(Instance);
        if (FromRevision != Gaunt->BlendPoseRevision)
        {
            FromRevision = Gaunt->BlendPoseRevision;
            FromPose = Gaunt->BlendPose;
            FromDuration = Gaunt->BlendPoseSeconds;
            FromElapsed = 0.f;
        }
        if (LastRevision != Gaunt->RequestRevision)
        {
            LastRevision = Gaunt->RequestRevision;
            ActiveRequestSerial = Gaunt->RequestRevision;
            ActiveRequestedClip = Gaunt->RequestedClip.Get();
            // Preserve every contributing outgoing player when a transition is interrupted.
            // InitAnim may have updated once before the first clip request. A null
            // placeholder is not an outgoing pose: Idle must start at weight 1 even at dt=0.
            Layers.RemoveAll([](const FLayer& Layer) { return !Layer.Clip || Layer.Weight <= 0.f; });
            Target = INDEX_NONE;
            for (int32 Index = 0; Index < Layers.Num(); ++Index)
            {
                Layers[Index].StartWeight = Layers[Index].Weight;
                if (!Gaunt->bRequestedRestart && Layers[Index].Clip == Gaunt->RequestedClip.Get()
                    && Layers[Index].bLoop == Gaunt->bRequestedLoop)
                {
                    Target = Index;
                }
            }
            if (Target == INDEX_NONE)
            {
                Target = Layers.AddDefaulted();
                Layers[Target].Clip = Gaunt->RequestedClip.Get();
                Layers[Target].bLoop = Gaunt->bRequestedLoop;
                if (Layers.Num() == 1)
                {
                    Layers[Target].Weight = Layers[Target].StartWeight = 1.f;
                }
            }
            BlendElapsed = 0.f;
            BlendDuration = Gaunt->RequestedBlend;
        }
        if (Layers.IsValidIndex(Target))
        {
            Layers[Target].Rate = Gaunt->RequestedRate;
        }
    }

    virtual void Update(float DeltaSeconds) override
    {
        const float Dt = FMath::IsFinite(DeltaSeconds) ? FMath::Max(0.f, DeltaSeconds) : 0.f;
        BlendElapsed += Dt;
        FromElapsed += Dt;
        const float Alpha = FMath::Clamp(BlendElapsed / BlendDuration, 0.f, 1.f);
        for (int32 Index = 0; Index < Layers.Num(); ++Index)
        {
            FLayer& Layer = Layers[Index];
            Layer.Weight = FMath::Lerp(Layer.StartWeight, Index == Target ? 1.f : 0.f, Alpha);
            if (Layer.Clip)
            {
                FAnimationRuntime::AdvanceTime(Layer.bLoop, Dt * Layer.Rate,
                    Layer.Time, Layer.Clip->GetPlayLength());
            }
        }
        if (Alpha >= 1.f && Layers.IsValidIndex(Target))
        {
            const FLayer Kept = Layers[Target];
            Layers.Reset();
            Layers.Add(Kept);
            Target = 0;
        }
    }

    static void Sample(const FLayer& Layer, FPoseContext& Pose)
    {
        Pose.ResetToRefPose();
        if (Layer.Clip)
        {
            FAnimationPoseData Data(Pose);
            // Extract no actor motion; also lock root translation even on clips not flagged for RM.
            FAnimExtractContext Context(static_cast<double>(Layer.Time), true, {}, Layer.bLoop);
            Layer.Clip->GetAnimationPose(Data, Context);
            if (Pose.Pose.GetNumBones() > 0)
            {
                const FCompactPoseBoneIndex Root(0);
                Pose.Pose[Root].SetTranslation(Pose.Pose.GetRefPose(Root).GetTranslation());
            }
        }
    }

    virtual bool Evaluate(FPoseContext& Output) override
    {
        Output.ResetToRefPose();
        float TotalWeight = 0.f;
        bool bSampledRequestedClip = false;
        for (const FLayer& Layer : Layers)
        {
            if (!Layer.Clip || Layer.Weight <= 0.f)
            {
                continue;
            }
            if (TotalWeight == 0.f)
            {
                Sample(Layer, Output);
            }
            else
            {
                FPoseContext Next(Output);
                Sample(Layer, Next);
                FAnimationPoseData MixedData(Output);
                const FAnimationPoseData NextData(Next);
                FAnimationRuntime::BlendTwoPosesTogetherInPlace(MixedData, NextData,
                    TotalWeight / (TotalWeight + Layer.Weight));
            }
            TotalWeight += Layer.Weight;
            if (Layer.Clip == ActiveRequestedClip)
            {
                bSampledRequestedClip = true;
            }
        }
        if (FromPose.Num() > 0 && FromElapsed < FromDuration)
        {
            const float Alpha = FMath::SmoothStep(0.f, 1.f, FromElapsed / FMath::Max(FromDuration, 0.01f));
            const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
            for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
            {
                const int32 MeshBone = Bones.MakeMeshPoseIndex(Bone).GetInt();
                if (FromPose.IsValidIndex(MeshBone))
                {
                    const FTransform To = Output.Pose[Bone];
                    Output.Pose[Bone].Blend(FromPose[MeshBone], To, Alpha);
                }
            }
        }
        Output.Pose.NormalizeRotations();
        if (TotalWeight > 0.f && bSampledRequestedClip
            && ActiveRequestSerial != 0 && ActiveRequestedClip != nullptr
            && Output.Pose.GetNumBones() > 0)
        {
            LastEvaluatedClip.store(ActiveRequestedClip, std::memory_order_relaxed);
            LastEvaluatedSerial.store(ActiveRequestSerial, std::memory_order_release);
        }
        return true;
    }
};

UGauntAnimInstance::UGauntAnimInstance()
{
    RootMotionMode = ERootMotionMode::IgnoreRootMotion;
}

uint64 UGauntAnimInstance::RequestClip(UAnimSequence* Clip, bool bLoop, float Rate,
    float BlendSeconds, bool bRestart)
{
    check(IsInGameThread());
    if (Clip != RequestedClip.Get() || bLoop != bRequestedLoop || bRestart)
    {
        RequestedClip = Clip;
        bRequestedLoop = bLoop;
        bRequestedRestart = bRestart;
        RequestedBlend = FMath::IsFinite(BlendSeconds) ? FMath::Clamp(BlendSeconds, 0.01f, 1.f) : 0.16f;
        ++RequestRevision;
    }
    RequestedRate = FMath::IsFinite(Rate) ? FMath::Clamp(Rate, 0.65f, 1.5f) : 1.f;
    if (Clip)
    {
        RetainedClips.AddUnique(Clip);
    }
    return RequestRevision;
}

void UGauntAnimInstance::StartPoseBlend(TArray<FTransform>&& LocalPose, float Seconds)
{
    check(IsInGameThread());
    BlendPose = MoveTemp(LocalPose);
    BlendPoseSeconds = FMath::Clamp(Seconds, 0.f, 2.f);
    ++BlendPoseRevision;
}

bool UGauntAnimInstance::HasEvaluatedClipRequest(const UAnimSequence* ExpectedClip,
    uint64 ExpectedSerial) const
{
    check(IsInGameThread());
    if (!ExpectedClip)
    {
        return false;
    }
    const uint64 TargetSerial = ExpectedSerial != 0 ? ExpectedSerial : RequestRevision;
    if (TargetSerial == 0 || TargetSerial != RequestRevision || RequestedClip.Get() != ExpectedClip)
    {
        return false;
    }
    const FGauntAnimInstanceProxy& Proxy = GetProxyOnGameThread<FGauntAnimInstanceProxy>();
    const uint64 EvaluatedSerial = Proxy.LastEvaluatedSerial.load(std::memory_order_acquire);
    const UAnimSequence* EvaluatedClip = Proxy.LastEvaluatedClip.load(std::memory_order_relaxed);
    return EvaluatedSerial == TargetSerial && EvaluatedClip == ExpectedClip;
}

FAnimInstanceProxy* UGauntAnimInstance::CreateAnimInstanceProxy()
{
    return new FGauntAnimInstanceProxy(this);
}

void UGauntAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
    delete static_cast<FGauntAnimInstanceProxy*>(InProxy);
}
