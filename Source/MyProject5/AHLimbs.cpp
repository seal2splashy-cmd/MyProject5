// AHLimbs.cpp

#include "AHLimbs.h"
#include "AEnemy.h"
#include "AHArmsSkin.h"
#include "AHFxComponent.h"
#include "AHLeftover.h"
#include "HAL/IConsoleManager.h"
#include "AHMetaHumanSetup.h"
#include "RealismUtils.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "ReferenceSkeleton.h"
#include "Misc/PackageName.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"

namespace
{
    TAutoConsoleVariable<float> CVarGetUp(TEXT("ah.LimbsGetUp"), 0.f, TEXT("Above 0: every arm on the floor gets up after this many seconds. Below 0: none do"));

    // the same numbers as KIND in Tools/build_body_parts_blender.py
    struct FCut { const TCHAR* Slot; const TCHAR* Above; const TCHAR* Below; float Along; };
    const FCut Cuts[AHNumLimbs] = {
        { TEXT("uarm_l"),  TEXT("upperarm_l"), TEXT("lowerarm_l"), 0.40f },
        { TEXT("farm_l"),  TEXT("lowerarm_l"), TEXT("hand_l"),     0.30f },
        { TEXT("thigh_l"), TEXT("thigh_l"),    TEXT("calf_l"),     0.46f },
        { TEXT("shin_l"),  TEXT("calf_l"),     TEXT("foot_l"),     0.24f },
        { TEXT("uarm_r"),  TEXT("upperarm_r"), TEXT("lowerarm_r"), 0.40f },
        { TEXT("farm_r"),  TEXT("lowerarm_r"), TEXT("hand_r"),     0.30f },
        { TEXT("thigh_r"), TEXT("thigh_r"),    TEXT("calf_r"),     0.46f },
        { TEXT("shin_r"),  TEXT("calf_r"),     TEXT("foot_r"),     0.24f },
    };
    const FCut& CutOf(EAHLimb L) { return Cuts[FMath::Clamp(static_cast<int32>(L), 0, AHNumLimbs - 1)]; }

    void Show(USkinnedMeshComponent* Mesh, const FString& Slot, bool bShow)
    {
        const int32 Index = Mesh->GetMaterialIndex(FName(*Slot));
        if (Index != INDEX_NONE)
        {
            Mesh->ShowMaterialSection(Index, 0, bShow, 0);
        }
    }

}

UAHFxComponent* AHLimbs::Fx(const UObject* WorldContext)
{
    APawn* Player = UGameplayStatics::GetPlayerPawn(WorldContext, 0);
    if (!Player)
    {
        return nullptr;
    }
    // by name: his breath's one of these as well, and it isn't blood
    UAHFxComponent* Found = nullptr;
    TInlineComponentArray<UAHFxComponent*> All(Player);
    for (UAHFxComponent* One : All)
    {
        if (One && One->GetFName() != TEXT("BreathFx")) { Found = One; break; }
    }
    if (!Found)
    {
        Found = NewObject<UAHFxComponent>(Player, TEXT("BloodFx"));       // the guns and the fists have their own; this one's for blood
        Found->RegisterComponent();
    }
    return Found;
}

// ------------------------------------------------------------------ the mesh

