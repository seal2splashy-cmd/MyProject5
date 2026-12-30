// OperatorArmsComponent.cpp

#include "OperatorArmsComponent.h"
#include "AHArmsSkin.h"
#include "AHDying.h"
#include "AHLimbs.h"
#include "AHGaitData.h"

#include "AHArmForm.h"
#include "AGun.h"
#include "BodycamTorchComponent.h"
#include "Components/LightComponent.h"
#include "UObject/UObjectIterator.h"
#include "AHMetaHumanSetup.h"
#include "AEnemy.h"
#include "EngineUtils.h"
#include "GrappleComponent.h"
#include "MeleeCombatComponent.h"
#include "MyFPSPawn.h"
#include "MeleeWeapon.h"

#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "DrawDebugHelpers.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/World.h"
#include "EngineModule.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "ReferenceSkeleton.h"
#include "RendererInterface.h"
#include "RenderingThread.h"

UOperatorArmsComponent::UOperatorArmsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// after the pawn (camera), the gun's sway and the melee weapon's physics have all updated
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;

	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	CastShadow = false;
	bCastDynamicShadow = false;
	SetOnlyOwnerSee(true);
	BoundsScale = 3.f;   // the posed arms leave the reference-pose bounds; don't let them get culled

	OperatorMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(
		TEXT("/Game/Generated/Operator/SK_AH_ContainmentOperator_FP.SK_AH_ContainmentOperator_FP")));
	MeshyArmsMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(
		TEXT("/Game/Generated/Operator/SK_AH_OperatorArms_Meshy.SK_AH_OperatorArms_Meshy")));
	GloveMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
		TEXT("/Game/AnomalyHunter/Characters/Materials/MI_AH_TacticalGlove.MI_AH_TacticalGlove")));
}

// ------------------------------------------------------------------ setup

bool UOperatorArmsComponent::SelectMesh(USkeletalMesh*& OutMesh, FAHMetaHumanProfile* OutProfile, bool& bOutMetaHuman)
{
	OutMesh = nullptr;
	bOutMetaHuman = false;

	// 1. The MetaHuman Operator body (real hands)
	if (bPreferMetaHuman && OutProfile && AHMetaHuman::FindProfile(MetaHumanProfile, *OutProfile))
	{
		if (USkeletalMesh* Body = AHMetaHuman::LoadSkeletalMesh(OutProfile->Body))
		{
			OutMesh = Body;
			bOutMetaHuman = true;
			return true;
		}
	}

	// 2. The Meshy arms if they're imported (checked first so a missing package doesn't log a load
	//    warning), else 3. the original operator arms. Same skeleton.
	if (bPreferMeshyArms && !MeshyArmsMesh.IsNull() &&
		FPackageName::DoesPackageExist(MeshyArmsMesh.ToSoftObjectPath().GetLongPackageName()))
	{
		OutMesh = MeshyArmsMesh.LoadSynchronous();
	}
	if (!OutMesh && !OperatorMesh.IsNull() &&
		FPackageName::DoesPackageExist(OperatorMesh.ToSoftObjectPath().GetLongPackageName()))
	{
		OutMesh = OperatorMesh.LoadSynchronous();
	}
	return OutMesh != nullptr;
}

bool UOperatorArmsComponent::InitOperatorArms()
{
	bReady = false;
	bShortKept = false;
	LongerNow = 0.f;
	ClearMetaHumanExtras();

	FAHMetaHumanProfile Profile;
	USkeletalMesh* MeshAsset = nullptr;
	bool bMetaHuman = false;
	if (!SelectMesh(MeshAsset, &Profile, bMetaHuman))
	{
		UE_LOG(LogTemp, Log, TEXT("OperatorArms: no MetaHuman '%s' and %s isn't imported - using the old arms."),
			*MetaHumanProfile, *OperatorMesh.ToString());
		SetVisibility(false);
		return false;
	}

	SetSkinnedAssetAndUpdate(MeshAsset, true);
	UE_LOG(LogTemp, Log, TEXT("OperatorArms: using %s%s"), *MeshAsset->GetName(),
		bMetaHuman ? TEXT(" (MetaHuman body, first-person)") : TEXT(""));

	if (!CalibrateRig())
	{
		if (bMetaHuman)
		{
			// A MetaHuman that doesn't calibrate shouldn't cost the player their arms: fall back.
			UE_LOG(LogTemp, Warning, TEXT("OperatorArms: MetaHuman body didn't calibrate - trying the old arms."));
			const bool bSavedPrefer = bPreferMetaHuman;
			bPreferMetaHuman = false;
			const bool bOk = InitOperatorArms();
			bPreferMetaHuman = bSavedPrefer;
			return bOk;
		}
		SetVisibility(false);
		return false;
	}

	if (bMetaHuman)
	{
		ApplyMetaHumanExtras(Profile);
	}
	ApplyFirstPersonRendering();

	bReady = true;
	Source[0] = Source[1] = -1;
	ResetDynamics();
	SetVisibility(true);
	UpdateBody(0.f);
	return true;
}

void UOperatorArmsComponent::ClearMetaHumanExtras()
{
	TArray<USceneComponent*> Old;
	for (USceneComponent* Comp : Followers)
	{
		Old.Add(Comp);
	}
	AHMetaHuman::DestroyComponents(Old);
	Followers.Reset();
	Hair[0] = Hair[1] = nullptr;
	ShownSweat = -1.f;

	for (const FName& Bone : HiddenBones)
	{
		UnHideBoneByName(Bone);
	}
	HiddenBones.Reset();
	EmptyOverrideMaterials();
	SetForcedLOD(0);
	if (Skin)
	{
		Skin->DestroyComponent();
		Skin = nullptr;
		bHideSkin = false;
		MarkRenderStateDirty();
	}
}

// The body as a normal skeletal mesh on top of this one, so its own muscle/skin correctives run (AHArmsSkin.h).
void UOperatorArmsComponent::MakeSkin()
{
	USkeletalMesh* Body = Cast<USkeletalMesh>(GetSkinnedAsset());
	if (!bBodyCorrectives || Skin || !GetOwner() || !Body)
	{
		return;
	}
	if (!Body->GetPostProcessAnimBlueprint())
	{
		UE_LOG(LogTemp, Log, TEXT("OperatorArms: %s has no body correctives - using the hand-made helper joints."), *Body->GetName());
		return;
	}
	UAHArmsSkinComponent* New = NewObject<UAHArmsSkinComponent>(GetOwner(), NAME_None, RF_Transient);
	New->SetupAttachment(this);
	// the same body, but the arms come off (AHLimbs.h)
	UAHLimbsComponent* Limbs = GetOwner()->FindComponentByClass<UAHLimbsComponent>();
	USkeletalMesh* Parts = Limbs ? AHLimbs::Parts() : nullptr;
	const bool bParts = Parts && Parts->GetPostProcessAnimBlueprint() && AHMetaHuman::SkeletonsCompatible(Parts->GetSkeleton(), Body->GetSkeleton());
	UMaterialInterface* OwnSkin = Body->GetMaterials().Num() > 0 ? Body->GetMaterials()[0].MaterialInterface : nullptr;
	New->SetSkeletalMeshAsset(bParts ? Parts : Body);
	New->SetAnimInstanceClass(UAHPoseCopyAnimInstance::StaticClass());
	New->SetOnlyOwnerSee(true);
	New->SetForcedLOD(1);
	New->RegisterComponent();
	if (!New->HasCorrectives())
	{
		UE_LOG(LogTemp, Warning, TEXT("OperatorArms: the body correctives (%s) didn't start - using the hand-made helper joints."),
			*Body->GetPostProcessAnimBlueprint()->GetName());
		New->DestroyComponent();
		return;
	}
	if (bParts)
	{
		Limbs->Use(New, OwnSkin, true);
	}
	Skin = New;
	bHideSkin = true;           // this component keeps solving, the skin is what gets drawn
	MarkRenderStateDirty();
	SkinLogTimer = 2.f;
	UE_LOG(LogTemp, Log, TEXT("OperatorArms: skin and muscle correctives on (%s)"), *Body->GetPostProcessAnimBlueprint()->GetName());
}

// The skin is a 4K virtual texture: only the tiles on screen are loaded, so an arm swinging into view used to show
// soft tiles for a few frames that then popped sharp. Asking for all of them now and then keeps them in the pool
// (3 maps, about 85 tiles each).
void UOperatorArmsComponent::KeepSkinTexturesLoaded(float Dt)
{
	SkinTextureTimer -= Dt;
	const UWorld* World = GetWorld();
	if (!bKeepSkinTexturesLoaded || SkinTextureTimer > 0.f || !World)
	{
		return;
	}
	SkinTextureTimer = 0.1f;
	const UMeshComponent* Drawn = Skin ? static_cast<const UMeshComponent*>(Skin.Get()) : this;
	const ERHIFeatureLevel::Type Level = World->GetFeatureLevel();
	const UMaterialInterface* Last = nullptr;
	for (int32 Slot = 0; Slot < FMath::Min(Drawn->GetNumMaterials(), 9); ++Slot)      // the skin comes first
	{
		const UMaterialInterface* Material = Drawn->GetMaterial(Slot);
		if (Material == Last)
		{
			continue;
		}
		Last = Material;
		const FMaterialRenderProxy* Proxy = Material ? Material->GetRenderProxy() : nullptr;
		if (Proxy)
		{
			ENQUEUE_RENDER_COMMAND(AHKeepSkinLoaded)([Proxy, Level](FRHICommandListImmediate&)
			{
				GetRendererModule().RequestVirtualTextureTiles(Proxy, FVector2D(4096.0, 4096.0), Level);
			});
		}
	}
}

void UOperatorArmsComponent::SetFlesh(int32 Bone, float Girth)
{
	if (Skin)
	{
		Skin->SetGirth(Bone, Girth);
	}
	else if (BoneSpaceTransforms.IsValidIndex(Bone))
	{
		BoneSpaceTransforms[Bone].SetScale3D(FVector(1.f, Girth, Girth));
	}
}

void UOperatorArmsComponent::ApplyMetaHumanExtras(const FAHMetaHumanProfile& Profile)
{
	// Fingers can be stripped from lower LODs: keep LOD0 (it's one mesh, right in front of the eye)
	SetForcedLOD(1);
	MakeSkin();
	MakeHair();

	// Nothing above the collar or below the belt: hide those bones (and their children)
	for (const FName& Bone : FirstPersonHiddenBones)
	{
		if (!Bone.IsNone() && GetBoneIndex(Bone) != INDEX_NONE)
		{
			HideBoneByName(Bone, PBO_None);
			if (Skin)
			{
				Skin->HideBoneByName(Bone, PBO_None);
			}
			HiddenBones.Add(Bone);
		}
	}

	// Gloved hands: the skin you can see is the hands (sleeves cover the arms), so the glove
	// material goes on the body's skin slots.
	if (bGloveHands)
	{
		UMaterialInterface* Glove = AHMetaHuman::LoadMaterial(Profile.BodyMaterialOverride);
		if (!Glove && !GloveMaterial.IsNull())
		{
			Glove = AHMetaHuman::LoadMaterial(GloveMaterial.ToSoftObjectPath());
		}
		if (Glove)
		{
			for (int32 Slot = 0; Slot < GetNumMaterials(); ++Slot)
			{
				SetMaterial(Slot, Glove);
				if (Skin)
				{
					Skin->SetMaterial(Slot, Glove);
				}
			}
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("OperatorArms: no glove material yet (run Tools/build_metahuman_gear_materials_ue59.py) - bare hands."));
		}
	}

	if (bShowClothing && GetOwner())
	{
		AHMetaHuman::FFollowerOptions Options;
		Options.bFace = false;          // the head is hidden in first person
		Options.bClothing = true;
		Options.bGrooms = false;        // grooms aren't supported by first-person rendering
		Options.bOnlyOwnerSee = true;
		Options.bCastShadow = false;
		Options.bFirstPerson = bFirstPersonRendering;
		Options.ForcedLOD = 1;
		TArray<USceneComponent*> Made;
		AHMetaHuman::AddFollowers(GetOwner(), Skin ? static_cast<USkinnedMeshComponent*>(Skin.Get()) : this, Profile, Options, Made);
		for (USceneComponent* Comp : Made)
		{
			Followers.Add(Comp);
		}
	}
}

void UOperatorArmsComponent::ApplyFirstPersonRendering()
{
	const bool bOwnChannel = bFirstPersonRendering && bFirstPersonLightingChannel;
	SetFirstPersonPrimitiveType(bFirstPersonRendering ? EFirstPersonPrimitiveType::FirstPerson : EFirstPersonPrimitiveType::None);
	SetLightingChannels(!bOwnChannel, bOwnChannel, false);
	if (Skin)
	{
		Skin->SetFirstPersonPrimitiveType(bFirstPersonRendering ? EFirstPersonPrimitiveType::FirstPerson : EFirstPersonPrimitiveType::None);
		Skin->SetLightingChannels(!bOwnChannel, bOwnChannel, false);
	}
	for (USceneComponent* Comp : Followers)
	{
		if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp))
		{
			Prim->SetFirstPersonPrimitiveType(bFirstPersonRendering ? EFirstPersonPrimitiveType::FirstPerson : EFirstPersonPrimitiveType::None);
			Prim->SetLightingChannels(!bOwnChannel, bOwnChannel, false);
		}
	}
	if (bOwnChannel)
	{
		// every light already in the level also lights channel 1 (the torch keeps to channel 0: its spill
		// copy lights the first-person meshes at the right strength)
		if (UWorld* World = GetWorld())
		{
			for (TObjectIterator<ULightComponent> It; It; ++It)
			{
				ULightComponent* Light = *It;
				if (Light && Light->GetWorld() == World && !Light->IsA<UBodycamTorchComponent>()
					&& !Light->GetName().StartsWith(TEXT("TorchFirstPerson")) && Light->GetName() != TEXT("MuzzleLight") && Light->GetName() != TEXT("HandsFlash") && Light->GetName() != TEXT("DarkEyes"))
				{
					Light->SetLightingChannels(true, true, Light->LightingChannels.bChannel2);
				}
			}
		}
	}
}

void UOperatorArmsComponent::OnVisibilityChanged()
{
	Super::OnVisibilityChanged();
	const bool bShow = GetVisibleFlag();
	if (IsValid(Skin))
	{
		Skin->SetVisibility(bShow);
	}
	for (USceneComponent* Comp : Followers)
	{
		if (IsValid(Comp))
		{
			Comp->SetVisibility(bShow);
		}
	}
}

void UOperatorArmsComponent::SetSources(AGun* InGun, UMeleeCombatComponent* InMelee)
{
	Gun = InGun;
	Melee = InMelee;
}

