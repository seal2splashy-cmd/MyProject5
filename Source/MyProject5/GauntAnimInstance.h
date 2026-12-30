#pragma once

#include "CoreMinimal.h"
#include "AHMotion.h"
#include "Animation/AnimInstance.h"
#include "GauntAnimInstance.generated.h"

class UAnimSequence;
struct FGauntAnimInstanceProxy;

/** What the clip doesn't know about: where you are, what just hit it, where the floor is. Laid over whatever's playing.
 *  Component space of the mesh: X its left, Y the way it faces, Z up. */
struct FAHFeel
{
    /** Head (and a bit of the neck and chest) turn to this. */
    FVector LookAt = FVector::ZeroVector;
    float Look = 0.f;
    /** Degrees: x leans it forward, y to its left, z twists the chest to its left. */
    FVector Lean = FVector::ZeroVector;
    /** Going sideways or backwards: the hips turn that way (degrees, to its left) and the chest stays where it was. */
    float Hips = 0.f;
    /** The blow going through it: a turn for the spine, one for the head, and one each for the arms (axis times degrees). */
    FVector Knock = FVector::ZeroVector, HeadKnock = FVector::ZeroVector, ArmKnock[2] = { FVector::ZeroVector, FVector::ZeroVector };
    /** A hand that knows where it's going. */
    FVector Hand[2] = { FVector::ZeroVector, FVector::ZeroVector };
    float HandPull[2] = { 0.f, 0.f };
    /** Fingers: this much more shut than the clip has them (0..1). For anything with something in its hand. */
    float Fist[2] = { 0.f, 0.f };
    /** Feet stay where they're put down (0 off). */
    float Plant = 0.f;
    /** Chest goes in and out (degrees). */
    float Breath = 0.f;
    /** Knees give: this much lower (cm). */
    float Sag = 0.f;
    /** Weight on the back foot, or past the front one: the hips go this far back (cm), and the feet don't. */
    float Back = 0.f;
};

/** Engine-only sequence pose mixer. No AnimBP, AnimGraphRuntime, root displacement or notify gameplay. */
UCLASS(Transient, NotBlueprintable)
class MYPROJECT5_API UGauntAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

public:
    UGauntAnimInstance();

    // Game-thread request; returns the active request serial (>0 once a request has been issued).
    // The proxy snapshots it in PreUpdate and never reads or mutates this UObject on workers.
    uint64 RequestClip(UAnimSequence* Clip, bool bLoop, float Rate, float BlendSeconds, bool bRestart, float From = 0.f);

    /** The same for either kind of thing (AHMotion.h). */
    uint64 Request(const FAHMove& Move, bool bLoop, float Rate, float BlendSeconds, bool bRestart, float From = 0.f);

    /** This one at exactly this moment of it: for anything that has to arrive when it says it will. bNew = a fresh go of it. */
    void RequestAt(const FAHMove& Move, float Seconds, float BlendSeconds, bool bNew);

    /** Moves have no fingers in them, or anything else past the wrist: that all comes from this. And how this skeleton's bones lie when it isn't doing anything. */
    void SetUnder(UAnimSequence* Idle, const class USkeleton* Skeleton);

    /** How much of what's showing is moves rather than clips (0..1), and how fast the one that's playing thinks the floor's going by, against its own average. */
    float GetMotionShare() const;
    float GetPace() const;
    /** How many times that foot's been put down since it began (0 left, 1 right), and how fast one that's down is being dragged along (cm/s). */
    int32 GetSteps(int32 Side) const;
    float GetDragging() const;

    /** What to lay over the clips. Game thread, every tick. */
    void SetFeel(const FAHFeel& Now) { Feel = Now; }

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
    FAHMove Requested;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> Under;
    /** Component space, one a bone (AHMotion::BoneName). */
    TArray<FQuat> Rests;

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
    float RequestedFrom = 0.f;
    /** Below nought: it runs by itself. */
    float RequestedAt = -1.f;
    FAHFeel Feel;
};