USkeletalMesh* AHLimbs::Parts()
{
    return AHMetaHuman::LoadSkeletalMesh(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Parts/SKM_AH_BodyParts.SKM_AH_BodyParts")));
}

float AHLimbs::Costs(EAHLimb L) { return (IsArm(L) ? 1.f : 1.4f) * (IsUpper(L) ? 1.f : 0.6f); }
FName AHLimbs::BoneAbove(EAHLimb L) { return FName(CutOf(L).Above); }
FName AHLimbs::BoneBelow(EAHLimb L) { return FName(CutOf(L).Below); }

bool AHLimbs::Where(const USkinnedMeshComponent* Body, EAHLimb L, FVector& OutPoint, FVector& OutDir)
{
    if (!Body || L == EAHLimb::None || Body->GetBoneIndex(BoneAbove(L)) == INDEX_NONE || Body->GetBoneIndex(BoneBelow(L)) == INDEX_NONE)
    {
        return false;
    }
    const FVector A = Body->GetSocketLocation(BoneAbove(L)), B = Body->GetSocketLocation(BoneBelow(L));
    OutPoint = FMath::Lerp(A, B, CutOf(L).Along);
    OutDir = (B - A).GetSafeNormal(UE_SMALL_NUMBER, FVector::DownVector);
    return true;
}

float AHLimbs::TearsAt(EAHLimb L) { return CutOf(L).Along + (IsUpper(L) ? 0.f : 1.f); }

FAHCut AHLimbs::TearPlane(EAHLimb L)
{
    FAHCut Cut;
    if (const FAHFlesh* Flesh = L == EAHLimb::None ? nullptr : FAHFlesh::Get())
    {
        const EAHRegion Region = RegionOf(L);
        const FVector P = Flesh->OnLimb(Region, CutOf(L).Along + (IsUpper(L) ? 0.f : 1.f));
        Cut.N = Flesh->LimbDir(Region, P);
        Cut.D = static_cast<float>(FVector::DotProduct(Cut.N, P));
    }
    return Cut;
}

void AHLimbs::SetSkin(USkinnedMeshComponent* Body, UMaterialInterface* Skin)
{
    const TArray<FName> Slots = Body->GetMaterialSlotNames();
    for (int32 i = 0; i < Slots.Num(); ++i)
    {
        if (Skin && Slots[i].ToString().StartsWith(TEXT("skin_")))
        {
            Body->SetMaterial(i, Skin);
        }
    }
}

void AHLimbs::ShowWhole(USkinnedMeshComponent* Body)
{
    for (const FCut& Cut : Cuts)
    {
        Show(Body, FString(TEXT("stump_")) + Cut.Slot, false);
        Show(Body, FString(TEXT("end_")) + Cut.Slot, false);
    }
}

void AHLimbs::ShowLimb(USkinnedMeshComponent* Mesh, EAHLimb L, bool bOuterGone, bool bEnd, bool bCloth, bool bExact)
{
    Show(Mesh, TEXT("skin_body"), false);
    Show(Mesh, TEXT("cloth_body"), false);
    for (int32 i = 0; i < AHNumLimbs; ++i)
    {
        const EAHLimb P = static_cast<EAHLimb>(i);
        // (an exact cut can go through either side of the place it would have torn: the skin decides, not the slots)
        const bool bPair = P == L || P == Other(L);
        const bool bMine = bExact ? bPair && (IsUpper(P) || !bOuterGone) : P == L || (IsUpper(L) && P == Other(L) && !bOuterGone);
        Show(Mesh, FString(TEXT("skin_")) + Cuts[i].Slot, bMine);
        Show(Mesh, FString(TEXT("cloth_")) + Cuts[i].Slot, bMine && bCloth);
        Show(Mesh, FString(TEXT("end_")) + Cuts[i].Slot, bEnd && P == L);
        Show(Mesh, FString(TEXT("stump_")) + Cuts[i].Slot, bOuterGone && bPair && !IsUpper(P) && (IsUpper(L) || bExact));      // it had already lost the other half
    }
}

void UAHLimbMeshComponent::TakePose(const USkeletalMeshComponent* From)
{
    const USkeletalMesh* Asset = GetSkeletalMeshAsset();
    if (!Asset || !From)
    {
        return;
    }
    const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
    const TArray<FTransform>& CS = From->GetComponentSpaceTransforms();
    Pose = Ref.GetRefBonePose();
    for (int32 i = 1; i < Pose.Num(); ++i)
    {
        const int32 Theirs = From->GetBoneIndex(Ref.GetBoneName(i));
        const int32 Parent = From->GetBoneIndex(Ref.GetBoneName(Ref.GetParentIndex(i)));
        if (CS.IsValidIndex(Theirs) && CS.IsValidIndex(Parent) && CS[Parent].GetScale3D().GetAbsMin() > 0.05 && CS[Theirs].GetScale3D().GetAbsMin() > 0.05)
        {
            FTransform T = CS[Theirs].GetRelativeTransform(CS[Parent]);
            T.SetScale3D(FVector::OneVector);
            Pose[i] = T;
        }
    }
}

// ------------------------------------------------------------------ what's there and what isn't

UAHLimbsComponent::UAHLimbsComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;     // after the pose: the bud sits on the stump
    RawFlesh = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Parts/M_AH_RawFlesh.M_AH_RawFlesh")));
}

void UAHLimbsComponent::Use(USkinnedMeshComponent* Body, UMaterialInterface* Skin, bool bArmsOnly)
{
    Mesh = Body;
    SkinLook = Skin;
    bOnlyArms = bArmsOnly;
    if (Body)
    {
        AHLimbs::SetSkin(Body, Skin);
        Refresh();
    }
}

bool UAHLimbsComponent::IsGone(EAHLimb L) const
{
    if (L == EAHLimb::None)
    {
        return false;
    }
    return Pieces[static_cast<int32>(L)].bGone || (!AHLimbs::IsUpper(L) && Pieces[static_cast<int32>(AHLimbs::Other(L))].bGone);
}

float UAHLimbsComponent::GetGrown(EAHLimb L) const
{
    if (!IsGone(L))
    {
        return 1.f;
    }
    const FPiece& P = Pieces[static_cast<int32>(L)];
    return P.bGone ? P.Grown : Pieces[static_cast<int32>(AHLimbs::Other(L))].Grown;
}

void UAHLimbsComponent::DropStump(EAHLimb L)
{
    TObjectPtr<UAHFleshPiece>& Piece = Stumps[static_cast<int32>(L)];
    if (Piece)
    {
        Piece->DestroyComponent();
        Piece = nullptr;
    }
}

const FAHCut& UAHLimbsComponent::GetCut(EAHRegion Region) const
{
    static const FAHCut None;
    if (Region >= EAHRegion::Trunk) return None;
    const FPiece& Upper = Pieces[static_cast<int32>(AHLimbs::In(Region, true))];
    return Upper.bGone ? Upper.Cut : Pieces[static_cast<int32>(AHLimbs::In(Region, false))].Cut;
}

const FVector& UAHLimbsComponent::GetCutMiddle(EAHRegion Region) const
{
    if (Region >= EAHRegion::Trunk) return FVector::ZeroVector;
    const FPiece& Upper = Pieces[static_cast<int32>(AHLimbs::In(Region, true))];
    return Upper.bGone ? Upper.Middle : Pieces[static_cast<int32>(AHLimbs::In(Region, false))].Middle;
}

bool UAHLimbsComponent::IsThere(EAHRegion Region, const FVector& Modelled) const
{
    const FAHFlesh* Flesh = FAHFlesh::Get();
    if (Region >= EAHRegion::Trunk || !Flesh) return true;
    const EAHLimb Upper = AHLimbs::In(Region, true), Outer = AHLimbs::In(Region, false);
    if (!IsGone(Outer)) return true;
    const FAHCut& Cut = GetCut(Region);
    if (Cut.IsOn()) return FVector::DotProduct(Modelled, Cut.N) < Cut.D + 0.5;
    const float Along = Flesh->AlongLimb(Region, Modelled);
    return Along < (IsGone(Upper) ? CutOf(Upper).Along : 1.f + CutOf(Outer).Along);
}

