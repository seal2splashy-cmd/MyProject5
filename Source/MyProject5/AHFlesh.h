// AHFlesh.h
// Real cuts. A blade is a plane: where it goes through somebody decides where the skin opens and what you see inside, so nothing here is picked
// from a list of places a body can come apart.
//
//  - FAHFlesh is the body everybody wears (SKM_AH_BodyParts) as plain triangles, as it was modelled: what does this ray go into, what's the
//    outline of a leg just there.
//  - Skin, clothes and dirt all read the same numbers (Tools/body_parts_ue59.py, cutaway()): past Cut<0-3> a limb isn't drawn, and inside
//    Gash<0-7> the skin has parted.
//  - What shows then is built on the spot from that outline: fat under the skin, bundles of muscle, bone (UAHFleshPiece).
//
// "Modelled" is always centimetres, standing, facing +Y, its left at +X.

#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "AHFlesh.generated.h"

class UMaterialInstanceDynamic;
class USkinnedMeshComponent;
struct FHitResult;

/** Which part of a body: the shader splits it up the same way. */
constexpr int32 AHFleshAround = 88;        // how many directions the outline of a limb is measured in

enum class EAHRegion : uint8 { ArmL, ArmR, LegL, LegR, Trunk, Neck, Head };

/** The plane something came off along (modelled). N points towards what came off. */
struct FAHCut
{
    FVector N = FVector::ZeroVector;
    float D = 0.f;
    float Rag = 0.f;            // 0 a blade, 1 it was torn off
    bool IsOn() const { return !N.IsNearlyZero(); }
};

/** An open cut (modelled). B across it, Along it, In into the body: In = Along x B, the shader counts on it. */
struct FAHGash
{
    FVector P = FVector::ZeroVector, B = FVector::RightVector, Along = FVector::ForwardVector, In = FVector::DownVector;
    float Half = 0.f, Gape = 0.f, Depth = 0.f;      // half its length, half its width, cm
    EAHRegion Region = EAHRegion::Trunk;
    FName Bone;
    bool bSpilled = false;      // what was in there has come out
    /** How far this is from the middle of a rib (cm; far off where there aren't any). */
    static float RibAt(const FVector& P);
    /** Nothing in front of it but skin and muscle. */
    static bool IsBelly(const FVector& P);
    TArray<FVector> Edge;       // the skin along it, looked up once: middle, one side further and further, the other, which way is out
};

class FAHFlesh
{
public:
    /** Null without the body mesh (or if its triangles can't be read in this build). */
    static const FAHFlesh* Get();

    /** The neck belongs to the head, and that's a mesh of its own: read from the first one that turns up. */
    static bool HasNeck(const USkinnedMeshComponent* Head = nullptr);

    static EAHRegion RegionOf(const FVector& P);
    static EAHRegion RegionOfBone(FName Bone);

    struct FSpot { FVector P = FVector::ZeroVector, N = FVector::UpVector; FName Bone; };
    /** First skin a ray goes into (or out of: bBack). */
    bool Ray(const FVector& From, const FVector& Dir, float Length, EAHRegion Region, FSpot& Out, bool bBack = false) const;
    /** Many of them, all about here. */
    struct FTri { FVector3f A, B, C; int32 V[3]; };
    /** Something that goes with the skin: where it was modelled, and which bones carry it. */
    struct FVert { FVector3f P; int16 B[6]; float W[6]; };
    TArray<FTri> Around(EAHRegion Region, const FVector& Where, float Radius) const;
    bool Ray(const TArray<FTri>& In, const FVector& From, const FVector& Dir, float Length, FSpot& Out, bool bBack = false, int32* OutIndex = nullptr) const;
    /** The outline a plane makes through a limb: how far the skin is from Middle in Num directions, starting at X and turning towards Y. */
    bool Outline(const FAHCut& Cut, EAHRegion Region, const FVector& Near, FVector& Middle, FVector& X, FVector& Y, TArray<float>& Radius, FName& Bone) const;
    /** The bones of a limb: where a plane crosses them, and how thick they are. */
    int32 Bones(const FAHCut& Cut, EAHRegion Region, const FVector& Middle, FVector OutAt[2], float OutRadius[2]) const;
    /** 0 at the shoulder / hip, 1 at the elbow / knee, 2 at the wrist / ankle. */
    float AlongLimb(EAHRegion Region, const FVector& P) const;
    /** The place along it where a limb is this far along. */
    FVector OnLimb(EAHRegion Region, float Along) const;
    /** The limb's own direction there, away from the body. */
    FVector LimbDir(EAHRegion Region, const FVector& P) const;

    /** Things pinned to the skin: each to a place on one of its triangles and so far off it, which is where the skin itself goes when it's drawn. */
    struct FPins
    {
        struct FPin { int32 V[3]; float B[3]; FVector3f P, Off; float Core; };      // V: in Skin
        TArray<FPin> All;
        TArray<int32> Skin;
        FVert Middle;               // what carries the inside of it
    };
    /** Roots: which bit of skin each goes with, P: where it is (Radius: how far round Where to look). What's deeper inside goes more and more with all of it together. */
    void Pin(EAHRegion Region, const FVector& Where, float Radius, const TArray<FVector>& Roots, const TArray<FVector>& P, FPins& Out) const;
    /** Modelled -> the world, for the skin just here: what every bone under it has done to it. */
    FTransform At(const USkinnedMeshComponent* Body, EAHRegion Region, const FVector& Modelled) const;