bool UOperatorArmsComponent::CalibrateRig()
{
	const USkinnedAsset* Asset = GetSkinnedAsset();
	if (!Asset)
	{
		return false;
	}

	// Reference pose in component space
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	const TArray<FTransform>& Local = Ref.GetRefBonePose();
	TArray<FTransform> CS;
	CS.SetNum(Local.Num());
	for (int32 i = 0; i < Local.Num(); ++i)
	{
		const int32 Parent = Ref.GetParentIndex(i);
		CS[i] = (Parent == INDEX_NONE) ? Local[i] : Local[i] * CS[Parent];
	}
	auto BonePos = [&](FName Bone) -> FVector
	{
		const int32 BoneIdx = Ref.FindBoneIndex(Bone);
		return (BoneIdx == INDEX_NONE) ? FVector::ZeroVector : CS[BoneIdx].GetLocation();
	};

	// Which skeleton is it? The old FP rigs have a separate wrist bone; the MetaHuman / UE5
	// full-body skeleton has no wrist bone (hand_X is the wrist) and does have a pelvis + neck.
	const bool bHasLegacyWrist = Ref.FindBoneIndex(TEXT("wrist_r")) != INDEX_NONE;
	bFullBody = !bHasLegacyWrist && Ref.FindBoneIndex(TEXT("pelvis")) != INDEX_NONE
		&& Ref.FindBoneIndex(TEXT("hand_r")) != INDEX_NONE;

	TArray<FString> Missing;
	auto Find = [&](const FString& Name, FTransform& OutT)
	{
		const int32 BoneIdx = Ref.FindBoneIndex(FName(*Name));
		if (BoneIdx == INDEX_NONE)
		{
			Missing.Add(Name);
			OutT = FTransform::Identity;
			return;
		}
		OutT = CS[BoneIdx];
	};

	static const TCHAR* DigitNames[NumDigits] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb") };
	FVector DigitHead[2][NumDigits][3];
	FVector DigitBase[2][NumDigits];   // where each digit's chain starts (metacarpal or hand)

	for (int32 Side = 0; Side < 2; ++Side)
	{
		const TCHAR* X = (Side == 0) ? TEXT("r") : TEXT("l");
		FArmRig& A = Arms[Side];
		auto Name = [X](const TCHAR* Base) { return FString::Printf(TEXT("%s_%s"), Base, X); };

		A.Clav  = FName(*Name(TEXT("clavicle")));
		A.Upper = FName(*Name(TEXT("upperarm")));
		A.Lower = FName(*Name(TEXT("lowerarm")));
		A.Hand  = FName(*Name(TEXT("hand")));
		A.NumTwists = 0;

		FTransform TC, TU, TL, TT, TW, TH;
		Find(A.Clav.ToString(), TC);
		Find(A.Upper.ToString(), TU);
		Find(A.Lower.ToString(), TL);
		Find(A.Hand.ToString(), TH);

		if (bFullBody)
		{
			// No wrist bone: the hand bone sits on the wrist joint. Its twist bones are leaf children of
			// lowerarm_X, each taking a share of the hand's roll by how far down the forearm it is.
			A.Wrist = A.Hand;
			TW = TH;
			const FName TwistCandidates[] = { FName(*Name(TEXT("lowerarm_twist_01"))), FName(*Name(TEXT("lowerarm_twist_02"))),
				FName(*Name(TEXT("lowerarm_twist_03"))) };
			A.Twist = NAME_None;
			for (const FName& TwistName : TwistCandidates)
			{
				const int32 BoneIdx = Ref.FindBoneIndex(TwistName);
				if (BoneIdx != INDEX_NONE && A.NumTwists < FArmRig::MaxTwists)
				{
					A.Twists[A.NumTwists] = TwistName;
					A.RTwists[A.NumTwists] = CS[BoneIdx].GetRotation();
					++A.NumTwists;
				}
			}
			TT = TL;   // used only for the twist axis below (forearm direction)
			A.NumUpTwists = 0;
			const FName UpTwistCandidates[] = { FName(*Name(TEXT("upperarm_twist_01"))), FName(*Name(TEXT("upperarm_twist_02"))) };
			for (const FName& TwistName : UpTwistCandidates)
			{
				const int32 BoneIdx = Ref.FindBoneIndex(TwistName);
				if (BoneIdx != INDEX_NONE && A.NumUpTwists < 2)
				{
					A.UpTwists[A.NumUpTwists] = TwistName;
					A.RUpTwists[A.NumUpTwists] = CS[BoneIdx].GetRotation();
					A.UpTwistAlong[A.NumUpTwists] = static_cast<float>(FVector::Dist(CS[BoneIdx].GetLocation(), TU.GetLocation()));
					++A.NumUpTwists;
				}
			}
		}
		else
		{
			A.Twist = FName(*Name(TEXT("forearm_twist")));
			A.Wrist = FName(*Name(TEXT("wrist")));
			Find(A.Twist.ToString(), TT);
			Find(A.Wrist.ToString(), TW);
		}

		A.C0 = TC.GetLocation();  A.RClav  = TC.GetRotation();
		A.S  = TU.GetLocation();  A.RUpper = TU.GetRotation();
		A.E0 = TL.GetLocation();  A.RLower = TL.GetRotation();
		A.M0 = TT.GetLocation();  A.RTwist = TT.GetRotation();
		A.W0 = TW.GetLocation();  A.RWrist = TW.GetRotation();
		A.H0 = TH.GetLocation();  A.RHand  = TH.GetRotation();

		for (int32 d = 0; d < NumDigits; ++d)
		{
			for (int32 j = 0; j < 3; ++j)
			{
				const FString BoneName = FString::Printf(TEXT("%s_%02d_%s"), DigitNames[d], j + 1, X);
				A.Digit[d][j] = FName(*BoneName);
				FTransform TD;
				Find(BoneName, TD);
				DigitHead[Side][d][j] = TD.GetLocation();
				A.RDigit[d][j] = TD.GetRotation();
			}
			// chain start = the first knuckle's parent (metacarpal on MetaHumans, the hand otherwise)
			const int32 FirstIndex = Ref.FindBoneIndex(A.Digit[d][0]);
			const int32 ParentIndex = (FirstIndex == INDEX_NONE) ? INDEX_NONE : Ref.GetParentIndex(FirstIndex);
			DigitBase[Side][d] = (ParentIndex == INDEX_NONE) ? A.H0 : CS[ParentIndex].GetLocation();
			if (FVector::DistSquared(DigitBase[Side][d], DigitHead[Side][d][0]) < KINDA_SMALL_NUMBER)
			{
				DigitBase[Side][d] = A.H0;
			}
		}
	}

	if (Missing.Num() > 0)
	{
		UE_LOG(LogTemp, Error, TEXT("OperatorArms: mesh is missing bones: %s"), *FString::Join(Missing, TEXT(", ")));
		return false;
	}

	// Work out the mesh's own forward / right / up from the bones, so any import axis works
	FVector Right = Arms[0].S - Arms[1].S;
	const float ShoulderWidth = Right.Size();
	if (ShoulderWidth < KINDA_SMALL_NUMBER)
	{
		UE_LOG(LogTemp, Error, TEXT("OperatorArms: shoulders are on top of each other - bad rig?"));
		return false;
	}
	Right /= ShoulderWidth;

	FVector Fwd, Up;
	if (bFullBody)
	{
		// A full body in an A-pose: the arms hang, so "forward" comes from the spine instead
		const TArray<FString> NeckCandidates = { TEXT("neck_01"), TEXT("spine_05"), TEXT("spine_04"), TEXT("head") };
		const FName NeckBone = AHMetaHuman::FindFirstBone(Ref, NeckCandidates);
		Up = BonePos(NeckBone) - BonePos(TEXT("pelvis"));
		Up = (Up - Right * FVector::DotProduct(Up, Right)).GetSafeNormal();
		if (Up.IsNearlyZero())
		{
			UE_LOG(LogTemp, Error, TEXT("OperatorArms: can't find the spine direction on the full-body mesh."));
			return false;
		}
		Fwd = FVector::CrossProduct(Right, Up);   // Y x Z = X
	}
	else
	{
		Fwd = (Arms[0].W0 - Arms[0].S) + (Arms[1].W0 - Arms[1].S);
		Fwd = (Fwd - Right * FVector::DotProduct(Fwd, Right)).GetSafeNormal();
		if (Fwd.IsNearlyZero())
		{
			UE_LOG(LogTemp, Error, TEXT("OperatorArms: collapsed forward calibration basis."));
			return false;
		}
		Up = FVector::CrossProduct(Fwd, Right);   // UE: X(fwd) x Y(right) = Z(up)
	}
	MeshDown = -Up;
	MeshBasis = FRotationMatrix::MakeFromXY(Fwd, Right).ToQuat();
	ShoulderMid = (Arms[0].S + Arms[1].S) * 0.5f;
	ShoulderHalfWidth = ShoulderWidth * 0.5f;

	UnitFix = 1.f;
	if (!bFullBody)
	{
		// The authored FP rig has 41 cm between shoulders. If the FBX came in metres (or 100x), fix it.
		UnitFix = 41.f / ShoulderWidth;
		if (FMath::Abs(UnitFix - 1.f) > 0.1f)
		{
			UE_LOG(LogTemp, Warning, TEXT("OperatorArms: shoulder width %.3f units, applying x%.3f unit fix"), ShoulderWidth, UnitFix);
		}
		else
		{
			UnitFix = 1.f;
		}
	}
	else if (ShoulderWidth < 20.f || ShoulderWidth > 60.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("OperatorArms: full-body shoulder joints are %.1f units apart - is the MetaHuman in cm?"), ShoulderWidth);
	}

	for (int32 Side = 0; Side < 2; ++Side)
	{
		FArmRig& A = Arms[Side];
		const bool bRightSide = (Side == 0);
		A.L1 = (A.E0 - A.S).Size();
		A.L2 = (A.W0 - A.E0).Size();
		A.Mid1 = DigitHead[Side][Middle][0];
		A.PalmLen = (A.Mid1 - A.H0).Size();
		if (A.L1 < KINDA_SMALL_NUMBER || A.L2 < KINDA_SMALL_NUMBER || A.PalmLen < KINDA_SMALL_NUMBER)
		{
			UE_LOG(LogTemp, Error, TEXT("OperatorArms: degenerate arm chain on side %d"), Side);
			return false;
		}

		const FVector ForearmDir = (A.W0 - A.E0).GetSafeNormal();
		A.TwistAxis = bFullBody ? ForearmDir : (A.W0 - A.M0).GetSafeNormal(UE_SMALL_NUMBER, ForearmDir);

		// rest hand frame: X = wrist->knuckles, Y = index->pinky
		const FVector KnuckleDir = (A.Mid1 - A.H0).GetSafeNormal();
		const FVector PinkyDir = (DigitHead[Side][Pinky][0] - DigitHead[Side][Index][0]).GetSafeNormal();
		A.HandBasisRest = FRotationMatrix::MakeFromXY(A.Mid1 - A.H0, PinkyDir).ToQuat();

		// Palm normal. A right hand's (knuckles x index->pinky) points out of the BACK of the hand
		// whatever the pose (a left hand's out of the palm). The old FP rigs are authored palm down,
		// so they keep using the mesh's down exactly as before.
		const FVector Chiral = FVector::CrossProduct(KnuckleDir, PinkyDir).GetSafeNormal();
		A.Palmar = bFullBody ? (bRightSide ? -Chiral : Chiral) : MeshDown;
		if (A.Palmar.IsNearlyZero())
		{
			A.Palmar = MeshDown;
		}

		// Wrist axes, perpendicular to the forearm: +flex turns the knuckles palm-wards, +dev pinky-wards
		FVector Flex = FVector::CrossProduct(KnuckleDir, A.Palmar);
		Flex = (Flex - A.TwistAxis * FVector::DotProduct(Flex, A.TwistAxis)).GetSafeNormal();
		if (Flex.IsNearlyZero())
		{
			Flex = FVector::CrossProduct(A.TwistAxis, A.Palmar).GetSafeNormal(UE_SMALL_NUMBER, MeshBasis.GetAxisY());
		}
		FVector Dev = FVector::CrossProduct(A.TwistAxis, Flex).GetSafeNormal();
		if (FVector::DotProduct(Dev, FVector::CrossProduct(KnuckleDir, PinkyDir)) < 0.f)
		{
			Dev = -Dev;
		}
		A.FlexAxis = Flex;
		A.DevAxis = Dev;

		// Elbow hinge in the rest pose. A bent rest elbow defines it; a (nearly) straight one gets the anatomical
		// axis: flexion swings the forearm forward from a hanging arm.
		{
			const FVector U0 = (A.E0 - A.S).GetSafeNormal();
			FVector FwdPerp = Fwd - U0 * FVector::DotProduct(Fwd, U0);
			FwdPerp.Normalize();
			const FVector Anat = FVector::CrossProduct(U0, FwdPerp).GetSafeNormal();
			const FVector Bent = FVector::CrossProduct(U0, ForearmDir);
			const float SinBend = static_cast<float>(Bent.Size());
			A.HingeRest = (SinBend > 0.14f && FVector::DotProduct(Bent / SinBend, Anat) > 0.3f) ? Bent / SinBend : Anat;
			A.RestElbowBend = FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(U0, ForearmDir)), -1.f, 1.f));
			for (int32 t = 0; t < A.NumUpTwists; ++t)
			{
				A.UpTwistAlong[t] = FMath::Clamp(A.UpTwistAlong[t] / FMath::Max(A.L1, 1.f), 0.f, 1.f);
			}
		}

		// Twist bone shares by position along the forearm (a bone at the wrist takes all the roll)
		for (int32 t = 0; t < A.NumTwists; ++t)
		{
			const int32 BoneIdx = Ref.FindBoneIndex(A.Twists[t]);
			const FVector P = (BoneIdx == INDEX_NONE) ? A.E0 : CS[BoneIdx].GetLocation();
			const float Along = FMath::Clamp(static_cast<float>(FVector::DotProduct(P - A.E0, ForearmDir)) / A.L2, 0.f, 1.f);
			A.TwistShares[t] = FMath::Clamp(Along * 1.1f, 0.f, 1.f);
		}

		for (int32 d = 0; d < NumDigits; ++d)
		{
			const FVector Dir = (DigitHead[Side][d][1] - DigitHead[Side][d][0]).GetSafeNormal();
			// rotating +angle about (dir x palm) swings the finger towards the palm
			A.DigitAxis[d] = FVector::CrossProduct(Dir, A.Palmar).GetSafeNormal();

			for (int32 j = 0; j < 3; ++j)
			{
				A.DigitPos[d][j] = DigitHead[Side][d][j];
			}
			const FVector Seg0 = DigitHead[Side][d][1] - DigitHead[Side][d][0];
			const FVector Seg1 = DigitHead[Side][d][2] - DigitHead[Side][d][1];
			A.DigitLen[d][0] = Seg0.Size();
			A.DigitLen[d][1] = Seg1.Size();
			A.DigitLen[d][2] = 0.8f * A.DigitLen[d][1];   // no tip bone: distal phalanx ~0.8 x middle

			// How bent the fingers already are in the reference pose, about the curl axis (MetaHumans
			// rest with relaxed, slightly curled fingers - subtract it so a wrap doesn't over-close)
			auto SignedBend = [&A, d](const FVector& From, const FVector& To) -> float
			{
				const FVector F = From.GetSafeNormal();
				const FVector T = To.GetSafeNormal();
				if (F.IsNearlyZero() || T.IsNearlyZero())
				{
					return 0.f;
				}
				const double S = FVector::DotProduct(FVector::CrossProduct(F, T), A.DigitAxis[d]);
				const double C = FVector::DotProduct(F, T);
				return static_cast<float>(FMath::Atan2(S, C));
			};
			const bool bMeasureRest = bFullBody && d != Thumb;
			A.DigitRestBend[d][0] = bMeasureRest ? SignedBend(DigitHead[Side][d][0] - DigitBase[Side][d], Seg0) : 0.f;
			A.DigitRestBend[d][1] = bMeasureRest ? SignedBend(Seg0, Seg1) : 0.f;
			A.DigitRestBend[d][2] = A.DigitRestBend[d][1] * 0.6f;

			// Its joints are hinges, and a finger that rests a little bent shows where they are: they bend it in the plane
			// its bones already lie in. (For the thumb that's across the palm, nowhere near the way the fingers go.)
			const FVector Across = (DigitHead[Side][Pinky][0] - DigitHead[Side][Index][0]).GetSafeNormal();
			const FVector Hint = d == Thumb ? FVector::CrossProduct(Dir, Across).GetSafeNormal(UE_SMALL_NUMBER, A.DigitAxis[d]) : A.DigitAxis[d];
			const FVector Plane = FVector::CrossProduct(Dir, Seg1.GetSafeNormal());
			A.DigitHinge[d] = Plane.Size() > 0.05 ? Plane.GetSafeNormal() : Hint;
			if (FVector::DotProduct(A.DigitHinge[d], Hint) < 0.7)
			{
				A.DigitHinge[d] = Hint;
			}
		}

		const FVector ThumbDir = (DigitHead[Side][Thumb][1] - DigitHead[Side][Thumb][0]).GetSafeNormal();
		A.ThumbRestDir = (DigitHead[Side][Thumb][2] - DigitHead[Side][Thumb][1]).GetSafeNormal();
		A.ThumbDirRest = ThumbDir;
		FVector ToCentre = FMath::Lerp(A.H0, A.Mid1, 0.6f) - DigitHead[Side][Thumb][0];
		ToCentre -= ThumbDir * FVector::DotProduct(ToCentre, ThumbDir);
		A.ThumbOppAxis = FVector::CrossProduct(ThumbDir, ToCentre).GetSafeNormal();
	}

	// MetaHuman helper joints (normally driven by the body's post-process anim blueprint): each *_half joint sits
	// on a finger joint and takes half its bend; the corrective roots do the same at the shoulder and elbow, and
	// the wrist pads between the forearm and the hand. Their children (knuckle bumps, palm pads) ride along.
	HelperJoints.Reset();
	if (bFullBody)
	{
		auto AddHelper = [&](int32 Bone, int32 Child, int32 Parent, float Weight)
		{
			if (Bone == INDEX_NONE || Child == INDEX_NONE || Parent == INDEX_NONE)
			{
				return;
			}
			FHelperJoint H;
			H.Bone = Bone; H.Child = Child; H.Parent = Parent;
			H.RBone = CS[Bone].GetRotation(); H.RChild = CS[Child].GetRotation(); H.RParent = CS[Parent].GetRotation();
			H.Weight = Weight;
			HelperJoints.Add(H);
		};
		for (int32 i = 0; i < Ref.GetNum(); ++i)
		{
			const FString N = Ref.GetBoneName(i).ToString();
			if (N.Contains(TEXT("_half_")) && (N.EndsWith(TEXT("_r")) || N.EndsWith(TEXT("_l"))))
			{
				const int32 X = Ref.GetParentIndex(i);
				AddHelper(i, X, X == INDEX_NONE ? INDEX_NONE : Ref.GetParentIndex(X), 1.f);
				if (HelperJoints.Num() > 0 && HelperJoints.Last().Bone == i)
				{
					// its children: knuckle tops (_mcp/_pip/_dip, back of the hand) rise, palm-side creases (_in) sink
					FHelperJoint& H = HelperJoints.Last();
					int32 NB = 0;
					for (int32 c = i + 1; c < Ref.GetNum() && NB < 3; ++c)
					{
						if (Ref.GetParentIndex(c) != i)
						{
							continue;
						}
						const FString CN = Ref.GetBoneName(c).ToString();
						const bool bTop = CN.Contains(TEXT("_mcp_")) || CN.Contains(TEXT("_pip_")) || CN.Contains(TEXT("_dip_"));
						const bool bCrease = CN.Contains(TEXT("_in_"));
						if (!bTop && !bCrease)
						{
							continue;
						}
						H.Bump[NB] = c;
						H.BumpRest[NB] = Local[c].GetLocation();
						H.BumpGain[NB] = bTop ? 1.f : -1.f;   // scaled by KnuckleRiseCm / CreaseSinkCm at runtime
						++NB;
					}
				}
			}
		}
		for (const TCHAR* X : { TEXT("r"), TEXT("l") })
		{
			auto Idx = [&](const TCHAR* Base) { return Ref.FindBoneIndex(FName(*FString::Printf(TEXT("%s_%s"), Base, X))); };
			AddHelper(Idx(TEXT("upperarm_correctiveRoot")), Idx(TEXT("upperarm")), Idx(TEXT("clavicle")), 1.f);
			AddHelper(Idx(TEXT("lowerarm_correctiveRoot")), Idx(TEXT("lowerarm")), Idx(TEXT("upperarm")), 1.f);
			const int32 WristSide = Idx(TEXT("lowerarm_twist_01")) != INDEX_NONE ? Idx(TEXT("lowerarm_twist_01")) : Idx(TEXT("lowerarm"));
			AddHelper(Idx(TEXT("wrist_inner")), Idx(TEXT("hand")), WristSide, 1.f);
			AddHelper(Idx(TEXT("wrist_outer")), Idx(TEXT("hand")), WristSide, 1.f);
		}
		HelperJoints.Sort([](const FHelperJoint& A, const FHelperJoint& B) { return A.Bone < B.Bone; });

		FlexPads.Reset();
		for (const TCHAR* X : { TEXT("r"), TEXT("l") })
		{
			auto Idx = [&](const TCHAR* Base) { return Ref.FindBoneIndex(FName(*FString::Printf(TEXT("%s_%s"), Base, X))); };
			auto AddPad = [&](int32 Bone, int32 Prox, int32 Dist, int32 Tip, uint8 Kind)
			{
				if (Bone == INDEX_NONE || Prox == INDEX_NONE || Dist == INDEX_NONE || Tip == INDEX_NONE)
				{
					return;
				}
				FFlexPad P;
				P.Bone = Bone; P.Prox = Prox; P.Dist = Dist; P.Kind = Kind;
				P.RestLocal = Local[Bone].GetLocation();
				P.DistAxisLocal = Local[Tip].GetLocation().GetSafeNormal();
				const FVector DistCS = CS[Dist].GetRotation().RotateVector(P.DistAxisLocal);
				// which side of the limb the pad sits on: its offset off the proximal segment's axis, then made
				// perpendicular to the rest distal direction so the signed bend measures folding towards it
				const FVector ProxAxis = (CS[Dist].GetLocation() - CS[Prox].GetLocation()).GetSafeNormal();
				FVector Side = CS[Bone].GetLocation() - CS[Prox].GetLocation();
				Side -= ProxAxis * FVector::DotProduct(Side, ProxAxis);
				Side -= DistCS * FVector::DotProduct(Side, DistCS);
				if (Side.SizeSquared() < 0.01f || P.RestLocal.SizeSquared() < 0.01f)
				{
					return;
				}
				const FQuat ProxInv = CS[Prox].GetRotation().Inverse();
				P.RestDistInProx = ProxInv.RotateVector(DistCS);
				P.PadSideInProx = ProxInv.RotateVector(Side.GetSafeNormal());
				FlexPads.Add(P);
			};
			const int32 Fore = Idx(TEXT("lowerarm_twist_01")) != INDEX_NONE ? Idx(TEXT("lowerarm_twist_01")) : Idx(TEXT("lowerarm"));
			AddPad(Idx(TEXT("wrist_inner")), Fore, Idx(TEXT("hand")), Idx(TEXT("middle_metacarpal")), 0);
			AddPad(Idx(TEXT("wrist_outer")), Fore, Idx(TEXT("hand")), Idx(TEXT("middle_metacarpal")), 0);
			AddPad(Idx(TEXT("upperarm_bicep")), Idx(TEXT("upperarm")), Idx(TEXT("lowerarm")), Idx(TEXT("hand")), 1);
			AddPad(Idx(TEXT("upperarm_tricep")), Idx(TEXT("upperarm")), Idx(TEXT("lowerarm")), Idx(TEXT("hand")), 2);
		}
		UE_LOG(LogTemp, Log, TEXT("OperatorArms: %d flesh pads driven"), FlexPads.Num());
		UE_LOG(LogTemp, Log, TEXT("OperatorArms: %d MetaHuman helper joints driven"), HelperJoints.Num());
	}

	ResetPoseCache();
	return true;
}

void UOperatorArmsComponent::DriveHelperJoints()
{
	const float HelperBlend = FMath::Clamp(HelperJointBlend, 0.f, 1.f);
	if (HelperJoints.Num() == 0 || PoseCSValid.Num() != BoneSpaceTransforms.Num())
	{
		return;
	}
	for (const FHelperJoint& H : HelperJoints)
	{
		if (!BoneSpaceTransforms.IsValidIndex(H.Bone) || !BoneSpaceTransforms.IsValidIndex(H.Child) || !BoneSpaceTransforms.IsValidIndex(H.Parent))
		{
			continue;
		}
		// how far each side of the joint has turned from the rest pose; the helper takes the share in between
		const FQuat DParent = (GetBoneCS(H.Parent).GetRotation() * H.RParent.Inverse()).GetNormalized();
		const FQuat DChild = (GetBoneCS(H.Child).GetRotation() * H.RChild.Inverse()).GetNormalized();
		const FQuat Q = FQuat::Slerp(DChild, DParent, HelperBlend * H.Weight).GetNormalized() * H.RBone;
		SetBoneRotationCS(GetBoneName(H.Bone), Q);

		// skin markers: knuckle tops rise and palm creases sink with the joint's bend
		if (H.Bump[0] != INDEX_NONE && HelperBlend > 0.f)
		{
			const float Bend = static_cast<float>(DParent.AngularDistance(DChild));
			for (int32 k = 0; k < 3; ++k)
			{
				const int32 Bi = H.Bump[k];
				if (Bi == INDEX_NONE || !BoneSpaceTransforms.IsValidIndex(Bi))
				{
					continue;
				}
				const FVector Dir = H.BumpRest[k].GetSafeNormal();
				const float Cm = H.BumpGain[k] > 0.f ? KnuckleRiseCm : -CreaseSinkCm;
				BoneSpaceTransforms[Bi].SetTranslation(H.BumpRest[k] + Dir * (Cm * FMath::Min(Bend, 1.9f)));
				for (int32 j = Bi; j < PoseCSValid.Num(); ++j)
				{
					PoseCSValid[j] = 0;
				}
			}
		}
	}
}

void UOperatorArmsComponent::DriveFlexPads()
{
	if (FlexPads.Num() == 0 || PoseCSValid.Num() != BoneSpaceTransforms.Num() || HelperJointBlend <= 0.f)
	{
		return;
	}
	for (const FFlexPad& P : FlexPads)
	{
		if (!BoneSpaceTransforms.IsValidIndex(P.Bone))
		{
			continue;
		}
		const FQuat ProxQ = GetBoneCS(P.Prox).GetRotation();
		const FVector Rest = ProxQ.RotateVector(P.RestDistInProx);
		const FVector Side = ProxQ.RotateVector(P.PadSideInProx);
		const FVector Now = GetBoneCS(P.Dist).GetRotation().RotateVector(P.DistAxisLocal);
		// signed bend from rest: + when the distal segment folds towards the pad's side
		const float Theta = FMath::Atan2(FVector::DotProduct(Now, Side), FVector::DotProduct(Now, Rest));
		float Bunch = WristPadBunchCm, Stretch = WristPadStretchCm;
		if (P.Kind == 1)
		{
			Bunch = BicepPeakCm; Stretch = 0.f;
		}
		else if (P.Kind == 2)
		{
			Bunch = 0.f; Stretch = TricepFlattenCm;
		}
		const float A = FMath::Clamp(Theta, -1.6f, 1.6f);
		const float Cm = A > 0.f ? Bunch * A : Stretch * A;   // A < 0 -> pulls the pad in
		const FVector Dir = P.RestLocal.GetSafeNormal();
		BoneSpaceTransforms[P.Bone].SetTranslation(P.RestLocal + Dir * (Cm * HelperJointBlend * 2.f));
		for (int32 j = P.Bone; j < PoseCSValid.Num(); ++j)
		{
			PoseCSValid[j] = 0;
		}
	}
}

void UOperatorArmsComponent::ResetDynamics()
{
	LagPos = LagPosVel = LagRot = LagRotVel = Lean = FVector::ZeroVector;
	Torso = FVector2D::ZeroVector;
	HandVel[0] = HandVel[1] = FVector::ZeroVector;
	bHasPrevGrip[0] = bHasPrevGrip[1] = false;
	bHasPrevCam = false;
	MoveAlpha = 0.f;
	LastAmmo = -1;
	bFingerInit[0] = bFingerInit[1] = false;
	for (int32 i = 0; i < 2; ++i)
	{
		HandEase[i] = FHandEase();
		bHoldChanged[i] = false;
		ElbowSide[i] = ShoulderShift[i] = FVector::ZeroVector;
		ElbowSideVel[i] = 0.f;
	}
}

// ------------------------------------------------------------------ body

void UOperatorArmsComponent::UpdateBody(float Dt)
{
	// The component hangs off the camera. Instead of welding the shoulders to it, the body is a
	// spring: it trails the camera when you turn or move, bobs, breathes, turns towards the hands
	// and leans to keep them in reach. The hands are IK'd afterwards, so they stay on the weapon.
	const float Scale = ActiveScale();
	const float L = Looseness;
	const FVector ShoulderCentre = ActiveShoulderOffset();

	const USceneComponent* Cam = GetAttachParent();
	if (Cam && Dt > KINDA_SMALL_NUMBER)
	{
		const FVector CamPos = Cam->GetComponentLocation();
		const FQuat CamQuat = Cam->GetComponentQuat();

		FVector TargetPos = FVector::ZeroVector;   // cm
		FVector TargetRot = FVector::ZeroVector;   // pitch, yaw, roll (degrees)
		float PlanarSpeed = 0.f;

		if (bHasPrevCam && FVector::DistSquared(CamPos, PrevCamPos) < FMath::Square(300.f))
		{
			// how the camera moved this frame, in its own frame
			const FVector VelLocal = CamQuat.UnrotateVector((CamPos - PrevCamPos) / Dt);
			const FRotator Turn = (PrevCamQuat.Inverse() * CamQuat).Rotator();
			const float RateToLag = TurnLagSeconds / Dt;
			const float MaxDeg = MaxTurnLagDegrees;

			// trail behind: opposite to the motion
			TargetPos = (VelLocal * -MoveLagSeconds).GetClampedToMaxSize(MaxMoveLagCm);
			TargetRot.X = FMath::Clamp(-static_cast<float>(Turn.Pitch) * RateToLag, -MaxDeg, MaxDeg);
			TargetRot.Y = FMath::Clamp(-static_cast<float>(Turn.Yaw) * RateToLag, -MaxDeg, MaxDeg);
			TargetRot.Z = FMath::Clamp(-static_cast<float>(Turn.Roll) * RateToLag * 0.5f, -MaxDeg, MaxDeg);
			PlanarSpeed = static_cast<float>(FVector2D(VelLocal.X, VelLocal.Y).Size());
		}
		else
		{
			// first frame, or a teleport/respawn: don't whip the arms across the screen
			LagPos = LagPosVel = LagRot = LagRotVel = FVector::ZeroVector;
		}
		PrevCamPos = CamPos;
		PrevCamQuat = CamQuat;
		bHasPrevCam = true;

		// hit: the shoulders go after the head (x: away from you, y: to your right)
		if (AMyFPSPawn* Me = Cast<AMyFPSPawn>(GetOwner()))
		{
			const FVector Shove = Me->TakeShoulderShove();
			if (!Shove.IsNearlyZero())
			{
				LagPosVel += FVector(Shove.X * 260., Shove.Y * 300., -70. * Shove.Size());
				LagRotVel += FVector(Shove.X * -420., Shove.Y * 560., Shove.Y * 420.);
			}
		}

		// Spring-damper towards the trailing target (sub-stepped so it's stable at low fps)
		const float W = 2.f * UE_PI * BodySpringHz;
		const float K = W * W;
		const float C = 2.f * BodySpringDamping * W;
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / 0.012f), 1, 8);
		const float H = Dt / static_cast<float>(Steps);
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			LagPosVel += ((TargetPos * L - LagPos) * K - LagPosVel * C) * H;
			LagPos += LagPosVel * H;
			LagRotVel += ((TargetRot * L - LagRot) * K - LagRotVel * C) * H;
			LagRot += LagRotVel * H;
		}
		const float Slack = 2.f * FMath::Max(L, 1.f);
		LagPos = LagPos.GetClampedToMaxSize(MaxMoveLagCm * Slack);
		LagRot = LagRot.GetClampedToMaxSize(MaxTurnLagDegrees * Slack);

		// Walk bob + breathing
		MoveAlpha = FMath::FInterpTo(MoveAlpha, FMath::Clamp(PlanarSpeed / 480.f, 0.f, 1.f), Dt, 8.f);
		if (MoveAlpha > 0.02f)
		{
			BobPhase = FMath::Fmod(BobPhase + Dt * 10.f, 4.f * UE_PI);
		}
		BreathTime += Dt;

		// Torso turns towards where the hands are, so a wind-up uses the whole body
		FVector Mid = FVector::ZeroVector;
		int32 Count = 0;
		for (int32 i = 0; i < 2; ++i)
		{
			if (Source[i] > 0)
			{
				Mid += Out[i].Grip;
				++Count;
			}
		}
		FVector2D TorsoTarget = FVector2D::ZeroVector;
		if (Count > 0)
		{
			const FVector D = Mid / static_cast<float>(Count) - ShoulderCentre;
			const float Follow = FMath::Min(TorsoFollow * L, 0.9f);
			const float Yaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(D.Y, FMath::Max(D.X, 1.0))));
			const float Pitch = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(D.Z, FMath::Max(D.Size2D(), 1.0))));
			TorsoTarget.X = FMath::Clamp(Pitch * Follow * 0.5f, -MaxTorsoDegrees * 0.5f, MaxTorsoDegrees * 0.5f);
			TorsoTarget.Y = FMath::Clamp(Yaw * Follow, -MaxTorsoDegrees, MaxTorsoDegrees);
		}
		Torso = FMath::Vector2DInterpTo(Torso, TorsoTarget, Dt, 14.f);

		// Lean in when a hand gets further than a comfortable reach: keeps the elbows bent
		// (straight, locked-out arms are what reads as "stiff") and the hands on the weapon
		FVector LeanTarget = FVector::ZeroVector;
		if (bLeanToReach)
		{
			int32 LeanCount = 0;
			for (int32 i = 0; i < 2; ++i)
			{
				if (Source[i] <= 0)
				{
					continue;
				}
				const FArmRig& A = Arms[i];
				const FVector GripRest = FMath::Lerp(A.H0, A.Mid1, GripAlong) + A.Palmar * (GripPalmDepth * A.PalmLen);
				const float HandLen = 0.8f * static_cast<float>((GripRest - A.W0).Size()) * Scale;
				const float Reach = ComfortReach * (A.L1 + A.L2) * Scale;
				const FVector ShoulderCam = ShoulderCentre + FVector(0.f, (i == 0 ? 1.f : -1.f) * ShoulderHalfWidth * Scale, 0.f);
				const FVector ToGrip = Out[i].Grip - ShoulderCam;
				const float Over = static_cast<float>(ToGrip.Size()) - HandLen - Reach;
				if (Over > 0.f)
				{
					LeanTarget += ToGrip.GetSafeNormal() * Over;
					++LeanCount;
				}
			}
			if (LeanCount > 1)
			{
				LeanTarget /= static_cast<float>(LeanCount);
			}
			// Keep the shoulders/collar from lunging upward into the bottom of the view
			LeanTarget.Z = FMath::Min(LeanTarget.Z, 4.f);
			// ...or into it at all: a weapon that gets left behind by a dropped frame must not drag the chest after it
			LeanTarget = LeanTarget.GetClampedToMaxSize(MaxLeanCm);
		}
		Lean = FMath::VInterpTo(Lean, LeanTarget, Dt, 25.f);
	}

	const float BobAmount = MoveAlpha * L;
	FVector Bob = FVector::ZeroVector;
	FVector GaitTurn = FVector::ZeroVector;      // yaw, pitch, roll of the chest against the head
	const AMyFPSPawn* Walker = Cast<AMyFPSPawn>(GetOwner());
	if (bMeasuredSwing && bFullBody && Walker)
	{
		// real shoulders: they twist against the head once a stride, in step with the feet (AHGaitData.h)
		const float Phase = Walker->GetStridePhase(), Spd = Walker->GetGaitSpeed();
		const float Amount = Walker->GetGaitAlpha() * (Source[0] > 0 && Source[1] > 0 ? GaitBodyScale.Y : GaitBodyScale.X);
		Bob = 0.5f * (AHGait::Sample(AHGait::Shoulder, Spd, Phase) + AHGait::SampleRight(AHGait::Shoulder, Spd, Phase)) * Amount;
		GaitTurn = AHGait::Sample(AHGait::ChestRot, Spd, Phase) * Amount - Walker->GetGaitViewTurn();
		GaitTurn.Y *= 0.3f;                      // the lean itself belongs to the whole body, head included
	}
	else
	{
		Bob = FVector(0.f,
			FMath::Sin(BobPhase * 0.5f) * BobSwayCm * BobAmount,
			FMath::Sin(BobPhase) * BobHeightCm * BobAmount);
		GaitTurn.Z = FMath::Sin(BobPhase * 0.5f) * BobRollDegrees * BobAmount;
	}
	// the ribs lift the shoulders, and the shoulders carry the arms: more of it the harder he's breathing, and they roll back as they come up
	const float Chest = Walker ? Walker->GetBreath() : FMath::Sin(BreathTime * 1.5f), Blown = Walker ? Walker->GetBreathLevel() : 0.f;
	Bob.Z += Chest * BreathCm * L * (1.f + 2.4f * Blown);
	Bob.X -= Chest * BreathCm * 0.45f * L * (1.f + 1.6f * Blown);
	GaitTurn.Y += Chest * (0.35f + 0.9f * Blown) * L;

	// Rotate about the point between the shoulders, which sits at the shoulder offset (+ all the offsets)
	const FQuat BodyQ = FRotator(LagRot.X + Torso.X + GaitTurn.Y, LagRot.Y + Torso.Y + GaitTurn.X, LagRot.Z + GaitTurn.Z).Quaternion();
	const FQuat RelRot = BodyQ * MeshBasis.Inverse();
	const FVector Pivot = ShoulderCentre + LagPos + Bob + Lean;
	SetRelativeTransform(FTransform(RelRot, Pivot - RelRot.RotateVector(ShoulderMid * Scale), FVector(Scale)));
}

