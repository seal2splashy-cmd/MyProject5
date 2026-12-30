// AHLimbs.h
// Bodies that come apart and grow back.
//
// Every human in the game wears the same mesh: SKM_AH_BodyParts (Tools/build_body_parts_blender.py), one body with a ragged tear already
// made in it in eight places and everything that's inside each tear modelled. Whole, you can't see any of it. A piece is a set of material
// slots, so losing an arm is: hide its slots, show the stump's, and leave the arm itself lying there as an AAHTornLimb.
//
// That's how one is torn off by hand. A blade is exact (AHFlesh.h): the limb is there up to the plane it went through and what's inside is
// made for that place, so an arm can come off anywhere along it, at any angle.
//
// Growing back: what's under the skin comes first. A small raw copy of the limb pushes out of the stump, gets bigger, and closes over.

#pragma once

#include "CoreMinimal.h"
#include "AHFlesh.h"
#include "Components/ActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "AHArmForm.h"
#include "AHLimbs.generated.h"

class UStaticMeshComponent;

class UAHFxComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPhysicsAsset;
class USkeletalMesh;

/** Where a body comes apart. The outer half goes with the inner one: no upper arm, no forearm. */
UENUM(BlueprintType)
enum class EAHLimb : uint8
{
    UpperArmL, ForearmL, ThighL, ShinL,
    UpperArmR, ForearmR, ThighR, ShinR,
    None
};
constexpr int32 AHNumLimbs = 8;

namespace AHLimbs
{
    /** The body that comes apart, or null if it hasn't been imported (Tools/body_parts_ue59.py): everybody keeps their old one. */
    MYPROJECT5_API USkeletalMesh* Parts();

    inline bool IsUpper(EAHLimb L) { return (static_cast<int32>(L) & 1) == 0; }
    inline bool IsArm(EAHLimb L) { return (static_cast<int32>(L) & 2) == 0; }
    inline bool IsLeft(EAHLimb L) { return static_cast<int32>(L) < 4; }
    /** The other half of the same arm or leg. */
    inline EAHLimb Other(EAHLimb L) { return static_cast<EAHLimb>(static_cast<int32>(L) ^ 1); }
    inline EAHLimb Make(bool bArm, bool bLeft, bool bUpper) { return static_cast<EAHLimb>((bLeft ? 0 : 4) + (bArm ? 0 : 2) + (bUpper ? 0 : 1)); }

    inline EAHRegion RegionOf(EAHLimb L) { return static_cast<EAHRegion>((IsArm(L) ? 0 : 2) + (IsLeft(L) ? 0 : 1)); }
    inline EAHLimb In(EAHRegion R, bool bUpper) { return R >= EAHRegion::Trunk ? EAHLimb::None : Make(static_cast<int32>(R) < 2, (static_cast<int32>(R) & 1) == 0, bUpper); }

    /** How much it takes to grow one back (UAHLimbsComponent::Reserve). */
    MYPROJECT5_API float Costs(EAHLimb L);
    /** The bones the tear lies between: upperarm_l -> lowerarm_l, and so on. */
    MYPROJECT5_API FName BoneAbove(EAHLimb L);
    MYPROJECT5_API FName BoneBelow(EAHLimb L);
    /** Where the tear is right now (world), and which way the limb goes from there. */
    MYPROJECT5_API bool Where(const USkinnedMeshComponent* Body, EAHLimb L, FVector& OutPoint, FVector& OutDir);

    /** The place it tears, as a plane (modelled). */
    MYPROJECT5_API FAHCut TearPlane(EAHLimb L);
    /** ...and how far along the limb that is (FAHFlesh::AlongLimb). */
    MYPROJECT5_API float TearsAt(EAHLimb L);

    /** Whoever draws the blood: one pool, on the player. */
    MYPROJECT5_API UAHFxComponent* Fx(const UObject* WorldContext);

    /** Whose skin it is: on every slot that's skin. */
    MYPROJECT5_API void SetSkin(USkinnedMeshComponent* Body, UMaterialInterface* Skin);
    /** Everything on, nothing torn. */
    MYPROJECT5_API void ShowWhole(USkinnedMeshComponent* Body);
    /** Show only this limb: its skin, its cloth and its torn end. bOuterGone: the outer half had already come off. */
    MYPROJECT5_API void ShowLimb(USkinnedMeshComponent* Mesh, EAHLimb L, bool bOuterGone, bool bEnd, bool bCloth, bool bExact = false);
}

/** A mesh that holds whatever pose it's given (UAHPoseCopyAnimInstance): a torn-off limb keeps the shape it had. */
UCLASS()
class MYPROJECT5_API UAHLimbMeshComponent : public USkeletalMeshComponent
{
    GENERATED_BODY()
public:
    TArray<FTransform> Pose;        // one parent-space transform per bone
    void TakePose(const USkeletalMeshComponent* From);
};