bool UAHLimbsComponent::GetStump(EAHLimb L, FVector& OutPoint, FVector& OutDir) const
{
    if (L == EAHLimb::None || !IsGone(L)) return false;
    const EAHLimb At = Pieces[static_cast<int32>(L)].bGone ? L : AHLimbs::Other(L);
    if (const UAHFleshPiece* Piece = Stumps[static_cast<int32>(At)])
    {
        OutPoint = Piece->GetMiddle();
        OutDir = Piece->GetOut();
        return true;
    }
    return AHLimbs::Where(Mesh.Get(), At, OutPoint, OutDir);
}

void UAHLimbsComponent::Lose(EAHLimb L, const FAHCut& Cut, const FVector& Near)
{
    USkinnedMeshComponent* Body = Mesh.Get();
    if (L == EAHLimb::None || !Body || (!AHLimbs::IsUpper(L) && IsGone(AHLimbs::Other(L))))
    {
        return;
    }
    const EAHRegion Region = AHLimbs::RegionOf(L);
    UAHFleshPiece* Stump = UAHFleshPiece::Stump(Body, Cut, Region, Near, false, FMath::Rand() % 1000);
    if (!Stump)
    {
        Lose(L);
        return;
    }
    if (AHLimbs::IsUpper(L))
    {
        const EAHLimb Outer = AHLimbs::Other(L);
        DropBud(Outer);
        DropStump(Outer);
        Pieces[static_cast<int32>(Outer)] = FPiece();
    }
    DropBud(L);
    DropStump(L);
    FPiece& P = Pieces[static_cast<int32>(L)];
    P = FPiece();
    P.bGone = true;
    P.Cut = Cut;
    P.Middle = Near;
    Stumps[static_cast<int32>(L)] = Stump;
    // whatever's left of the trouser leg by now, whichever cut was higher
    FAHCut& Leg = Cloth[static_cast<int32>(Region)];
    if (!Leg.IsOn() || FVector::DotProduct(Near, Leg.N) < Leg.D)
    {
        Leg = Cut;
    }
    SetComponentTickEnabled(true);
    Refresh();
}

void UAHLimbsComponent::Lose(EAHLimb L)
{
    if (L == EAHLimb::None || IsGone(L))
    {
        return;
    }
    if (AHLimbs::IsUpper(L))
    {
        const EAHLimb Outer = AHLimbs::Other(L);
        DropBud(Outer);
        DropStump(Outer);
        Pieces[static_cast<int32>(Outer)] = FPiece();           // it's part of this one now
        Pieces[static_cast<int32>(Outer)].bBare = true;
    }
    FPiece& P = Pieces[static_cast<int32>(L)];
    P = FPiece();
    P.bGone = true;
    P.bBare = true;
    SetComponentTickEnabled(true);
    Refresh();
}

void UAHLimbsComponent::Restore()
{
    for (int32 i = 0; i < AHNumLimbs; ++i)
    {
        DropBud(static_cast<EAHLimb>(i));
        DropStump(static_cast<EAHLimb>(i));
        Pieces[i] = FPiece();
    }
    for (FAHCut& Leg : Cloth) Leg = FAHCut();
    Refresh();
}

TArray<EAHLimb> UAHLimbsComponent::TakeGrown()
{
    TArray<EAHLimb> Out = MoveTemp(Finished);
    Finished.Reset();
    return Out;
}

void UAHLimbsComponent::Refresh()
{
    USkinnedMeshComponent* Body = Mesh.Get();
    if (!Body)
    {
        return;
    }
    Show(Body, TEXT("skin_body"), !bOnlyArms);
    Show(Body, TEXT("cloth_body"), !bOnlyArms);
    for (int32 i = 0; i < AHNumLimbs; ++i)
    {
        const EAHLimb L = static_cast<EAHLimb>(i);
        const bool bMine = !bOnlyArms || AHLimbs::IsArm(L);
        const bool bExact = GetCut(AHLimbs::RegionOf(L)).IsOn();        // the skin knows where it ends
        const bool bThere = !IsGone(L) || bExact;
        Show(Body, FString(TEXT("skin_")) + Cuts[i].Slot, bMine && bThere);
        Show(Body, FString(TEXT("cloth_")) + Cuts[i].Slot, bMine && bThere && !Pieces[i].bBare);
        Show(Body, FString(TEXT("stump_")) + Cuts[i].Slot, bMine && Pieces[i].bGone && !Pieces[i].Cut.IsOn());
        Show(Body, FString(TEXT("end_")) + Cuts[i].Slot, false);
    }
    if (!bOnlyArms && !Leader.IsValid() && AHCut::CanCut(Body))
    {
        for (int32 r = 0; r < 4; ++r)
        {
            const EAHRegion Region = static_cast<EAHRegion>(r);
            AHCut::SetCut(Body, Region, GetCut(Region), Cloth[r]);
        }
    }
    if (bOnlyArms)
    {
        // the shoulder the arm hangs from belongs to the body: needed as soon as there's a stump to look at
        Show(Body, TEXT("skin_body"), true);
    }
}

void UAHLimbsComponent::DropBud(EAHLimb L)
{
    const int32 i = static_cast<int32>(L);
    if (Buds[i])
    {
        Buds[i]->DestroyComponent();
        Buds[i] = nullptr;
        BudRaw[i] = nullptr;
    }
    if (Tools[i])
    {
        Tools[i]->DestroyComponent();
        Tools[i] = nullptr;
    }
}

bool UAHLimbsComponent::WillGrow(EAHLimb L) const
{
    return bRegrows && (Reserve < 0.f || Reserve >= AHLimbs::Costs(L) || Pieces[static_cast<int32>(L)].Grown > 0.f);
}