// ------------------------------------------------------------------ targets

// Hammer grip: the thumb closes round the handle onto the index finger. Solved for three thicknesses on the hand's own skin
// (Tools/meleesim/handle_thumb.py): root lift / across / roll, then the two hinges, degrees.
static void AHArmsHandleThumb(float Radius, FVector& Root, FVector2D& Bend)
{
	struct FKey { float R; FVector Root; FVector2D Bend; };
	static const FKey Keys[3] = {
		{ 1.25f, FVector(19.8, 12.3, 30.2), FVector2D(6.2, 28.9) },
		{ 1.56f, FVector(12.1, 15.4, 26.7), FVector2D(3.3, 18.9) },
		{ 1.90f, FVector(20.6, 16.6, 38.0), FVector2D(0.5, 26.8) } };
	const int32 K = Radius < Keys[1].R ? 0 : 1;
	const float U = FMath::Clamp((Radius - Keys[K].R) / (Keys[K + 1].R - Keys[K].R), 0.f, 1.f);
	Root = FMath::Lerp(Keys[K].Root, Keys[K + 1].Root, U);
	Bend = FMath::Lerp(Keys[K].Bend, Keys[K + 1].Bend, U);
}

void UOperatorArmsComponent::GatherTargets(FHandTarget OutTargets[2], int32 OutSources[2]) const
{
	const USceneComponent* Cam = GetAttachParent();
	const FTransform CamT = Cam ? Cam->GetComponentTransform() : GetComponentTransform();
	auto ToCam = [&CamT](const FVector& World) { return CamT.InverseTransformPosition(World); };
	auto ToCamDir = [&CamT](const FVector& World) { return CamT.InverseTransformVectorNoScale(World).GetSafeNormal(); };

	// Default: free hands hang low, slightly curled
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FVector Idle = IdleHandOffset;
		if (Side == 0) Idle.Y = -Idle.Y;
		OutTargets[Side].Grip = Idle;
		OutTargets[Side].Axis = FVector(0.3f, Side == 0 ? -0.2f : 0.2f, 1.f).GetSafeNormal();
		OutTargets[Side].Curl = RelaxedCurl;
		OutTargets[Side].IndexCurl = RelaxedCurl;
		OutTargets[Side].GripRadius = 0.f;
		OutSources[Side] = 0;
	}
	const FHandTarget Hanging = OutTargets[1];

	const UMeleeCombatComponent* MeleeComp = Melee.Get();
	const AMeleeWeapon* Weapon = (MeleeComp && MeleeComp->IsMeleeActive()) ? MeleeComp->GetWeapon() : nullptr;
	if (Weapon)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			// fingers that long don't make a fist: that hand hangs in front of you, open, until you hit something with it
			if (Side == 1 && LongerNow > 0.35f && Weapon->IsUnarmed() && !Weapon->IsSwinging())
			{
				continue;
			}
			FVector P, Axis;
			if (Weapon->GetHandGrip(Side == 0, P, Axis))
			{
				OutTargets[Side].Grip = ToCam(P);
				OutTargets[Side].Axis = ToCamDir(Axis);
				OutTargets[Side].Curl = 1.f;
				OutTargets[Side].IndexCurl = 1.f;
				OutTargets[Side].GripRadius = Weapon->GetGripRadius();
				OutTargets[Side].bFist = Weapon->IsUnarmed();
				OutSources[Side] = 1;
				if (bMeleeContactGrip && bFullBody && !Weapon->IsUnarmed())
				{
					FHandTarget& T = OutTargets[Side];
					T.bContact = true;
					T.SecFwd = ToCamDir(Weapon->GetActorUpVector());   // knuckles in line with the edge (FitMeleeHands eases that)
					Weapon->GetGripShape(T.SecA, T.SecB, T.SecN);
					T.PalmAngle = Side == 0 ? 90.f : -90.f;
					T.PalmPad = MeleePalmPadCm;
					T.PalmRoll = 0.f;
					T.Knuckle = MeleeKnuckle;
					T.FingerR = ContactFingerRadius;
					T.bTrigger = false;
					T.bThumbFist = true;
					T.ThumbBase = MeleeThumbDegrees;
					T.ThumbOpposition = MeleeThumbOpposition;
					AHArmsHandleThumb(0.5f * (T.SecA + T.SecB), T.ThumbRoot, T.ThumbBend);
					T.bThumbReal = true;
				}
			}
		}
		return;
	}

	if (const AGun* G = Gun.Get())
	{
		FVector R, L, Axis;
		if (G->GetHandTargets(R, L, Axis))
		{
			const FVector AxisCam = ToCamDir(Axis);

			// index finger rests on the trigger and squeezes for a moment on each pull
			float IndexCurl = TriggerFingerCurl;
			if (const UWorld* World = GetWorld())
			{
				const float Since = static_cast<float>(World->GetTimeSeconds()) - G->GetLastFireTime();
				if (Since >= 0.f && Since < 0.15f)
				{
					IndexCurl = FMath::Lerp(TriggerPullCurl, TriggerFingerCurl, Since / 0.15f);
				}
			}

			OutTargets[0].Grip = ToCam(R);
			OutTargets[0].Axis = AxisCam;
			OutTargets[0].Curl = 1.f;
			OutTargets[0].IndexCurl = FMath::Lerp(0.12f, IndexCurl, TriggerReady);
			OutTargets[0].GripRadius = G->GetGripRadius();
			OutTargets[1].Grip = ToCam(L);
			OutTargets[1].Axis = AxisCam;
			OutTargets[1].Curl = 1.f;
			OutTargets[1].IndexCurl = 1.f;
			OutTargets[1].GripRadius = G->GetSupportGripRadius();   // the support hand wraps the firing hand
			// Real grips are oval, not round: the fingers follow a ~3 x 5 cm section (firing hand) and the
			// support fingers the firing fist in front of it. Both thumbs lie forward along the frame
			// (thumbs-forward grip), and the support wrist is cammed forward so its fingers angle down.
			OutTargets[0].GripDepth = G->GetGripDepth();
			OutTargets[1].GripDepth = G->GetSupportGripDepth();
			OutTargets[0].ThumbCurl = 0.12f;
			OutTargets[0].ThumbOpposition = 12.f;
			OutTargets[1].ThumbCurl = 0.08f;
			OutTargets[1].ThumbOpposition = 8.f;
			OutTargets[1].FwdHint = SupportKnuckleHint;
			OutTargets[0].ThumbAim = PistolThumbAim;   // both thumbs forward along the frame
			OutTargets[1].ThumbAim = PistolThumbAim;
			{
				const float Tilt = FMath::DegreesToRadians(FMath::Clamp(G->GetSupportAxisTiltDegrees(), -40.f, 40.f));
				OutTargets[1].Axis = (AxisCam + FVector::ForwardVector * FMath::Tan(Tilt)).GetSafeNormal(UE_SMALL_NUMBER, AxisCam);
			}
			if (G->IsReloading())
			{
				const float P = G->GetReloadProgress();
				const FVector Right = ToCam(R);
				const FVector Left = ToCam(L);
				// Offsets are camera-axis deltas from the retracted/lowered firing grip.
				// Keep waypoints inside the comfortable forward reach envelope so the
				// support arm does not collapse into the shoulder/elbow-pole singularity.
				const FVector Magazine = Right + ReloadMagazineOffset.GetClampedToMaxSize(15.f);
				const FVector Pouch = Right + ReloadPouchOffset.GetClampedToMaxSize(22.f);
				const FVector Settle = Left + FVector(-1.5f, -1.5f, -1.5f);
				const FVector Upper = G->IsEmptyReload()
					? Right + ReloadUpperOffset.GetClampedToMaxSize(14.f) : Settle;
				const float Times[] = { 0.f, 0.15f, 0.40f, 0.55f, 0.70f, 0.80f, 0.90f, 1.f };
				const FVector Points[] = { Left, Left, Magazine, Pouch, Magazine, Upper, Settle, Left };
				const float BaseRelax = FMath::Clamp(RelaxedCurl, 0.f, 1.f);
				const float Curls[] = { 1.f, 1.f, 0.55f, FMath::Max(BaseRelax, 0.35f), 0.85f,
					G->IsEmptyReload() ? 0.75f : 0.65f, 0.80f, 1.f };
				for (int32 Segment = 0; Segment < 7; ++Segment)
				{
					if (P <= Times[Segment + 1])
					{
						const float A = FMath::SmoothStep(Times[Segment], Times[Segment + 1], P);
						OutTargets[1].Grip = FMath::Lerp(Points[Segment], Points[Segment + 1], A);
						OutTargets[1].Curl = FMath::Lerp(Curls[Segment], Curls[Segment + 1], A);
						break;
					}
				}
				const float Released = FMath::SmoothStep(0.15f, 0.35f, P) *
					(1.f - FMath::SmoothStep(0.85f, 1.f, P));
				// Tilt the support hand axis gently forward while off the foregrip so the
				// wrist does not twist sharply against the forearm during lower waypoints.
				const FVector MagAxis = FVector(0.35f, 0.25f, 0.90f).GetSafeNormal();
				OutTargets[1].Axis = FQuat::Slerp(FQuat::Identity,
					FQuat::FindBetweenVectors(AxisCam, MagAxis), Released)
					.RotateVector(AxisCam).GetSafeNormal(UE_SMALL_NUMBER, AxisCam);
				OutTargets[1].IndexCurl = FMath::Clamp(OutTargets[1].Curl * 0.92f, 0.f, 1.f);
				// a magazine is ~1.5 cm thick: hold it, not the support grip, while it's off the gun
				OutTargets[1].GripRadius = FMath::Lerp(G->GetSupportGripRadius(), 1.5f, Released);
				OutTargets[1].GripDepth = FMath::Lerp(G->GetSupportGripDepth(), 1.5f, Released);
				if (Released > 0.5f)
				{
					OutTargets[1].ThumbAim = FVector::ZeroVector;   // off the gun: a natural thumb on the magazine
				}
				// Right hand remains on the gun; support hand and gun settle exactly at P=1.
				OutTargets[0].IndexCurl = FMath::Clamp(TriggerFingerCurl, 0.f, 1.f);
			}
			OutSources[0] = OutSources[1] = 2;

			// Contact grip on the gun's measured section (both hands; the support hand only while it's on the gun)
			FVector SecC, SecAx, SecFwdW, TrigW;
			FQuat GunRot;
			if (bPistolContactGrip && bFullBody && G->GetGripSection(SecC, SecAx, SecFwdW, TrigW, GunRot))
			{
				const float PullSpan = TriggerPullCurl - TriggerFingerCurl;
				const float Pull = PullSpan > KINDA_SMALL_NUMBER
					? FMath::Clamp((IndexCurl - TriggerFingerCurl) / PullSpan, 0.f, 1.f) : 0.f;
				for (int32 Side = 0; Side < 2; ++Side)
				{
					if (AGun::FHandWork W; Side == 1 && G->GetHandWork(W))
					{
						// off the grip and on something else: the gun says what, and where it is this moment
						FHandTarget& T = OutTargets[1];
						T.bContact = T.bThickness = T.bElbowSearch = true;
						T.Grip = ToCam(W.P);
						T.Axis = ToCamDir(W.Axis);
						T.SecFwd = ToCamDir(W.Fwd);
						T.SecA = W.A;
						T.SecB = W.B;
						T.SecN = W.N;
						T.PalmAngle = W.Palm;
						T.PalmPad = W.Pad;
						T.PalmRoll = W.Roll;
						T.Knuckle = W.Knuckle;
						T.FingerR = SupportFingerRadius;
						T.ThumbBase = W.ThumbBase;
						T.ThumbAim = ToCamDir(W.ThumbAim);
						T.ThumbTip = 6.f;
						T.Open = W.Open;
						T.Easy = W.Easy;
						continue;
					}
					if (Side == 1 && G->IsReloading() && !G->HasMovingParts())
					{
						continue;   // the old wrap carries the support hand to the pouch and back
					}
					FHandTarget& T = OutTargets[Side];
					const bool bFire = Side == 0;
					T.bContact = true;
					T.bSupportHull = !bFire;
					T.Grip = ToCam(SecC);
					T.Axis = ToCamDir(SecAx);
					T.SecFwd = ToCamDir(SecFwdW);
					T.SecA = G->GetGripRadius();
					T.SecB = G->GetGripDepth();
					T.SecN = G->GetSectionExponent();
					T.PalmAngle = bFire ? FirePalmAngle : SupportPalmAngle;
					T.PalmPad = bFire ? FirePalmPadCm : SupportPalmPadCm;
					T.PalmRoll = bFire ? FirePalmRoll : SupportPalmRoll;
					T.Knuckle = bFire ? FireKnuckle : SupportKnuckle;
					T.FingerR = bFire ? ContactFingerRadius : SupportFingerRadius;
					T.bThickness = true;
					T.ThumbTip = bFire ? FireThumbTipDegrees : SupportThumbTipDegrees;
					T.Slip = bFire ? ShotSlip : 0.7f * ShotSlip;
					T.SlipAxis = ToCamDir(GunRot.RotateVector(FVector::RightVector));
					T.bTrigger = bFire && G->HasTriggerFace();
					T.TriggerPos = ToCam(TrigW);
					T.TriggerPull = Pull;
					T.IndexOff = bFire ? 1.f - TriggerReady : 0.f;
					T.ThumbBase = bFire ? FireThumbBase : SupportThumbBase;
					T.bElbowSearch = true;
					T.ThumbAim = ToCamDir(GunRot.RotateVector((bFire ? FireThumbAim : SupportThumbAim).GetSafeNormal()));
				}
			}
			if (const AMyFPSPawn* Me = Cast<AMyFPSPawn>(GetOwner()); Me && bFullBody && Me->IsArmDead(true) && !G->IsReloading())
			{
				OutTargets[1] = Hanging;        // that one's let go of it
				OutSources[1] = 0;
			}
		}
	}
}

// ------------------------------------------------------------------ longer

/**
 * The bones are only moved apart: everything from the elbow down is measured again as if he'd been born with it, so the
 * hand still closes on a gun or a throat the same way. Forearm x 1.46, fingers x 1.38 at the end of it, and no thicker.
 */
void UOperatorArmsComponent::Lengthen()
{
	if (!bReady || !bFullBody || (!bShortKept && LongerWanted <= 0.f) || (bShortKept && FMath::IsNearlyEqual(LongerNow, LongerWanted, 1.e-4f)))
	{
		return;
	}
	const USkinnedAsset* Asset = GetSkinnedAsset();
	if (!Asset)
	{
		return;
	}
	if (!bShortKept)
	{
		bShortKept = true;
		ShortArm = Arms[1];
	}
	LongerNow = LongerWanted;
	FArmRig& A = Arms[1];
	const float Fore = 1.f + LongerForearm * LongerNow, Fing = 1.f + LongerFingers * LongerNow;
	A.L2 = ShortArm.L2 * Fore;
	for (int32 d = 0; d < NumDigits; ++d)
	{
		for (int32 j = 0; j < 3; ++j)
		{
			A.DigitLen[d][j] = ShortArm.DigitLen[d][j] * Fing;
			A.DigitPos[d][j] = ShortArm.DigitPos[d][0] + (ShortArm.DigitPos[d][j] - ShortArm.DigitPos[d][0]) * Fing;
		}
	}
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	const int32 Lower = Ref.FindBoneIndex(A.Lower), Hand = Ref.FindBoneIndex(A.Hand);
	int32 First[NumDigits];
	for (int32 d = 0; d < NumDigits; ++d) First[d] = Ref.FindBoneIndex(A.Digit[d][0]);
	for (int32 i = 0; i < BoneSpaceTransforms.Num(); ++i)
	{
		const int32 Parent = Ref.GetParentIndex(i);
		if (Parent == INDEX_NONE) continue;
		float By = 0.f;
		if (Parent == Lower) By = Fore;
		for (int32 b = Parent; b != INDEX_NONE && b != Hand && By == 0.f; b = Ref.GetParentIndex(b))
		{
			for (int32 d = 0; d < NumDigits; ++d) if (b == First[d]) By = Fing;
			if (b == Lower) break;
		}
		if (By > 0.f) BoneSpaceTransforms[i].SetTranslation(Ref.GetRefBonePose()[i].GetTranslation() * By);
	}
	ResetPoseCache();
}

// ------------------------------------------------------------------ free arm

/**
 * The left arm when it isn't on a weapon. Either it's holding somebody (UGrappleComponent says where), or it
 * is a free arm: a two-segment pendulum off the shoulder that a loose spring follows in world space, so it
 * swings with the stride (opposite the leg on its side), folds at the elbow as you run, trails when you turn,
 * carries on when you stop, comes up when there's trouble, throws itself the other way when you swing a
 * weapon, and puts a palm on the wall when you're creeping along one.
 */
