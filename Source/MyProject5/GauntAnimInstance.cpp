#include "GauntAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/Skeleton.h"
#include "AnimationRuntime.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"

#include <atomic>

struct FGauntAnimInstanceProxy final : public FAnimInstanceProxy
{
    explicit FGauntAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

    struct FLayer
    {
        FAHMove Move;                   // a clip's owned by the instance's RetainedClips; a move's nobody's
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

    // ---- laid over the clips (FAHFeel)
    FAHFeel Feel;
    FTransform ToWorld = FTransform::Identity;
    float Step = 0.f;
    /** Where everything is in this skeleton at this level of detail. INDEX_NONE: hasn't got one. */
    struct FJoints
    {
        int32 Serial = -1, Num = -1;
        int32 Pelvis = INDEX_NONE, Head = INDEX_NONE;
        int32 Spine[5] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE }, Neck[2] = { INDEX_NONE, INDEX_NONE };
        int32 Upper[2] = { INDEX_NONE, INDEX_NONE }, Lower[2] = { INDEX_NONE, INDEX_NONE }, Hand[2] = { INDEX_NONE, INDEX_NONE };
        int32 Thigh[2] = { INDEX_NONE, INDEX_NONE }, Calf[2] = { INDEX_NONE, INDEX_NONE }, Foot[2] = { INDEX_NONE, INDEX_NONE };
        int32 Ball[2] = { INDEX_NONE, INDEX_NONE }, All[FAHMotion::NumBones];
        /** Four fingers of three, a thumb of three; and the way they shut (each knuckle, in the hand's own space). */
        int32 Fingers[2][5][3];
        FVector Shuts[2] = { FVector::ZeroVector, FVector::ZeroVector }, ThumbShuts[2] = { FVector::ZeroVector, FVector::ZeroVector };
        FQuat HeadRest = FQuat::Identity;
        FVector HipsRest = FVector::ZeroVector;
        float FootRest[2] = { 8.f, 8.f }, BallRest[2] = { 2.f, 2.f };
        /** Hip to ankle. */
        double Leg = 84.;
        bool bBody = false, bLegs = false, bArms = false;
    } J;
    TArray<FQuat> Rests;
    UAnimSequence* Under = nullptr;
    float UnderTime = 0.f;
    std::atomic<float> MotionShare{ 0.f }, Pace{ 1.f };
    struct FFoot
    {
        FVector Held = FVector::ZeroVector, Last = FVector::ZeroVector, Off = FVector::ZeroVector, Shown = FVector::ZeroVector;
        float Behind = 0.f, Lifted = 0.f;
        bool bDown = false, bSeen = false, bWasLow = false;
    } Feet[2];
    std::atomic<int32> Steps[2] = { 0, 0 };
    std::atomic<float> Dragging{ 0.f };
    float Drags = 0.f;

    virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
    {
        FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
        const UGauntAnimInstance* Gaunt = CastChecked<UGauntAnimInstance>(Instance);
        Feel = Gaunt->Feel;
        Under = Gaunt->Under.Get();
        if (Rests.Num() != Gaunt->Rests.Num()) Rests = Gaunt->Rests;
        if (const USkeletalMeshComponent* Skel = Instance->GetSkelMeshComponent())
        {
            ToWorld = Skel->GetComponentTransform();
        }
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
            Layers.RemoveAll([](const FLayer& Layer) { return !Layer.Move.IsSet() || Layer.Weight <= 0.f; });
            Target = INDEX_NONE;
            for (int32 Index = 0; Index < Layers.Num(); ++Index)
            {
                Layers[Index].StartWeight = Layers[Index].Weight;
                if (!Gaunt->bRequestedRestart && Layers[Index].Move == Gaunt->Requested
                    && Layers[Index].bLoop == Gaunt->bRequestedLoop)
                {
                    Target = Index;
                }
            }
            if (Target == INDEX_NONE)
            {
                Target = Layers.AddDefaulted();
                Layers[Target].Move = Gaunt->Requested;
                Layers[Target].bLoop = Gaunt->bRequestedLoop;
                Layers[Target].Time = FMath::Clamp(Gaunt->RequestedFrom, 0.f, Layers[Target].Move.Length());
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
            if (Gaunt->RequestedAt >= 0.f && Layers[Target].Move.IsSet())
            {
                // somebody else is keeping time
                Layers[Target].Time = FMath::Clamp(Gaunt->RequestedAt, 0.f, Layers[Target].Move.Length() - 0.001f);
                Layers[Target].Rate = 0.f;
            }
        }
    }