void UAHLimbsComponent::Grow(EAHLimb L, float DeltaTime)
{
    const int32 i = static_cast<int32>(L);
    FPiece& P = Pieces[i];
    USkinnedMeshComponent* Body = Mesh.Get();
    USkeletalMesh* Parts = Body ? AHLimbs::Parts() : nullptr;
    if (!Parts || !bRegrows || P.Since < RegrowDelay || (P.Grown <= 0.f && !WillGrow(L)))
    {
        return;
    }
    const bool bBone = AHArmForm::IsBone(P.Form);
    if (bBone && P.Grown >= 1.f)
    {
        PlaceTool(L);           // that's what it is now
        return;
    }
    if (P.Grown <= 0.f && Reserve >= 0.f && RegrowRate > 0.f)
    {
        Reserve = FMath::Max(0.f, Reserve - AHLimbs::Costs(L));
        UE_LOG(LogTemp, Log, TEXT("[Limbs] %s grows one back, %.2f left in it"), *GetNameSafe(GetOwner()), Reserve);
    }
    P.Grown = FMath::Min(1.f, P.Grown + DeltaTime * RegrowRate / FMath::Max(RegrowSeconds, 0.1f));
    PlaceBud(L);
    if (bBone)
    {
        if (P.Grown >= 1.f) Finished.Add(L);
        return;
    }
    if (P.Grown >= 1.f)
    {
        DropBud(L);
        DropStump(L);
        P.bGone = false;
        P.Cut = FAHCut();
        Finished.Add(L);
        Refresh();
    }
}

void UAHLimbsComponent::PlaceBud(EAHLimb L)
{
    const int32 i = static_cast<int32>(L);
    const FPiece& P = Pieces[i];
    USkinnedMeshComponent* Body = Mesh.Get();
    USkeletalMesh* Parts = Body ? AHLimbs::Parts() : nullptr;
    FVector Point, Dir;
    if (AHArmForm::IsBone(P.Form))
    {
        PlaceTool(L);
        return;
    }
    if (!Parts || !GetStump(L, Point, Dir))
    {
        return;
    }
    if (!Buds[i])
    {
        USkeletalMeshComponent* Bud = NewObject<USkeletalMeshComponent>(GetOwner(), NAME_None, RF_Transient);
        Bud->SetupAttachment(Body);
        Bud->SetSkeletalMeshAsset(Parts);
        Bud->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Bud->SetDisablePostProcessBlueprint(true);
        Bud->SetOnlyOwnerSee(Body->bOnlyOwnerSee);
        Bud->SetVisibleInSceneCaptureOnly(Body->bVisibleInSceneCaptureOnly);
        Bud->SetFirstPersonPrimitiveType(Body->FirstPersonPrimitiveType);
        Bud->LightingChannels = Body->LightingChannels;
        Bud->CastShadow = Body->CastShadow;
        Bud->SetForcedLOD(1);
        Bud->SetBoundsScale(3.f);
        Bud->RegisterComponent();
        Bud->SetLeaderPoseComponent(Body, true);
        AHLimbs::SetSkin(Bud, SkinLook);
        AHLimbs::ShowLimb(Bud, L, false, false, false, P.Cut.IsOn());
        if (P.Cut.IsOn())
        {
            AHCut::SetOnly(Bud, AHLimbs::RegionOf(L), P.Cut);
        }
        if (UMaterialInterface* Raw = RawFlesh.LoadSynchronous())
        {
            BudRaw[i] = UMaterialInstanceDynamic::Create(Raw, this);
            if (P.Cut.IsOn())
            {
                BudRaw[i]->SetScalarParameterValue(TEXT("Only"), static_cast<float>(AHLimbs::RegionOf(L)));
                BudRaw[i]->SetVectorParameterValue(TEXT("From"), FLinearColor(FVector(P.Cut.N * (1. + P.Cut.Rag)).X, FVector(P.Cut.N * (1. + P.Cut.Rag)).Y, FVector(P.Cut.N * (1. + P.Cut.Rag)).Z, P.Cut.D));
            }
            Bud->SetOverlayMaterial(BudRaw[i]);
        }
        Buds[i] = Bud;
        if (!Leader.IsValid())
        {
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, Point, 0.8f, 1200.f);
        }
    }
    // Small and in a hurry at first, then slower; it swells with the pulse
    const float Beat = FMath::Max(0.f, FMath::Sin(P.Since * 8.2f)) * FMath::Max(0.f, FMath::Sin(P.Since * 8.2f));
    const float Size = FMath::Min(1.f, FMath::Lerp(0.10f, 1.f, FMath::Pow(P.Grown, 0.72f)) * (1.f + 0.035f * Beat * (1.f - P.Grown)));
    const FVector Local = Body->GetComponentTransform().InverseTransformPosition(Point);
    Buds[i]->SetRelativeTransform(FTransform(FQuat::Identity, Local * (1.f - Size), FVector(Size)));
    if (BudRaw[i])
    {
        BudRaw[i]->SetScalarParameterValue(TEXT("Raw"), 1.f - FMath::SmoothStep(0.55f, 1.f, P.Grown));
    }
}

void UAHLimbsComponent::SetForm(EAHLimb L, EAHArmForm Form)
{
    FPiece& P = Pieces[static_cast<int32>(L)];
    if (P.bGone && P.Grown <= 0.f && AHLimbs::IsArm(L)) P.Form = Form;
}

void UAHLimbsComponent::Finish(EAHLimb L)
{
    FPiece& P = Pieces[static_cast<int32>(L)];
    if (P.bGone)
    {
        P.Since = FMath::Max(P.Since, RegrowDelay + 0.1f);
        P.Grown = 0.999f;
    }
}