void UOperatorArmsComponent::DriveFreeHand(FHandTarget& T, int32& InOutSource, float Dt)
{
	const AMyFPSPawn* Pawn = Cast<AMyFPSPawn>(GetOwner());
	const USceneComponent* Cam = GetAttachParent();
	UWorld* World = GetWorld();
	if (!Pawn || !Cam || !World || !bFullBody)
	{
		return;
	}
	const FTransform CamT = Cam->GetComponentTransform();
	auto ToCam = [&CamT](const FVector& W) { return CamT.InverseTransformPosition(W); };
	auto ToCamDir = [&CamT](const FVector& W) { return CamT.InverseTransformVectorNoScale(W).GetSafeNormal(); };

	// ---- holding somebody
	FAHGrabHand H;
	const UGrappleComponent* Grapple = Pawn->GetGrapple();
	if (Grapple && Grapple->GetHand(H))
	{
		bFreeInit = false;
		bBracing = false;
		BraceAlpha = 0.f;
		T = FHandTarget();
		InOutSource = 3;
		if (H.bThroat && bThroatContactGrip && bMeleeContactGrip)
		{
			// a throat: palm across the front and side of it, fingers round one side, thumb round the other. Each
			// finger closes until it touches, like on a handle.
			T.Grip = ToCam(H.Centre);
			T.Axis = ToCamDir(H.LimbAxis);
			T.SecFwd = ToCamDir(H.PalmDir);
			T.Curl = T.IndexCurl = 1.f;
			T.GripRadius = static_cast<float>(ThroatRadii.X);
			T.bContact = true;
			T.SecA = static_cast<float>(ThroatRadii.X);
			T.SecB = static_cast<float>(ThroatRadii.Y);
			T.SecN = 2.f;
			T.PalmAngle = ThroatPalmAngle;
			T.PalmRoll = ThroatPalmRoll;
			T.PalmPad = MeleePalmPadCm;
			const float Phi = FMath::DegreesToRadians(ThroatPalmAngle);
			T.Knuckle = FVector2D((T.GripRadius + MeleePalmPadCm) * FMath::Cos(Phi) - 2.f * FMath::Sin(Phi), 0.f);   // knuckles 2 cm past where the palm touches
			T.FingerR = ContactFingerRadius;
			T.bThumbFist = true;
			T.ThumbBase = ThroatThumbDegrees;
			T.ThumbOpposition = ThroatThumbOpposition;
			return;
		}
		if (H.bCylinder)
		{
			// a limb is a handle: the same wrap the weapons use
			T.Grip = ToCam(H.Centre);
			T.Axis = ToCamDir(H.LimbAxis);
			T.Curl = T.IndexCurl = 1.f;
			T.GripRadius = H.Radius;
			T.bContact = bMeleeContactGrip;
			T.SecA = T.SecB = H.Radius;
			T.SecN = 2.f;
			T.PalmAngle = -90.f;
			T.PalmPad = MeleePalmPadCm;
			T.Knuckle = MeleeKnuckle;
			T.FingerR = ContactFingerRadius;
			T.bThumbFist = true;
			T.ThumbBase = MeleeThumbDegrees;
			T.ThumbOpposition = MeleeThumbOpposition;
			return;
		}
		// a throat / head / collar: palm on the near side of it, fingers one way, thumb the other
		const FVector Palm = ToCamDir(H.PalmDir);
		const FVector Fwd = ToCamDir(H.HandDir);
		T.Grip = ToCam(H.Centre) - Palm * H.Radius;
		T.FwdHint = Fwd;
		T.Axis = FVector::CrossProduct(Fwd, Palm).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);   // left hand: pinky -> index
		T.Curl = H.Curl;
		T.IndexCurl = H.Curl * 0.9f;
		T.ThumbCurl = H.Curl * 0.8f;
		T.ThumbOpposition = 25.f;
		return;
	}

	// ---- bone where the hand was
	FVector BoneHand, BoneFwd, BoneThumb, BoneElbow;
	if (const UAHArmFormComponent* Form = Pawn->GetArmForm(); Form && Form->GetHand(BoneHand, BoneFwd, BoneThumb, BoneElbow))
	{
		bFreeInit = false;
		bBracing = false;
		BraceAlpha = 0.f;
		T = FHandTarget();
		InOutSource = 4;
		T.Grip = BoneHand;
		T.FwdHint = BoneFwd.GetSafeNormal();
		T.Axis = (BoneThumb - T.FwdHint * FVector::DotProduct(BoneThumb, T.FwdHint)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		T.ElbowDir = BoneElbow.GetSafeNormal();
		return;
	}

	if (InOutSource != 0 || !bPhysicalFreeArm)
	{
		bFreeInit = false;
		bBracing = false;
		BraceAlpha = 0.f;
		return;
	}

	// ---- free
	const float Now = static_cast<float>(World->GetTimeSeconds());
	const FVector CamPos = CamT.GetLocation();
	const FRotator Yaw(0.f, CamT.Rotator().Yaw, 0.f);
	const FTransform BodyT(Yaw, CamPos);                       // the shoulders turn with you, they don't look up and down
	// his own shoulder and his own bones, so the angles below come out as the angles his arm actually makes
	const FArmRig& Rig = Arms[1];
	const float Size = ActiveScale();
	const FVector ShoulderW = bMeasuredSwing ? GetComponentTransform().TransformPosition(Rig.S) : BodyT.TransformPosition(FreeShoulder);
	const FVector ShoulderL = BodyT.InverseTransformPosition(ShoulderW);
	const float UpperLen = bMeasuredSwing ? Rig.L1 * Size : FreeUpperLength;
	const float ForeLen = bMeasuredSwing ? (Rig.L2 + GripAlong * Rig.PalmLen) * Size : FreeForeLength;
	if (!bFreeInit)
	{
		bFreeInit = true;
		FreePos = CamT.TransformPosition(Out[1].Grip);
		FreeVel = FVector::ZeroVector;
		FreeLastCam = CamPos;
		FreeCamVel = Pawn->GetPlanarVelocity();
	}
	const FVector CamStep = CamPos - FreeLastCam;
	FreeLastCam = CamPos;
	if (CamStep.SizeSquared() > FMath::Square(200.f))
	{
		FreePos += CamStep;                                    // teleported
	}
	else
	{
		FreeCamVel = FMath::VInterpTo(FreeCamVel, CamStep / FMath::Max(Dt, 0.001f), Dt, 16.f);
	}

	// anything nearby?
	ThreatTimer -= Dt;
	if (ThreatTimer <= 0.f)
	{
		ThreatTimer = 0.25f;
		bThreat = false;
		for (TActorIterator<AEnemy> It(World); It; ++It)
		{
			if (!It->IsDead() && !It->IsDormant() && FVector::DistSquared(It->GetActorLocation(), CamPos) < FMath::Square(650.f))
			{
				bThreat = true;
				break;
			}
		}
	}
	const AMeleeWeapon* Weapon = Melee.IsValid() ? Melee->GetWeapon() : nullptr;
	const FVector Swing = Weapon ? Weapon->GetHandVelocityRelative() : FVector::ZeroVector;
	if (Swing.SizeSquared() > FMath::Square(320.f) && Dt < 0.04f)   // (a dropped frame looks like a swing)
	{
		LastSwingTime = Now;
	}
	const bool bGuard = Weapon && Weapon->IsGuarding();

	const float Speed = Pawn->GetPlanarSpeed();
	const float Walk = FMath::Clamp(Speed / 130.f, 0.f, 1.f);
	const float Run = FMath::SmoothStep(270.f, 460.f, Speed);      // walk 230, sprint 510
	const bool bGone = Pawn->IsArmDead(true);                  // it's dead: it just hangs there
	const bool bReadyWanted = !bGone && (bGuard || bThreat || Now - LastSwingTime < 2.5f);
	FreeReady = FMath::FInterpTo(FreeReady, bReadyWanted ? 1.f - 0.75f * Run : 0.f, Dt, bReadyWanted ? 5.f : 1.6f);
	FreeReady = FMath::Max(FreeReady, 0.82f * LongerNow);

	// The pendulum. Below ~0.8 m/s arms swing twice a stride (once per step) and hardly move; above it,
	// once a stride and further the faster you go.
	const float Phase = Pawn->GetStridePhase();
	const float SwingPhase = Speed < 80.f ? FMath::Sin(Phase * 2.f) * 0.25f : FMath::Sin(Phase);
	const float Amp = FMath::Lerp(WalkSwingDegrees * Walk, RunSwingDegrees, Run);
	const float ShoulderDeg = FMath::Lerp(5.f, -6.f, Run) + Amp * SwingPhase;
	const float ElbowDeg = FMath::Lerp(FMath::Lerp(12.f, WalkElbowDegrees, Walk), RunElbowDegrees, Run)
		+ FMath::Lerp(8.f, 16.f, Run) * SwingPhase * Walk;      // folds on the way forward, opens on the way back
	const float A0 = FMath::DegreesToRadians(ShoulderDeg), A1 = FMath::DegreesToRadians(ShoulderDeg + ElbowDeg);
	const FVector Upper(FMath::Sin(A0), -0.12f, -FMath::Cos(A0));
	const FVector Fore(FMath::Sin(A1), 0.05f + 0.22f * Run * FMath::Max(SwingPhase, 0.f), -FMath::Cos(A1));   // running hands come in towards the middle
	FVector UpperDir = Upper.GetSafeNormal(), ForeDir2 = Fore.GetSafeNormal();
	const float Gait = Pawn->GetGaitAlpha();
	if (bMeasuredSwing && Gait > 0.001f)
	{
		// how the measured people's arms went, at this speed and this point of the stride
		const float Spd = Pawn->GetGaitSpeed();
		const FVector E = AHGait::Sample(AHGait::Elbow, Spd, Phase), W = AHGait::Sample(AHGait::Wrist, Spd, Phase);
		const FVector E0 = AHGait::Mean(AHGait::Elbow, Spd), W0m = AHGait::Mean(AHGait::Wrist, Spd);
		const float Vary = Pawn->GetArmSwingScale();
		FVector U = E0 + (E - E0) * Vary;
		FVector F = (W0m - E0) + ((W - E) - (W0m - E0)) * Vary;
		// flat out: the hand comes up at the front of the swing
		const float Sprint = FMath::SmoothStep(4.1f, 5.1f, Spd);
		if (Sprint > 0.f)
		{
			const float Front = 0.5f + 0.5f * FMath::Cos(Phase - FMath::DegreesToRadians(70.f));   // their hands were furthest forward at 70 degrees
			const FVector Hinge = FVector::RightVector;
			const float LiftU = SprintLiftDegrees.X * Sprint * Front, LiftF = LiftU + SprintLiftDegrees.Y * Sprint * Front;
			U = U.RotateAngleAxis(-LiftU, Hinge);
			F = F.RotateAngleAxis(-LiftF, Hinge);
		}
		UpperDir = FMath::Lerp(UpperDir, U.GetSafeNormal(), Gait).GetSafeNormal();
		ForeDir2 = FMath::Lerp(ForeDir2, F.GetSafeNormal(), Gait).GetSafeNormal();
	}
	const FVector HangLocal = ShoulderL + UpperDir * UpperLen + ForeDir2 * ForeLen;
	const FVector Hang = BodyT.TransformPosition(HangLocal);
	// the muscles know where the swing is going, so the arm keeps up with it instead of chasing it
	FVector HangVel = FVector::ZeroVector;
	if (bFreeInit && Dt > KINDA_SMALL_NUMBER && !PrevHangLocal.IsNearlyZero())
	{
		HangVel = BodyT.TransformVectorNoScale(((HangLocal - PrevHangLocal) / Dt).GetClampedToMaxSize(900.f));
	}
	PrevHangLocal = HangLocal;

	const float Breath = FMath::Sin(Now * 1.4f) * 0.7f;
	const FVector Ready = CamT.TransformPosition((bGuard ? GuardHand : ReadyHand)
		+ FVector(0.f, 2.5f * SwingPhase * Walk, Breath + 1.8f * FMath::Abs(SwingPhase) * Walk));
	FVector Want = FMath::Lerp(Hang, Ready, FMath::SmoothStep(0.f, 1.f, FreeReady));
	Want -= (Swing * 0.022f).GetClampedToMaxSize(15.f);         // the other arm balances the swing

	// ---- palm on the wall
	BraceCooldown -= Dt;
	if (bBraceOnWalls)
	{
		const float Tired = 1.f - Pawn->GetStamina() / FMath::Max(Pawn->GetMaxStamina(), 1.f);
		const bool bMayBrace = !bGone && !bGuard && !bThreat && Now - LastSwingTime > 1.5f && Speed < 330.f && Pawn->IsOnGround()
			&& (Speed > 40.f || Tired > 0.55f || Pawn->IsCrouched());
		// where along this wall could the palm go, 'Ahead' cm in front of the shoulder?
		auto FindWall = [&](float Ahead, FVector& OutAt, FVector& OutNormal) -> bool
		{
			FCollisionQueryParams Q(SCENE_QUERY_STAT(BraceHand), false, Pawn);
			if (AActor* Held = Weapon ? const_cast<AMeleeWeapon*>(Weapon) : nullptr) Q.AddIgnoredActor(Held);
			const FVector From = ShoulderW + BodyT.TransformVectorNoScale(FVector(Ahead, 0.f, -4.f));
			// (the way there has to be clear too: no reaching through a door frame)
			FHitResult Way, Wall;
			if (World->LineTraceSingleByChannel(Way, ShoulderW, From, ECC_Visibility, Q))
			{
				return false;
			}
			const FVector Left = BodyT.TransformVectorNoScale(FVector(0.f, -1.f, 0.f));
			if (!World->LineTraceSingleByChannel(Wall, From, From + Left * BraceReach, ECC_Visibility, Q)
				|| FMath::Abs(Wall.ImpactNormal.Z) > 0.3f || (Wall.GetActor() && Wall.GetActor()->IsA<APawn>()))
			{
				return false;
			}
			OutAt = Wall.ImpactPoint + Wall.ImpactNormal * 0.8f;
			OutNormal = Wall.ImpactNormal;
			return FVector::Dist(OutAt, ShoulderW) < (UpperLen + ForeLen) * 0.97f;
		};
		if (bBracing)
		{
			// planted: you walk past it, then it trails along the wall beside you, and every so often reaches ahead again
			BraceTime += Dt;
			const FVector Rel = BodyT.InverseTransformVectorNoScale(BraceAt - ShoulderW);
			bool bKeep = bMayBrace && Rel.Size() < (UpperLen + ForeLen) * 1.06f && Rel.X < 60.f;
			const float Trail = FMath::Min(BraceTrailCm, BraceStart);
			if (bKeep && Rel.X < Trail)
			{
				FVector At = BraceAt, N = BraceNormal;
				bKeep = BraceTime < BraceHold && FindWall(Trail, At, N);     // the wall ran out (a doorway), or time for a new reach
				if (bKeep)
				{
					BraceAt = At;
					BraceNormal = N;
				}
			}
			if (!bKeep)
			{
				bBracing = false;
				BraceCooldown = 0.3f;
			}
		}
		else if (bMayBrace && BraceCooldown <= 0.f)
		{
			// as far ahead as the arm goes from here, then a bit less if that spot is no good
			bool bFound = false;
			for (const float Ahead : { 46.f, 40.f, 35.5f, 26.f, 15.f })
			{
				if (FindWall(Ahead, BraceAt, BraceNormal))
				{
					bFound = true;
					BraceStart = Ahead;      // far from the wall the arm can't lead as much
					break;
				}
			}
			if (bFound)
			{
				bBracing = true;
				BraceTime = 0.f;
				BraceHold = FMath::FRandRange(1.3f, 2.4f);
			}
			else
			{
				BraceCooldown = 0.12f;
			}
		}
	}
	else
	{
		bBracing = false;
	}
	BraceAlpha = FMath::FInterpTo(BraceAlpha, bBracing ? 1.f : 0.f, Dt, bBracing ? 11.f : 8.f);
	if (bBracing)
	{
		Want = BraceAt;
	}

	// ---- the arm follows as a damped spring: soft and swingy when relaxed, quick when it means it
	const float Hz = FMath::Lerp(FMath::Lerp(FreeRelaxedHz, FreeReadyHz, FMath::Max3(FreeReady, Run * 0.7f, bMeasuredSwing ? Gait : 0.f)), 4.5f, BraceAlpha);
	const float W0 = 2.f * UE_PI * Hz;
	const float Zeta = FMath::Lerp(FreeDamping, 0.95f, BraceAlpha);
	const FVector TrailVel = bBracing && Dt > KINDA_SMALL_NUMBER ? ((BraceAt - PrevBraceAt) / Dt).GetClampedToMaxSize(400.f) : FVector::ZeroVector;
	PrevBraceAt = BraceAt;
	const FVector Follow = FMath::Lerp(FreeCamVel + HangVel * (bMeasuredSwing ? 1.f - FMath::SmoothStep(0.f, 1.f, FreeReady) : 0.f),
		TrailVel, bBracing ? BraceAlpha : 0.f);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / 0.008f), 1, 12);
	const float Sub = Dt / static_cast<float>(Steps);
	for (int32 i = 0; i < Steps; ++i)
	{
		FreeVel += ((Want - FreePos) * (W0 * W0) - (FreeVel - Follow) * (2.f * Zeta * W0)) * Sub;
		FreePos += FreeVel * Sub;
	}
	const FVector Reach = FreePos - ShoulderW;
	const float MaxReach = (UpperLen + ForeLen) * 0.985f;
	if (Reach.Size() > MaxReach)
	{
		FreePos = ShoulderW + Reach.GetSafeNormal() * MaxReach;
	}

	// ---- and the hand on the end of it
	const FVector Hand = ToCam(FreePos);
	const FVector ForeDir = bMeasuredSwing
		? ToCamDir(FreePos - (ShoulderW + BodyT.TransformVectorNoScale(UpperDir * UpperLen)))
		: (Hand - ToCam(ShoulderW) + FVector(0.f, 0.f, 14.f)).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	FVector Fwd = FMath::Lerp(ForeDir, FVector(0.75f, 0.2f, 0.62f), FreeReady * 0.7f).GetSafeNormal();
	// thumb leads: forward when the arm hangs, up when the elbow's bent; half-open palm towards the threat when ready
	FVector Thumb = FMath::Lerp(FVector::ForwardVector, FVector(-0.25f, 0.25f, 1.f), FMath::Clamp(ElbowDeg / 80.f + FreeReady, 0.f, 1.f));
	Thumb = FMath::Lerp(Thumb, FVector(-0.35f, 0.75f, 0.5f), FreeReady * 0.8f);
	if (BraceAlpha > 0.01f)
	{
		const FVector N = ToCamDir(BraceNormal);
		const FVector Up = ToCamDir(FVector::UpVector + BodyT.GetUnitAxis(EAxis::X) * 0.45f);
		const FVector FwdW = (Up - N * FVector::DotProduct(Up, N)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const FVector ThumbW = FVector::CrossProduct(FwdW, -N).GetSafeNormal();      // palm flat to the wall
		Fwd = FMath::Lerp(Fwd, FwdW, BraceAlpha).GetSafeNormal(UE_SMALL_NUMBER, FwdW);
		Thumb = FMath::Lerp(Thumb, ThumbW, BraceAlpha);
	}
	// a loose wrist: the hand is a weight on the end of the forearm, so it trails, swings past and settles
	{
		const float HandLength = 9.f;
		const FVector FwdW = CamT.TransformVectorNoScale(Fwd);
		const FVector TipWant = FreePos + FwdW * HandLength;
		if (!bTipInit || FVector::DistSquared(TipPos, TipWant) > FMath::Square(40.f))
		{
			bTipInit = true;
			TipPos = TipWant;
			TipVel = FreeVel;
		}
		const float Stiff = FMath::Max(FreeReady * 0.8f, BraceAlpha);
		const float WT = 2.f * UE_PI * FMath::Lerp(WristFlopHz, 9.f, Stiff);
		const float ZT = FMath::Lerp(WristFlopDamping, 0.95f, Stiff);
		for (int32 i = 0; i < Steps; ++i)
		{
			TipVel += ((TipWant - TipPos) * (WT * WT) - (TipVel - FreeVel) * (2.f * ZT * WT)) * Sub;
			TipPos += TipVel * Sub;
		}
		const FVector Loose = (TipPos - FreePos).GetSafeNormal(UE_SMALL_NUMBER, FwdW);
		// the fingers are looser still: whatever throws the hand throws them further
		const FVector PalmW = CamT.TransformVectorNoScale(FVector::CrossProduct(Thumb, Fwd).GetSafeNormal());   // left hand: out of the palm
		T.FingerLag = FMath::Clamp(static_cast<float>(FVector::DotProduct(TipWant - TipPos, PalmW)) * 6.f * (1.f - BraceAlpha), -16.f, 16.f);
		const float Bend = FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(Loose, FwdW)), -1.f, 1.f));
		const float Most = FMath::DegreesToRadians(38.f);
		const FVector Final = Bend > Most ? FMath::Lerp(FwdW, Loose, Most / Bend).GetSafeNormal() : Loose;
		Fwd = ToCamDir(Final);
	}
	Thumb = (Thumb - Fwd * FVector::DotProduct(Thumb, Fwd)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	{
		// a one-handed swing comes right across: the empty hand is pulled back to the chest before it gets there
		const UMeleeCombatComponent* MeleeComp = Melee.Get();
		const AMeleeWeapon* Swung = (MeleeComp && MeleeComp->IsMeleeActive()) ? MeleeComp->GetWeapon() : nullptr;
		const bool bAcross = Swung && !Swung->IsUnarmed() && Swung->IsSwinging();
		FreeTuck = FMath::FInterpTo(FreeTuck, bAcross ? 1.f : 0.f, Dt, bAcross ? 14.f : 4.f);
	}
	T.Grip = Hand + FVector(-15.f, -9.f, -3.f) * (FreeTuck * (1.f - BraceAlpha));
	T.FwdHint = Fwd;
	T.Axis = Thumb;
	const float Curl = FMath::Lerp(FMath::Lerp(FMath::Lerp(RelaxedCurl, 0.55f, Run), 0.2f, FreeReady), 0.03f, BraceAlpha);
	T.Curl = Curl;
	T.IndexCurl = Curl * 0.8f;
	if (bMeasuredSwing)
	{
		// at rest 1; running people carry a loose fist; ready = half open; on a wall = flat
		T.bRelaxed = true;
		T.Openness = FMath::Lerp(FMath::Lerp(FMath::Lerp(1.f, 1.75f, Run), 0.55f, FreeReady), 0.12f, BraceAlpha);
		// the elbow goes where theirs went; it drops back to the usual place as the hand comes up
		const FVector ElbowAt = ShoulderL + UpperDir * UpperLen;
		const FVector HandAt = BodyT.InverseTransformPosition(FreePos);
		const FVector Line = (HandAt - ShoulderL).GetSafeNormal();
		FVector Out3 = (ElbowAt - ShoulderL) - Line * FVector::DotProduct(ElbowAt - ShoulderL, Line);
		const float Weight = FMath::Clamp(static_cast<float>(Out3.Size()) / 4.f, 0.f, 1.f) * Gait * (1.f - FreeReady) * (1.f - BraceAlpha);
		if (Weight > 0.02f)
		{
			FVector Usual = BodyElbowPole.GetSafeNormal();
			Usual.Y = -Usual.Y;
			T.ElbowDir = FMath::Lerp(Usual, ToCamDir(BodyT.TransformVectorNoScale(Out3)), Weight).GetSafeNormal();
		}
	}
}

