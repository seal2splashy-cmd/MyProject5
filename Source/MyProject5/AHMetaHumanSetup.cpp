// AHMetaHumanSetup.cpp

#include "AHMetaHumanSetup.h"

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ReferenceSkeleton.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UnrealType.h"

namespace
{
	FSoftObjectPath PathFromString(const FString& In)
	{
		FString S = In.TrimStartAndEnd();
		if (S.IsEmpty())
		{
			return FSoftObjectPath();
		}
		// "/Game/A/B" -> "/Game/A/B.B" (the script writes full object paths, but be forgiving)
		if (!S.Contains(TEXT(".")))
		{
			S = S + TEXT(".") + FPackageName::GetShortName(S);
		}
		return FSoftObjectPath(S);
	}

	FSoftObjectPath ReadPath(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field)
	{
		FString S;
		if (Obj.IsValid() && Obj->TryGetStringField(Field, S))
		{
			return PathFromString(S);
		}
		return FSoftObjectPath();
	}

	bool PackageExists(const FSoftObjectPath& Path)
	{
		return Path.IsValid() && FPackageName::DoesPackageExist(Path.GetLongPackageName());
	}

	bool ReadProfileFromJson(const FString& ProfileName, FAHMetaHumanProfile& Out)
	{
		const FString File = AHMetaHuman::ManifestPath();
		if (!IFileManager::Get().FileExists(*File))
		{
			return false;
		}
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *File))
		{
			return false;
		}
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("[AHMetaHuman] %s is not valid JSON - ignoring it."), *File);
			return false;
		}
		const TSharedPtr<FJsonObject>* Profiles = nullptr;
		if (!Root->TryGetObjectField(TEXT("profiles"), Profiles) || !Profiles || !Profiles->IsValid())
		{
			return false;
		}

		TSharedPtr<FJsonObject> P;
		for (const auto& Pair : (*Profiles)->Values)
		{
			if (FString(Pair.Key.ToView()).Equals(ProfileName, ESearchCase::IgnoreCase) && Pair.Value.IsValid())
			{
				P = Pair.Value->AsObject();
				break;
			}
		}
		if (!P.IsValid())
		{
			return false;
		}

		Out = FAHMetaHumanProfile();
		Out.Name = ProfileName;
		Out.Body = ReadPath(P, TEXT("body"));
		Out.Face = ReadPath(P, TEXT("face"));
		Out.PhysicsAsset = ReadPath(P, TEXT("physics"));
		Out.BodyMaterialOverride = ReadPath(P, TEXT("body_material_override"));
		Out.OverlayMaterial = ReadPath(P, TEXT("overlay_material"));

		const TArray<TSharedPtr<FJsonValue>>* Clothing = nullptr;
		if (P->TryGetArrayField(TEXT("clothing"), Clothing) && Clothing)
		{
			for (const TSharedPtr<FJsonValue>& V : *Clothing)
			{
				FString S;
				if (V.IsValid() && V->TryGetString(S))
				{
					const FSoftObjectPath Path = PathFromString(S);
					if (Path.IsValid())
					{
						Out.Clothing.Add(Path);
					}
				}
			}
		}

		const TArray<TSharedPtr<FJsonValue>>* Grooms = nullptr;
		if (P->TryGetArrayField(TEXT("grooms"), Grooms) && Grooms)
		{
			for (const TSharedPtr<FJsonValue>& V : *Grooms)
			{
				const TSharedPtr<FJsonObject> G = V.IsValid() ? V->AsObject() : TSharedPtr<FJsonObject>();
				if (!G.IsValid())
				{
					continue;
				}
				FAHMetaHumanGroom Entry;
				Entry.Groom = ReadPath(G, TEXT("groom"));
				Entry.Binding = ReadPath(G, TEXT("binding"));
				FString Parent;
				Entry.bOnFace = !(G->TryGetStringField(TEXT("parent"), Parent) && Parent.Equals(TEXT("body"), ESearchCase::IgnoreCase));
				if (Entry.Groom.IsValid())
				{
					Out.Grooms.Add(Entry);
				}
			}
		}

		const TSharedPtr<FJsonObject>* Anims = nullptr;
		if (P->TryGetObjectField(TEXT("anims"), Anims) && Anims && Anims->IsValid())
		{
			Out.IdleAnim = ReadPath(*Anims, TEXT("idle"));
			Out.WalkAnim = ReadPath(*Anims, TEXT("walk"));
			Out.RunAnim = ReadPath(*Anims, TEXT("run"));
			Out.AttackAnim = ReadPath(*Anims, TEXT("attack"));
			Out.DeathAnim = ReadPath(*Anims, TEXT("death"));
			Out.DormantAnim = ReadPath(*Anims, TEXT("dormant"));
			Out.DormantLyingAnim = ReadPath(*Anims, TEXT("dormant_lying"));
			Out.WakeAnim = ReadPath(*Anims, TEXT("wake"));
			Out.WakeLyingAnim = ReadPath(*Anims, TEXT("wake_lying"));
			Out.HitAnim = ReadPath(*Anims, TEXT("hit"));
			Out.AgonizeAnim = ReadPath(*Anims, TEXT("agonize"));
			Out.Attack2Anim = ReadPath(*Anims, TEXT("attack2"));
			Out.Attack3Anim = ReadPath(*Anims, TEXT("attack3"));
			double Num = 0.0;
			if ((*Anims)->TryGetNumberField(TEXT("walk_cm_s"), Num)) Out.WalkCmS = static_cast<float>(Num);
			if ((*Anims)->TryGetNumberField(TEXT("run_cm_s"), Num)) Out.RunCmS = static_cast<float>(Num);
			if ((*Anims)->TryGetNumberField(TEXT("run_above_cm_s"), Num)) Out.RunAboveCmS = static_cast<float>(Num);
		}
		return Out.HasBody();
	}

	/** Folder convention when there's no JSON entry: /Game/MetaHumans/AH_<Name>/... then /Game/MetaHumans/<Name>/... */
	bool ReadProfileFromConvention(const FString& ProfileName, FAHMetaHumanProfile& Out)
	{
		const FString Folders[] = { FString::Printf(TEXT("AH_%s"), *ProfileName), ProfileName };
		for (const FString& Folder : Folders)
		{
			const FString Root = FString::Printf(TEXT("/Game/MetaHumans/%s"), *Folder);
			const FString BodyCandidates[] = {
				FString::Printf(TEXT("%s/Body/SKM_%s_BodyMesh"), *Root, *Folder),
				FString::Printf(TEXT("%s/Face/SKM_%s_BodyMesh"), *Root, *Folder),
				FString::Printf(TEXT("%s/SKM_%s_BodyMesh"), *Root, *Folder),
			};
			const FString FaceCandidates[] = {
				FString::Printf(TEXT("%s/Face/SKM_%s_FaceMesh"), *Root, *Folder),
				FString::Printf(TEXT("%s/Body/SKM_%s_FaceMesh"), *Root, *Folder),
				FString::Printf(TEXT("%s/SKM_%s_FaceMesh"), *Root, *Folder),
			};
			for (const FString& Candidate : BodyCandidates)
			{
				const FSoftObjectPath Path = PathFromString(Candidate);
				if (PackageExists(Path))
				{
					Out = FAHMetaHumanProfile();
					Out.Name = ProfileName;
					Out.Body = Path;
					for (const FString& FaceCandidate : FaceCandidates)
					{
						const FSoftObjectPath FacePath = PathFromString(FaceCandidate);
						if (PackageExists(FacePath))
						{
							Out.Face = FacePath;
							break;
						}
					}
					return true;
				}
			}
		}
		return false;
	}

	void ApplyCommon(UPrimitiveComponent* Comp, const AHMetaHuman::FFollowerOptions& Options)
	{
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetOnlyOwnerSee(Options.bOnlyOwnerSee);
		Comp->SetCastShadow(Options.bCastShadow);
		Comp->bCastDynamicShadow = Options.bCastShadow;
		if (Options.bFirstPerson)
		{
			Comp->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
		}
	}
}