/** Bone doesn't need a pose: it's stuck to the forearm where that ends (Tools/build_arm_forms.py made it to fit there). */
void UAHLimbsComponent::PlaceTool(EAHLimb L)
{
    const int32 i = static_cast<int32>(L);
    const FPiece& P = Pieces[i];
    USkinnedMeshComponent* Body = Mesh.Get();
    USkeletalMesh* Parts = Body ? AHLimbs::Parts() : nullptr;
    if (!Parts || !AHLimbs::IsArm(L))
    {
        return;
    }
    if (!Tools[i])
    {
        const FString Path = FString(TEXT("/Game/AnomalyHunter/Characters/Parts/SM_AH_Arm_")) + (P.Form == EAHArmForm::Club ? TEXT("Club") : TEXT("Spike"));
        UStaticMesh* Bone = FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, *(Path + TEXT(".") + FPackageName::GetShortName(Path))) : nullptr;
        if (!Bone)
        {
            UE_LOG(LogTemp, Warning, TEXT("[Limbs] %s hasn't been imported (Tools/body_parts_ue59.py forms)"), *Path);
            return;
        }
        UStaticMeshComponent* Tool = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
        Tool->SetStaticMesh(Bone);
        Tool->SetupAttachment(Body, FName(Cuts[i].Above));
        Tool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Tool->SetCanEverAffectNavigation(false);
        Tool->SetOnlyOwnerSee(Body->bOnlyOwnerSee);
        Tool->SetVisibleInSceneCaptureOnly(Body->bVisibleInSceneCaptureOnly);
        Tool->SetFirstPersonPrimitiveType(Body->FirstPersonPrimitiveType);
        Tool->LightingChannels = Body->LightingChannels;
        Tool->CastShadow = Body->CastShadow;
        Tool->SetBoundsScale(2.f);
        Tool->RegisterComponent();
        Tools[i] = Tool;
        if (!Leader.IsValid()) AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, Tool->GetComponentLocation(), 0.6f, 900.f);
    }
    // the frame it was made in: down the forearm, the thumb's side, the back of the arm
    const FReferenceSkeleton& Ref = Parts->GetRefSkeleton();
    const FString S = AHLimbs::IsLeft(L) ? TEXT("_l") : TEXT("_r");
    auto At = [&](const FString& Name)
    {
        FTransform T = FTransform::Identity;
        for (int32 b = Ref.FindBoneIndex(FName(*(Name + S))); b != INDEX_NONE; b = Ref.GetParentIndex(b)) T = T * Ref.GetRefBonePose()[b];
        return T;
    };
    const FTransform Elbow = At(TEXT("lowerarm")), Hand = At(TEXT("hand"));
    const FVector X = (Hand.GetLocation() - Elbow.GetLocation()).GetSafeNormal();
    const FVector Y = FVector::VectorPlaneProject(At(TEXT("index_01")).GetLocation() - At(TEXT("pinky_01")).GetLocation(), X).GetSafeNormal();
    const FTransform Made(FRotationMatrix::MakeFromXY(X, Y).ToQuat(), FMath::Lerp(Elbow.GetLocation(), Hand.GetLocation(), static_cast<double>(Cuts[i].Along)));
    // it comes out thin and long, and thickens; and it shoves its way out in jumps
    const float Jump = 0.03f * FMath::Max(0.f, FMath::Sin(P.Since * 5.1f)) * (1.f - P.Grown), G = FMath::Clamp(P.Grown + Jump, 0.02f, 1.f);
    const FVector Size(ToolShows * FMath::Lerp(0.10f, 1.f, FMath::Pow(G, 0.75f)), FMath::Lerp(0.30f, 1.f, FMath::Pow(G, 1.25f)), FMath::Lerp(0.30f, 1.f, FMath::Pow(G, 1.25f)));
    Tools[i]->SetRelativeTransform(FTransform(FQuat::Identity, FVector::ZeroVector, Size) * Made.GetRelativeTransform(Elbow));
}

void UAHLimbsComponent::Follow(const UAHLimbsComponent* Other)
{
    Leader = Other;
    SetComponentTickEnabled(Other != nullptr);
}

void UAHLimbsComponent::Bleed(EAHLimb L, float DeltaTime)
{
    FPiece& P = Pieces[static_cast<int32>(L)];
    FVector Point, Dir;
    UAHFxComponent* Out = P.Grown > 0.f || P.Since > 45.f ? nullptr : AHLimbs::Fx(this);
    if (!Out || !GetStump(L, Point, Dir))
    {
        return;
    }
    const UAHFleshPiece* Stump = Stumps[static_cast<int32>(L)];
    const bool bLeg = !AHLimbs::IsArm(L);
    const float Lasts = (bLeg ? 8.f : 5.5f) * (AHLimbs::IsUpper(L) ? 1.25f : 0.8f);
    Out->Bleed(Stump ? static_cast<const UObject*>(Stump) : this, Point, Dir, Stump, P.Since, Lasts, bLeg ? 1.25f : 0.9f, P.NextSpurt, P.Fed, DeltaTime);
}

void UAHLimbsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (const UAHLimbsComponent* Other = Leader.Get())
    {
        for (int32 i = 0; i < AHNumLimbs; ++i)
        {
            const bool bChanged = Pieces[i].bGone != Other->Pieces[i].bGone || Pieces[i].Form != Other->Pieces[i].Form;
            const bool bBare = Pieces[i].bBare || Other->Pieces[i].bBare;
            Pieces[i] = Other->Pieces[i];
            Pieces[i].bBare = bBare;
            if (bChanged)
            {
                DropBud(static_cast<EAHLimb>(i));
                Refresh();
            }
            if (Pieces[i].bGone && Pieces[i].Grown > 0.f)
            {
                PlaceBud(static_cast<EAHLimb>(i));
            }
        }
        return;
    }
    bool bAny = false;
    for (int32 i = 0; i < AHNumLimbs; ++i)
    {
        if (Pieces[i].bGone)
        {
            bAny = true;
            Pieces[i].Since += DeltaTime;
            Bleed(static_cast<EAHLimb>(i), DeltaTime);
            Grow(static_cast<EAHLimb>(i), DeltaTime);
        }
    }
    if (!bAny)
    {
        SetComponentTickEnabled(false);
    }
}