void UOperatorArmsComponent::HandsToFace(FHandTarget* Targets, int32* Sources) const
{
	const AMyFPSPawn* Pawn = Cast<AMyFPSPawn>(GetOwner());
	float Coming = 0.f;
	if (!Pawn || !bFullBody || !Pawn->IsShielding(Coming))
	{
		return;
	}
	const UMeleeCombatComponent* MeleeComp = Melee.Get();
	const AMeleeWeapon* Held = MeleeComp && MeleeComp->IsMeleeActive() ? MeleeComp->GetWeapon() : nullptr;
	const AGun* G = Gun.Get();
	const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
	for (int32 i = 0; i < 2; ++i)
	{
		// what's in that hand stays in it. The one that's only helping comes off
		const bool bFull = i == 0 ? !(Held && Held->IsUnarmed()) : Sources[1] >= 3 || (Sources[1] == 1 && !(Held && Held->IsUnarmed())) || (!Held && G && G->IsReloading());
		if (bFull || !Pawn->ArmWorks(i == 1))
		{
			continue;
		}
		const float Side = i == 1 ? -1.f : 1.f;
		const float Near = 0.5f + 0.5f * FMath::Clamp(Coming * Side * 1.4f, -1.f, 1.f);      // 1: it's coming from this side, so this one's higher and further out
		const float Shake = 0.35f * FMath::Sin(Now * (31.f + 4.f * i));
		FHandTarget& T = Targets[i];
		T = FHandTarget();
		Sources[i] = 8;
		T.Grip = FVector(24.f - 3.f * Near, Side * (8.5f + 4.f * Near) + Shake, -9.f + 7.f * Near + Shake);
		// fingers up and in, spread, and the palm at whatever it is
		T.FwdHint = FVector(0.16f, -Side * 0.40f, 0.90f).GetSafeNormal();
		FVector Palm(0.95f, Side * 0.22f, 0.05f);
		Palm = (Palm - T.FwdHint * FVector::DotProduct(Palm, T.FwdHint)).GetSafeNormal();
		const FVector Thumb = FVector::CrossProduct(T.FwdHint, Palm) * (i == 1 ? 1.f : -1.f);
		T.Axis = (Thumb - T.FwdHint * FVector::DotProduct(Thumb, T.FwdHint)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		T.ElbowDir = FVector(0.15f, Side * 0.60f, -0.78f).GetSafeNormal();
		T.bRelaxed = true;
		T.Openness = 0.35f;
		T.Curl = 0.22f;
		T.IndexCurl = 0.16f;
	}
}

void UOperatorArmsComponent::HandsToMouth(FHandTarget* Targets, int32* Sources) const
{
	const AMyFPSPawn* Pawn = Cast<AMyFPSPawn>(GetOwner());
	const float Torn = Pawn && bFullBody ? Pawn->GetMouthTear01() : 0.f;
	if (Torn <= 0.f || (Pawn->IsTearingMouth() == false && Torn < 0.25f))
	{
		return;
	}
	const UMeleeCombatComponent* MeleeComp = Melee.Get();
	const AMeleeWeapon* Held = MeleeComp && MeleeComp->IsMeleeActive() ? MeleeComp->GetWeapon() : nullptr;
	const bool bBothFree = Held && Held->IsUnarmed();
	const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
	const float Wide = FMath::Pow(Torn, 1.6f);
	for (int32 i = bBothFree ? 0 : 1; i < 2; ++i)
	{
		const float Side = i == 1 ? -1.f : 1.f;         // left is -Y
		// it doesn't come smoothly: they strain, and shake
		const float Shake = (0.15f + 0.55f * Torn) * FMath::Sin(Now * (37.f + 5.f * i)) + 0.35f * FMath::Sin(Now * 23.f + 2.f * i);
		FHandTarget& T = Targets[i];
		T = FHandTarget();
		Sources[i] = 5;
		T.Grip = FVector(17.f + 2.f * Wide, Side * (7.5f + 11.f * Wide + 0.4f * Shake), -13.f + 1.5f * Wide + 0.5f * Shake);
		T.FwdHint = FVector(-0.42f, -Side * (0.62f - 0.35f * Wide), 0.60f).GetSafeNormal();
		const FVector Palm = FVector(-0.85f, Side * 0.25f, -0.45f).GetSafeNormal();
		const FVector Thumb = FVector::CrossProduct(T.FwdHint, Palm) * (i == 1 ? 1.f : -1.f);
		T.Axis = (Thumb - T.FwdHint * FVector::DotProduct(Thumb, T.FwdHint)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		T.ElbowDir = FVector(0.1f, Side * 0.75f, -0.65f).GetSafeNormal();
		T.bRelaxed = true;
		T.Openness = 1.35f;
		T.Curl = 0.5f;
		T.IndexCurl = 0.42f;
	}
}

void UOperatorArmsComponent::HandToLure(FHandTarget* Targets, int32* Sources) const
{
	const AMyFPSPawn* Pawn = Cast<AMyFPSPawn>(GetOwner());
	const USceneComponent* Eye = GetAttachParent();
	FVector Where;
	if (!Pawn || !Eye || !bFullBody || !Pawn->GetLureHand(Where))
	{
		return;
	}
	const FTransform EyeT = Eye->GetComponentTransform();
	FHandTarget& T = Targets[1];
	T = FHandTarget();
	Sources[1] = 7;
	T.Grip = EyeT.InverseTransformPosition(Where);
	T.Grip = FVector(FMath::Clamp(T.Grip.X, 15.0, 60.0), FMath::Clamp(T.Grip.Y, -44.0, 20.0), FMath::Clamp(T.Grip.Z, -46.0, 24.0));
	// a fist with a handle hanging through it: knuckles ahead, palm in and down
	const FVector Palm = FVector(0.10f, 0.80f, -0.58f).GetSafeNormal();
	T.FwdHint = FVector(0.97f, -0.12f, 0.05f);
	T.FwdHint = (T.FwdHint - Palm * FVector::DotProduct(T.FwdHint, Palm)).GetSafeNormal();
	T.Axis = FVector::CrossProduct(T.FwdHint, Palm).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	T.ElbowDir = FVector(-0.25f, -0.50f, -0.82f).GetSafeNormal();
	T.bRelaxed = true;
	T.Openness = 0.4f;
	T.Curl = 0.95f;
	T.IndexCurl = 0.95f;
}

void UOperatorArmsComponent::HandsToChoir(FHandTarget* Targets, int32* Sources) const
{
	const AMyFPSPawn* Pawn = Cast<AMyFPSPawn>(GetOwner());
	const USceneComponent* Eye = GetAttachParent();
	FVector Where[2];		// right, left, like the targets
	int32 Kind = 0;
	if (!Pawn || !Eye || !bFullBody || !Pawn->GetChoirHands(Where[1], Where[0], Kind))
	{
		return;
	}
	const FTransform EyeT = Eye->GetComponentTransform();
	for (int32 i = Pawn->HasBothHands() ? 0 : 1; i < 2; ++i)
	{
		if (!Pawn->HasArm(i == 1)) continue;
		const float Side = i == 1 ? -1.f : 1.f;
		FHandTarget& T = Targets[i];
		T = FHandTarget();
		Sources[i] = 6;
		T.Grip = EyeT.InverseTransformPosition(Where[i]);
		T.Grip = FVector(FMath::Clamp(T.Grip.X, 15.0, 64.0), FMath::Clamp(T.Grip.Y, -46.0, 46.0), FMath::Clamp(T.Grip.Z, -48.0, 30.0));
		const FVector Palm = (Kind == 1 ? FVector(0.12f, -Side, 0.05f) : FVector(0.45f, -Side * 0.45f, -0.80f)).GetSafeNormal();
		T.FwdHint = Kind == 1 ? FVector(0.80f, 0.f, 0.60f) : FVector(0.86f, -Side * 0.18f, 0.44f);
		T.FwdHint = (T.FwdHint - Palm * FVector::DotProduct(T.FwdHint, Palm)).GetSafeNormal();
		const FVector Thumb = FVector::CrossProduct(T.FwdHint, Palm) * (i == 1 ? 1.f : -1.f);
		T.Axis = Thumb.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		T.ElbowDir = FVector(-0.15f, Side * 0.55f, -0.8f).GetSafeNormal();
		T.bRelaxed = true;
		T.Openness = Kind == 1 ? 0.85f : 2.f;
		T.Curl = Kind == 1 ? 0.3f : 0.95f;
		T.IndexCurl = Kind == 1 ? 0.25f : 0.9f;
	}
}

void UOperatorArmsComponent::HandsToFloor(FHandTarget* Targets, int32* Sources) const
{
	const AMyFPSPawn* Pawn = Cast<AMyFPSPawn>(GetOwner());
	const USceneComponent* Eye = GetAttachParent();
	const UAHDyingComponent* End = Pawn ? Pawn->GetDying() : nullptr;
	float Down = 1.f, Over = 0.f, High = 0.f, Since = 0.f;
	if (!End || !Eye || !bFullBody || !End->GetFall(Down, Over, High, Since))
	{
		return;
	}
	const FVector Up = Eye->GetComponentQuat().UnrotateVector(FVector::UpVector);      // which way's up, from in here
	const float There = FMath::SmoothStep(0.25f, 0.95f, Over);
	// it isn't finished with you all at once
	float Jerk = 0.f;
	for (const float At : { 0.55f, 0.82f, 1.55f, 2.35f })
	{
		if (Since > At) Jerk = FMath::Max(Jerk, FMath::Exp(-8.f * (Since - At)) * (1.f - 0.30f * At));
	}
	for (int32 i = 0; i < 2; ++i)
	{
		// (a stump, or whatever's grown there, goes the same way)
		const float Side = i == 1 ? -1.f : 1.f;      // left is -Y
		const bool bUnder = Side * Down > 0.f;
		FHandTarget& T = Targets[i];
		T = FHandTarget();
		Sources[i] = 9;
		// hanging, on the way
		const FVector Loose(24.f, Side * 15.f, -30.f), LoosePalm(0.f, -Side, 0.f), LooseFwd(0.42f, 0.f, -0.90f);
		// on the floor. Where that is depends on how far over you are. What's held (the middle of a fist) is above a palm that's up, and under one that's down
		FVector Flat = bUnder ? FVector(38.f, 0.f, -2.f) : FVector(30.f, 0.f, -13.f);
		const FVector Palm = bUnder ? Up : -Up;
		if (FMath::Abs(Up.Y) > 0.25)
		{
			Flat.Y = FMath::Clamp((-(High - (bUnder ? 5.2f : 1.8f)) - Flat.X * Up.X - Flat.Z * Up.Z) / Up.Y, -34., 34.);
		}
		else
		{
			Flat = Loose;
		}
		T.Grip = FMath::Lerp(Loose, Flat, There) + Up * (0.9f * Jerk);
		const FVector P = FMath::Lerp(LoosePalm, Palm, There).GetSafeNormal(UE_SMALL_NUMBER, Palm);
		T.FwdHint = FMath::Lerp(LooseFwd, bUnder ? FVector(0.88f, 0.f, 0.40f) : FVector(0.86f, 0.f, 0.46f), There);
		T.FwdHint = (T.FwdHint - P * FVector::DotProduct(T.FwdHint, P)).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		T.Axis = (FVector::CrossProduct(T.FwdHint, P) * (i == 1 ? 1.f : -1.f)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		T.ElbowDir = FMath::Lerp(FVector(-0.35f, Side * 0.35f, -0.85f), (bUnder ? -Up * 0.45 : Up * 0.30) + FVector(-0.35f, 0.f, -0.75f), There).GetSafeNormal();
		T.bRelaxed = true;
		// a hand with nobody in it closes a little by itself
		T.Openness = FMath::Lerp(1.25f, bUnder ? 0.95f : 0.42f, There) + 0.55f * Jerk;
		T.Curl = (bUnder ? 0.40f : 0.24f) + 0.35f * Jerk;
		T.IndexCurl = (bUnder ? 0.30f : 0.18f) + 0.45f * Jerk;
	}
}

// ------------------------------------------------------------------ tick

void UOperatorArmsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bReady || !IsVisible())
	{
		return;
	}

	const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.1f);

	// Trigger discipline: finger onto the trigger only while aiming / pressing fire / just after a shot
	{
		float Want = 1.f;
		if (bTriggerDiscipline)
		{
			Want = 0.f;
			if (const AGun* G = Gun.Get())
			{
				const UWorld* World = GetWorld();
				const float Since = World ? static_cast<float>(World->GetTimeSeconds()) - G->GetLastFireTime() : 1.e6f;
				bool bFirePressed = false;
				if (const APawn* P = Cast<APawn>(GetOwner()))
				{
					if (const APlayerController* PC = Cast<APlayerController>(P->GetController()))
					{
						bFirePressed = PC->IsInputKeyDown(EKeys::LeftMouseButton);
					}
				}
				if (G->GetAimAlpha() > 0.35f || bFirePressed || (Since >= 0.f && Since < TriggerReadyHoldSeconds))
				{
					Want = 1.f;
				}
				if (G->IsReloading())
				{
					Want = 0.f;   // finger off the trigger while the hands work
				}
			}
		}
		const float Travel = FMath::Max(TriggerFingerTravelSeconds, 0.03f) * (Want < TriggerReady ? 2.f : 1.f);
		TriggerReady = FMath::FInterpConstantTo(TriggerReady, Want, Dt, 1.f / Travel);
	}

	// A shot goes into the hands before it goes into the arms: how far the gun's got ahead of whoever's holding it
	{
		const AGun* G = Gun.Get();
		const float Now = G ? G->GetTossed() : 0.f;
		if (!G || FMath::Abs(Now - TossedLate) > 25.f) TossedLate = Now;
		TossedLate += (Now - TossedLate) * (1.f - FMath::Exp(-Dt / FMath::Max(SlipSeconds, 0.002f)));
		ShotSlip = FMath::Clamp((Now - TossedLate) * SlipShare, -0.8f, 2.4f);

		const float V = Dt > 1.e-4f && FMath::Abs(Now - TossedWas) < 25.f ? (Now - TossedWas) / Dt : 0.f;
		const float Jolt = FMath::Clamp(V - TossedV, -420.f, 420.f);
		TossedWas = Now;
		TossedV = V;
		const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Dt / 0.003f), 1, 24);
		const float H = FMath::Min(Dt, 0.07f) / static_cast<float>(Steps);
		for (int32 s = 0; s < 2; ++s)
		{
			const float W = 2.f * UE_PI * (s == 0 ? 14.f : 12.5f);
			ShakenV[s] += (FMath::Abs(Jolt) > 25.f ? Jolt : 0.f) * (s == 0 ? 0.62f : -0.42f);
			for (int32 k = 0; k < Steps; ++k)
			{
				ShakenV[s] += (-W * W * Shaken[s] - 2.f * 0.17f * W * ShakenV[s]) * H;
				Shaken[s] = FMath::Clamp(Shaken[s] + ShakenV[s] * H, -4.f, 4.f);
			}
		}
	}

	// Living hands: occasional re-grips while idle, and the support hand always re-seats after a reload
	{
		const AGun* G = Gun.Get();
		const UWorld* World = GetWorld();
		const float Since = (G && World) ? static_cast<float>(World->GetTimeSeconds()) - G->GetLastFireTime() : 1.e6f;
		const bool bReloadingNow = G && G->IsReloading();
		for (int32 i = 0; i < 2; ++i)
		{
			RegripTime[i] += Dt;
			RegripCountdown[i] -= Dt;
			if (RegripCountdown[i] <= 0.f)
			{
				const bool bCalm = Since > 2.f && !bReloadingNow && TriggerReady < 0.5f;
				if (bCalm && RegripTime[i] > 1.f)
				{
					RegripTime[i] = 0.f;
				}
				RegripCountdown[i] = FMath::FRandRange(RegripIntervalSeconds.X, FMath::Max(RegripIntervalSeconds.X, RegripIntervalSeconds.Y));
			}
		}
		if (bWasReloading && !bReloadingNow)
		{
			RegripTime[1] = -0.1f;   // left (support) hand settles back onto the grip
		}
		bWasReloading = bReloadingNow;
	}

	Lengthen();
	FHandTarget Targets[2];
	int32 Sources[2];
	GatherTargets(Targets, Sources);
	DriveFreeHand(Targets[1], Sources[1], Dt);
	FitMeleeHands(Targets, Sources, Dt);
	HandsToFace(Targets, Sources);
	HandsToMouth(Targets, Sources);
	HandsToChoir(Targets, Sources);
	HandToLure(Targets, Sources);
	HandsToFloor(Targets, Sources);

	// Blend in camera space when a hand changes what it's holding; otherwise track exactly
	for (int32 i = 0; i < 2; ++i)
	{
		if (Source[i] == -1)
		{
			Out[i] = Targets[i];
			Blend[i] = 1.f;
			Source[i] = Sources[i];
			continue;
		}
		bHoldChanged[i] = Sources[i] != Source[i];
		if (const bool bBusy = i == 1 && Sources[1] == 2 && Gun.IsValid() && Gun->IsHandWorking(); i == 1 && bBusy != bHandBusy)
		{
			bHandBusy = bBusy;
			bJobChanged = true;             // (nothing to blend: the gun says where it is. But it gets there like a hand)
		}
		if (bHoldChanged[i])
		{
			From[i] = Out[i];
			Blend[i] = 0.f;
			Source[i] = Sources[i];
		}
		Blend[i] = FMath::Min(1.f, Blend[i] + Dt / FMath::Clamp(SwitchBlendTime, 0.15f, 0.3f));
		if (Blend[i] >= 1.f)
		{
			Out[i] = Targets[i];
		}
		else
		{
			const float A = FMath::SmoothStep(0.f, 1.f, Blend[i]);
			Out[i].Grip = FMath::Lerp(From[i].Grip, Targets[i].Grip, A);
			const FVector FromAxis = From[i].Axis.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			const FVector ToAxis = Targets[i].Axis.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			Out[i].Axis = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(FromAxis, ToAxis), A)
				.RotateVector(FromAxis).GetSafeNormal(UE_SMALL_NUMBER, ToAxis);
			Out[i].Curl = FMath::Lerp(From[i].Curl, Targets[i].Curl, A);
			Out[i].IndexCurl = FMath::Lerp(From[i].IndexCurl, Targets[i].IndexCurl, A);
			Out[i].bFist = Targets[i].bFist;
			Out[i].GripDepth = FMath::Lerp(From[i].GripDepth, Targets[i].GripDepth, A);
			Out[i].ThumbCurl = Targets[i].ThumbCurl;
			Out[i].ThumbOpposition = Targets[i].ThumbOpposition;
			Out[i].FwdHint = Targets[i].FwdHint;
			Out[i].ThumbAim = Targets[i].ThumbAim;
			Out[i].bContact = Targets[i].bContact;
			Out[i].bSupportHull = Targets[i].bSupportHull;
			Out[i].SecFwd = Targets[i].SecFwd;
			Out[i].SecA = Targets[i].SecA;
			Out[i].SecB = Targets[i].SecB;
			Out[i].SecN = Targets[i].SecN;
			Out[i].PalmAngle = Targets[i].PalmAngle;
			Out[i].PalmPad = Targets[i].PalmPad;
			Out[i].PalmRoll = Targets[i].PalmRoll;
			Out[i].Knuckle = Targets[i].Knuckle;
			Out[i].FingerR = Targets[i].FingerR;
			Out[i].bThickness = Targets[i].bThickness;
			Out[i].ThumbTip = Targets[i].ThumbTip;
			Out[i].Slip = Targets[i].Slip;
			Out[i].Open = Targets[i].Open;
			Out[i].SlipAxis = Targets[i].SlipAxis;
			Out[i].bTrigger = Targets[i].bTrigger;
			Out[i].TriggerPull = Targets[i].TriggerPull;
			Out[i].IndexOff = Targets[i].IndexOff;
			Out[i].ThumbBase = Targets[i].ThumbBase;
			Out[i].bThumbFist = Targets[i].bThumbFist;
			Out[i].bThumbReal = Targets[i].bThumbReal;
			Out[i].ThumbRoot = Targets[i].ThumbRoot;
			Out[i].ThumbBend = Targets[i].ThumbBend;
			Out[i].bElbowSearch = Targets[i].bElbowSearch;
			Out[i].bRelaxed = Targets[i].bRelaxed;
			Out[i].Openness = Targets[i].Openness;
			Out[i].FingerLag = Targets[i].FingerLag;
			Out[i].ElbowDir = Targets[i].ElbowDir;
			Out[i].TriggerPos = FMath::Lerp(From[i].TriggerPos, Targets[i].TriggerPos, A);
			// an open hand (radius 0) blends into a wrap through the target's radius
			const float FromRadius = From[i].GripRadius > 0.f ? From[i].GripRadius : Targets[i].GripRadius;
			const float ToRadius = Targets[i].GripRadius > 0.f ? Targets[i].GripRadius : From[i].GripRadius;
			Out[i].GripRadius = FMath::Lerp(FromRadius, ToRadius, A);
			if (Targets[i].GripRadius <= 0.f && A > 0.5f)
			{
				Out[i].GripRadius = 0.f;
			}
		}
	}

	// The support hand carries the magazine during a reload: tell the gun where it is
	if (AGun* G = Gun.Get())
	{
		if (G->IsReloading() && Source[1] == 2)
		{
			if (const USceneComponent* Cam = GetAttachParent())
			{
				G->SetSupportHandForMag(Cam->GetComponentTransform().TransformPosition(Out[1].Grip));
			}
		}
	}

	// How fast each hand is moving (camera space) - drives elbow drag and grip tightness
	for (int32 i = 0; i < 2; ++i)
	{
		if (bHasPrevGrip[i] && Dt > KINDA_SMALL_NUMBER)
		{
			const FVector Velocity = ((Out[i].Grip - PrevGrip[i]) / Dt).GetClampedToMaxSize(600.f);
			HandVel[i] = FMath::VInterpTo(HandVel[i], Velocity, Dt, 10.f);
		}
		PrevGrip[i] = Out[i].Grip;
		bHasPrevGrip[i] = true;
	}

	// A shot jolts the shoulders back and up
	if (const AGun* G = Gun.Get())
	{
		const int32 Ammo = G->GetAmmoInMag();
		if (LastAmmo >= 0 && Ammo < LastAmmo && Source[0] == 2)
		{
			LagPosVel.X -= RecoilKick * Looseness;
			LagRotVel.X += RecoilKick * 2.5f * Looseness;
		}
		LastAmmo = Ammo;
	}

	UpdateBody(Dt);

	// camera space -> component space, then solve (right first: the support hand wraps its fingers)
	ResetPoseCache();
	LastDt = Dt;
	bFiringJointsValid = false;
	const FTransform Rel = GetRelativeTransform();
	for (int32 i = 0; i < 2; ++i)
	{
		FHandTarget T = Out[i];
		T.Grip = Rel.InverseTransformPosition(Out[i].Grip);
		T.Axis = Rel.GetRotation().UnrotateVector(Out[i].Axis);
		T.FwdHint = Rel.GetRotation().UnrotateVector(Out[i].FwdHint);
		T.ThumbAim = Rel.GetRotation().UnrotateVector(Out[i].ThumbAim);
		T.SecFwd = Rel.GetRotation().UnrotateVector(Out[i].SecFwd);
		T.TriggerPos = Rel.InverseTransformPosition(Out[i].TriggerPos);
		T.ElbowDir = Rel.GetRotation().UnrotateVector(Out[i].ElbowDir);

		const FVector ElbowExtra = (HandVel[i] * (-ElbowDrag * Looseness)).GetClampedToMaxSize(0.6f);
		const float Squeeze = FMath::Clamp(static_cast<float>(HandVel[i].Size()) / 300.f, 0.f, 1.f);
		SolveArm(Arms[i], i == 0, T, ElbowExtra, Squeeze);
		bFingerInit[i] = true;
	}
	if (!Skin)
	{
		DriveHelperJoints();
		DriveFlexPads();
	}

	MarkRefreshTransformDirty();
	RefreshBoneTransforms();
	if (Skin)
	{
		Skin->Present(BoneSpaceTransforms, DeltaTime);
		if (SkinLogTimer > 0.f && (SkinLogTimer -= DeltaTime) <= 0.f)
		{
			UE_LOG(LogTemp, Log, TEXT("OperatorArms: correctives are moving skin joints by up to %.2f cm right now"), Skin->GetCorrectiveCm());
		}
	}
	KeepSkinTexturesLoaded(Dt);
	TickSkin(Dt);
}

void UOperatorArmsComponent::MakeHair()
{
	USkinnedMeshComponent* On = Skin ? static_cast<USkinnedMeshComponent*>(Skin.Get()) : this;
	const USkinnedAsset* Body = On->GetSkinnedAsset();
	for (int32 i = 0; i < 2; ++i)
	{
		Hair[i] = nullptr;
		const TCHAR* Where = i == 0 ? TEXT("/Game/AnomalyHunter/Characters/ArmHair/SKM_AH_ArmHair_L.SKM_AH_ArmHair_L") : TEXT("/Game/AnomalyHunter/Characters/ArmHair/SKM_AH_ArmHair_R.SKM_AH_ArmHair_R");
		USkeletalMesh* Asset = AHMetaHuman::LoadSkeletalMesh(FSoftObjectPath(Where));
		if (!Asset || !GetOwner() || !Body || !AHMetaHuman::SkeletonsCompatible(Asset->GetSkeleton(), Body->GetSkeleton()))
		{
			continue;
		}
		USkeletalMeshComponent* New = NewObject<USkeletalMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		New->SetupAttachment(On);
		New->SetSkeletalMeshAsset(Asset);
		New->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		New->SetOnlyOwnerSee(true);
		New->SetCastShadow(false);
		New->bUseBoundsFromLeaderPoseComponent = true;
		New->PrimaryComponentTick.TickGroup = On->PrimaryComponentTick.TickGroup;
		New->RegisterComponent();
		New->SetLeaderPoseComponent(On, true);
		Hair[i] = New;
		Followers.Add(New);
	}
	if (Hair[0] || Hair[1])
	{
		UE_LOG(LogTemp, Log, TEXT("OperatorArms: hair on %d arms"), (Hair[0] ? 1 : 0) + (Hair[1] ? 1 : 0));
	}
}

void UOperatorArmsComponent::TickSkin(float Dt)
{
	const AMyFPSPawn* You = Cast<AMyFPSPawn>(GetOwner());
	if (!You)
	{
		return;
	}
	// The hair's finer than a pixel: it takes a few frames to add up to hair. A muzzle flash is one frame, and in that one it's black crumbs all over his arm
	const AGun* Held = You->GetCurrentGun();
	const bool bFlash = Held && Held->IsFlashing();
	for (USkeletalMeshComponent* One : Hair) if (One && One->bHiddenInGame != bFlash) One->SetHiddenInGame(bFlash);

	// a couple of sprints and it's there; it takes a minute or two to dry
	const float Worked = 1.f - FMath::Clamp(You->GetStamina() / FMath::Max(You->GetMaxStamina(), 1.f), 0.f, 1.f);
	const float Want = FMath::Clamp(0.12f + Worked * 1.05f + You->GetFear01() * 0.35f, 0.f, 1.f);
	Sweat = FMath::FInterpConstantTo(Sweat, Want, Dt, Want > Sweat ? 0.07f : 0.011f);

	SkinTickTimer -= Dt;
	if (SkinTickTimer > 0.f)
	{
		return;
	}
	SkinTickTimer = 0.2f;
	if (Hair[0] || Hair[1])
	{
		const UAHLimbsComponent* Limbs = GetOwner()->FindComponentByClass<UAHLimbsComponent>();
		for (int32 i = 0; i < 2; ++i)
		{
			const bool bShow = GetVisibleFlag() && (!Limbs || Limbs->IsArmWhole(i == 0));
			if (IsValid(Hair[i]) && Hair[i]->GetVisibleFlag() != bShow)
			{
				Hair[i]->SetVisibility(bShow);
			}
		}
	}
	UMeshComponent* Drawn = Skin ? static_cast<UMeshComponent*>(Skin.Get()) : this;
	if (FMath::Abs(Sweat - ShownSweat) < 0.02f)
	{
		return;
	}
	ShownSweat = Sweat;
	static const FName Grain(TEXT("Micro Skin Roughess"));     // (sic: that's what the MetaHuman's skin calls it)
	const float Rough = FMath::Lerp(static_cast<float>(SweatRoughness.X), static_cast<float>(SweatRoughness.Y), Sweat * Sweat * (3.f - 2.f * Sweat));
	for (int32 Slot = 0; Slot < Drawn->GetNumMaterials(); ++Slot)
	{
		UMaterialInterface* Look = Drawn->GetMaterial(Slot);
		float Is = 0.f;
		if (!Look || !Look->GetScalarParameterValue(FHashedMaterialParameterInfo(Grain), Is))
		{
			continue;
		}
		UMaterialInstanceDynamic* Own = Cast<UMaterialInstanceDynamic>(Look);
		if (!Own)
		{
			Own = Drawn->CreateDynamicMaterialInstance(Slot, Look);
		}
		if (Own)
		{
			Own->SetScalarParameterValue(Grain, Rough);
		}
	}
}

// ------------------------------------------------------------------ IK

/**
 * Joint bends for a finger chain wrapped round an OVAL handle section (half-width SemiSide across the
 * palm, half-depth SemiDepth front to back, both already including the finger pad). The knuckle sits on
 * the palm side of the oval with the straight finger pointing forward (tangent); each joint is marched
 * along the outline until it is one bone length from the previous one, and the bend at a joint is the
 * turn between the bones either side of it. A circle gives the same answer as the chord formula.
 */
static void AHArmsWrapOval(float SemiSide, float SemiDepth, const float BoneLen[3], float OutBend[3])
{
	auto P = [SemiSide, SemiDepth](double Th) { return FVector2D(SemiSide * FMath::Cos(Th), SemiDepth * FMath::Sin(Th)); };
	double Th = UE_DOUBLE_PI;                 // (-side, 0): the palm side
	FVector2D At = P(Th);
	FVector2D PrevDir(0.f, 1.f);              // a straight finger points forward along the tangent
	const double Step = 0.01;
	for (int32 j = 0; j < 3; ++j)
	{
		const float Len = FMath::Max(BoneLen[j], 0.01f);
		double T = Th;
		FVector2D Best = At;
		float BestDist = 0.f;
		bool bFound = false;
		for (int32 k = 0; k < 600; ++k)       // at most ~1.9 pi round the outline
		{
			const double Next = T - Step;
			const FVector2D Q = P(Next);
			const float D = static_cast<float>(FVector2D::Distance(Q, At));
			if (D >= Len)
			{
				// refine between T and Next
				const float D0 = static_cast<float>(FVector2D::Distance(P(T), At));
				const double Alpha = (D - D0) > KINDA_SMALL_NUMBER ? (Len - D0) / (D - D0) : 1.0;
				T = T - Step * FMath::Clamp(Alpha, 0.0, 1.0);
				Best = P(T);
				bFound = true;
				break;
			}
			if (D > BestDist)
			{
				BestDist = D;
				Best = Q;
			}
			T = Next;
		}
		const FVector2D Dir = (Best - At).GetSafeNormal();
		// positive = curling in towards the handle (from forward (0,1) round to +side)
		const float Cross = static_cast<float>(PrevDir.X * Dir.Y - PrevDir.Y * Dir.X);
		const float Dot = static_cast<float>(FVector2D::DotProduct(PrevDir, Dir));
		OutBend[j] = FMath::Max(0.f, -FMath::Atan2(Cross, Dot));
		if (!bFound)
		{
			OutBend[j] = FMath::Max(OutBend[j], UE_HALF_PI);   // handle too small for the bone: close hard
		}
		At = Best;
		Th = bFound ? T : Th - UE_DOUBLE_PI;
		PrevDir = Dir.IsNearlyZero() ? PrevDir : Dir;
	}
}

// ------------------------------------------------------------------ contact grip geometry
// A grip cross-section as a convex polygon in the section plane (X across the grip towards the muzzle,
// Y to the gun's right). Sd() is the polygon's (sharp-cornered) signed distance: < 0 inside.
// Offline twin with renders: Tools/handsim/grip3.py.
namespace AHGrip
{
	struct FHull
	{
		TArray<FVector2D, TInlineAllocator<64>> P, N;

		void Build(TArray<FVector2D, TInlineAllocator<256>>& Pts)
		{
			P.Reset();
			N.Reset();
			Pts.Sort([](const FVector2D& L, const FVector2D& R) { return L.X < R.X || (L.X == R.X && L.Y < R.Y); });
			auto Cross = [](const FVector2D& O, const FVector2D& A, const FVector2D& B)
			{
				return (A.X - O.X) * (B.Y - O.Y) - (A.Y - O.Y) * (B.X - O.X);
			};
			TArray<FVector2D, TInlineAllocator<128>> Lo, Up;
			for (const FVector2D& Q : Pts)
			{
				while (Lo.Num() >= 2 && Cross(Lo[Lo.Num() - 2], Lo.Last(), Q) <= 0.f) { Lo.RemoveAt(Lo.Num() - 1); }
				Lo.Add(Q);
			}
			for (int32 i = Pts.Num() - 1; i >= 0; --i)
			{
				const FVector2D& Q = Pts[i];
				while (Up.Num() >= 2 && Cross(Up[Up.Num() - 2], Up.Last(), Q) <= 0.f) { Up.RemoveAt(Up.Num() - 1); }
				Up.Add(Q);
			}
			for (int32 i = 0; i + 1 < Lo.Num(); ++i) { P.Add(Lo[i]); }
			for (int32 i = 0; i + 1 < Up.Num(); ++i) { P.Add(Up[i]); }
			for (int32 i = 0; i < P.Num(); ++i)
			{
				const FVector2D E = P[(i + 1) % P.Num()] - P[i];
				N.Add(FVector2D(E.Y, -E.X).GetSafeNormal());
			}
		}

		float Sd(const FVector2D& Q) const
		{
			float M = -1.e9f;
			for (int32 i = 0; i < P.Num(); ++i)
			{
				M = FMath::Max(M, static_cast<float>(FVector2D::DotProduct(N[i], Q - P[i])));
			}
			return M;
		}

		float Support(const FVector2D& Dir) const
		{
			float M = -1.e9f;
			for (const FVector2D& Q : P)
			{
				M = FMath::Max(M, static_cast<float>(FVector2D::DotProduct(Q, Dir)));
			}
			return M;
		}
	};

	static void AddSuperellipse(TArray<FVector2D, TInlineAllocator<256>>& Out, float A, float B, float Exp, int32 K = 32)
	{
		const float E = 2.f / FMath::Max(Exp, 1.f);
		for (int32 k = 0; k < K; ++k)
		{
			const float Ang = 2.f * UE_PI * k / K;
			const float Cs = FMath::Cos(Ang), Sn = FMath::Sin(Ang);
			Out.Add(FVector2D(B * FMath::Sign(Cs) * FMath::Pow(FMath::Abs(Cs), E), A * FMath::Sign(Sn) * FMath::Pow(FMath::Abs(Sn), E)));
		}
	}

	static FVector2D Rot2(const FVector2D& D, float Ang)
	{
		const float Cs = FMath::Cos(Ang), Sn = FMath::Sin(Ang);
		return FVector2D(Cs * D.X - Sn * D.Y, Sn * D.X + Cs * D.Y);
	}

	static bool SegClear(const FHull& H, const FVector2D& P, const FVector2D& D, float L, float R)
	{
		for (int32 i = 1; i <= 8; ++i)
		{
			if (H.Sd(P + D * (L * i / 8.f)) < R)
			{
				return false;
			}
		}
		return true;
	}