    virtual void Update(float DeltaSeconds) override
    {
        const float Dt = FMath::IsFinite(DeltaSeconds) ? FMath::Max(0.f, DeltaSeconds) : 0.f;
        Step = Dt;
        UnderTime += Dt;
        BlendElapsed += Dt;
        FromElapsed += Dt;
        const float Alpha = FMath::Clamp(BlendElapsed / BlendDuration, 0.f, 1.f);
        for (int32 Index = 0; Index < Layers.Num(); ++Index)
        {
            FLayer& Layer = Layers[Index];
            Layer.Weight = FMath::Lerp(Layer.StartWeight, Index == Target ? 1.f : 0.f, Alpha);
            if (Layer.Move.IsSet())
            {
                FAnimationRuntime::AdvanceTime(Layer.bLoop, Dt * Layer.Rate,
                    Layer.Time, Layer.Move.Length());
            }
        }
        if (Layers.IsValidIndex(Target))
        {
            const FAHMotion* M = Layers[Target].Move.Motion;
            Pace.store(M && M->bLoop && FMath::Abs(M->CmS) > 10.f ? FMath::Clamp(M->SpeedAt(Layers[Target].Time) / M->CmS, 0.2f, 2.f) : 1.f, std::memory_order_relaxed);
        }
        if (Alpha >= 1.f && Layers.IsValidIndex(Target))
        {
            const FLayer Kept = Layers[Target];
            Layers.Reset();
            Layers.Add(Kept);
            Target = 0;
        }
    }

    static void SampleClip(const UAnimSequence* Clip, float Time, bool bLoop, FPoseContext& Pose)
    {
        Pose.ResetToRefPose();
        if (Clip)
        {
            FAnimationPoseData Data(Pose);
            // Extract no actor motion; also lock root translation even on clips not flagged for RM.
            FAnimExtractContext Context(static_cast<double>(Time), true, {}, bLoop);
            Clip->GetAnimationPose(Data, Context);
            if (Pose.Pose.GetNumBones() > 0)
            {
                const FCompactPoseBoneIndex Root(0);
                Pose.Pose[Root].SetTranslation(Pose.Pose.GetRefPose(Root).GetTranslation());
            }
        }
    }

    void Sample(const FLayer& Layer, FPoseContext& Pose)
    {
        if (!Layer.Move.Motion)
        {
            SampleClip(Layer.Move.Clip, Layer.Time, Layer.bLoop, Pose);
            KeepLengths(Pose.Pose);
            return;
        }
        SampleClip(Under, Under ? FMath::Fmod(UnderTime, FMath::Max(0.1f, Under->GetPlayLength())) : 0.f, true, Pose);
        KeepLengths(Pose.Pose);
        Wear(Pose.Pose, *Layer.Move.Motion, Layer.Time, Layer.Move.bMirror);
    }

    /** The clips were made on somebody else, and on this skeleton some of them come out with no upper arms at all: the elbow on the shoulder.
     *  Every bone's as long as it is on this body. Only the hips go anywhere. */
    void KeepLengths(FCompactPose& P)
    {
        FindJoints(P);
        if (!J.bArms) return;
        for (const FCompactPoseBoneIndex B : P.ForEachBoneIndex())
        {
            if (B.GetInt() == 0 || B.GetInt() == J.Pelvis) continue;
            P[B].SetTranslation(P.GetRefPose(B).GetTranslation());
        }
    }