// ------------------------------------------------------------------ a head

AAHTornHead::AAHTornHead()
{
    PrimaryActorTick.bCanEverTick = true;
    Ball = CreateDefaultSubobject<USphereComponent>(TEXT("Ball"));
    RootComponent = Ball;
    Ball->InitSphereRadius(8.6f);
    Ball->SetCollisionProfileName(TEXT("Ragdoll"));
    Ball->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    Ball->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    Ball->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
    Ball->SetNotifyRigidBodyCollision(true);
    Ball->SetAngularDamping(1.6f);
    Ball->SetCanEverAffectNavigation(false);
    Face = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Face"));
    Face->SetupAttachment(Ball);
    Face->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Face->SetGenerateOverlapEvents(false);
}

AAHTornHead* AAHTornHead::Off(AActor* Owner, USkeletalMeshComponent* Body, USkeletalMeshComponent* Head, const FAHCut& Cut, const FVector& Near, const FVector& Velocity)
{
    UWorld* World = Owner ? Owner->GetWorld() : nullptr;
    USkeletalMesh* Asset = Head ? Head->GetSkeletalMeshAsset() : nullptr;
    if (!World || !Asset || !Body)
    {
        return nullptr;
    }
    // it keeps the face it was modelled with: nobody's pulling at it any more
    const FTransform Out = FAHFlesh::ToModel(Body, TEXT("head")).Inverse();
    const FVector Middle = FVector(Asset->GetComposedRefPoseMatrix(TEXT("head")).GetOrigin()) + FVector(0.f, 1.5f, 6.5f);
    const FTransform At(Out.GetRotation(), Out.TransformPosition(Middle));
    AAHTornHead* New = World->SpawnActorDeferred<AAHTornHead>(StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!New)
    {
        return nullptr;
    }
    New->Face->SetSkeletalMeshAsset(Asset);
    New->Face->SetDisablePostProcessBlueprint(true);
    New->Face->SetRelativeLocation(-Middle);
    New->FinishSpawning(At);
    AHCut::Copy(New->Face, Head);
    AHCut::SetOnly(New->Face, EAHRegion::Neck, Cut);
    New->Opening = UAHFleshPiece::Stump(New->Face, Cut, EAHRegion::Neck, Near, true, FMath::Rand() % 1000);
    New->Ball->SetSimulatePhysics(true);
    New->Ball->SetMassOverrideInKg(NAME_None, 5.f);
    New->Ball->SetPhysicsLinearVelocity(Velocity);
    New->Ball->SetPhysicsAngularVelocityInDegrees(FVector::CrossProduct(FVector::UpVector, Velocity).GetSafeNormal() * FMath::FRandRange(160.f, 380.f) + FMath::VRand() * 80.f);
    New->Ball->OnComponentHit.AddDynamic(New, &AAHTornHead::OnHit);
    New->SetLifeSpan(180.f);
    return New;
}

void AAHTornHead::OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const float Hard = FMath::Clamp(static_cast<float>(NormalImpulse.Size()) / 5.f / 450.f, 0.f, 1.f);
    if (Now - LastThud < 0.18f || Hard < 0.12f)
    {
        return;
    }
    LastThud = Now;
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Hit.ImpactPoint, Hard, 2000.f);
    if (UAHFxComponent* Out = AHLimbs::Fx(this))
    {
        Out->Blood(Hit.ImpactPoint, Hit.ImpactNormal * 80.f, 3, 0.9f);
    }
    AEnemy::ReportNoise(this, Hit.ImpactPoint, FMath::Lerp(200.f, 1200.f, Hard), nullptr);
}

void AAHTornHead::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Age += DeltaTime;
    if (!bSolid && Age > 0.4f)
    {
        bSolid = true;
        Ball->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
    }
    NextDrip -= DeltaTime;
    if (!Opening || Age > 14.f || NextDrip > 0.f)
    {
        return;
    }
    NextDrip = FMath::Lerp(0.10f, 1.4f, FMath::Min(Age / 9.f, 1.f)) * FMath::FRandRange(0.7f, 1.4f);
    if (UAHFxComponent* Out = AHLimbs::Fx(this))
    {
        const FVector P = Opening->GetMiddle();
        Out->Blood(P, Opening->GetOut() * FMath::Lerp(90.f, 10.f, FMath::Min(Age / 3.f, 1.f)), Age < 1.5f ? 4 : 1, 0.5f);
        if (!bPooled && Age > 2.f && Ball->GetPhysicsLinearVelocity().SizeSquared() < 400.f)
        {
            bPooled = true;
            Out->Pool(P + FVector(0.f, 0.f, 12.f), FMath::FRandRange(12.f, 19.f), 6.f);
        }
    }
}

// ------------------------------------------------------------------ the bit that came off

AAHTornLimb::AAHTornLimb()
{
    PrimaryActorTick.bCanEverTick = true;
    Mesh = CreateDefaultSubobject<UAHLimbMeshComponent>(TEXT("Limb"));
    RootComponent = Mesh;
    Mesh->SetDisablePostProcessBlueprint(true);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}