/** Which pieces of a body are there. Goes on whatever has the body; Use() says which mesh. */
UCLASS(ClassGroup = (Body))
class MYPROJECT5_API UAHLimbsComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UAHLimbsComponent();
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    /** Body must already show AHLimbs::Parts(). bArmsOnly: first person, there's nothing else to see. */
    void Use(USkinnedMeshComponent* Body, UMaterialInterface* Skin, bool bArmsOnly = false);
    bool IsReady() const { return Mesh.IsValid(); }
    /** Show whatever this one shows (you, in the mirror). */
    void Follow(const UAHLimbsComponent* Other);
    UMaterialInterface* GetSkin() const { return SkinLook; }

    /** This half isn't there (torn off itself, or it went with the half above). Still true while it's growing. */
    bool IsGone(EAHLimb L) const;
    bool IsArmWhole(bool bLeft) const { return !IsGone(AHLimbs::Make(true, bLeft, false)); }
    bool IsLegWhole(bool bLeft) const { return !IsGone(AHLimbs::Make(false, bLeft, false)); }
    /** 0 just lost, 1 whole again. */
    float GetGrown(EAHLimb L) const;

    /** It's off. (Whoever calls this makes the AAHTornLimb first: it takes the pose from the body.) */
    void Lose(EAHLimb L);
    /** It's off exactly there. Near: the middle of where it was cut (modelled). Another piece of the same arm can go after it, nearer the body. */
    void Lose(EAHLimb L, const FAHCut& Cut, const FVector& Near);
    /** Where it ends and which way the end faces, in the world; false if it's whole. */
    bool GetStump(EAHLimb L, FVector& OutPoint, FVector& OutDir) const;
    UAHFleshPiece* GetStumpPiece(EAHLimb L) const { return L == EAHLimb::None ? nullptr : Stumps[static_cast<int32>(L)].Get(); }
    /** The exact cut, if that's how it went. */
    const FAHCut& GetCut(EAHRegion Region) const;
    /** ...and the middle of it (modelled). */
    const FVector& GetCutMiddle(EAHRegion Region) const;
    /** Whether this bit of the body (modelled) is still on it. */
    bool IsThere(EAHRegion Region, const FVector& Modelled) const;
    /** Straight back to whole. */
    void Restore();
    /** What it's growing back as (AHArmForm.h). Bone forms take the hand's place: it's never "whole" again, but it's finished. Only before it starts. */
    void SetForm(EAHLimb L, EAHArmForm Form);
    /** It's done growing, now (testing). */
    void Finish(EAHLimb L);
    UStaticMeshComponent* GetTool(EAHLimb L) const { return L == EAHLimb::None ? nullptr : Tools[static_cast<int32>(L)].Get(); }
    /** The pieces that finished growing since you last asked. */
    TArray<EAHLimb> TakeGrown();

    /** Grows back by itself, this long after it came off... */
    UPROPERTY(EditAnywhere, Category = "Limbs")
    bool bRegrows = true;
    UPROPERTY(EditAnywhere, Category = "Limbs")
    float RegrowDelay = 9.f;
    /** ...and takes this long. */
    UPROPERTY(EditAnywhere, Category = "Limbs")
    float RegrowSeconds = 13.f;
    /** 0 stops it (dead, starving, burned), 2 is twice as fast. */
    float RegrowRate = 1.f;

    /** There's only so much of it in them: an arm takes 1, a leg 1.4, half of one half as much. Below 0: no end to it (you: it's food that runs out). */
    UPROPERTY(EditAnywhere, Category = "Limbs")
    float Reserve = -1.f;
    /** This one's going to grow back. */
    bool WillGrow(EAHLimb L) const;

    /** Raw flesh over the growing limb: M_AH_RawFlesh, scalar Raw 1 -> 0 as the skin closes. */
    UPROPERTY(EditAnywhere, Category = "Limbs")
    TSoftObjectPtr<UMaterialInterface> RawFlesh;

private:
    struct FPiece
    {
        bool bGone = false;         // this is where it came off
        bool bBare = false;         // the trouser leg went with it, and that doesn't grow
        float Since = 0.f;          // seconds
        float Grown = 0.f;
        float NextSpurt = 0.f, Fed = 0.f;
        bool bPooled = false;
        EAHArmForm Form = EAHArmForm::Normal;
        FAHCut Cut;                 // on: a blade did it
        FVector Middle = FVector::ZeroVector;
    };
    FAHCut Cloth[4];                // how much of each trouser leg is left
    UPROPERTY(Transient)
    TObjectPtr<UAHFleshPiece> Stumps[AHNumLimbs];
    void DropStump(EAHLimb L);
    FPiece Pieces[AHNumLimbs];
    TWeakObjectPtr<USkinnedMeshComponent> Mesh;
    TArray<EAHLimb> Finished;
    bool bOnlyArms = false;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInterface> SkinLook;
    UPROPERTY(Transient)
    TObjectPtr<USkeletalMeshComponent> Buds[AHNumLimbs];
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> BudRaw[AHNumLimbs];

    void Refresh();
    void Grow(EAHLimb L, float DeltaTime);
    void PlaceBud(EAHLimb L);
    void PlaceTool(EAHLimb L);
