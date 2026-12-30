// AHArmsSkin.cpp

#include "AHArmsSkin.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "AHLimbs.h"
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
		else if (const UAHLimbMeshComponent* Limb = Cast<UAHLimbMeshComponent>(Instance->GetSkelMeshComponent()))
		{
			Pose = Limb->Pose;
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
	bReceivesDecals = false;                                  // an arm lying in blood has it round it, not across the top of it (and skin turns purple under a decal)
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
	PresentDt = FMath::Clamp(DeltaTime, 0.f, 0.05f);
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

		const FTransform World = GetComponentTransform();
		for (FGirth& G : Girths)
		{
			if (!CS.IsValidIndex(G.Bone))
			{
				continue;
			}
			const FTransform Was = CS[G.Bone];
			FTransform Now = Was;
			Now.SetScale3D(Was.GetScale3D() * FVector(1.f, G.Scale, G.Scale));   // X runs down the bone
			if (WobbleCm > 0.f && PresentDt > 1.e-4f)
			{
				// the muscle belly is a weight on a soft spring, dragged along by the bone
				const FVector Pos = World.TransformPosition(Was.GetTranslation());
				const FVector Vel = G.bMoving ? FMath::Lerp(G.LastVel, (Pos - G.LastPos) / PresentDt, 0.5f) : FVector::ZeroVector;
				if (G.bMoving && FVector::DistSquared(Pos, G.LastPos) < FMath::Square(60.f))
				{
					const FVector Jerked = ((Vel - G.LastVel) / PresentDt).GetClampedToMaxSize(9000.f);
					const float W = 2.f * UE_PI * WobbleHz;
					const int32 Steps = FMath::Clamp(FMath::CeilToInt(PresentDt / 0.005f), 1, 10);
					const float H = PresentDt / static_cast<float>(Steps);
					for (int32 k = 0; k < Steps; ++k)
					{
						G.FleshVel += (G.Flesh * (-W * W) - G.FleshVel * (2.f * WobbleDamping * W) - Jerked * 0.10f) * H;
						G.Flesh += G.FleshVel * H;
					}
					G.Flesh = G.Flesh.GetClampedToMaxSize(WobbleCm);
				}
				G.LastPos = Pos;
				G.LastVel = Vel;
				G.bMoving = true;
				const FVector Bone = Was.GetUnitAxis(EAxis::X);
				FVector Slide = World.InverseTransformVectorNoScale(G.Flesh);
				Slide -= Bone * (FVector::DotProduct(Slide, Bone) * 0.6f);      // it's held at both ends: mostly sideways
				Now.AddToTranslation(Slide);
			}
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