AAHTornLimb* AAHTornLimb::TearFrom(AActor* Owner, USkeletalMeshComponent* From, EAHLimb L, UMaterialInterface* Skin, bool bOuterGone, const FVector& Velocity,
    const FAHCut* Cut, const FVector* Near)
{
    UWorld* World = Owner ? Owner->GetWorld() : nullptr;
    USkeletalMesh* Parts = AHLimbs::Parts();
    if (!World || !From || !Parts || L == EAHLimb::None)
    {
        return nullptr;
    }
    const FTransform At = From->GetComponentTransform();
    AAHTornLimb* Limb = World->SpawnActorDeferred<AAHTornLimb>(StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Limb)
    {
        return nullptr;
    }
    Limb->Limb = L;
    UAHLimbMeshComponent* M = Limb->Mesh;
    M->SetSkeletalMeshAsset(Parts);
    if (UPhysicsAsset* Bodies = From->GetPhysicsAsset())
    {
        M->SetPhysicsAsset(Bodies);
    }
    M->SetAnimInstanceClass(UAHPoseCopyAnimInstance::StaticClass());
    M->TakePose(From);
    Limb->FinishSpawning(At);

    const EAHRegion Region = AHLimbs::RegionOf(L);
    if (Cut)
    {
        // every cut and all the blood that was on it goes with it
        AHLimbs::ShowWhole(M);
        AHCut::Copy(M, From);
        AHLimbs::ShowLimb(M, L, bOuterGone, false, true, true);
        AHCut::SetOnly(M, Region, *Cut);
    }
    else
    {
        AHLimbs::SetSkin(M, Skin);
        AHLimbs::ShowLimb(M, L, bOuterGone, true, true);
        M->SetOverlayMaterial(From->GetOverlayMaterial());
    }
    M->TickAnimation(0.f, false);
    M->RefreshBoneTransforms();
    M->UpdateKinematicBonesToAnim(M->GetComponentSpaceTransforms(), ETeleportType::ResetPhysics, true);

    // Only this limb's bodies exist as far as the world is concerned; the joint to the rest of him is what broke
    M->SetCollisionProfileName(TEXT("Ragdoll"));
    M->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    M->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    M->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);      // it starts inside the body it came off: not till it's clear of it
    Limb->Root = AHLimbs::BoneAbove(L);
    if (!M->GetBodyInstance(Limb->Root))
    {
        Limb->Root = AHLimbs::BoneBelow(L);
    }
    for (int32 i = 0; i < M->Bodies.Num(); ++i)
    {
        FBodyInstance* Body = M->Bodies[i];
        const FName Bone = Body && Body->GetBodySetup() ? Body->GetBodySetup()->BoneName : NAME_None;
        const bool bMine = Bone == Limb->Root || M->BoneIsChildOf(Bone, Limb->Root);
        if (Body && !bMine)
        {
            Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
    }
    M->SetAllBodiesBelowSimulatePhysics(Limb->Root, true, true);
    M->SetAllBodiesBelowPhysicsBlendWeight(Limb->Root, 1.f, false, true);
    M->bBlendPhysics = true;
    M->BreakConstraint(FVector::ZeroVector, M->GetSocketLocation(Limb->Root), Limb->Root);
    M->SetNotifyRigidBodyCollision(true);
    M->OnComponentHit.AddDynamic(Limb, &AAHTornLimb::OnHit);
    M->SetAllPhysicsLinearVelocity(Velocity);
    for (FBodyInstance* Body : M->Bodies)
    {
        if (Body && Body->IsInstanceSimulatingPhysics())
        {
            Body->LinearDamping = 0.1f;
            Body->AngularDamping = 1.5f;
            Body->UpdateDampingProperties();
        }
    }
    Limb->Grip = AHLimbs::IsArm(L) ? (AHLimbs::IsLeft(L) ? TEXT("lowerarm_l") : TEXT("lowerarm_r")) : (AHLimbs::IsLeft(L) ? TEXT("calf_l") : TEXT("calf_r"));
    if (bOuterGone || !M->GetBodyInstance(Limb->Grip) || (Limb->Root != Limb->Grip && !M->BoneIsChildOf(Limb->Grip, Limb->Root)))
    {
        Limb->Grip = Limb->Root;
    }
    Limb->SkinLook = Skin;
    if (const AEnemy* Whose = Cast<AEnemy>(Owner)) Limb->Meat = Whose->GetMeat();
    Limb->bWhole = !bOuterGone;
    // some of them aren't finished
    Limb->GetsUpAt = FMath::FRand() < 0.4f ? FMath::FRandRange(28.f, 75.f) : -1.f;
    if (Cut && Near)
    {
        Limb->CutAt = *Cut;
        Limb->CutMiddle = *Near;
        Limb->Opening = UAHFleshPiece::Stump(M, *Cut, Region, *Near, true, FMath::Rand() % 1000);
        const UAHLimbsComponent* Was = Owner->FindComponentByClass<UAHLimbsComponent>();
        if (Was && Was->GetCut(Region).IsOn())
        {
            Limb->bWhole = false;
            UAHFleshPiece::Stump(M, Was->GetCut(Region), Region, Was->GetCutMiddle(Region), false, FMath::Rand() % 1000);     // it had already lost the end of it
        }
    }
    Limb->SetLifeSpan(180.f);
    return Limb;
}

bool AAHTornLimb::GetEnd(FVector& OutPoint, FVector& OutDir) const
{
    if (Opening)
    {
        OutPoint = Opening->GetMiddle();
        OutDir = -Opening->GetOut();
        return true;
    }
    return AHLimbs::Where(Mesh, Limb, OutPoint, OutDir);
}