	/** Close a 3-bone finger round the hull: each bone bends (from the previous bone's direction) as far as
	 *  it can without its pad going inside, so it ends up touching. Bisection on the bend angle. */
	static void March(const FHull& H, FVector2D P, FVector2D D, const float Len[3], const FVector& Thick, float Sign,
		const float MaxBend[3], float Compress, float Out[3])
	{
		const float Lo = -0.35f;
		D = D.GetSafeNormal();
		for (int32 j = 0; j < 3; ++j)
		{
			// each bone is as thick as it really is: a fingertip is half what a knuckle is (one number for all three left the tips hovering)
			const float Rj = FMath::Max(FMath::Min(static_cast<float>(Thick[j]) - Compress, H.Sd(P) - 0.02f), 0.f);
			float A = Lo, B = MaxBend[j], Th;
			if (SegClear(H, P, Rot2(D, Sign * B), Len[j], Rj)) { Th = B; }
			else if (!SegClear(H, P, Rot2(D, Sign * A), Len[j], Rj)) { Th = A; }
			else
			{
				for (int32 It = 0; It < 12; ++It)
				{
					const float M = 0.5f * (A + B);
					if (SegClear(H, P, Rot2(D, Sign * M), Len[j], Rj)) { A = M; } else { B = M; }
				}
				Th = A;
			}
			D = Rot2(D, Sign * Th);
			P += D * Len[j];
			Out[j] = Th;
		}
	}

	/** Trigger finger: the last joint's pad on the trigger face, distal bone across the blade, the middle
	 *  joint kept clear of the frame. Coarse grid + local refine (DIP coupled to 0.7 x PIP). */
	static void TriggerIK(const FHull& H, const FVector2D& Q0, const FVector2D& D0, const float Len[3], float Sign,
		const FVector2D& Trig, const FVector2D& CrossDir, float Out[3])
	{
		auto Cost = [&](float B0, float B1) -> float
		{
			FVector2D P = Q0, D = D0.GetSafeNormal(), P1 = Q0, P2 = Q0, D2 = D;
			const float Bs[3] = { B0, B1, 0.7f * B1 };
			for (int32 j = 0; j < 3; ++j)
			{
				D = Rot2(D, Sign * Bs[j]);
				if (j == 1) { P1 = P; }
				if (j == 2) { P2 = P; D2 = D; }
				P += D * Len[j];
			}
			const FVector2D Pad = P2 + FVector2D(-D2.Y, D2.X) * (Sign * 0.6f);
			return static_cast<float>(FVector2D::Distance(Pad, Trig)) + (H.Sd(P1) < 0.7f ? 2.f : 0.f)
				+ 1.5f * (1.f - static_cast<float>(FVector2D::DotProduct(D2, CrossDir)));
		};
		float Best = 1.e9f, BB0 = 0.f, BB1 = 0.f;
		for (int32 i = 0; i <= 26; ++i)
		{
			for (int32 k = 0; k <= 32; ++k)
			{
				const float B0 = -0.4f + 1.3f * i / 26.f, B1 = 1.6f * k / 32.f;
				const float C = Cost(B0, B1);
				if (C < Best) { Best = C; BB0 = B0; BB1 = B1; }
			}
		}
		for (float Step = 0.025f; Step > 0.002f; Step *= 0.5f)
		{
			for (int32 Di = -1; Di <= 1; ++Di)
			{
				for (int32 Dk = -1; Dk <= 1; ++Dk)
				{
					const float B0 = FMath::Clamp(BB0 + Di * Step, -0.4f, 0.9f), B1 = FMath::Clamp(BB1 + Dk * Step, 0.f, 1.6f);
					const float C = Cost(B0, B1);
					if (C < Best) { Best = C; BB0 = B0; BB1 = B1; }
				}
			}
		}
		Out[0] = BB0;
		Out[1] = BB1;
		Out[2] = 0.7f * BB1;
	}
}

