// AHArmsSkin.cpp

#include "AHArmsSkin.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"

// ------------------------------------------------------------------ the pose player

struct FAHPoseCopyProxy final : public FAnimInstanceProxy
{
	explicit FAHPoseCopyProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	TArray<FTransform> Pose;

	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
	{
		FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
		if (const UAHArmsSkinComponent* Skin = Cast<UAHArmsSkinComponent>(Instance->GetSkelMeshComponent()))
		{
			Pose = Skin->GetWantedPose();
		}
	}

	virtual bool Evaluate(FPoseContext& Output) override
	{
		Output.ResetToRefPose();
		const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
		for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
		{
			const int32 MeshBone = Bones.MakeMeshPoseIndex(Bone).GetInt();
			if (!Pose.IsValidIndex(MeshBone))
			{
				continue;
			}
			FTransform& Out = Output.Pose[Bone];
			// The correctives read the four quaternion numbers as they are, so "the same turn written with the
			// other sign" would make a muscle jump: always the version nearest the rest pose.
			FQuat Q = Pose[MeshBone].GetRotation();
			if ((Q | Out.GetRotation()) < 0.f)
			{
				Q = -Q;
			}
			Out.SetRotation(Q.GetNormalized());
			Out.SetTranslation(Pose[MeshBone].GetTranslation());
		}
		return true;
	}
};

FAnimInstanceProxy* UAHPoseCopyAnimInstance::CreateAnimInstanceProxy()
{
	return new FAHPoseCopyProxy(this);
}

void UAHPoseCopyAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete static_cast<FAHPoseCopyProxy*>(InProxy);
}

// ------------------------------------------------------------------ the skin

UAHArmsSkinComponent::UAHArmsSkinComponent()
{
	PrimaryComponentTick.bCanEverTick = false;                // the arms component drives it (Present)
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;       // followers (clothes) copy this group
	VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	bEnableUpdateRateOptimizations = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	CastShadow = false;
	bCastDynamicShadow = false;
	BoundsScale = 3.f;                                        // the posed arms leave the reference-pose bounds
}

bool UAHArmsSkinComponent::HasCorrectives() const
{
	return GetPostProcessInstance() != nullptr && !GetDisablePostProcessBlueprint();
}

void UAHArmsSkinComponent::SetGirth(int32 Bone, float Scale)
{
	if (!FMath::IsFinite(Scale))
	{
		return;
	}
	for (FGirth& G : Girths)
	{
		if (G.Bone == Bone)
		{
			G.Scale = Scale;
			return;
		}
	}
	const USkeletalMesh* Asset = GetSkeletalMeshAsset();
	if (!Asset || !Asset->GetRefSkeleton().IsValidIndex(Bone))
	{
		return;
	}
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	FGirth& G = Girths.AddDefaulted_GetRef();
	G.Bone = Bone;
	G.Scale = Scale;
	for (int32 i = Bone + 1; i < Ref.GetNum(); ++i)
	{
		const int32 Parent = Ref.GetParentIndex(i);
		if (Parent == Bone || G.Children.Contains(Parent))
		{
			G.Children.Add(i);
		}
	}
}

void UAHArmsSkinComponent::Present(const TArray<FTransform>& LocalPose, float DeltaTime)
{
	if (!IsRegistered() || !GetSkeletalMeshAsset())
	{
		return;
	}
	WantedPose = LocalPose;
	TickAnimation(DeltaTime, false);
	bGirthPending = true;
	RefreshBoneTransforms(nullptr);           // no tick function = evaluated here and now, not on a worker
	bGirthPending = false;
}

void UAHArmsSkinComponent::FinalizeBoneTransform()
{
	if (bGirthPending)
	{
		bGirthPending = false;
		TArray<FTransform>& CS = GetEditableComponentSpaceTransforms();

		CorrectiveCm = 0.f;
		if (const USkeletalMesh* Asset = GetSkeletalMeshAsset())
		{
			const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
			for (int32 i = 1; i < CS.Num() && i < WantedPose.Num(); ++i)
			{
				const int32 Parent = Ref.GetParentIndex(i);
				if (CS.IsValidIndex(Parent) && !IsBoneHidden(i))
				{
					const FVector Asked = CS[Parent].TransformPosition(WantedPose[i].GetTranslation());
					CorrectiveCm = FMath::Max(CorrectiveCm, static_cast<float>(FVector::Dist(Asked, CS[i].GetTranslation())));
				}
			}
		}

		for (const FGirth& G : Girths)
		{
			if (!CS.IsValidIndex(G.Bone))
			{
				continue;
			}
			const FTransform Was = CS[G.Bone];
			FTransform Now = Was;
			Now.SetScale3D(Was.GetScale3D() * FVector(1.f, G.Scale, G.Scale));   // X runs down the bone
			CS[G.Bone] = Now;
			for (const int32 Child : G.Children)
			{
				if (CS.IsValidIndex(Child))
				{
					CS[Child] = CS[Child].GetRelativeTransform(Was) * Now;
				}
			}
		}
	}
	Super::FinalizeBoneTransform();
}