FVector AAHTornLimb::GetGripPoint() const
{
    const FName End = AHLimbs::BoneBelow(AHLimbs::IsUpper(Limb) && Grip != Root ? AHLimbs::Other(Limb) : Limb);
    return FMath::Lerp(Mesh->GetSocketLocation(Grip), Mesh->GetSocketLocation(End), 0.84f);
}

FVector AAHTornLimb::GetAxis() const
{
    return (Mesh->GetSocketLocation(Grip) - GetGripPoint()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
}

void AAHTornLimb::SetHeld(bool bNow)
{
    bHeld = bNow;
    SetLifeSpan(bNow ? 0.f : 180.f);
    Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
}

void AAHTornLimb::SetJammed(bool bNow)
{
    SetLifeSpan(bNow ? 0.f : 180.f);
    Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic, bNow ? ECR_Ignore : ECR_Block);
    Mesh->SetCollisionResponseToChannel(ECC_WorldStatic, bNow ? ECR_Ignore : ECR_Block);
}

FVector AAHTornLimb::GetFarPoint(FName& OutBone) const
{
    if (Grip == Root)
    {
        // half of one: the same bone at both ends
        OutBone = Grip;
        return FMath::Lerp(Mesh->GetSocketLocation(Grip), Mesh->GetSocketLocation(AHLimbs::BoneBelow(Limb)), 0.12f);
    }
    OutBone = Root;
    return FMath::Lerp(Mesh->GetSocketLocation(Grip), Mesh->GetSocketLocation(Root), 0.28f);
}

void AAHTornLimb::Throw(const FVector& Velocity, AActor* By)
{
    ThrownBy = By;
    ThrownAt = static_cast<float>(GetWorld()->GetTimeSeconds());
    Mesh->SetAllPhysicsLinearVelocity(Velocity);
    Mesh->SetAllPhysicsAngularVelocityInDegrees(FVector::CrossProduct(FVector::UpVector, Velocity.GetSafeNormal()) * FMath::FRandRange(500.f, 900.f));
    Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void AAHTornLimb::OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const float Speed = static_cast<float>(Mesh->GetPhysicsLinearVelocity(Grip).Size());
    if (Now - LastThud < 0.22f || Speed < 90.f)
    {
        return;
    }
    LastThud = Now;
    const float Hard = FMath::Clamp(Speed / 700.f, 0.1f, 1.f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Hit.ImpactPoint, Hard, 2000.f);
    if (UAHFxComponent* Out = AHLimbs::Fx(this))
    {
        Out->Blood(Hit.ImpactPoint, Hit.ImpactNormal * 90.f, 3, 0.9f);
    }
    if (AEnemy* Enemy = Cast<AEnemy>(OtherActor))
    {
        if (Now - ThrownAt < 2.f)
        {
            UGameplayStatics::ApplyPointDamage(Enemy, ThrownDamage * Hard * (AHLimbs::IsArm(Limb) ? 1.f : 1.6f), Mesh->GetPhysicsLinearVelocity(Grip).GetSafeNormal(), Hit,
                nullptr, ThrownBy.Get(), UDamageType::StaticClass());
            Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
        }
        return;
    }
    if (!bHeld)
    {
        // They come to look. That's what it's for.
        AEnemy::ReportNoise(this, Hit.ImpactPoint, FMath::Lerp(250.f, 1500.f, Hard), ThrownBy.Get());
    }
}

void AAHTornLimb::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Age += DeltaTime;
    if (!bSolid && Age > 0.5f)
    {
        bSolid = true;
        Mesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
    }
    NextDrip -= DeltaTime;
    if (Age < 14.f && NextDrip <= 0.f)
    {
        FVector Point, Dir;
        UAHFxComponent* Out = AHLimbs::Fx(this);
        const bool bWhere = GetEnd(Point, Dir);
        if (Out && bWhere)
        {
            Out->Blood(Point - Dir * 2.f, Dir * -FMath::Lerp(80.f, 8.f, FMath::Min(Age / 3.f, 1.f)), Age < 1.5f ? 3 : 1, 0.5f);
        }
        if (Out && bWhere && !bPooled && Age > 2.2f && !bHeld && Mesh->GetPhysicsLinearVelocity(Grip).SizeSquared() < 900.f)
        {
            bPooled = true;
            Out->Pool(Point + FVector(0.f, 0.f, 12.f), FMath::FRandRange(9.f, 15.f), 5.f);
        }
        NextDrip = FMath::Lerp(0.12f, 1.6f, FMath::Min(Age / 10.f, 1.f)) * FMath::FRandRange(0.7f, 1.4f);
    }
    const float Forced = CVarGetUp.GetValueOnGameThread(), At = Forced > 0.f ? Forced : Forced < 0.f ? -1.f : GetsUpAt;
    if (At > 0.f && Age > At && CanGetUp() && Mesh->GetPhysicsLinearVelocity(Grip).SizeSquared() < 400. && AAHLeftover::Count(GetWorld()) < 7)
    {
        if (AAHLeftover::GetUp(this)) return;
    }
    // the nerves haven't been told yet
    NextTwitch -= DeltaTime;
    if (Age < 26.f && NextTwitch <= 0.f)
    {
        NextTwitch = FMath::FRandRange(0.25f, 1.1f) * FMath::Lerp(1.f, 4.f, Age / 26.f);
        const float K = FMath::Lerp(1.f, 0.35f, Age / 26.f);
        const FName Tip = AHLimbs::BoneBelow(AHLimbs::IsUpper(Limb) ? AHLimbs::Other(Limb) : Limb);
        if (Mesh->GetBodyInstance(Tip))
        {
            Mesh->AddAngularImpulseInDegrees(FMath::VRand() * 700.f * K, Tip, true);
            Mesh->AddImpulse(FVector(0.f, 0.f, 45.f * K) + FMath::VRand() * 25.f * K, Tip, true);
        }
    }
}