    /** From the world to modelled space by what this bone has done. */
    static FTransform ToModel(const USkinnedMeshComponent* Body, FName Bone);
    /** Where a blow that hit this body really went into the skin, as it's standing now. Out: modelled -> the world, just there. */
    bool Locate(const USkinnedMeshComponent* Body, const FHitResult& Hit, const FVector& Dir, FSpot& Model, EAHRegion& Region, FTransform& Out) const;

private:
    bool Read();
    void ReadNeck(const class USkeletalMesh* Head);
    int32 Take(const class FSkeletalMeshLODRenderData& Lod, const struct FSkelMeshRenderSection& Section, uint32 Vertex, const TArray<int32>& ToOurs);
    TMap<uint32, int32> Taken;
    TArray<FVert> Verts;
    TArray<int32> Mine[7];              // the vertices of each region
    TArray<FMatrix44f> Undo;            // out of the pose it was modelled in, per bone
    friend class FAHPose;
    TArray<FTri> Tris[7];
    TArray<FName> BoneNames;
    FVector Joint[5][3];
    static int32 JointsOf(EAHRegion Region) { return Region >= EAHRegion::Neck ? 4 : static_cast<int32>(Region); }
};

/** What the bones of a body are doing to the skin right now. */
class FAHPose
{
public:
    explicit FAHPose(const USkinnedMeshComponent* InBody) : Body(InBody), Flesh(FAHFlesh::Get()) {}
    /** Modelled -> the component. */
    FMatrix44f Of(const FAHFlesh::FVert& V);
    /** All of them, in the component. N: turned along with it. */
    void Put(const FAHFlesh::FPins& Pins, const TArray<FVector>& N, TArray<FVector>& OutP, TArray<FVector>& OutN);
private:
    const USkinnedMeshComponent* Body;
    const FAHFlesh* Flesh;
    TMap<int16, FMatrix44f> Has;
};

/** Meat, made to measure. It bends with the skin it's under: hung on the same bones, by the same amounts. */
UCLASS()
class MYPROJECT5_API UAHFleshPiece : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    UAHFleshPiece(const FObjectInitializer& Init);
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    /** The end of what's left (bFar false), or of what came off. */
    static UAHFleshPiece* Stump(USkinnedMeshComponent* Body, const FAHCut& Cut, EAHRegion Region, const FVector& Near, bool bFar, int32 Seed);
    static UAHFleshPiece* Open(USkinnedMeshComponent* Body, FAHGash& Gash, int32 Seed);
    /** It's healing, or it's got deeper. */
    void Reshape(FAHGash& Gash, int32 Seed);
    /** The middle of the stump, and which way it faces, in the world. */
    FVector GetMiddle() const { return GetComponentTransform().TransformPosition(NowMiddle); }
    FVector GetOut() const { return GetComponentTransform().TransformVectorNoScale(NowOut); }
    /** The end of an artery (world). */
    FVector GetVessel(int32 i) const;
    int32 NumVessels() const { return Vessels.Num(); }

private:
    FVector Middle = FVector::ZeroVector, Out = FVector::UpVector, NowMiddle = FVector::ZeroVector, NowOut = FVector::UpVector;
    /** bStiff: on this one bone (a head on its own keeps the shape it was modelled in). */
    static UAHFleshPiece* Make(USkinnedMeshComponent* Body, FName Bone, bool bStiff);
    void Frame(const FVector& Along);
    /** Where something lies across the fibres. */
    FVector2f Across(const FVector& P) const;
    void Show(struct FAHMeat& Meat, EAHRegion Region, float Radius, int32 Seed);
    void Bend(float DeltaTime);
    FVector Fibre = FVector::UpVector, AcrossX = FVector::RightVector, AcrossY = FVector::ForwardVector;
    TArray<FVector> Vessels, NowVessels;
    // what hangs out of it has some weight
    FVector Swing = FVector::ZeroVector, SwingVel = FVector::ZeroVector, LastWhere = FVector::ZeroVector, LastVel = FVector::ZeroVector;
    bool bSwings = false;
    TArray<float> Loose;
    bool bBends = false;
    TWeakObjectPtr<USkinnedMeshComponent> On;
    FAHFlesh::FPins Hung;               // the mesh, then its middle, then the vessels
    TArray<FVector> Normals;
};

namespace AHCut
{
    enum class EKind : uint8 { Skin, Cloth, Dirt };
    /** Whether its skin knows how to be cut away (Tools/body_parts_ue59.py cutaway). Without, it comes apart in the old places. */
    bool CanCut(const USkinnedMeshComponent* Body);
    /** The materials of this body that can be cut away: made its own the first time. */
    void Each(USkinnedMeshComponent* Body, TFunctionRef<void(UMaterialInstanceDynamic*, EKind)> Do);
    /** Look like that one, as it is right now, without sharing anything with it. */
    void Copy(USkinnedMeshComponent* To, const USkinnedMeshComponent* From);
    /** Cloth doesn't grow back: that stays cut where it was. */
    void SetCut(USkinnedMeshComponent* Body, EAHRegion Region, const FAHCut& Cut, const FAHCut& Cloth);
    /** Eyes, teeth, lashes: gone. */
    void OnlySkin(USkinnedMeshComponent* Head);
    void SetGash(USkinnedMeshComponent* Body, int32 i, const FAHGash* Gash);
    /** This mesh is only what came off: nothing but this limb, past the plane. */
    void SetOnly(USkinnedMeshComponent* Body, EAHRegion Region, const FAHCut& From);
}