void UOperatorArmsComponent::SolveArm(const FArmRig& A, bool bRight, const FHandTarget& T, const FVector& ElbowExtraCam, float Squeeze)
{
	const FVector MeshFwd = MeshBasis.GetAxisX();
	const FVector Axis = T.Axis.GetSafeNormal(UE_SMALL_NUMBER, -A.Palmar);
	const float Scale = FMath::Max(ActiveScale(), KINDA_SMALL_NUMBER);
	const float InvScale = 1.f / Scale;
	const bool bWrap = T.GripRadius > KINDA_SMALL_NUMBER;

	// 0. Shoulder: the clavicle swings so the shoulder follows the hand a little
	const FVector ClavRest = A.S - A.C0;
	const FVector Neutral = A.S + MeshFwd * (0.7f * (A.L1 + A.L2));
	const FVector Shift = ((T.Grip - Neutral) * (FMath::Min(ShoulderFollow * Looseness, 0.6f) * (T.bRelaxed ? 0.3f : 1.f)))   // a hanging arm doesn't pull the shoulder down
		.GetClampedToMaxSize(MaxShoulderShift * A.L1);
	const int32 SideIdx = bRight ? 0 : 1;
	ShoulderShift[SideIdx] = bFingerInit[SideIdx] ? FMath::VInterpTo(ShoulderShift[SideIdx], Shift, LastDt, 12.f) : Shift;
	FQuat QClav = FQuat::Identity;
	FVector S = A.S;
	if (!ShoulderShift[SideIdx].IsNearlyZero() && ClavRest.SizeSquared() > KINDA_SMALL_NUMBER)
	{
		QClav = FQuat::FindBetweenVectors(ClavRest, A.S + ShoulderShift[SideIdx] - A.C0);
		S = A.C0 + QClav.RotateVector(ClavRest);   // clavicle keeps its length
	}
	SetBoneRotationCS(A.Clav, QClav * A.RClav);

	// 1. Hand orientation: index->pinky runs down the handle, knuckles roughly along the arm
	const FVector Hint = !T.FwdHint.IsNearlyZero()
		? T.FwdHint.GetSafeNormal()
		: (T.Grip - S).GetSafeNormal(UE_SMALL_NUMBER, MeshFwd);
	FVector HandFwd = Hint - Axis * FVector::DotProduct(Hint, Axis);
	if (!HandFwd.Normalize())
	{
		const FVector Fallback = FMath::Abs(FVector::DotProduct(Axis, MeshFwd)) < 0.9f
			? MeshFwd : MeshBasis.GetAxisY();
		HandFwd = (Fallback - Axis * FVector::DotProduct(Fallback, Axis)).GetSafeNormal();
	}
	FQuat QHand = FRotationMatrix::MakeFromXY(HandFwd, -Axis).ToQuat() * A.HandBasisRest.Inverse();

	// 2. Where the handle's axis sits in the rest hand: under the knuckles, one palm pad + the
	//    handle radius out from the bones (so the palm skin touches the handle surface).
	const FVector GripRest = bWrap
		? FMath::Lerp(A.H0, A.Mid1, GripAlongWrap) + A.Palmar * ((PalmPadCm + T.GripRadius) * InvScale)
		: FMath::Lerp(A.H0, A.Mid1, GripAlong) + A.Palmar * (GripPalmDepth * A.PalmLen);

	// 2b. Contact grip (pistols): palm flat on the real section's tangent line, middle knuckle placed by
	//     position, palm rolled along the grip (Tools/handsim/grip3.py is the same maths, offline).
	bool bContact = T.bContact && bFullBody;
	FVector SecEx = FVector::ForwardVector, SecEy = FVector::RightVector;
	AHGrip::FHull Hull;
	FVector ContactMcp = FVector::ZeroVector;
	auto To2 = [&](const FVector& P, float& OutH) -> FVector2D
	{
		const FVector D = P - T.Grip;
		OutH = static_cast<float>(FVector::DotProduct(D, Axis));
		return FVector2D(FVector::DotProduct(D, SecEx), FVector::DotProduct(D, SecEy));
	};
	auto To3 = [&](const FVector2D& Q, float H) -> FVector
	{
		return T.Grip + SecEx * Q.X + SecEy * Q.Y + Axis * H;
	};
	if (bContact)
	{
		const FVector SecRef = T.SecFwd.IsNearlyZero() ? Hint : T.SecFwd;   // melee: knuckles away from the shoulder
		SecEx = (SecRef - Axis * FVector::DotProduct(SecRef, Axis)).GetSafeNormal();
		SecEy = FVector::CrossProduct(Axis, SecEx).GetSafeNormal();
		bContact = !SecEx.IsNearlyZero() && !SecEy.IsNearlyZero();
	}
	if (bContact)
	{
		TArray<FVector2D, TInlineAllocator<256>> Pts;
		AHGrip::AddSuperellipse(Pts, T.SecA, T.SecB, T.SecN);
		if (T.bSupportHull && bFiringJointsValid)
		{
			// the support fingers close round the firing fingers (middle/ring/pinky, below the guard)
			for (int32 F = 0; F + 3 < FiringJoints.Num(); F += 4)
			{
				for (int32 Sg = 0; Sg < 3; ++Sg)
				{
					for (int32 K = 0; K < 3; ++K)
					{
						float H = 0.f;
						const FVector2D Q = To2(FMath::Lerp(FiringJoints[F + Sg], FiringJoints[F + Sg + 1], 0.5f * K), H);
						if (H > 2.5f)
						{
							continue;
						}
						for (int32 C8 = 0; C8 < 8; ++C8)
						{
							const float Ang = C8 * UE_PI / 4.f;
							Pts.Add(Q + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * FiringFingerHullRadius);
						}
					}
				}
			}
		}
		Hull.Build(Pts);

		const float SideSign = bRight ? 1.f : -1.f;
		const float Phi = FMath::DegreesToRadians(T.PalmAngle);
		const FVector2D N2(FMath::Cos(Phi), FMath::Sin(Phi));
		const FVector2D Tang = FVector2D(N2.Y, -N2.X) * SideSign;   // the way the fingers travel round the grip
		const FVector N3 = SecEx * N2.X + SecEy * N2.Y;
		FVector Fwd = SecEx * Tang.X + SecEy * Tang.Y;
		if (!FMath::IsNearlyZero(T.PalmRoll))
		{
			Fwd = FQuat(FVector::CrossProduct(Fwd, Axis).GetSafeNormal(), FMath::DegreesToRadians(T.PalmRoll)).RotateVector(Fwd);
		}
		const FQuat QC = FRotationMatrix::MakeFromXY(Fwd, -Axis).ToQuat() * A.HandBasisRest.Inverse();
		if (FVector::DotProduct(QC.RotateVector(A.Palmar), -N3) > 0.5f && FMath::Abs(Tang.X) > 0.05f)
		{
			const FVector2D QLine = N2 * (Hull.Support(N2) + T.PalmPad);
			const float SAlong = (T.Knuckle.X - QLine.X) / Tang.X;
			ContactMcp = To3(QLine + Tang * SAlong, T.Knuckle.Y);
			QHand = QC;
			if (!FMath::IsNearlyZero(T.Slip) && !T.SlipAxis.IsNearlyZero())
			{
				// a shot: the gun turns in the hand before the hand's had time to follow it
				const FQuat Behind(T.SlipAxis, FMath::DegreesToRadians(T.Slip));
				ContactMcp = T.Grip + Behind.RotateVector(ContactMcp - T.Grip);
				QHand = (Behind * QC).GetNormalized();
			}
		}
		else
		{
			bContact = false;   // the hand would face away from the grip: keep the old wrap
		}
	}
	const FVector AnchorRest = bContact ? A.Mid1 : GripRest;
	const FVector AnchorTarget = bContact ? ContactMcp : T.Grip;
	FVector WristTarget = AnchorTarget - QHand.RotateVector(AnchorRest - A.W0);

	const FQuat QHold = QHand;                         // the hold itself, before easing and wrist limits
	const FVector HoldPos = WristTarget + QHand.RotateVector(A.H0 - A.W0);

	// A new hold (gun -> magazine, swinging -> wall, wrap -> contact grip): the hand glides over, it never jumps
	const bool bNewJob = SideIdx == 1 && bJobChanged;
	if (SideIdx == 1) bJobChanged = false;
	EaseHand(SideIdx, QHand, WristTarget, bNewJob || bHoldChanged[SideIdx] || bContact != bWasContact[SideIdx] || bWrap != bWasWrap[SideIdx]);
	bWasContact[SideIdx] = bContact;
	bWasWrap[SideIdx] = bWrap;
	WristSlack[SideIdx] = FMath::FInterpTo(WristSlack[SideIdx], bContact ? 1.f : 0.f, LastDt, 8.f);

	// Elbow points down-and-out, and drags behind a fast-moving hand
	const AMyFPSPawn* Aimer = Cast<AMyFPSPawn>(GetOwner());
	const FVector PistolPole = FMath::Lerp(PistolElbowPole.GetSafeNormal(), PistolElbowPoleAimed.GetSafeNormal(), Aimer ? Aimer->GetAimAlpha() : 0.f);
	FVector PoleCam = (bFullBody ? (bContact && T.bElbowSearch ? PistolPole : BodyElbowPole) : ElbowPole).GetSafeNormal(UE_SMALL_NUMBER, FVector(0.f, 0.f, -1.f));
	if (!bRight)
	{
		PoleCam.Y = -PoleCam.Y;
	}
	PoleCam += ElbowExtraCam;
	FVector Pole = GetRelativeTransform().GetRotation().UnrotateVector(PoleCam.GetSafeNormal(UE_SMALL_NUMBER, FVector(0.f, 0.f, -1.f)));

	if (!T.ElbowDir.IsNearlyZero())
	{
		Pole = T.ElbowDir;
	}

	// 3. Two-bone IK from the (moved) shoulder to a wrist position
	FVector Elbow = A.E0;
	FVector Wrist = A.W0;
	FQuat QUpper = FQuat::Identity;
	FQuat QFore = FQuat::Identity;
	auto SolveChain = [&](const FVector& WristTarget)
	{
		const FVector ToWrist = WristTarget - S;
		float Dist = ToWrist.Size();
		const FVector Dir = (Dist > KINDA_SMALL_NUMBER) ? ToWrist / Dist : MeshFwd;
		const float MinReach = FMath::Abs(A.L1 - A.L2) + 0.01f * FMath::Min(A.L1, A.L2);
		const float MaxReach = FMath::Max(MinReach, (A.L1 + A.L2) * 0.98f);
		Dist = FMath::Clamp(Dist, MinReach, MaxReach);
		Wrist = S + Dir * Dist;

		const float Along = (A.L1 * A.L1 - A.L2 * A.L2 + Dist * Dist) / (2.f * Dist);
		const float Height = FMath::Sqrt(FMath::Max(A.L1 * A.L1 - Along * Along, 0.f));

		FVector PoleDir = Pole - Dir * FVector::DotProduct(Pole, Dir);
		if (!PoleDir.Normalize())
		{
			const FVector Fallback = FMath::Abs(FVector::DotProduct(Dir, MeshDown)) < 0.9f
				? MeshDown : MeshBasis.GetAxisY();
			PoleDir = (Fallback - Dir * FVector::DotProduct(Fallback, Dir)).GetSafeNormal();
		}
		Elbow = S + Dir * Along + PoleDir * Height;

		if (bFullBody && bHingeElbow && !A.HingeRest.IsNearlyZero())
		{
			// A real elbow is a hinge: both bones keep the hinge axis between them, so the upper arm rolls with the
			// bend (no twisted elbow skin) and the forearm's own roll is left to the twist bones + wrist.
			const FVector U = (Elbow - S).GetSafeNormal(UE_SMALL_NUMBER, Dir);
			const FVector F = (Wrist - Elbow).GetSafeNormal(UE_SMALL_NUMBER, Dir);
			// near straight the bend plane is undefined: lean on the side the elbow points away from
			const FVector Hinge = (FVector::CrossProduct(U, F) + 0.05f * FVector::CrossProduct(U, -PoleDir))
				.GetSafeNormal(UE_SMALL_NUMBER, FVector::CrossProduct(U, -PoleDir).GetSafeNormal());
			const FVector U0 = (A.E0 - A.S).GetSafeNormal();
			const FVector F0 = (A.W0 - A.E0).GetSafeNormal();
			QUpper = FRotationMatrix::MakeFromXY(U, Hinge).ToQuat() * FRotationMatrix::MakeFromXY(U0, A.HingeRest).ToQuat().Inverse();
			QFore = FRotationMatrix::MakeFromXY(F, Hinge).ToQuat() * FRotationMatrix::MakeFromXY(F0, A.HingeRest).ToQuat().Inverse();
		}
		else
		{
			QUpper = FQuat::FindBetweenVectors(A.E0 - A.S, Elbow - S);
			QFore = FQuat::FindBetweenVectors(A.W0 - A.E0, Wrist - Elbow);
		}
	};

	// Human wrist: elliptical flexion/extension + radial/ulnar deviation limits, and a limited
	// forearm roll. Both are relative to the (rest-aligned) forearm.
	auto ClampQuatAngle = [](const FQuat& Q, float MaxRad) -> FQuat
	{
		FQuat N = Q.GetNormalized();
		if (N.W < 0.f)
		{
			N = -N;
		}
		FVector RotAxis = FVector::ZeroVector;
		float Angle = 0.f;
		N.ToAxisAndAngle(RotAxis, Angle);
		if (Angle > MaxRad && !RotAxis.IsNearlyZero())
		{
			return FQuat(RotAxis, MaxRad);
		}
		return N;
	};
	float WristFlexDeg = 0.f;   // + = palm-wards
	float WristStrain = 0.f;    // 1 = as far as it goes
	EasyNow[SideIdx] = FMath::FInterpTo(EasyNow[SideIdx], T.Easy, LastDt, 14.f);
	float Spare = FMath::Lerp(1.f, 0.55f, EasyNow[SideIdx]);         // nobody bends a wrist as far as it goes to pick up a shotgun shell
	auto ClampWrist = [&](const FQuat& Fore, const FQuat& Desired, FQuat& OutTwist) -> FQuat
	{
		FQuat Swing, Twist;
		(Fore.Inverse() * Desired).GetNormalized().ToSwingTwist(A.TwistAxis, Swing, Twist);
		if (Swing.W < 0.f)
		{
			Swing = -Swing;
		}
		FVector SwingAxis = FVector::ZeroVector;
		float SwingAngle = 0.f;
		Swing.ToAxisAndAngle(SwingAxis, SwingAngle);
		const FVector V = SwingAxis * SwingAngle;
		float Flex = static_cast<float>(FVector::DotProduct(V, A.FlexAxis));
		float Dev = static_cast<float>(FVector::DotProduct(V, A.DevAxis));
		const float Extra = ContactWristExtraDegrees * WristSlack[SideIdx];   // a firm pistol grip cants the wrist further
		const float FlexLimit = FMath::DegreesToRadians((Flex >= 0.f ? WristFlexDegrees : WristExtendDegrees) + Extra) * Spare;
		const float DevLimit = FMath::DegreesToRadians((Dev >= 0.f ? WristUlnarDegrees : WristRadialDegrees) + Extra) * Spare;
		const float Ellipse = FMath::Square(Flex / FMath::Max(FlexLimit, 0.01f)) + FMath::Square(Dev / FMath::Max(DevLimit, 0.01f));
		WristStrain = FMath::Sqrt(Ellipse);
		if (Ellipse > 1.f)
		{
			const float K = 1.f / FMath::Sqrt(Ellipse);
			Flex *= K;
			Dev *= K;
		}
		WristFlexDeg = FMath::RadiansToDegrees(Flex);
		const FVector Clamped = A.FlexAxis * Flex + A.DevAxis * Dev;
		const float ClampedAngle = static_cast<float>(Clamped.Size());
		const FQuat SafeSwing = ClampedAngle > KINDA_SMALL_NUMBER ? FQuat(Clamped / ClampedAngle, ClampedAngle) : FQuat::Identity;
		OutTwist = ClampQuatAngle(Twist, FMath::DegreesToRadians(ForearmTwistDegrees * FMath::Lerp(1.f, 0.8f, EasyNow[SideIdx])));
		return (Fore * SafeSwing * OutTwist).GetNormalized();
	};

	if (bContact && bContactElbowSearch && T.bElbowSearch)
	{
		// Pistol grip: pick the elbow on its circle that lines the forearm up behind the hand (a shooter's
		// forearm runs along the hand, not up into it), staying near the natural elbow direction.
		const FVector ToW = WristTarget - S;
		const float Dist = FMath::Clamp(static_cast<float>(ToW.Size()), FMath::Abs(A.L1 - A.L2) + 0.1f, (A.L1 + A.L2) * 0.98f);
		const FVector Dir = ToW.GetSafeNormal(UE_SMALL_NUMBER, MeshFwd);
		const float Along = (A.L1 * A.L1 - A.L2 * A.L2 + Dist * Dist) / (2.f * Dist);
		const float Height = FMath::Sqrt(FMath::Max(A.L1 * A.L1 - Along * Along, 0.f));
		FVector P0 = (Pole - Dir * FVector::DotProduct(Pole, Dir)).GetSafeNormal();
		if (P0.IsNearlyZero())
		{
			P0 = (MeshDown - Dir * FVector::DotProduct(MeshDown, Dir)).GetSafeNormal();
		}
		const FVector P1 = FVector::CrossProduct(Dir, P0).GetSafeNormal();
		const FVector HandDir = QHand.RotateVector(A.Mid1 - A.H0).GetSafeNormal();
		const FVector WristAt = S + Dir * Dist;
		auto ScoreAt = [&](float Ang) -> float
		{
			const FVector PD = P0 * FMath::Cos(Ang) + P1 * FMath::Sin(Ang);
			const FVector E = S + Dir * Along + PD * Height;
			const float Align = static_cast<float>(FVector::DotProduct((WristAt - E).GetSafeNormal(), HandDir));
			const float Natural = static_cast<float>(FVector::DotProduct(PD, P0));
			const float Up = static_cast<float>(FVector::DotProduct(PD, -MeshDown));
			if (!T.bThickness || !bHingeElbow || A.HingeRest.IsNearlyZero())
			{
				return Align + ContactElbowNaturalWeight * Natural - (Up > 0.2f ? 2.f * (Up - 0.2f) : 0.f);
			}
			// ...and wherever that is, the wrist has to be able to do the rest (Tools/handsim/wrist.py is the same sum)
			const FVector U = (E - S).GetSafeNormal(), F = (WristAt - E).GetSafeNormal();
			const FVector Hinge = (FVector::CrossProduct(U, F) + 0.05f * FVector::CrossProduct(U, -PD)).GetSafeNormal();
			const FQuat Fore = FRotationMatrix::MakeFromXY(F, Hinge).ToQuat() * FRotationMatrix::MakeFromXY((A.W0 - A.E0).GetSafeNormal(), A.HingeRest).ToQuat().Inverse();
			FQuat Roll = FQuat::Identity;
			const float Over = FMath::RadiansToDegrees(static_cast<float>(ClampWrist(Fore, QHand, Roll).AngularDistance(QHand)));
			return ContactElbowNaturalWeight * Natural - 0.1f * Over - 0.6f * FMath::Max(0.f, WristStrain - 0.8f) - (Up > 0.2f ? 6.f * (Up - 0.2f) : 0.f);
		};
		const float Step = FMath::DegreesToRadians(7.5f);
		float BestScore = -1.e9f, BestAng = 0.f;
		for (int32 k = -12; k <= 12; ++k)
		{
			const float Score = ScoreAt(Step * k);
			if (Score > BestScore)
			{
				BestScore = Score;
				BestAng = Step * k;
			}
		}
		// ...and the real top between the samples (the elbow used to click from one 7.5 degree sample to the next)
		const float Before = ScoreAt(BestAng - Step), After = ScoreAt(BestAng + Step);
		const float Curve = Before - 2.f * BestScore + After;
		if (Curve < -1.e-6f)
		{
			BestAng += Step * FMath::Clamp(0.5f * (Before - After) / Curve, -0.5f, 0.5f);
		}
		Pole = P0 * FMath::Cos(BestAng) + P1 * FMath::Sin(BestAng);
	}
	Pole = GlideElbow(SideIdx, Pole, (WristTarget - S).GetSafeNormal(UE_SMALL_NUMBER, MeshFwd));
	SolveChain(WristTarget);
	FQuat SafeTwist = FQuat::Identity;
	FQuat QHandSafe = ClampWrist(QFore, QHand, SafeTwist);
	if (EasyNow[SideIdx] > 0.02f && !QHandSafe.Equals(QHand, 1.e-3f))
	{
		// it turns about whatever's in its fingers till the wrist's happy, and that's how it's held
		const FVector Held = T.Grip, InHand = QHand.UnrotateVector(Held - WristTarget);
		for (int32 k = 0; k < 4; ++k)
		{
			SolveChain(Held - QHandSafe.RotateVector(InHand));
			QHandSafe = ClampWrist(QFore, QHand, SafeTwist);
		}
		QHand = FQuat::Slerp(QHand, QHandSafe, EasyNow[SideIdx]).GetNormalized();
		WristTarget = Held - QHand.RotateVector(InHand);
		Spare = 1.f;
		SolveChain(WristTarget);
		QHandSafe = ClampWrist(QFore, QHand, SafeTwist);
	}
	if (!QHandSafe.Equals(QHand, 1.e-3f))
	{
		// The hand can't turn that far: re-place the wrist so the fist still lands on the grip with
		// the angle it CAN make, re-solve the arm, and clamp again against the new forearm.
		const FVector Anchor = WristTarget + QHand.RotateVector(AnchorRest - A.W0);   // contact: the middle knuckle
		SolveChain(Anchor - QHandSafe.RotateVector(AnchorRest - A.W0));
		QHandSafe = ClampWrist(QFore, QHand, SafeTwist);
	}

	WristMiss[SideIdx] = FMath::RadiansToDegrees(static_cast<float>(QHand.AngularDistance(QHandSafe)));
	SetBoneRotationCS(A.Upper, QUpper * A.RUpper);
	SetBoneRotationCS(A.Lower, QFore * A.RLower);
	ForeDirCam[SideIdx] = GetRelativeTransform().GetRotation().RotateVector((Wrist - Elbow).GetSafeNormal(UE_SMALL_NUMBER, MeshFwd));
	ArmRootCam[SideIdx] = GetRelativeTransform().TransformPosition(S);

	// Muscle: how bent the elbow is (biceps) and how hard the hand is working (forearm flexors)
	const float ElbowBend = FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(
		(Elbow - S).GetSafeNormal(), (Wrist - Elbow).GetSafeNormal())), -1.f, 1.f));
	const float Flex01 = FMath::Clamp((ElbowBend - A.RestElbowBend) / FMath::DegreesToRadians(115.f), 0.f, 1.f);
	// (flesh swells and slackens over a tenth of a second or so; it used to change size from one frame to the next)
	const float TensionNow = FMath::Clamp(0.1f + 0.35f * FMath::SmoothStep(0.3f, 0.8f, T.Curl) + 0.4f * Squeeze + 0.3f * T.TriggerPull + (T.bFist ? 0.3f : 0.f) + 0.5f * FMath::Clamp(FMath::Abs(T.Slip), 0.f, 1.4f), 0.f, 1.f);
	MuscleTension[SideIdx] = bFingerInit[SideIdx] ? FMath::FInterpTo(MuscleTension[SideIdx], TensionNow, LastDt, MuscleSpeed * (FMath::Abs(T.Slip) > 0.1f ? 5.f : 1.f)) : TensionNow;
	MuscleFlex[SideIdx] = bFingerInit[SideIdx] ? FMath::FInterpTo(MuscleFlex[SideIdx], Flex01, LastDt, 2.f * MuscleSpeed) : Flex01;
	const float Tension = MuscleTension[SideIdx];
	const float BicepsFlex = MuscleFlex[SideIdx] * (Skin ? 0.35f : 1.f);     // the body's own correctives do most of it

	// Upper-arm twist bones: the humerus rolls with the hinge, the skin near the shoulder mostly doesn't
	if (bFullBody && A.NumUpTwists > 0)
	{
		const FVector U0 = (A.E0 - A.S).GetSafeNormal();
		const FQuat QSwing = FQuat::FindBetweenNormals(U0, (Elbow - S).GetSafeNormal(UE_SMALL_NUMBER, U0));
		const FQuat Roll = (QSwing.Inverse() * QUpper).GetNormalized();   // about the rest upper-arm axis
		for (int32 t = 0; t < A.NumUpTwists; ++t)
		{
			const float Counter = FMath::Lerp(UpperTwistCounterNear, UpperTwistCounterMid, FMath::Clamp(A.UpTwistAlong[t] * 1.6f, 0.f, 1.f));
			const FQuat QT = (QSwing * FQuat::Slerp(Roll, FQuat::Identity, FMath::Clamp(Counter, 0.f, 1.f))).GetNormalized();
			SetBoneRotationCS(A.UpTwists[t], QT * A.RUpTwists[t]);
			// the biceps belly sits on the far twist bone: it swells as the elbow closes and the hand grips
			const float Belly = t == A.NumUpTwists - 1 ? 1.f : 0.35f;
			SetFlesh(GetBoneIndex(A.UpTwists[t]), 1.f + Belly * (BicepsBulge * BicepsFlex + 0.25f * BicepsBulge * Tension));
		}
	}

	if (A.NumTwists > 0)
	{
		for (int32 t = 0; t < A.NumTwists; ++t)
		{
			const float Shake = FleshShake * Shaken[SideIdx] * (1.f - 0.7f * FMath::Clamp(A.TwistShares[t], 0.f, 1.f));
			const FQuat QT = (QFore * FQuat::Slerp(FQuat::Identity, SafeTwist, A.TwistShares[t]) * FQuat(A.TwistAxis, FMath::DegreesToRadians(Shake))).GetNormalized();
			SetBoneRotationCS(A.Twists[t], QT * A.RTwists[t]);
			// Extra forearm girth: the twist bones carry the forearm's muscle volume and are leaves, so
			// scaling their cross-section (local Y/Z; X runs down the bone) thickens it without changing length.
			// Thickest at the muscle bellies below the elbow, tapering to the wrist; the flexors swell on a hard grip.
			if (bFullBody)
			{
				const float G = FMath::Clamp(ForearmGirthScale, 0.8f, 1.6f);
				const float Along = FMath::Clamp(A.TwistShares[t], 0.f, 1.f);
				const float Girth = 1.f + (G - 1.f) * FMath::Lerp(1.f, FMath::Clamp(ForearmTaper, 0.f, 1.f), Along);
				const float Flexor = 1.f + FlexorBulge * Tension * (1.f - 0.6f * Along);
				SetFlesh(GetBoneIndex(A.Twists[t]), Girth * Flexor * (1.f + 0.011f * Shake));
			}
		}
	}
	else if (!A.Twist.IsNone())
	{
		const FQuat QTwist = (QFore * FQuat::Slerp(FQuat::Identity, SafeTwist, TwistShare)).GetNormalized();
		SetBoneRotationCS(A.Twist, QTwist * A.RTwist);
	}
	if (A.Wrist != A.Hand)
	{
		SetBoneRotationCS(A.Wrist, QHandSafe * A.RWrist);
	}
	SetBoneRotationCS(A.Hand, QHandSafe * A.RHand);

	// 4. Curl fingers (planar chain about one axis per digit), thumb opposes towards the palm.
	//    Around a handle: each finger's joints are put on a circle of (handle radius + finger pad)
	//    round the handle axis, so the joint bends are half the arcs either side of them - the
	//    fingers close until they touch the surface and no further. A holding hand relaxes slightly
	//    when still and clamps down as it speeds up; every finger also drifts a touch.
	// 4a. Contact grip fingers: knuckle deviation lines each finger's curl up with the grip axis, then the
	//     bones close onto the section (trigger finger: onto the trigger face); the thumbs go onto targets.
	if (bContact)
	{
		// While the hand is still on its way (EaseHand) the fingers are worked out for where it's going: they shape
		// up for the grip on the way there, opened a little like any reaching hand, instead of closing on thin air.
		// (On a melee handle they keep the shape of the hold itself: a hand on a swinging pipe stays shut, whatever the wrist does.)
		const FQuat QThere = T.bThumbReal ? QHold : (FQuat::MakeFromRotationVector(HandEase[SideIdx].R).Inverse() * QHandSafe).GetNormalized();
		const FQuat QBack = (QHandSafe * QThere.Inverse()).GetNormalized();
		const FVector HandPos = T.bThumbReal ? HoldPos : Wrist - HandEase[SideIdx].P + QThere.RotateVector(A.H0 - A.W0);
		const float ReachOpen = FMath::SmoothStep(1.5f, 9.f, static_cast<float>(HandEase[SideIdx].P.Size()));
		const float MaxBend[3] = {
			FMath::DegreesToRadians(FMath::Clamp(static_cast<float>(AnatomicalMaxDegrees.X), 10.f, 120.f)),
			FMath::DegreesToRadians(FMath::Clamp(static_cast<float>(AnatomicalMaxDegrees.Y), 10.f, 120.f)),
			FMath::DegreesToRadians(FMath::Clamp(static_cast<float>(AnatomicalMaxDegrees.Z), 10.f, 120.f)) };
		if (bRight)
		{
			FiringJoints.Reset();
		}
		for (int32 d = 0; d < Thumb; ++d)
		{
			const FVector P0 = HandPos + QThere.RotateVector(A.DigitPos[d][0] - A.H0);
			const FVector Dir0 = (A.DigitPos[d][1] - A.DigitPos[d][0]).GetSafeNormal();
			const FVector AxW = QThere.RotateVector(A.DigitAxis[d]);
			const FVector TgtAx = FVector::DotProduct(AxW, Axis) > 0.f ? Axis : -Axis;
			FQuat Qf = ClampQuatAngle(FQuat::FindBetweenNormals(AxW, TgtAx), FMath::DegreesToRadians(T.bThickness && !bRight ? SupportKnuckleDeviation : MaxKnuckleDeviation)) * QThere;
			const bool bTrig = d == Index && T.bTrigger;
			FVector2D Trig2 = FVector2D::ZeroVector;
			if (bTrig)
			{
				// the trigger finger runs at the trigger's height, above the guard bar
				float TrigH = 0.f, Hm = 0.f;
				Trig2 = To2(T.TriggerPos, TrigH);
				To2(P0, Hm);
				const float Dev = FMath::Asin(FMath::Clamp((TrigH + TriggerFingerRaise + T.IndexOff * IndexedRaiseCm - Hm) / 5.f, -0.5f, 0.5f));
				const FVector Spin = FVector::CrossProduct(Qf.RotateVector(Dir0), Axis).GetSafeNormal();
				if (!Spin.IsNearlyZero())
				{
					Qf = FQuat(Spin, Dev) * Qf;
				}
			}
			float H0 = 0.f;
			const FVector2D Q0 = To2(P0, H0);
			const FVector Dw = Qf.RotateVector(Dir0);
			const FVector2D D0 = FVector2D(FVector::DotProduct(Dw, SecEx), FVector::DotProduct(Dw, SecEy)).GetSafeNormal();
			const float Sign = FVector::DotProduct(Qf.RotateVector(A.DigitAxis[d]), Axis) > 0.f ? 1.f : -1.f;
			float Bend[3];
			if (bTrig)
			{
				const FVector2D Press = Trig2 + FVector2D(TriggerFingerInset - TriggerPullTravel * T.TriggerPull, 0.f);
				AHGrip::TriggerIK(Hull, Q0, D0, A.DigitLen[d], Sign, Press, FVector2D(0.f, -1.f), Bend);
				if (T.IndexOff > 0.f)
				{
					// indexed: out to its own side of the frame, then straight along it. (It used to be so many degrees at each joint, whatever
					// the hand was doing: it came out through the other side of the gun.)
					const float Beside = static_cast<float>(T.SecA) + IndexedBesideCm;
					const float Rise = FMath::Clamp((Beside - static_cast<float>(Q0.Y)) / FMath::Max(A.DigitLen[d][0], 0.1f), -0.5f, 0.75f);
					const FVector2D First(FMath::Sqrt(1.f - Rise * Rise), Rise), Then(FMath::Cos(0.05f), -FMath::Sin(0.05f));
					auto Between = [Sign](const FVector2D& From, const FVector2D& To) { return Sign * static_cast<float>(FMath::Atan2(From.X * To.Y - From.Y * To.X, From.X * To.X + From.Y * To.Y)); };
					const float Lie[3] = { FMath::Clamp(Between(D0, First), -0.5f, 1.4f), FMath::Clamp(Between(First, Then), -0.15f, 1.2f), 0.06f };
					for (int32 j = 0; j < 3; ++j)
					{
						Bend[j] = FMath::Lerp(Bend[j], Lie[j], FMath::SmoothStep(0.f, 1.f, T.IndexOff));
					}
				}
			}
			else
			{
				AHGrip::March(Hull, Q0, D0, A.DigitLen[d], T.bThickness && FingerThickness.IsValidIndex(d) ? FingerThickness[d] : FVector(T.FingerR), Sign, MaxBend, T.bThickness ? GunPadCompress : ContactPadCompress, Bend);
				if (bRight && T.bThickness)
				{
					// the last joint digs in: pads pressed flat to it, not lying along it
					static const float More[4] = { 1.f, 0.8f, 1.f, 1.f };          // (the ring finger's longest round there and was the one left hanging: its middle joint goes in too)
					Bend[2] = FMath::Min(Bend[2] + FMath::DegreesToRadians(GunTipPress * More[d & 3]), MaxBend[2]);
					if (d == Middle + 1) Bend[1] = FMath::Min(Bend[1] + FMath::DegreesToRadians(0.4f * GunTipPress), MaxBend[1]);
				}
			}
			if (const float Lift = RegripLift(SideIdx, d); Lift > 0.f)
			{
				// lifting off the grip only opens the joints, so it can never push a finger into the gun
				static const float JointShare[3] = { 1.f, 0.7f, 0.4f };
				for (int32 j = 0; j < 3; ++j)
				{
					Bend[j] = FMath::Max(0.f, Bend[j] - FMath::DegreesToRadians(RegripLiftDegrees) * JointShare[j] * Lift);
				}
			}
			if (T.Open > 0.f && !bTrig)
			{
				static const float OffIt[3] = { 1.f, 0.9f, 0.5f };
				for (int32 j = 0; j < 3; ++j)
				{
					Bend[j] = FMath::Max(FMath::Min(Bend[j], 0.f), Bend[j] - FMath::DegreesToRadians(T.Open) * OffIt[j]);
				}
			}
			if (T.Slip > 0.f && !bTrig)
			{
				// the butt swings forward into the lower fingers and prises them open; they shut again as the hand catches up
				static const float Prise[4] = { 1.6f, 4.4f, 7.2f, 9.5f };
				for (int32 j = 0; j < 3; ++j)
				{
					Bend[j] = FMath::Max(FMath::Min(Bend[j], 0.f), Bend[j] - FMath::DegreesToRadians(Prise[FMath::Min(d, 3)] * T.Slip) * (j == 0 ? 1.f : 0.8f));
				}
			}
			if (ReachOpen > 0.f)
			{
				static const float OpenShare[3] = { 14.f, 22.f, 12.f };
				for (int32 j = 0; j < 3; ++j)
				{
					Bend[j] = FMath::Max(FMath::Min(Bend[j], 0.f), Bend[j] - FMath::DegreesToRadians(OpenShare[j]) * ReachOpen);
				}
			}
			float Cum = 0.f;
			FQuat Qs[3];
			FVector Really = Wrist + QHandSafe.RotateVector(A.DigitPos[d][0] - A.W0);
			for (int32 j = 0; j < 3; ++j)
			{
				Cum += Bend[j] - (j == 0 ? 0.f : A.DigitRestBend[d][j]);
				Qs[j] = Qf * FQuat(A.DigitAxis[d], Cum);
				PoseFinger(A, SideIdx, d, j, QHandSafe, QBack * Qs[j]);
				if (j < 2)
				{
					Really += (QBack * Qs[j]).RotateVector(A.DigitPos[d][j + 1] - A.DigitPos[d][j]);
				}
				else if (T.bThickness && FingerThickness.IsValidIndex(d))
				{
					// how far the pad really is from what it's supposed to be pressing on (AHGunTest writes it down)
					float Hq = 0.f;
					const FVector Pad = Really + (QBack * Qs[2]).RotateVector(A.DigitPos[d][2] - A.DigitPos[d][1]) * 0.45f;
					PadGap[SideIdx][d] = Hull.Sd(To2(Pad, Hq)) - static_cast<float>(FingerThickness[d].Z) + GunPadCompress;
				}
			}
			if (bRight && d != Index)
			{
				const FVector P1 = P0 + Qs[0].RotateVector(A.DigitPos[d][1] - A.DigitPos[d][0]);
				const FVector P2 = P1 + Qs[1].RotateVector(A.DigitPos[d][2] - A.DigitPos[d][1]);
				const FVector Tip = P2 + Qs[2].RotateVector((A.DigitPos[d][2] - A.DigitPos[d][1]) * 0.8f);
				FiringJoints.Add(P0);
				FiringJoints.Add(P1);
				FiringJoints.Add(P2);
				FiringJoints.Add(Tip);
			}
		}
		if (bRight)
		{
			bFiringJointsValid = FiringJoints.Num() == 12;
		}

		if (T.bThumbReal)
		{
			PoseThumb(A, SideIdx, QHandSafe, T.ThumbRoot, T.ThumbBend);
		}
		else if (T.bThumbFist)
		{
			// hammer grip: the thumb closes over the index/middle like a fist thumb, opened by the handle
			float Cum = 0.f;
			const FQuat Opp(A.ThumbOppAxis, FMath::DegreesToRadians(FMath::Clamp(T.ThumbOpposition, 0.f, 60.f)));
			for (int32 j = 0; j < 3; ++j)
			{
				Cum += FMath::DegreesToRadians(FMath::Clamp(static_cast<float>(T.ThumbBase[j]), -20.f, 90.f));
				PoseFinger(A, SideIdx, Thumb, j, QHandSafe, QHandSafe * Opp * FQuat(A.DigitAxis[Thumb], Cum));
			}
		}
		else
		// thumb: metacarpal swung so the thumb's MCP lands on its target, phalanges along the aim
		{
			const FVector P0 = HandPos + QThere.RotateVector(A.DigitPos[Thumb][0] - A.H0);
			const FVector Base = To3(FVector2D(T.ThumbBase.X, T.ThumbBase.Y), T.ThumbBase.Z);
			const FVector Seg0 = (A.DigitPos[Thumb][1] - A.DigitPos[Thumb][0]).GetSafeNormal();
			const FVector Seg1 = (A.DigitPos[Thumb][2] - A.DigitPos[Thumb][1]).GetSafeNormal();
			const FQuat Q0 = ClampQuatAngle(FQuat::FindBetweenNormals(QThere.RotateVector(Seg0), (Base - P0).GetSafeNormal()),
				FMath::DegreesToRadians(75.f)) * QThere;
			FQuat Q1 = Q0;
			if (!T.ThumbAim.IsNearlyZero())
			{
				Q1 = ClampQuatAngle(FQuat::FindBetweenNormals(Q0.RotateVector(Seg1), T.ThumbAim.GetSafeNormal()),
					FMath::DegreesToRadians(80.f)) * Q0;
			}
			const FQuat Q2 = Q1 * FQuat(A.DigitAxis[Thumb], FMath::DegreesToRadians(T.bThickness ? T.ThumbTip : ThumbTipBendDegrees));
			PoseFinger(A, SideIdx, Thumb, 0, QHandSafe, QBack * Q0);
			PoseFinger(A, SideIdx, Thumb, 1, QHandSafe, QBack * Q1);
			PoseFinger(A, SideIdx, Thumb, 2, QHandSafe, QBack * Q2);
		}

		if (bDrawDebug)
		{
			const FTransform& C = GetComponentTransform();
			UWorld* World = GetWorld();
			for (int32 i = 0; i < Hull.P.Num(); ++i)
			{
				DrawDebugLine(World, C.TransformPosition(To3(Hull.P[i], 0.f)), C.TransformPosition(To3(Hull.P[(i + 1) % Hull.P.Num()], 0.f)),
					bRight ? FColor::Yellow : FColor::Cyan, false, -1.f, SDPG_Foreground, 0.1f);
			}
			DrawDebugSphere(World, C.TransformPosition(ContactMcp), 0.6f, 6, FColor::Red, false, -1.f, SDPG_Foreground);
		}
		return;
	}

	const float Relax = FMath::Min(GripSqueeze * Looseness, 0.35f) * (1.f - Squeeze);
	const float WrapR = (T.GripRadius + FingerPadCm) * InvScale;
	for (int32 d = 0; d < NumDigits; ++d)
	{
		if (T.bFist)
		{
			// a real fist: fingertips in the palm, the thumb folded over the outside of the first two fingers
			if (d == Thumb)
			{
				PoseThumb(A, SideIdx, QHandSafe, FistThumbRoot, FistThumbBend);
				continue;
			}
			const float Breath = FMath::Sin(BreathTime * 1.3f + static_cast<float>(d) * 1.7f + (bRight ? 0.f : 0.9f)) * 0.004f;
			const float Close = FMath::Clamp(1.f - (FistLoose + Breath) * (1.f - Squeeze), 0.8f, 1.f);
			const FVector Deg = FistFingerDegrees.IsValidIndex(d) ? FistFingerDegrees[d] : FVector(87.f, 107.f, 69.f);
			const float Splay = FistFingerSpread.IsValidIndex(d) ? FistFingerSpread[d] : 0.f;
			const FQuat Side(A.Palmar, FMath::DegreesToRadians(bRight ? Splay : -Splay));
			float Bent = 0.f;
			for (int32 j = 0; j < 3; ++j)
			{
				Bent += FMath::DegreesToRadians(FMath::Clamp(static_cast<float>(Deg[j]), 0.f, 120.f)) * Close - A.DigitRestBend[d][j];
				PoseFinger(A, SideIdx, d, j, QHandSafe, QHandSafe * Side * FQuat(A.DigitHinge[d], Bent));
			}
			continue;
		}
		float Curl = (d == Index) ? T.IndexCurl : T.Curl;
		if (T.Curl > 0.5f)
		{
			Curl *= 1.f - Relax;
		}
		Curl += FMath::Sin(BreathTime * 1.3f + static_cast<float>(d) * 1.7f + (bRight ? 0.f : 0.9f)) * 0.02f * Looseness;
		const float Gain = FingerCurlGains.IsValidIndex(d) ? FMath::Clamp(FingerCurlGains[d], 0.f, 1.5f) : 1.f;
		const FVector2D Limits = FingerCurlLimits.IsValidIndex(d) ? FingerCurlLimits[d] : FVector2D(0.f, 1.f);
		const float MinCurl = FMath::Clamp(static_cast<float>(Limits.X), 0.f, 1.f);
		const float MaxCurl = FMath::Clamp(static_cast<float>(Limits.Y), MinCurl, 1.f);
		Curl = FMath::Clamp(Curl * Gain, MinCurl, MaxCurl);
		const float ThumbScale = T.ThumbCurl >= 0.f ? T.ThumbCurl : ThumbCurlScale;
		const float DigitScale = (d == Thumb) ? FMath::Clamp(ThumbScale, 0.f, 1.f) : 1.f;

		float Bend[3];
		if (bWrap && d != Thumb && WrapR > KINDA_SMALL_NUMBER)
		{
			float Wrap[3];
			const float WrapD = (FMath::Max(T.GripDepth, T.GripRadius) + FingerPadCm) * InvScale;
			if (WrapD > WrapR + 0.05f * InvScale)
			{
				AHArmsWrapOval(WrapR, WrapD, A.DigitLen[d], Wrap);
			}
			else
			{
				float Arc[3];
				for (int32 j = 0; j < 3; ++j)
				{
					Arc[j] = 2.f * FMath::Asin(FMath::Clamp(A.DigitLen[d][j] / (2.f * WrapR), 0.f, 1.f));
				}
				Wrap[0] = Arc[0] * 0.5f;
				Wrap[1] = (Arc[0] + Arc[1]) * 0.5f;
				Wrap[2] = (Arc[1] + Arc[2]) * 0.5f;
			}
			for (int32 j = 0; j < 3; ++j)
			{
				const float Anat = FMath::Clamp(static_cast<float>(AnatomicalMaxDegrees[j]), 10.f, 120.f);
				const float MaxBend = FMath::DegreesToRadians(FMath::Min(FMath::Clamp(static_cast<float>(JointCurlDegrees[j]), 0.f, 90.f) + 20.f, Anat));
				const float Target = FMath::Min(Wrap[j], MaxBend) * Curl;
				Bend[j] = FMath::Clamp(Target - A.DigitRestBend[d][j], -FMath::Abs(A.DigitRestBend[d][j]), MaxBend);
			}
		}
		else
		{
			for (int32 j = 0; j < 3; ++j)
			{
				if (T.bRelaxed && d != Thumb)
				{
					// an empty hand: measured rest pose, opened or closed, plus the tendons over the wrist, the
					// jolts, and the small movements fingers are never without
					const FVector& Rest = d == Index ? RestIndexDegrees : (d == Middle ? RestMiddleDegrees : (d == Ring ? RestRingDegrees : RestPinkyDegrees));
					static const float FistDeg[3] = { 62.f, 78.f, 40.f };
					const float Open = FMath::Clamp(T.Openness, 0.f, 2.f);
					float Deg = static_cast<float>(Rest[j]) * FMath::Min(Open, 1.f);
					Deg = FMath::Lerp(Deg, FistDeg[j], FMath::Clamp(Open - 1.f, 0.f, 1.f));
					Deg += static_cast<float>(TenodesisGain[j]) * (10.f - WristFlexDeg) * FMath::Clamp(Open * 1.5f, 0.f, 1.f);
					static const float JointShare[3] = { 0.6f, 1.f, 0.65f };
					Deg += JointShare[j] * (FingerFidgetDegrees * Fidget(SideIdx, d) - T.FingerLag * (0.8f + 0.12f * static_cast<float>(d))) * FMath::Clamp(Open * 1.5f, 0.f, 1.f);
					const float Straightest = j == 0 ? -12.f : -3.f;   // knuckles bend back a little, the others don't
					Deg = FMath::Clamp(Deg, Straightest, static_cast<float>(AnatomicalMaxDegrees[j]));
					Bend[j] = FMath::DegreesToRadians(Deg) - (j == 0 ? 0.f : A.DigitRestBend[d][j]);
					continue;
				}
				const float JointAngle = FMath::Clamp(static_cast<float>(JointCurlDegrees[j]), 0.f, 90.f);
				Bend[j] = FMath::DegreesToRadians(JointAngle) * Curl * DigitScale;
			}
		}

		float Cumulative = 0.f;
		FQuat DigitQ[3];
		for (int32 j = 0; j < 3; ++j)
		{
			Cumulative += Bend[j];
			FQuat Q(A.DigitAxis[d], Cumulative);
			if (d == Thumb)
			{
				const float Opp = T.ThumbOpposition >= 0.f ? FMath::Clamp(T.ThumbOpposition, 0.f, 80.f)
					: FMath::Clamp(ThumbOppositionDegrees, 0.f, 60.f);
				Q = FQuat(A.ThumbOppAxis, FMath::DegreesToRadians(Opp) * Curl) * Q;
			}
			DigitQ[j] = QHandSafe * Q;
		}
		// Thumb aim (pistols): the thumb swings at its base joint, inside a human cone, so it points
		// along the frame (thumbs-forward grip) whatever the wrist ended up doing.
		FQuat ThumbSwing = FQuat::Identity;
		if (d == Thumb && !T.ThumbAim.IsNearlyZero() && !A.ThumbRestDir.IsNearlyZero())
		{
			const FVector Cur = DigitQ[1].RotateVector(A.ThumbRestDir).GetSafeNormal();
			const FVector Aim = T.ThumbAim.GetSafeNormal();
			ThumbSwing = ClampQuatAngle(FQuat::FindBetweenNormals(Cur, Aim),
				FMath::DegreesToRadians(FMath::Clamp(ThumbAimMaxDegrees, 0.f, 90.f)));
		}
		for (int32 j = 0; j < 3; ++j)
		{
			PoseFinger(A, SideIdx, d, j, QHandSafe, ThumbSwing * DigitQ[j]);
		}
	}

	if (bDrawDebug)
	{
		const FTransform& C = GetComponentTransform();
		UWorld* World = GetWorld();
		DrawDebugSphere(World, C.TransformPosition(T.Grip), 1.5f, 8, FColor::Green, false, -1.f, SDPG_Foreground);
		DrawDebugSphere(World, C.TransformPosition(Elbow), 1.5f, 8, FColor::Orange, false, -1.f, SDPG_Foreground);
		DrawDebugLine(World, C.TransformPosition(T.Grip), C.TransformPosition(T.Grip + Axis * 10.f), FColor::Cyan, false, -1.f, SDPG_Foreground, 0.3f);
		if (bWrap)
		{
			// the handle surface the fingers wrap
			DrawDebugCircle(World, C.TransformPosition(T.Grip), T.GripRadius, 16, FColor::Yellow, false, -1.f, SDPG_Foreground, 0.2f,
				C.TransformVectorNoScale(HandFwd), C.TransformVectorNoScale(FVector::CrossProduct(Axis, HandFwd).GetSafeNormal()), false);
		}
	}
}