namespace AHMetaHuman
{
	bool SkeletonsCompatible(const USkeleton* A, const USkeleton* B)
	{
		if (!A || !B)
		{
			return false;
		}
		if (A == B)
		{
			return true;
		}
		const auto Lists = [](const USkeleton* Owner, const USkeleton* Other)
		{
			const FSoftObjectPath OtherPath(Other);
			for (const TSoftObjectPtr<USkeleton>& Entry : Owner->GetCompatibleSkeletons())
			{
				if (Entry.ToSoftObjectPath() == OtherPath)
				{
					return true;
				}
			}
			return false;
		};
		return Lists(A, B) || Lists(B, A);
	}

	FString ManifestPath()
	{
		return FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("AHMetaHumans.json"));
	}

	bool FindProfile(const FString& ProfileName, FAHMetaHumanProfile& OutProfile)
	{
		if (ProfileName.IsEmpty() || ProfileName.Equals(TEXT("None"), ESearchCase::IgnoreCase))
		{
			return false;
		}
		FAHMetaHumanProfile Found;
		if (!ReadProfileFromJson(ProfileName, Found) && !ReadProfileFromConvention(ProfileName, Found))
		{
			return false;
		}
		if (!PackageExists(Found.Body))
		{
			UE_LOG(LogTemp, Warning, TEXT("[AHMetaHuman] Profile %s lists body %s but that asset isn't in the project."),
				*ProfileName, *Found.Body.ToString());
			return false;
		}
		OutProfile = MoveTemp(Found);
		return true;
	}

	UObject* LoadIfExists(const FSoftObjectPath& Path)
	{
		if (!PackageExists(Path))
		{
			return nullptr;
		}
		if (UObject* Loaded = Path.ResolveObject())
		{
			return Loaded;
		}
		return Path.TryLoad();
	}

	USkeletalMesh* LoadSkeletalMesh(const FSoftObjectPath& Path)
	{
		return Cast<USkeletalMesh>(LoadIfExists(Path));
	}

	UMaterialInterface* LoadMaterial(const FSoftObjectPath& Path)
	{
		return Cast<UMaterialInterface>(LoadIfExists(Path));
	}

	UAnimSequence* LoadCompatibleSequence(const FSoftObjectPath& Path, const USkeletalMesh* Mesh)
	{
		UAnimSequence* Sequence = Cast<UAnimSequence>(LoadIfExists(Path));
		if (!Sequence || !Mesh)
		{
			return nullptr;
		}
		const USkeleton* MeshSkeleton = Mesh->GetSkeleton();
		const USkeleton* AnimSkeleton = Sequence->GetSkeleton();
		const bool bCompatible = MeshSkeleton && AnimSkeleton
			&& (AHMetaHuman::SkeletonsCompatible(MeshSkeleton, AnimSkeleton));
		if (!bCompatible || Sequence->IsValidAdditive() || !FMath::IsFinite(Sequence->GetPlayLength())
			|| Sequence->GetPlayLength() <= KINDA_SMALL_NUMBER)
		{
			UE_LOG(LogTemp, Warning, TEXT("[AHMetaHuman] %s doesn't fit %s's skeleton (or is additive/empty) - skipped. "
				"Tools/create_operator_metahuman_ue59.py marks the UE5 Mannequin skeleton as compatible."),
				*Path.ToString(), *Mesh->GetName());
			return nullptr;
		}
		return Sequence;
	}

	FName FindFirstBone(const FReferenceSkeleton& RefSkeleton, const TArray<FString>& Candidates)
	{
		for (const FString& Candidate : Candidates)
		{
			const FName BoneName(*Candidate);
			if (RefSkeleton.FindBoneIndex(BoneName) != INDEX_NONE)
			{
				return BoneName;
			}
		}
		return NAME_None;
	}

	void AddFollowers(AActor* Owner, USkinnedMeshComponent* Leader, const FAHMetaHumanProfile& Profile,
		const FFollowerOptions& Options, TArray<USceneComponent*>& OutCreated)
	{
		if (!Owner || !Leader)
		{
			return;
		}

		auto MakeFollower = [&](USkeletalMesh* MeshAsset, const TCHAR* BaseName) -> USkeletalMeshComponent*
		{
			const FName CompName = MakeUniqueObjectName(Owner, USkeletalMeshComponent::StaticClass(), FName(BaseName));
			USkeletalMeshComponent* Comp = NewObject<USkeletalMeshComponent>(Owner, CompName, RF_Transient);
			if (!Comp)
			{
				return nullptr;
			}
			Comp->SetupAttachment(Leader);
			Comp->SetSkeletalMeshAsset(MeshAsset);
			ApplyCommon(Comp, Options);
			Comp->bUseBoundsFromLeaderPoseComponent = true;
			Comp->PrimaryComponentTick.TickGroup = Leader->PrimaryComponentTick.TickGroup;
			if (Options.ForcedLOD > 0)
			{
				Comp->SetForcedLOD(Options.ForcedLOD);
			}
			Comp->RegisterComponent();
			Comp->SetRelativeTransform(FTransform::Identity);
			Comp->SetLeaderPoseComponent(Leader, true);
			OutCreated.Add(Comp);
			return Comp;
		};

		USkeletalMeshComponent* FaceComp = nullptr;
		if (Options.bFace)
		{
			if (USkeletalMesh* FaceMesh = LoadSkeletalMesh(Profile.Face))
			{
				FaceComp = MakeFollower(FaceMesh, TEXT("MH_Face"));
			}
		}

		if (Options.bClothing)
		{
			for (const FSoftObjectPath& Path : Profile.Clothing)
			{
				if (USkeletalMesh* ClothMesh = LoadSkeletalMesh(Path))
				{
					MakeFollower(ClothMesh, TEXT("MH_Clothing"));
				}
				else if (Path.IsValid())
				{
					UE_LOG(LogTemp, Log, TEXT("[AHMetaHuman] %s: clothing %s isn't a skeletal mesh in this project - skipped."),
						*Profile.Name, *Path.ToString());
				}
			}
		}

		if (Options.bGrooms && Profile.Grooms.Num() > 0)
		{
			// UGroomComponent lives in the HairStrands plugin. Find it by name so this module doesn't
			// need a hard dependency; set its two asset properties by reflection before registering.
			UClass* GroomClass = FindObject<UClass>(nullptr, TEXT("/Script/HairStrandsCore.GroomComponent"));
			if (!GroomClass)
			{
				UE_LOG(LogTemp, Log, TEXT("[AHMetaHuman] Groom plugin (HairStrands) not loaded - %s has no hair."), *Profile.Name);
				return;
			}
			FObjectPropertyBase* GroomProp = FindFProperty<FObjectPropertyBase>(GroomClass, TEXT("GroomAsset"));
			FObjectPropertyBase* BindingProp = FindFProperty<FObjectPropertyBase>(GroomClass, TEXT("BindingAsset"));
			if (!GroomProp)
			{
				return;
			}
			for (const FAHMetaHumanGroom& Entry : Profile.Grooms)
			{
				UObject* GroomAsset = LoadIfExists(Entry.Groom);
				if (!GroomAsset || !GroomAsset->IsA(GroomProp->PropertyClass))
				{
					continue;
				}
				UObject* BindingAsset = LoadIfExists(Entry.Binding);
				USceneComponent* Parent = (Entry.bOnFace && FaceComp) ? static_cast<USceneComponent*>(FaceComp)
					: static_cast<USceneComponent*>(Leader);
				const FName CompName = MakeUniqueObjectName(Owner, GroomClass, FName(TEXT("MH_Groom")));
				UPrimitiveComponent* Groom = NewObject<UPrimitiveComponent>(Owner, GroomClass, CompName, RF_Transient);
				if (!Groom)
				{
					continue;
				}
				Groom->SetupAttachment(Parent);
				GroomProp->SetObjectPropertyValue_InContainer(Groom, GroomAsset);
				if (BindingProp && BindingAsset && BindingAsset->IsA(BindingProp->PropertyClass))
				{
					BindingProp->SetObjectPropertyValue_InContainer(Groom, BindingAsset);
				}
				Groom->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Groom->SetOnlyOwnerSee(Options.bOnlyOwnerSee);
				Groom->SetCastShadow(Options.bCastShadow);
				Groom->RegisterComponent();
				Groom->SetRelativeTransform(FTransform::Identity);
				OutCreated.Add(Groom);
			}
		}
	}

	void DestroyComponents(TArray<USceneComponent*>& Components)
	{
		for (USceneComponent* Comp : Components)
		{
			if (IsValid(Comp))
			{
				Comp->DestroyComponent();
			}
		}
		Components.Reset();
	}
}