    /** Put somebody's move on, whatever size it is: turned the way they were, and standing on what they stood on. */
    void Wear(FCompactPose& P, const FAHMotion& Motion, float Time, bool bMirror)
    {
        FindJoints(P);
        if (!J.bLegs || Rests.Num() != FAHMotion::NumBones) return;
        FAHMotionPose Now;
        AHMotion::Sample(Motion, Time, bMirror, Now);
        const double K = J.Leg / FMath::Max(Motion.Leg, 1.f);
        for (int32 i = 0; i < FAHMotion::NumBones; ++i)
        {
            if (J.All[i] == INDEX_NONE) continue;
            const FCompactPoseBoneIndex I(J.All[i]), Over = P.GetParentBoneIndex(I);
            const FQuat Q = Over.IsValid() ? Whole(P, Over.GetInt()).GetRotation() : FQuat::Identity;
            P[I].SetRotation((Q.Inverse() * Now.Turn[i] * Rests[i]).GetNormalized());
        }
        double Lowest = 1.e6;
        for (int32 s = 0; s < 2; ++s)
        {
            Lowest = FMath::Min(Lowest, Whole(P, J.Foot[s]).GetLocation().Z - J.FootRest[s]);
            if (J.Ball[s] != INDEX_NONE) Lowest = FMath::Min(Lowest, Whole(P, J.Ball[s]).GetLocation().Z - J.BallRest[s]);
        }
        const FCompactPoseBoneIndex Hips(J.Pelvis), Over = P.GetParentBoneIndex(Hips);
        const FVector At = Whole(P, J.Pelvis).GetLocation(), To(J.HipsRest.X + Now.Sway.X * K, J.HipsRest.Y + Now.Sway.Y * K, At.Z + Now.Low * K - Lowest);
        P[Hips].SetTranslation(Over.IsValid() ? Whole(P, Over.GetInt()).InverseTransformPosition(To) : To);
        if (Motion.bFours && J.bArms)
        {
            // hands are feet too
            for (int32 s = 0; s < 2; ++s)
            {
                const FVector Hand = Whole(P, J.Hand[s]).GetLocation();
                Reach(P, J.Upper[s], J.Lower[s], J.Hand[s], FVector(Hand.X, Hand.Y, FMath::Max(5., Now.HandZ[s] * K)), 1.f, FVector(s == 0 ? 0.6 : -0.6, -0.7, 0.4), false);
            }
        }
    }

    // ------------------------------------------------------------ laid over the clips

    /** Where that one is, in the mesh's own space. */
    static FTransform Whole(const FCompactPose& P, int32 I)
    {
        FCompactPoseBoneIndex B(I);
        FTransform T = P[B];
        for (B = P.GetParentBoneIndex(B); B.IsValid(); B = P.GetParentBoneIndex(B)) T = T * P[B];
        return T;
    }

    /** Turn one, and everything that hangs off it, about where it starts. */
    static void Turn(FCompactPose& P, int32 I, const FQuat& Q)
    {
        if (I == INDEX_NONE) return;
        const FCompactPoseBoneIndex B(I), Up = P.GetParentBoneIndex(B);
        const FQuat Over = Up.IsValid() ? Whole(P, Up.GetInt()).GetRotation() : FQuat::Identity;
        P[B].SetRotation((Over.Inverse() * Q * Over * P[B].GetRotation()).GetNormalized());
    }

    /** Axis times degrees, this much of it. */
    static FQuat By(const FVector& AxisDegrees, float Share)
    {
        const double Degrees = AxisDegrees.Size() * Share;
        return FMath::Abs(Degrees) < 0.01 ? FQuat::Identity : FQuat(AxisDegrees.GetSafeNormal(), FMath::DegreesToRadians(Degrees));
    }

