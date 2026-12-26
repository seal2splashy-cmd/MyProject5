// AHWounds.h
// What a blow leaves behind on somebody. Cuts, holes, bruises: each one is kept where it is on the body as it was modelled, so it moves with
// the skin, crosses from one mesh to the next (head, body, trousers) and bleeds the way "down" was when it was made.
//
// It's drawn by the overlay material (M_AH_BloodGrime, Tools/body_parts_ue59.py), which reads eight of them: Wound<i>A..D.
//   A  middle (cm, modelled), half its length (a cut) or minus its radius (a hole, a bruise)
//   B  along, how wide it gapes; below 0 it's a bruise, 0 there's nothing there
//   C  out of the skin, the angle the blood runs at (from B towards C x B)
//   D  how far the blood has run (cm), how wet it is, a number of its own, how torn its edges are
//
// A blade goes deeper than paint: Slash() parts the skin and what's under it is modelled (AHFlesh.h). Another blow into the same cut goes in
// further, and Slash says when there's nothing left holding the limb on.
//
// Things here heal. A husk's cuts draw shut in under a minute; yours as fast as you've eaten well.

#pragma once

#include "CoreMinimal.h"
#include "AHFlesh.h"
#include "Components/ActorComponent.h"
#include "AHWounds.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class USkeletalMeshComponent;
struct FHitResult;

UCLASS(ClassGroup = (Anomaly), meta = (BlueprintSpawnableComponent))
class MYPROJECT5_API UAHWoundsComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UAHWoundsComponent();
    static constexpr int32 Max = 8;

    /** Whose skin. Look: the overlay to draw them with, if it hasn't one of its own on already. */
    void Use(USkeletalMeshComponent* InBody, UMaterialInterface* InLook = nullptr);
    bool IsReady() const { return Body.IsValid(); }
    USkeletalMeshComponent* GetHead() const { return Head.Get(); }

    /** Where a blow that hit this body really landed: on the skin, whatever was hit first (often it's the capsule). */
    struct FSpot
    {
        FVector Point = FVector::ZeroVector, Normal = FVector::UpVector;
        FName Bone;
        bool bExact = false;
        FTransform Out;         // if so: modelled -> the world, for the skin just there
    };
    bool Find(const FHitResult& Hit, const FVector& Dir, FSpot& Out) const;

    /** All sizes in cm. Along, and the gravity the blood runs with, are world directions. */
    void Cut(const FSpot& At, const FVector& Along, float Half, float Width, float Run, float Torn = 0.3f);
    void Hole(const FSpot& At, float Radius, float Run);
    void Bruise(const FSpot& At, float Radius);

    struct FSlash
    {
        FAHFlesh::FSpot At;                             // modelled (FAHFlesh::Locate)
        EAHRegion Region = EAHRegion::Trunk;
        FVector N = FVector::UpVector;                  // the plane the blade went through in, modelled
        FVector Dir = FVector::ForwardVector;           // which way it was going, modelled
        float Depth = 1.f, Half = 5.f;                  // cm
        bool bHole = false;                             // round, as wide as it's long (a bullet)
        // and what came of it: as it lies on the skin now
        FVector Along = FVector::ForwardVector;
        float Gape = 0.f;
        bool bSpilled = false;                          // the wall of the belly is through: what's behind it comes out
        int32 Which = INDEX_NONE;                       // which of the open ones it is
    };
    /** Open it. True if that's the limb through: OutCut is where, OutNear the middle of it. */
    bool Slash(FSlash& Blow, FAHCut& OutCut, FVector& OutNear);
    UAHFleshPiece* GetPiece(int32 i) const { return i >= 0 && i < Max ? Pieces[i].Get() : nullptr; }
    /** What's open on the far side of this goes with it. To: the bit that came off. */
    void Give(USkinnedMeshComponent* To, EAHRegion Region, const FAHCut& Cut);

    /** Three nails, down a forearm: whatever side of it faces From. */
    void Claw(bool bLeft, const FVector& From, float Hard);

    /** Gone with the limb it was on: everything on this bone and what hangs from it. */
    void Forget(FName Bone);
    void ForgetAll();

    /** Seconds for a cut to draw shut; 0 it stays (the dead). */
    UPROPERTY(EditAnywhere, Category = "Wounds")
    float CloseSeconds = 45.f;
    /** Times that, right now. */
    float CloseRate = 1.f;

    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
    struct FWound
    {
        FVector P = FVector::ZeroVector, Along = FVector::ForwardVector, N = FVector::UpVector;
        FName Bone;
        float Size = 0.f, Width = 0.f, Angle = 0.f, Run = 0.f, RunTo = 0.f, Seed = 0.f, Torn = 0.3f, Age = 0.f;
        bool bOn = false;
    };
    FWound Wounds[Max];
    struct FOpen
    {
        FAHGash G;
        float Age = 0.f, Rest = 0.f, Total = 0.f;       // Total: how deep, with the blows from the other side
        int32 Seed = 0;
        bool bOn = false;
    };
    FOpen Opens[Max];
    UPROPERTY(Transient) TObjectPtr<UAHFleshPiece> Pieces[Max];
    void Close(int32 i);
    void Shape(int32 i, bool bAlongIt);
    TWeakObjectPtr<USkeletalMeshComponent> Body, Head;       // the head is a mesh of its own on the same bones
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Look;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Drawn;
    float Wait = 0.f;

    /** From the world to the body as it was modelled, by what the bone has done since. */
    FTransform ToModel(FName Bone) const;
    FWound& Take(const FSpot& At, const FVector& Along);
    bool Draw();
    void Show(int32 i);
};
