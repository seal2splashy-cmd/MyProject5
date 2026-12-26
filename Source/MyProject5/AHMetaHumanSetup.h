// AHMetaHumanSetup.h
// Using an assembled MetaHuman (UE 5.9 MetaHuman Creator, "UE Optimized" or "UE Cine" pipeline) from
// C++ without its Blueprint: body skeletal mesh + face / clothing as leader-pose followers (+ grooms,
// found by reflection so the module doesn't have to link HairStrandsCore).
//
// Where the assets are comes from Config/AHMetaHumans.json, written by
// Tools/create_operator_metahuman_ue59.py after assembly (it reads the exact meshes/grooms out of each
// BP_<Name>). Without the JSON it falls back to folder conventions (/Game/MetaHumans/AH_<Name>/...).
// Every load checks FPackageName::DoesPackageExist first, so nothing logs or breaks when a MetaHuman
// isn't there - callers just keep their old meshes.
//
// Profiles used by the game (Docs/METAHUMAN_CHARACTERS.md):
//   Operator       - the player: first-person arms (UOperatorArmsComponent)
//   Husk           - infected staff (AEnemy default)
//   RogueOperator  - security in tactical kit (ASmartEnemy default)

#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

class AActor;
class UObject;
class USceneComponent;
class USkeletalMesh;
class USkinnedMeshComponent;
class USkeletalMeshComponent;
class UMaterialInterface;
class UAnimSequence;
class USkeleton;
struct FReferenceSkeleton;

/** One groom (hair, eyebrows, eyelashes, beard...) and the binding that fits it to the face/body. */
struct FAHMetaHumanGroom
{
	FSoftObjectPath Groom;
	FSoftObjectPath Binding;
	bool bOnFace = true;   // attach to the face mesh (false = body)
};

/** Everything the game needs from one assembled MetaHuman. */
struct MYPROJECT5_API FAHMetaHumanProfile
{
	FString Name;

	FSoftObjectPath Body;                 // SKM_..._BodyMesh (leader)
	FSoftObjectPath Face;                 // SKM_..._FaceMesh (follower)
	TArray<FSoftObjectPath> Clothing;     // outfit skeletal meshes (followers)
	TArray<FAHMetaHumanGroom> Grooms;

	/** Optional extras (any can be empty). */
	FSoftObjectPath PhysicsAsset;         // ragdoll; else the body mesh's own physics asset
	FSoftObjectPath BodyMaterialOverride; // e.g. MI_AH_TacticalGlove on the FP body (gloved hands)
	FSoftObjectPath OverlayMaterial;      // e.g. MI_AH_BloodGrime on the Husk
	FSoftObjectPath IdleAnim, WalkAnim, RunAnim, AttackAnim, DeathAnim;
	/** Ambush + reaction clips (Tools/import_mixamo_zombies_ue59.py): waiting standing / lying, the jolt or the
	 *  get-up when it wakes, a flinch when hit, more attack swings. */
	FSoftObjectPath DormantAnim, DormantLyingAnim, WakeAnim, WakeLyingAnim, HitAnim, Attack2Anim, Attack3Anim, AgonizeAnim;
	/** Ground speed the walk / run clips were captured at (cm/s, 0 = the body component's defaults), and the
	 *  speed above which the run clip plays. */
	float WalkCmS = 0.f, RunCmS = 0.f, RunAboveCmS = 0.f;

	bool HasBody() const { return Body.IsValid(); }
};

namespace AHMetaHuman
{
	/** Config/AHMetaHumans.json (re-read every call so a re-run of the editor script is picked up in PIE). */
	MYPROJECT5_API FString ManifestPath();

	/** Finds a profile by name (case-insensitive). False if neither the JSON nor the folder convention has a body. */
	MYPROJECT5_API bool FindProfile(const FString& ProfileName, FAHMetaHumanProfile& OutProfile);

	/** Loads an object only if its package exists (no load warnings for missing content). */
	MYPROJECT5_API UObject* LoadIfExists(const FSoftObjectPath& Path);

	MYPROJECT5_API USkeletalMesh* LoadSkeletalMesh(const FSoftObjectPath& Path);
	MYPROJECT5_API UMaterialInterface* LoadMaterial(const FSoftObjectPath& Path);

	/**
	 * Runtime-safe skeleton compatibility (USkeleton::IsCompatibleForRuntime is editor-only in 5.9):
	 * the same skeleton, or either one lists the other in its Compatible Skeletons.
	 */
	MYPROJECT5_API bool SkeletonsCompatible(const USkeleton* A, const USkeleton* B);

	/** A loaded, non-additive sequence whose skeleton is (runtime-)compatible with Mesh's, else null. */
	MYPROJECT5_API UAnimSequence* LoadCompatibleSequence(const FSoftObjectPath& Path, const USkeletalMesh* Mesh);

	/** First bone of Candidates that exists in the skeleton, else NAME_None. */
	MYPROJECT5_API FName FindFirstBone(const FReferenceSkeleton& RefSkeleton, const TArray<FString>& Candidates);

	struct FFollowerOptions
	{
		bool bFace = true;
		bool bClothing = true;
		bool bGrooms = true;
		bool bOnlyOwnerSee = false;
		bool bCastShadow = true;
		bool bFirstPerson = false;      // EFirstPersonPrimitiveType::FirstPerson on everything made
		int32 ForcedLOD = 0;            // 0 = automatic, 1 = LOD0, ...
	};

	/**
	 * Creates the face / clothing / groom components of Profile on Owner, attached to Leader with an
	 * identity transform, following Leader's pose. Leader must already show Profile's body mesh.
	 * Created components are appended to OutCreated (destroy them with DestroyComponents).
	 */
	MYPROJECT5_API void AddFollowers(AActor* Owner, USkinnedMeshComponent* Leader, const FAHMetaHumanProfile& Profile,
		const FFollowerOptions& Options, TArray<USceneComponent*>& OutCreated);

	MYPROJECT5_API void DestroyComponents(TArray<USceneComponent*>& Components);
}