// How much of finger i's movement finger j can't help following (index, middle, ring, little): shared tendons.
// Measured on 13 people bending one finger at a time (van den Noort et al. 2016, PMC5167409, table 2).
static const float AHEnslaving[4][4] = {
	{ 1.f,    0.213f, 0.069f, 0.034f },
	{ 0.249f, 1.f,    0.403f, 0.102f },
	{ 0.126f, 0.375f, 1.f,    0.308f },
	{ 0.086f, 0.246f, 0.640f, 1.f } };

float UOperatorArmsComponent::Fidget(int32 SideIdx, int32 Digit) const
{
	// each finger wants something small of its own every now and then; the others get dragged along
	float Sum = 0.f;
	for (int32 i = 0; i < 4; ++i)
	{
		const float Seed = 17.3f * static_cast<float>(i) + 101.f * static_cast<float>(SideIdx);
		const float Slow = FMath::PerlinNoise1D(BreathTime * 0.35f + Seed);
		const float Burst = FMath::Max(0.f, FMath::PerlinNoise1D(BreathTime * 0.23f + Seed + 50.f) - 0.25f) * 2.5f;   // mostly still
		const float Own = 0.45f * Slow + Burst * FMath::PerlinNoise1D(BreathTime * 1.9f + Seed);
		Sum += Own * (i == Digit ? 1.f : AHEnslaving[i][Digit] * FingerEnslaving);
	}
	return FMath::Clamp(Sum, -1.5f, 1.5f);
}

float UOperatorArmsComponent::RegripLift(int32 SideIdx, int32 Digit) const
{
	float Lift = OwnLift(SideIdx, Digit);
	const bool bTriggerFinger = SideIdx == 0 && Digit == Index;
	if (Digit < Thumb && !bTriggerFinger)
	{
		for (int32 i = 0; i < 4; ++i)
		{
			Lift = FMath::Max(Lift, OwnLift(SideIdx, i) * AHEnslaving[i][Digit] * FingerEnslaving);
		}
	}
	return Lift;
}

float UOperatorArmsComponent::OwnLift(int32 SideIdx, int32 Digit) const
{
	// pinky first, rolling towards the index; the thumb and the trigger finger stay put
	const bool bTriggerFinger = SideIdx == 0 && Digit == Index;
	if (Digit == Thumb || bTriggerFinger || SideIdx < 0 || SideIdx > 1)
	{
		return 0.f;
	}
	const float Delay = (Pinky - Digit) * 0.06f;
	const float U = (RegripTime[SideIdx] - Delay) / 0.32f;
	return (U > 0.f && U < 1.f) ? FMath::Sin(UE_PI * U) : 0.f;
}

// ------------------------------------------------------------------ hands on handles

// What a hold asks of the joints (Tools/meleesim/ergo.c is the same maths; camera space, cm, degrees).
namespace AHErgo
{
	struct FArm
	{
		FVector S;                                   // shoulder
		double L1, L2, Palm, Out, Along;             // bones; wrist to knuckles; handle's axis to the knuckles, and past them
		double Side;                                 // +1 right, -1 left
		double SlipDeg, DiagMin, DiagMax;
	};
	struct FPose
	{
		FVector Fingers = FVector::ForwardVector, ElbowDir = FVector::DownVector;
		double Diag = 30.0;
	};

	/** The hand turned Turn round the handle away from its edge, the elbow turned Swing out from hanging: how
	 *  uncomfortable that is. 1 is about where you'd start to notice; past 5 somebody gets hurt. */
	static double Conf(const FArm& A, const FVector& Grip, const FVector& Axis, const FVector& Edge, double Turn, double Swing, FPose* Out)
	{
		const FVector Sec = FQuat(Axis, Turn * A.Side).RotateVector(Edge);
		const FVector Off = FVector::CrossProduct(Axis, Sec) * A.Side;              // from the handle to the back of the hand
		const FVector Tilt = FVector::CrossProduct(Sec, Axis).GetSafeNormal();
		const FVector Hang(-0.2, 0.55 * A.Side, -1.0);
		FVector Fore = (Grip - A.S).GetSafeNormal(), Fwd = Sec, P = Hang, Elbow = A.S;
		double Diag = 30.0, Dist = 0.0;
		const double Reach = (A.L1 + A.L2) * 0.98;
		for (int32 i = 0; i < 4; ++i)
		{
			if (i > 0)
			{
				Diag = FMath::Clamp(90.0 - FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Fore, Axis), -1.0, 1.0))), A.DiagMin, A.DiagMax);
			}
			Fwd = FQuat(Tilt, FMath::DegreesToRadians(Diag)).RotateVector(Sec);
			const FVector ToWrist = Grip + Off * A.Out + Sec * A.Along - Fwd * A.Palm - A.S;
			Dist = FMath::Max(ToWrist.Size(), 1.0);
			const FVector U = ToWrist / Dist;
			const double Dc = FMath::Min(Dist, Reach);
			const double Al = (A.L1 * A.L1 - A.L2 * A.L2 + Dc * Dc) / (2.0 * Dc);
			const double Hi = FMath::Sqrt(FMath::Max(A.L1 * A.L1 - Al * Al, 0.0));
			const FVector P0 = (Hang - U * FVector::DotProduct(Hang, U)).GetSafeNormal();
			P = P0 * FMath::Cos(Swing) + FVector::CrossProduct(U, P0) * (A.Side * FMath::Sin(Swing));
			Elbow = A.S + U * Al + P * Hi;
			Fore = (A.S + U * Dc - Elbow).GetSafeNormal();
		}
		if (Out)
		{
			Out->Fingers = Sec;
			Out->ElbowDir = P;
			Out->Diag = Diag;
		}

		// the elbow's hinge says which way the forearm faces unturned; how far must it roll, and the wrist bend, from there?
		const FQuat Unbend = FQuat::FindBetweenNormals(Fwd, Fore);
		FVector Palm = Unbend.RotateVector(-Off);
		Palm = (Palm - Fore * FVector::DotProduct(Palm, Fore)).GetSafeNormal();
		FVector Index = Unbend.RotateVector((Axis - Fwd * FVector::DotProduct(Axis, Fwd)).GetSafeNormal());
		FVector Hinge = FVector::CrossProduct((Elbow - A.S).GetSafeNormal(), Fore) * A.Side;
		Hinge = (Hinge - Fore * FVector::DotProduct(Hinge, Fore)).GetSafeNormal();
		const double Roll = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(Hinge, Palm), Fore), FVector::DotProduct(Hinge, Palm)));
		FVector Radial = FVector::CrossProduct(Fore, Palm);
		if (FVector::DotProduct(Index, Radial) < 0.0)
		{
			Radial = -Radial;
		}
		const double Flex = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Fwd, Palm), FVector::DotProduct(Fwd, Fore)));
		const double Dev = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Fwd, Radial), -1.0, 1.0)));
		const double R = FMath::Abs(Roll), F = Flex / (Flex > 0.0 ? 60.0 : 50.0), D = Dev / (Dev > 0.0 ? 18.0 : 32.0);
		double Cost = FMath::Square(R / 75.0) + (R > 80.0 ? FMath::Square((R - 80.0) / 12.0) : 0.0);
		Cost += 0.8 * (F * F + D * D) + 12.0 * FMath::Square(FMath::Max(0.0, FMath::Sqrt(F * F + D * D) - 1.0));
		Cost += 0.5 * FMath::Square(FMath::RadiansToDegrees(Turn) / A.SlipDeg) + 0.25 * FMath::Square(FMath::RadiansToDegrees(Swing) / 60.0);
		Cost += 6.25 * FMath::Square(FMath::Max(0.0, P.Z - 0.3)) + FMath::Square(FMath::Max(0.0, Dist - Reach) / 3.0);
		return Cost;
	}

	/** The best Turn and Swing: looks round from where they are now (so they never jump), or everywhere. */
	static double Best(const FArm& A, const FVector& Grip, const FVector& Axis, const FVector& Edge, double& Turn, double& Swing, bool bEverywhere)
	{
		double Step = FMath::DegreesToRadians(8.0), Cost = 0.0;
		if (bEverywhere)
		{
			Cost = UE_DOUBLE_BIG_NUMBER;
			for (int32 i = -5; i <= 5; ++i)
			{
				for (int32 j = -3; j <= 6; ++j)
				{
					const double T = FMath::DegreesToRadians(20.0 * i), W = FMath::DegreesToRadians(20.0 * j);
					const double C = Conf(A, Grip, Axis, Edge, T, W, nullptr);
					if (C < Cost)
					{
						Cost = C;
						Turn = T;
						Swing = W;
					}
				}
			}
			Step = FMath::DegreesToRadians(12.0);
		}
		else
		{
			Cost = Conf(A, Grip, Axis, Edge, Turn, Swing, nullptr);
		}
		for (int32 n = 0; n < 14 && Step > FMath::DegreesToRadians(0.7); ++n)
		{
			bool bBetter = false;
			for (int32 k = 0; k < 4; ++k)
			{
				const double T = Turn + (k == 0 ? Step : (k == 1 ? -Step : 0.0)), W = Swing + (k == 2 ? Step : (k == 3 ? -Step : 0.0));
				const double C = Conf(A, Grip, Axis, Edge, T, W, nullptr);
				if (C < Cost - 1.e-9)
				{
					Cost = C;
					Turn = T;
					Swing = W;
					bBetter = true;
				}
			}
			if (!bBetter)
			{
				Step *= 0.5;
			}
		}
		return Cost;
	}
}

void UOperatorArmsComponent::FitMeleeHands(FHandTarget Targets[2], const int32 Sources[2], float Dt)
{
	const UMeleeCombatComponent* MeleeComp = Melee.Get();
	const AMeleeWeapon* Weapon = (MeleeComp && MeleeComp->IsMeleeActive()) ? MeleeComp->GetWeapon() : nullptr;
	for (int32 i = 0; i < 2; ++i)
	{
		if (!Weapon || Sources[i] != 1)
		{
			bHasGripTurn[i] = false;
			continue;
		}
		FHandTarget& T = Targets[i];
		const float Out01 = i == 0 ? 1.f : -1.f;
		const FVector Fore = ForeDirCam[i].GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		if (Weapon->IsUnarmed())
		{
			// a fist is hit with on a straight wrist: the knuckles simply go where the forearm points
			T.FwdHint = Fore;
			T.Axis = (T.Axis - Fore * FVector::DotProduct(T.Axis, Fore)).GetSafeNormal(UE_SMALL_NUMBER, T.Axis);
			T.ElbowDir = FMath::Lerp(FVector(-0.10f, 0.35f * Out01, -1.f), FVector(-0.25f, 1.f * Out01, 0.1f), Weapon->GetElbowLift(i == 0)).GetSafeNormal();
			continue;
		}
		if (!T.bContact)
		{
			continue;
		}
		const FVector Axis = T.Axis.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const FVector Edge = (T.SecFwd - Axis * FVector::DotProduct(T.SecFwd, Axis)).GetSafeNormal();
		if (Edge.IsNearlyZero())
		{
			continue;
		}
		// There are two things a person can choose without letting go: how the hand sits round the handle, and where the
		// elbow goes. Find the pair that asks least of the wrist and of the forearm's roll together.
		const FTransform& Rel = GetRelativeTransform();
		const double Sc = Rel.GetScale3D().X;
		AHErgo::FArm Arm;
		Arm.S = ArmRootCam[i].IsNearlyZero() ? Rel.TransformPosition(Arms[i].S) : ArmRootCam[i];
		Arm.L1 = Arms[i].L1 * Sc;
		Arm.L2 = Arms[i].L2 * Sc;
		Arm.Palm = Arms[i].PalmLen * Sc;
		Arm.Out = T.SecA + T.PalmPad;
		Arm.Along = T.Knuckle.X;
		Arm.Side = Out01;
		Arm.SlipDeg = FMath::Lerp(25.f, 95.f, FMath::Clamp(Weapon->GetGripSlip(), 0.f, 1.f));
		Arm.DiagMin = MeleePalmDiagonal.X;
		Arm.DiagMax = MeleePalmDiagonal.Y;
		double Cost = AHErgo::Best(Arm, T.Grip, Axis, Edge, ErgoTurn[i], ErgoElbow[i], !bHasGripTurn[i]);
		if (bHasGripTurn[i] && Cost > 7.0)
		{
			// stuck somewhere awkward: is there a much better way to hold it? (it's eased over to, like everything else)
			double Turn2 = 0.0, Elbow2 = 0.0;
			const double Cost2 = AHErgo::Best(Arm, T.Grip, Axis, Edge, Turn2, Elbow2, true);
			if (Cost2 < 0.45 * Cost)
			{
				ErgoTurn[i] = Turn2;
				ErgoElbow[i] = Elbow2;
			}
		}
		const float K = bHasGripTurn[i] ? 1.f - FMath::Exp(-MeleeErgoSpeed * Dt) : 1.f;
		GripTurn[i] += static_cast<float>(FMath::FindDeltaAngleRadians(GripTurn[i], static_cast<float>(ErgoTurn[i]))) * K;
		GripElbow[i] += static_cast<float>(FMath::FindDeltaAngleRadians(GripElbow[i], static_cast<float>(ErgoElbow[i]))) * K;
		bHasGripTurn[i] = true;
		AHErgo::FPose Pose;
		AHErgo::Conf(Arm, T.Grip, Axis, Edge, GripTurn[i], GripElbow[i], &Pose);
		T.SecFwd = Pose.Fingers;
		T.PalmRoll = static_cast<float>(Pose.Diag);
		T.ElbowDir = Pose.ElbowDir;
	}
}

// ------------------------------------------------------------------ nothing jumps

namespace AHEase
{
	/** The turn as axis x angle, the short way round. */
	static FVector RotVec(FQuat Q)
	{
		Q.Normalize();
		if (Q.W < 0.f)
		{
			Q = -Q;
		}
		return Q.ToRotationVector();
	}

	/** One critically damped (or looser) spring step of an offset back to zero. */
	static void Settle(FVector& X, FVector& V, float Hz, float Dt)
	{
		const float W = 2.f * UE_PI * Hz;
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / 0.006f), 1, 16);
		const float H = Dt / static_cast<float>(Steps);
		for (int32 i = 0; i < Steps; ++i)
		{
			V += (X * (-W * W) - V * (2.f * W)) * H;
			X += V * H;
		}
	}
}

void UOperatorArmsComponent::PoseThumb(const FArmRig& A, int32 SideIdx, const FQuat& QHand, const FVector& RootDeg, const FVector2D& BendDeg)
{
	// DigitAxis lifts it out of the palm, DigitHinge swings it across; rolling about its own length is mirrored on the left
	const float Mirror = SideIdx == 0 ? 1.f : -1.f;
	auto Turn = [](const FVector& Axis, double Deg) { return FQuat(Axis, FMath::DegreesToRadians(FMath::Clamp(Deg, -60.0, 90.0))); };
	FQuat Q = Turn(A.DigitAxis[Thumb], RootDeg.X) * Turn(A.DigitHinge[Thumb], RootDeg.Y) * Turn(A.ThumbDirRest, RootDeg.Z * Mirror);
	PoseFinger(A, SideIdx, Thumb, 0, QHand, QHand * Q);
	Q = Q * Turn(A.DigitHinge[Thumb], BendDeg.X);
	PoseFinger(A, SideIdx, Thumb, 1, QHand, QHand * Q);
	Q = Q * Turn(A.DigitHinge[Thumb], BendDeg.Y);
	PoseFinger(A, SideIdx, Thumb, 2, QHand, QHand * Q);
}

void UOperatorArmsComponent::PoseFinger(const FArmRig& A, int32 SideIdx, int32 Digit, int32 Joint, const FQuat& QHand, const FQuat& Wanted)
{
	// A finger bone is a small mass on tendons: it follows the turn it's asked for (against the hand, so the hand's
	// own movement costs it nothing) as a spring. Whichever way the turn was worked out - closing round a grip,
	// hanging loose, a fist, on the trigger - it goes through here, so changing between them is a movement.
	const FQuat Target = (QHand.Inverse() * Wanted).GetNormalized();
	FQuat& X = FingerQ[SideIdx][Digit][Joint];
	FVector& V = FingerVel[SideIdx][Digit][Joint];
	if (!bFingerInit[SideIdx] || X.ContainsNaN() || V.ContainsNaN())
	{
		X = Target;
		V = FVector::ZeroVector;
	}
	else
	{
		static const float DigitSpeed[NumDigits] = { 1.1f, 1.f, 0.88f, 0.8f, 1.f };   // the index is the quick one, the little finger the slow one
		const bool bTriggerFinger = SideIdx == 0 && Digit == Index;
		const float Hz = FMath::Clamp(FingerSpringHz, 2.f, 30.f) * DigitSpeed[FMath::Clamp(Digit, 0, NumDigits - 1)] * (bTriggerFinger ? 2.2f : 1.f);
		const float W = 2.f * UE_PI * Hz;
		const float K = W * W, C = 2.f * FMath::Clamp(FingerSpringDamping, 0.3f, 1.5f) * W;
		const float Dt = FMath::Clamp(LastDt, 0.f, 0.1f);
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / 0.005f), 1, 20);
		const float H = Dt / static_cast<float>(Steps);
		for (int32 i = 0; i < Steps; ++i)
		{
			V += (AHEase::RotVec(Target * X.Inverse()) * K - V * C) * H;
			X = (FQuat::MakeFromRotationVector(V * H) * X).GetNormalized();
		}
	}
	SetBoneRotationCS(A.Digit[Digit][Joint], QHand * X * A.RDigit[Digit][Joint]);
}

void UOperatorArmsComponent::EaseHand(int32 SideIdx, FQuat& Q, FVector& P, bool bChanged)
{
	FHandEase& E = HandEase[SideIdx];
	const float Dt = FMath::Clamp(LastDt, 1.e-3f, 0.1f);
	if (!E.bInit)
	{
		E = FHandEase();
		E.bInit = true;
		E.RawP = P;
		E.RawQ = Q;
		return;
	}

	const FVector StepP = P - E.RawP;
	const FVector StepR = AHEase::RotVec(Q * E.RawQ.Inverse());
	// besides the changes we know about: a step too big for one frame's movement (a held thing gets more room, the
	// hand has to stay on it through a kick)
	const float Room = FMath::Max(Dt * 60.f, 1.f) * (Source[SideIdx] == 1 ? 6.f : Source[SideIdx] == 8 ? 5.f : (Source[SideIdx] > 0 ? 2.5f : 1.f));   // a strike moves 15 cm a frame
	const bool bStep = StepP.Size() > 2.5f * Room + 2.f * E.RawV.Size() * Dt
		|| StepR.Size() > FMath::DegreesToRadians(10.f) * Room + 2.f * E.RawW.Size() * Dt;
	if (bChanged || bStep)
	{
		// where it would have been this frame, against where it's wanted now
		const FVector WasP = E.RawP + E.RawV * Dt;
		const FQuat WasQ = FQuat::MakeFromRotationVector(E.RawW * Dt) * E.RawQ;
		E.R = AHEase::RotVec(FQuat::MakeFromRotationVector(E.R) * WasQ * Q.Inverse());
		E.P += WasP - P;
		E.V = (E.V + E.RawV).GetClampedToMaxSize(250.f);
		E.W = (E.W + E.RawW).GetClampedToMaxSize(12.f);
		E.RawV = E.RawW = FVector::ZeroVector;
	}
	else
	{
		E.RawV = FMath::Lerp(E.RawV, StepP / Dt, 0.5f);
		E.RawW = FMath::Lerp(E.RawW, StepR / Dt, 0.5f);
	}
	E.RawP = P;
	E.RawQ = Q;

	AHEase::Settle(E.P, E.V, HandEaseHz, Dt);
	AHEase::Settle(E.R, E.W, HandEaseHz, Dt);
	if (E.P.ContainsNaN() || E.R.ContainsNaN())
	{
		E = FHandEase();
		return;
	}
	P += E.P;
	Q = (FQuat::MakeFromRotationVector(E.R) * Q).GetNormalized();
}

FVector UOperatorArmsComponent::GlideElbow(int32 SideIdx, const FVector& WantedPole, const FVector& ArmDir)
{
	// the elbow swings round the line from shoulder to wrist like a weight, it doesn't pick a new place
	const FVector Want = (WantedPole - ArmDir * FVector::DotProduct(WantedPole, ArmDir)).GetSafeNormal();
	const FVector Now = (ElbowSide[SideIdx] - ArmDir * FVector::DotProduct(ElbowSide[SideIdx], ArmDir)).GetSafeNormal();
	if (Want.IsNearlyZero())
	{
		return Now.IsNearlyZero() ? WantedPole : Now;
	}
	if (!bFingerInit[SideIdx] || Now.IsNearlyZero())
	{
		ElbowSide[SideIdx] = Want;
		ElbowSideVel[SideIdx] = 0.f;
		return Want;
	}
	float Left = static_cast<float>(FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(Now, Want), ArmDir), FVector::DotProduct(Now, Want)));
	float Turned = 0.f;
	float& Vel = ElbowSideVel[SideIdx];
	const float W = 2.f * UE_PI * FMath::Clamp(ElbowGlideHz * (Source[SideIdx] == 1 || Source[SideIdx] == 8 ? 3.f : 1.f), 0.5f, 20.f);   // it has to keep up with a blow
	const float Dt = FMath::Clamp(LastDt, 0.f, 0.1f);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / 0.006f), 1, 16);
	const float H = Dt / static_cast<float>(Steps);
	for (int32 i = 0; i < Steps; ++i)
	{
		Vel += (Left * W * W - Vel * 2.f * W) * H;
		Turned += Vel * H;
		Left -= Vel * H;
	}
	ElbowSide[SideIdx] = FQuat(ArmDir, Turned).RotateVector(Now).GetSafeNormal(UE_SMALL_NUMBER, Want);
	return ElbowSide[SideIdx];
}

// ------------------------------------------------------------------ fast pose edits

void UOperatorArmsComponent::ResetPoseCache()
{
	const int32 Num = BoneSpaceTransforms.Num();
	PoseCS.SetNum(Num);
	PoseCSValid.SetNumZeroed(Num);
	FMemory::Memzero(PoseCSValid.GetData(), Num);
}

const FTransform& UOperatorArmsComponent::GetBoneCS(int32 BoneIndex)
{
	if (PoseCSValid[BoneIndex] == 0)
	{
		const USkinnedAsset* Asset = GetSkinnedAsset();
		const int32 Parent = Asset ? Asset->GetRefSkeleton().GetParentIndex(BoneIndex) : INDEX_NONE;
		PoseCS[BoneIndex] = (Parent == INDEX_NONE || !PoseCS.IsValidIndex(Parent))
			? BoneSpaceTransforms[BoneIndex]
			: BoneSpaceTransforms[BoneIndex] * GetBoneCS(Parent);
		PoseCSValid[BoneIndex] = 1;
	}
	return PoseCS[BoneIndex];
}

void UOperatorArmsComponent::SetBoneRotationCS(FName Bone, const FQuat& Q)
{
	const int32 BoneIdx = GetBoneIndex(Bone);
	if (BoneIdx == INDEX_NONE || !BoneSpaceTransforms.IsValidIndex(BoneIdx))
	{
		return;
	}
	if (PoseCS.Num() != BoneSpaceTransforms.Num())
	{
		ResetPoseCache();
	}

	// Keep the bone's current (hierarchy-driven) position, replace only its rotation
	FTransform NewCS = GetBoneCS(BoneIdx);
	NewCS.SetRotation(Q.GetNormalized());

	const USkinnedAsset* Asset = GetSkinnedAsset();
	const int32 Parent = Asset ? Asset->GetRefSkeleton().GetParentIndex(BoneIdx) : INDEX_NONE;
	BoneSpaceTransforms[BoneIdx] = (Parent == INDEX_NONE) ? NewCS : NewCS.GetRelativeTransform(GetBoneCS(Parent));

	// Children always come after their parent in a reference skeleton: anything after this bone
	// may hang off it, so its cached component-space transform is stale now.
	PoseCS[BoneIdx] = NewCS;
	PoseCSValid[BoneIdx] = 1;
	for (int32 j = BoneIdx + 1; j < PoseCSValid.Num(); ++j)
	{
		PoseCSValid[j] = 0;
	}
}