    /** Two bones and what's on the end of them, to there. It goes on bending the way it's bent. */
    static void Reach(FCompactPose& P, int32 A, int32 B, int32 C, const FVector& To, float Pull, const FVector& Bends, bool bKeepEnd)
    {
        const FTransform End = Whole(P, C);
        const FVector a = Whole(P, A).GetLocation(), b = Whole(P, B).GetLocation(), c = End.GetLocation();
        const double L1 = FVector::Dist(a, b), L2 = FVector::Dist(b, c);
        FVector Way = FMath::Lerp(c, To, static_cast<double>(Pull)) - a;
        const double D = FMath::Clamp(Way.Size(), FMath::Abs(L1 - L2) + 0.5, L1 + L2 - 0.2);
        if (L1 < 1. || L2 < 1. || !Way.Normalize()) return;
        FVector Side = (b - a) - Way * FVector::DotProduct(b - a, Way);
        if (Side.SizeSquared() < 1.) Side += (Bends - Way * FVector::DotProduct(Bends, Way)) * 2.;
        if (!Side.Normalize()) return;
        const double X = (L1 * L1 - L2 * L2 + D * D) / (2. * D), Y = FMath::Sqrt(FMath::Max(0., L1 * L1 - X * X));
        Turn(P, A, FQuat::FindBetweenVectors(b - a, Way * X + Side * Y));
        const FVector b2 = Whole(P, B).GetLocation();
        Turn(P, B, FQuat::FindBetweenVectors(Whole(P, C).GetLocation() - b2, a + Way * D - b2));
        if (bKeepEnd) Turn(P, C, End.GetRotation() * Whole(P, C).GetRotation().Inverse());
    }

