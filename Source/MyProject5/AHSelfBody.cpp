// AHSelfBody.cpp

#include "AHSelfBody.h"
#include "AHLimbs.h"
#include "AHMetaHumanSetup.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "ReferenceSkeleton.h"

UAHSelfBodyComponent::UAHSelfBodyComponent()
{
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetBoundsScale(3.f);
    SetVisibility(false);
}

bool UAHSelfBodyComponent::Wear(const FString& ProfileName)
{
    FAHMetaHumanProfile Profile;
    USkeletalMesh* Parts = AHLimbs::Parts();
    if (!Parts || !AHMetaHuman::FindProfile(ProfileName, Profile))
    {
        return false;
    }
    const USkeletalMesh* Own = AHMetaHuman::LoadSkeletalMesh(Profile.Body);
    SetSkinnedAssetAndUpdate(Parts);
    AHLimbs::SetSkin(this, Own && Own->GetMaterials().Num() > 0 ? Own->GetMaterials()[0].MaterialInterface : nullptr);
    AHLimbs::ShowWhole(this);
    SetOverlayMaterial(AHMetaHuman::LoadMaterial(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Player/MI_AH_PlayerBlood_Body.MI_AH_PlayerBlood_Body"))));

    const FReferenceSkeleton& Ref = Parts->GetRefSkeleton();
    Rest = Ref.GetRefBonePose();
    for (int32 i = 1; i < Rest.Num(); ++i)
    {
        Rest[i] = Rest[i] * Rest[Ref.GetParentIndex(i)];
    }
    return true;
}

void UAHSelfBodyComponent::Pose(const FAHSelfPose& P)
{
    const USkinnedAsset* Asset = GetSkinnedAsset();
    if (!Asset || Rest.Num() == 0 || BoneSpaceTransforms.Num() != Rest.Num())
    {
        return;
    }
    const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
    // the turn that takes one direction (and what's beside it) to another
    auto Turn = [](const FVector& From, const FVector& FromSide, const FVector& To, const FVector& ToSide)
    {
        return FRotationMatrix::MakeFromXZ(To, ToSide).ToQuat() * FRotationMatrix::MakeFromXZ(From, FromSide).ToQuat().Inverse();
    };
    // modelled standing up, looking along +Y, its left at +X
    const FVector Up = P.Up.GetSafeNormal();
    const FVector Front = (P.Front - Up * FVector::DotProduct(P.Front, Up)).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
    const FQuat Back = Turn(FVector::UpVector, FVector::RightVector, Up, Front);

    TMap<int32, FQuat> Turned;
    const int32 Pelvis = Ref.FindBoneIndex(TEXT("pelvis"));
    if (Pelvis == INDEX_NONE)
    {
        return;
    }
    const FVector Hips = P.Eyes - Up * P.Length - Front * 9.f;
    // where a point of the back is once it's been moved
    auto Moved = [&](const TCHAR* Bone)
    {
        const int32 i = Ref.FindBoneIndex(Bone);
        return i == INDEX_NONE ? Hips : Hips + Back.RotateVector(Rest[i].GetTranslation() - Rest[Pelvis].GetTranslation());
    };
    auto Limb = [&](const TCHAR* A, const TCHAR* B, const TCHAR* C, const FVector& End, const FVector& Bend, const FVector& RestBend)
    {
        const int32 a = Ref.FindBoneIndex(A), b = Ref.FindBoneIndex(B), c = Ref.FindBoneIndex(C);
        if (a == INDEX_NONE || b == INDEX_NONE || c == INDEX_NONE)
        {
            return;
        }
        const FVector Ra = Rest[a].GetTranslation(), Rb = Rest[b].GetTranslation(), Rc = Rest[c].GetTranslation();
        const float L1 = static_cast<float>((Rb - Ra).Size()), L2 = static_cast<float>((Rc - Rb).Size());
        const FVector Root = Moved(A);
        FVector To = End - Root;
        const float D = FMath::Clamp(static_cast<float>(To.Size()), FMath::Abs(L1 - L2) + 1.f, L1 + L2 - 0.3f);
        To = To.GetSafeNormal(UE_SMALL_NUMBER, -Up);
        const FVector Side = (Bend - To * FVector::DotProduct(Bend, To)).GetSafeNormal(UE_SMALL_NUMBER, Front);
        const float Cos = FMath::Clamp((L1 * L1 + D * D - L2 * L2) / (2.f * L1 * D), -1.f, 1.f);
        const FVector Mid = Root + To * (L1 * Cos) + Side * (L1 * FMath::Sqrt(1.f - Cos * Cos));
        const FVector Tip = Root + To * D;
        Turned.Add(a, Turn(Rb - Ra, RestBend, Mid - Root, Side));
        Turned.Add(b, Turn(Rc - Rb, RestBend, Tip - Mid, Side));
    };
    for (int32 k = 0; k < 2; ++k)
    {
        const bool bLeft = k == 0;
        const FVector Out = Back.RotateVector(FVector(bLeft ? 1.f : -1.f, 0.f, 0.f));
        Limb(bLeft ? TEXT("thigh_l") : TEXT("thigh_r"), bLeft ? TEXT("calf_l") : TEXT("calf_r"), bLeft ? TEXT("foot_l") : TEXT("foot_r"), P.Ankle[k], P.Knees + Out * 0.12f, FVector::RightVector);
        Limb(bLeft ? TEXT("upperarm_l") : TEXT("upperarm_r"), bLeft ? TEXT("lowerarm_l") : TEXT("lowerarm_r"), bLeft ? TEXT("hand_l") : TEXT("hand_r"), P.Hand[k], Out * 0.7f - Front * 0.6f - Up * 0.3f, -FVector::RightVector);
        const int32 Foot = Ref.FindBoneIndex(bLeft ? TEXT("foot_l") : TEXT("foot_r"));
        const float Flat = P.FlatOf[k] >= 0.f ? P.FlatOf[k] : P.Flat;
        if (Foot != INDEX_NONE && Flat > 0.01f)
        {
            const FQuat Level = Turn(FVector::UpVector, FVector::RightVector, FVector::UpVector, FVector(P.Knees.X, P.Knees.Y, 0.f).GetSafeNormal(UE_SMALL_NUMBER, Front));
            const FQuat Hanging = Turned.Contains(Ref.GetParentIndex(Foot)) ? Turned[Ref.GetParentIndex(Foot)] : Level;
            Turned.Add(Foot, FQuat::Slerp(Hanging, Level, FMath::Clamp(Flat, 0.f, 1.f)));
        }
    }

    if (P.Nod != 0.f || P.Look != 0.f)
    {
        const TPair<const TCHAR*, float> Bones[] = { { TEXT("neck_01"), 0.3f }, { TEXT("neck_02"), 0.6f }, { TEXT("head"), 1.f } };
        for (const TPair<const TCHAR*, float>& B : Bones)
        {
            const int32 i = Ref.FindBoneIndex(B.Key);
            if (i != INDEX_NONE) Turned.Add(i, FQuat(Up, FMath::DegreesToRadians(P.Look * B.Value)) * FQuat(FVector::CrossProduct(Up, Front), FMath::DegreesToRadians(-P.Nod * B.Value)) * Back);
        }
    }

    TArray<FTransform> Now = Rest;
    for (int32 i = 0; i < Rest.Num(); ++i)
    {
        const int32 Parent = Ref.GetParentIndex(i);
        const FTransform Local = Ref.GetRefBonePose()[i];
        if (i == Pelvis)
        {
            Now[i] = FTransform(Back * Rest[i].GetRotation(), Hips);
        }
        else if (Parent != INDEX_NONE)
        {
            Now[i] = Local * Now[Parent];
            if (const FQuat* T = Turned.Find(i))
            {
                Now[i].SetRotation(*T * Rest[i].GetRotation());
            }
        }
        BoneSpaceTransforms[i] = Parent == INDEX_NONE ? Now[i] : Now[i].GetRelativeTransform(Now[Parent]);
    }
    MarkRefreshTransformDirty();
    RefreshBoneTransforms();
}