public:
    /** How much of the bone still shows (1 = all): the rest is inside somebody. */
    void SetToolShows(float Part) { ToolShows = Part; }
private:
    float ToolShows = 1.f;
    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> Tools[AHNumLimbs];
    TWeakObjectPtr<const UAHLimbsComponent> Leader;
    void Bleed(EAHLimb L, float DeltaTime);
    void DropBud(EAHLimb L);
};

/** A head on its own. It rolls. */
UCLASS()
class MYPROJECT5_API AAHTornHead : public AActor
{
    GENERATED_BODY()

public:
    AAHTornHead();
    virtual void Tick(float DeltaTime) override;
    static AAHTornHead* Off(AActor* Owner, USkeletalMeshComponent* Body, USkeletalMeshComponent* Head, const FAHCut& Cut, const FVector& Near, const FVector& Velocity);

private:
    UPROPERTY(VisibleAnywhere, Category = "Head")
    TObjectPtr<class USphereComponent> Ball;
    UPROPERTY(VisibleAnywhere, Category = "Head")
    TObjectPtr<USkeletalMeshComponent> Face;
    UPROPERTY(Transient)
    TObjectPtr<UAHFleshPiece> Opening;
    float Age = 0.f, NextDrip = 0.f, LastThud = -10.f;
    bool bPooled = false, bSolid = false;

    UFUNCTION()
    void OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
};

/** An arm or a leg on its own. It has weight, it bleeds for a bit, it twitches, and the things in here can hear it land. */
UCLASS()
class MYPROJECT5_API AAHTornLimb : public AActor
{
    GENERATED_BODY()

public:
    AAHTornLimb();
    virtual void Tick(float DeltaTime) override;

    /** Takes L off From, which is still in the pose it had. Velocity: how it leaves (cm/s). */
    static AAHTornLimb* TearFrom(AActor* Owner, USkeletalMeshComponent* From, EAHLimb L, UMaterialInterface* Skin, bool bOuterGone, const FVector& Velocity,
        const FAHCut* Cut = nullptr, const FVector* Near = nullptr);

    UAHLimbMeshComponent* GetMesh() const { return Mesh; }
    EAHLimb GetLimb() const { return Limb; }
    /** The bone whose body to hold it by, and where along it (world): the wrist, or the ankle. */
    FName GetGripBone() const { return Grip; }
    FVector GetGripPoint() const;
    /** From the grip towards the torn end. */
    FVector GetAxis() const;
    void SetHeld(bool bNow);
    void Throw(const FVector& Velocity, AActor* By);
    /** There's only so much on it. */
    bool CanBite() const { return Bites < (AHLimbs::IsUpper(Limb) ? 5 : 3); }
    void Bite() { ++Bites; }
    /** What's in it. */
    EAHMeat Meat = EAHMeat::Plain;
    /** Where it was cut (modelled). False if it came apart in one of the old places. */
    bool GetCut(FAHCut& Out, FVector& Middle) const { Out = CutAt; Middle = CutMiddle; return CutAt.IsOn() && Opening; }
    UMaterialInterface* GetSkin() const { return SkinLook; }
    /** Put through the handles of a door (AAHDoor): both ends are held there, and it's in nobody's way. */
    void SetJammed(bool bNow);
    /** Somewhere solid at the other end of it from the grip, and the body that's part of. */
    FVector GetFarPoint(FName& OutBone) const;
    int32 GetBites() const { return Bites; }
    /** It's an arm, all of it's there, and nobody has it. */
    bool CanGetUp() const { return AHLimbs::IsArm(Limb) && bWhole && !bHeld && Bites == 0; }

    UPROPERTY(EditAnywhere, Category = "Limb")
    float ThrownDamage = 9.f;

private:
    UPROPERTY(VisibleAnywhere, Category = "Limb")
    TObjectPtr<UAHLimbMeshComponent> Mesh;

    UPROPERTY(Transient)
    TObjectPtr<UAHFleshPiece> Opening;
    /** Where it came off, and which way the rest of it goes from there. */
    bool GetEnd(FVector& OutPoint, FVector& OutDir) const;

    EAHLimb Limb = EAHLimb::ForearmL;
    FName Grip, Root;
    int32 Bites = 0;
    float Age = 0.f, NextTwitch = 0.6f, NextDrip = 0.1f, LastThud = -10.f, ThrownAt = -10.f;
    bool bHeld = false, bSolid = false, bPooled = false;
    FAHCut CutAt;
    FVector CutMiddle = FVector::ZeroVector;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInterface> SkinLook;
    bool bWhole = true;             // to the fingertips
    float GetsUpAt = -1.f;          // AHLeftover.h
    TWeakObjectPtr<AActor> ThrownBy;

    UFUNCTION()
    void OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
};