    void FindJoints(const FCompactPose& P)
    {
        const FBoneContainer& Bones = P.GetBoneContainer();
        const int32 Serial = Bones.GetSerialNumber(), Num = P.GetNumBones();
        if (J.Serial == Serial && J.Num == Num) return;
        J = FJoints();
        J.Serial = Serial;
        J.Num = Num;
        const auto Of = [&](const TCHAR* Name)
        {
            const int32 Mesh = Bones.GetPoseBoneIndexForBoneName(FName(Name));
            if (Mesh == INDEX_NONE) return static_cast<int32>(INDEX_NONE);
            const FCompactPoseBoneIndex C = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
            return C.IsValid() ? C.GetInt() : static_cast<int32>(INDEX_NONE);
        };
        const auto Rest = [&](int32 I)
        {
            FCompactPoseBoneIndex B(I);
            FTransform T = P.GetRefPose(B);
            for (B = P.GetParentBoneIndex(B); B.IsValid(); B = P.GetParentBoneIndex(B)) T = T * P.GetRefPose(B);
            return T;
        };
        static const TCHAR* const Spines[5] = { TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05") };
        for (int32 i = 0; i < 5; ++i) J.Spine[i] = Of(Spines[i]);
        J.Pelvis = Of(TEXT("pelvis"));
        J.Neck[0] = Of(TEXT("neck_01"));
        J.Neck[1] = Of(TEXT("neck_02"));
        J.Head = Of(TEXT("head"));
        J.bBody = J.Pelvis != INDEX_NONE && J.Spine[0] != INDEX_NONE && J.Spine[4] != INDEX_NONE && J.Neck[0] != INDEX_NONE && J.Head != INDEX_NONE;
        if (J.bBody) J.HeadRest = Rest(J.Head).GetRotation();
        J.bLegs = J.bArms = J.bBody;
        static const TCHAR* const Names[6][2] = { { TEXT("upperarm_l"), TEXT("upperarm_r") }, { TEXT("lowerarm_l"), TEXT("lowerarm_r") }, { TEXT("hand_l"), TEXT("hand_r") },
            { TEXT("thigh_l"), TEXT("thigh_r") }, { TEXT("calf_l"), TEXT("calf_r") }, { TEXT("foot_l"), TEXT("foot_r") } };
        for (int32 s = 0; s < 2; ++s)
        {
            J.Upper[s] = Of(Names[0][s]);
            J.Lower[s] = Of(Names[1][s]);
            J.Hand[s] = Of(Names[2][s]);
            J.Thigh[s] = Of(Names[3][s]);
            J.Calf[s] = Of(Names[4][s]);
            J.Foot[s] = Of(Names[5][s]);
            J.bArms &= J.Upper[s] != INDEX_NONE && J.Lower[s] != INDEX_NONE && J.Hand[s] != INDEX_NONE;
            J.bLegs &= J.Thigh[s] != INDEX_NONE && J.Calf[s] != INDEX_NONE && J.Foot[s] != INDEX_NONE;
            J.Ball[s] = Of(s == 0 ? TEXT("ball_l") : TEXT("ball_r"));
            if (J.Foot[s] != INDEX_NONE) J.FootRest[s] = static_cast<float>(Rest(J.Foot[s]).GetLocation().Z);
            if (J.Ball[s] != INDEX_NONE) J.BallRest[s] = static_cast<float>(Rest(J.Ball[s]).GetLocation().Z);
        }
        for (int32 i = 0; i < FAHMotion::NumBones; ++i) J.All[i] = Of(AHMotion::BoneName(i));
        static const TCHAR* const Digits[5] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb") };
        for (int32 s = 0; s < 2; ++s)
        {
            for (int32 f = 0; f < 5; ++f)
            {
                for (int32 k = 0; k < 3; ++k) J.Fingers[s][f][k] = Of(*FString::Printf(TEXT("%s_%02d_%s"), Digits[f], k + 1, s == 0 ? TEXT("l") : TEXT("r")));
            }
            if (J.Hand[s] == INDEX_NONE || J.Fingers[s][0][0] == INDEX_NONE || J.Fingers[s][1][0] == INDEX_NONE || J.Fingers[s][3][0] == INDEX_NONE) continue;
            const FTransform H = Rest(J.Hand[s]);
            const FVector Along = (Rest(J.Fingers[s][1][0]).GetLocation() - H.GetLocation()).GetSafeNormal(), Across = (Rest(J.Fingers[s][0][0]).GetLocation() - Rest(J.Fingers[s][3][0]).GetLocation()).GetSafeNormal();
            // its palms face its thighs, standing there
            FVector Palm = FVector::CrossProduct(Across, Along).GetSafeNormal();
            if (Palm.X * (s == 0 ? -1. : 1.) < 0.) Palm = -Palm;
            // turning about this takes the end of a finger towards the palm
            J.Shuts[s] = H.GetRotation().UnrotateVector(FVector::CrossProduct(Along, Palm).GetSafeNormal());
            J.ThumbShuts[s] = H.GetRotation().UnrotateVector((FVector::CrossProduct(Across, Palm) * 0.75 - Along * (FVector::DotProduct(FVector::CrossProduct(Along, Palm), Across) > 0. ? -0.5 : 0.5)).GetSafeNormal());
        }
        if (J.bLegs)
        {
            const FVector A = Rest(J.Thigh[0]).GetLocation(), B = Rest(J.Calf[0]).GetLocation(), C = Rest(J.Foot[0]).GetLocation();
            J.Leg = FVector::Dist(A, B) + FVector::Dist(B, C);
            J.HipsRest = Rest(J.Pelvis).GetLocation();
        }
    }

    void Lay(FCompactPose& P)
    {
        FindJoints(P);
        if (!J.bBody) return;
        const FVector Left(1., 0., 0.), Front(0., 1., 0.), Up(0., 0., 1.);

        if (FMath::Abs(Feel.Hips) > 0.5f)
        {
            Turn(P, J.Pelvis, FQuat(Up, FMath::DegreesToRadians(-Feel.Hips)));
            for (int32 i = 0; i < 5; ++i) Turn(P, J.Spine[i], FQuat(Up, FMath::DegreesToRadians(Feel.Hips * 0.2f)));
        }
        FVector Stood[2] = { FVector::ZeroVector, FVector::ZeroVector };
        if (J.bLegs) for (int32 s = 0; s < 2; ++s) Stood[s] = Whole(P, J.Foot[s]).GetLocation();
        if (Feel.Sag > 0.05f)
        {
            // the hips go down; the feet don't
            const FCompactPoseBoneIndex Hips(J.Pelvis), Over = P.GetParentBoneIndex(Hips);
            const FQuat Q = Over.IsValid() ? Whole(P, Over.GetInt()).GetRotation() : FQuat::Identity;
            P[Hips].AddToTranslation(Q.UnrotateVector(Up * -Feel.Sag - Front * Feel.Back));
        }

        // back
        if (!Feel.Lean.IsNearlyZero(0.05) || !Feel.Knock.IsNearlyZero(0.05) || FMath::Abs(Feel.Breath) > 0.02f)
        {
            const FQuat Lean = By(Left * -Feel.Lean.X + Front * Feel.Lean.Y - Up * Feel.Lean.Z, 0.2f), Knock = By(Feel.Knock, 0.25f);
            for (int32 i = 0; i < 5; ++i)
            {
                Turn(P, J.Spine[i], i > 0 ? Knock * Lean : Lean);
            }
            Turn(P, J.Spine[4], By(Left, Feel.Breath));
        }
        if (!Feel.HeadKnock.IsNearlyZero(0.05))
        {
            Turn(P, J.Neck[0], By(Feel.HeadKnock, 0.45f));
            Turn(P, J.Head, By(Feel.HeadKnock, 0.55f));
        }

        // head: it's got its eye on you
        if (Feel.Look > 0.01f)
        {
            const FTransform H = Whole(P, J.Head);
            const FVector To = (Feel.LookAt - H.GetLocation()).GetSafeNormal(), Face = (H.GetRotation() * J.HeadRest.Inverse()).RotateVector(Front);
            const double YawTo = FMath::Atan2(To.X, To.Y), YawIs = FMath::Atan2(Face.X, Face.Y);
            const double Turned = FMath::RadiansToDegrees(FMath::UnwindRadians(YawTo - YawIs)), Tipped = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(To.Z, -1., 1.)) - FMath::Asin(FMath::Clamp(Face.Z, -1., 1.)));
            // not an owl: past its shoulder it gives up
            const double Can = Feel.Look * FMath::Clamp((150. - FMath::Abs(FMath::RadiansToDegrees(YawTo))) / 45., 0., 1.);
            const double Yaw = FMath::Clamp(Turned, -78., 78.) * Can, Pitch = FMath::Clamp(Tipped, -48., 48.) * Can;
            const FVector Ear = FQuat(Up, -YawIs).RotateVector(Left);
            const int32 Which[5] = { J.Spine[3], J.Spine[4], J.Neck[0], J.Neck[1], J.Head };
            static const float Share[5] = { 0.08f, 0.10f, 0.22f, 0.22f, 0.38f };
            for (int32 i = 0; i < 5; ++i) Turn(P, Which[i], FQuat(Up, FMath::DegreesToRadians(-Yaw * Share[i])) * FQuat(Ear, FMath::DegreesToRadians(Pitch * Share[i])));
        }

        if (J.bArms)
        {
            for (int32 s = 0; s < 2; ++s)
            {
                if (!Feel.ArmKnock[s].IsNearlyZero(0.05)) Turn(P, J.Upper[s], By(Feel.ArmKnock[s], 1.f));
                if (Feel.Fist[s] > 0.01f) Shut(P, s, Feel.Fist[s]);
                if (Feel.HandPull[s] > 0.01f) Reach(P, J.Upper[s], J.Lower[s], J.Hand[s], Feel.Hand[s], Feel.HandPull[s], (s == 0 ? Left : -Left) - Up * 0.6, false);
            }
        }

        if (J.bLegs)
        {
            Drags = 0.f;
            // how fast all of it's going: somebody running puts a foot down faster than somebody walking does, and it's still down
            const FVector Whole0 = ToWorld.GetLocation();
            const double Now = bWasAt && Step > 1.e-4f ? FVector::Dist2D(Whole0, WasAt) / Step : 0.;
            BodySpeed = Now < 1200. ? FMath::Lerp(BodySpeed, Now, FMath::Clamp(Step * 10.f, 0.f, 1.f)) : BodySpeed;
            WasAt = Whole0;
            bWasAt = true;
            for (int32 s = 0; s < 2; ++s) StandOn(P, s, Stood[s], Front);
            Dragging.store(Drags, std::memory_order_relaxed);
        }
    }

    /** Round whatever's in it. */
    void Shut(FCompactPose& P, int32 s, float How)
    {
        if (J.Shuts[s].IsZero()) return;
        const FQuat Hand = Whole(P, J.Hand[s]).GetRotation();
        static const float Bend[3] = { 58.f, 74.f, 42.f }, Thumb[3] = { 18.f, 26.f, 34.f };
        for (int32 f = 0; f < 5; ++f)
        {
            const FVector Axis = Hand.RotateVector(f == 4 ? J.ThumbShuts[s] : J.Shuts[s]);
            for (int32 k = 0; k < 3; ++k)
            {
                if (J.Fingers[s][f][k] != INDEX_NONE) Turn(P, J.Fingers[s][f][k], FQuat(Axis, FMath::DegreesToRadians(How * (f == 4 ? Thumb[k] : Bend[k]))));
            }
        }
    }

    /** A foot that's down stays down, where it was put, until it's picked up again. */
    double BodySpeed = 0.;
    FVector WasAt = FVector::ZeroVector;
    bool bWasAt = false;
    void StandOn(FCompactPose& P, int32 s, const FVector& Clip, const FVector& Front)
    {
        FFoot& F = Feet[s];
        const FVector At = ToWorld.TransformPosition(Clip);
        const float High = static_cast<float>(Clip.Z) - J.FootRest[s];
        const double Speed = Step > 1.e-4f && F.bSeen ? FVector::Dist2D(At, F.Last) / Step : 1.e6;
        if (F.bSeen && FVector::DistSquared(At, F.Last) > FMath::Square(120.)) F = FFoot();      // it's been moved, not walked
        F.Last = At;
        F.bSeen = true;
        // up, and down again: that's a step
        F.Lifted = FMath::Max(F.Lifted, High);
        if (High < 2.6f && F.Lifted > 4.5f)
        {
            F.Lifted = 0.f;
            Steps[s].fetch_add(1, std::memory_order_relaxed);
        }
        if (Feel.Plant <= 0.01f || Step > 0.12f)
        {
            F.bDown = false;
            F.Off = FVector::ZeroVector;
        }
        else if (!F.bDown)
        {
            if (High < 3.2f && Speed < FMath::Max(95., 0.45 * BodySpeed))
            {
                F.bDown = true;
                F.Held = At + F.Off;
            }
        }
        else if (High > 5.5f || FVector::Dist2D(At, F.Held) > 24. + 0.035 * BodySpeed || Speed > FMath::Max(260., 0.85 * BodySpeed))
        {
            F.bDown = false;
            F.Behind = High < 4.5f ? static_cast<float>(F.Off.Size2D()) : 0.f;          // left behind: it has to come along, and not along the floor
        }
        if (F.bDown) F.Off = FVector(F.Held.X - At.X, F.Held.Y - At.Y, 0.);
        else F.Off *= FMath::Exp(-14.f * Step);
        // down, and still going: that's a shoe being dragged
        const FVector Shown = At + F.Off * Feel.Plant;
        const double Yet = !F.bDown && F.Behind > 3.f ? FMath::Clamp(F.Off.Size2D() / F.Behind, 0., 1.) : 0.;
        const double Up = 4. * Yet * (1. - Yet) * FMath::Clamp(0.32 * F.Behind, 2., 8.) + (Yet > 0.5 ? 1.2 : 0.);
        const bool bLow = High + Up < 2.6;
        if (bLow && F.bWasLow && Step > 1.e-4f)
        {
            const double Going = FVector::Dist2D(Shown, F.Shown) / Step;
            if (Going > 3. && Going < 500.) Drags = FMath::Max(Drags, static_cast<float>(Going));
        }
        F.bWasLow = bLow;
        F.Shown = Shown;
        if (F.Off.SizeSquared() > 0.05 || Feel.Sag > 0.05f)
        {
            const FVector To = Clip + ToWorld.InverseTransformVectorNoScale(F.Off) * Feel.Plant + FVector(0., 0., Up * Feel.Plant);
            Reach(P, J.Thigh[s], J.Calf[s], J.Foot[s], To, 1.f, Front, true);
        }
    }

    virtual bool Evaluate(FPoseContext& Output) override
    {
        Output.ResetToRefPose();
        float TotalWeight = 0.f, Moves = 0.f;
        bool bSampledRequestedClip = false;
        for (const FLayer& Layer : Layers)
        {
            if (!Layer.Move.IsSet() || Layer.Weight <= 0.f)
            {
                continue;
            }
            if (Layer.Move.Motion) Moves += Layer.Weight;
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
            if (Layer.Move.Clip == ActiveRequestedClip)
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
        MotionShare.store(TotalWeight > 0.f ? Moves / TotalWeight : 0.f, std::memory_order_relaxed);
        if (TotalWeight > 0.f)
        {
            Lay(Output.Pose);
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
    float BlendSeconds, bool bRestart, float From)
{
    FAHMove Move;
    Move.Clip = Clip;
    return Request(Move, bLoop, Rate, BlendSeconds, bRestart, From);
}

uint64 UGauntAnimInstance::Request(const FAHMove& Move, bool bLoop, float Rate,
    float BlendSeconds, bool bRestart, float From)
{
    check(IsInGameThread());
    if (RequestedAt >= 0.f)
    {
        bRestart |= Move == Requested;        // it was being held at a moment: this is a go of its own
        RequestedAt = -1.f;
    }
    if (Move != Requested || bLoop != bRequestedLoop || bRestart)
    {
        Requested = Move;
        RequestedClip = Move.Clip;
        bRequestedLoop = bLoop;
        bRequestedRestart = bRestart;
        RequestedFrom = FMath::Max(0.f, From);
        RequestedBlend = FMath::IsFinite(BlendSeconds) ? FMath::Clamp(BlendSeconds, 0.01f, 1.f) : 0.16f;
        ++RequestRevision;
    }
    // backwards is allowed: somebody backing off is somebody walking, the other way
    RequestedRate = FMath::IsFinite(Rate) ? (Rate < 0.f ? -1.f : 1.f) * FMath::Clamp(FMath::Abs(Rate), 0.4f, 1.9f) : 1.f;
    if (Move.Clip)
    {
        RetainedClips.AddUnique(Move.Clip);
    }
    return RequestRevision;
}

void UGauntAnimInstance::RequestAt(const FAHMove& Move, float Seconds, float BlendSeconds, bool bNew)
{
    check(IsInGameThread());
    if (!Move.IsSet())
    {
        return;
    }
    if (bNew || Move != Requested || RequestedAt < 0.f)
    {
        Requested = Move;
        RequestedClip = Move.Clip;
        bRequestedLoop = false;
        bRequestedRestart = true;
        RequestedFrom = FMath::Max(0.f, Seconds);
        RequestedBlend = FMath::Clamp(BlendSeconds, 0.01f, 1.f);
        ++RequestRevision;
        if (Move.Clip) RetainedClips.AddUnique(Move.Clip);
    }
    RequestedAt = FMath::Max(0.f, Seconds);
}

void UGauntAnimInstance::SetUnder(UAnimSequence* Idle, const USkeleton* Skeleton)
{
    check(IsInGameThread());
    Under = Idle;
    Rests.Reset();
    if (!Skeleton)
    {
        return;
    }
    const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
    for (int32 i = 0; i < FAHMotion::NumBones; ++i)
    {
        FQuat Q = FQuat::Identity;
        int32 B = Ref.FindBoneIndex(FName(AHMotion::BoneName(i)));
        if (B == INDEX_NONE)
        {
            Rests.Reset();
            return;
        }
        for (; B != INDEX_NONE; B = Ref.GetParentIndex(B)) Q = Ref.GetRefBonePose()[B].GetRotation() * Q;
        Rests.Add(Q.GetNormalized());
    }
}

float UGauntAnimInstance::GetMotionShare() const
{
    return GetProxyOnGameThread<FGauntAnimInstanceProxy>().MotionShare.load(std::memory_order_relaxed);
}

float UGauntAnimInstance::GetPace() const
{
    return GetProxyOnGameThread<FGauntAnimInstanceProxy>().Pace.load(std::memory_order_relaxed);
}

int32 UGauntAnimInstance::GetSteps(int32 Side) const
{
    return GetProxyOnGameThread<FGauntAnimInstanceProxy>().Steps[Side == 0 ? 0 : 1].load(std::memory_order_relaxed);
}

float UGauntAnimInstance::GetDragging() const
{
    return GetProxyOnGameThread<FGauntAnimInstanceProxy>().Dragging.load(std::memory_order_relaxed);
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
