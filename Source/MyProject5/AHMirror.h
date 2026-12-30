// AHMirror.h
// A real mirror with you in it. The glass faces the actor's +X, z up, with the actor at its centre.
//
// It draws the room from where your eye would be behind the glass, through exactly the rectangle of the glass, so
// the reflection lines up from any angle. Only while you're near and in front of it: it costs a second view of the room.
// The game itself has no body for you to see, only arms, so the mirror brings its own: the player's MetaHuman,
// visible to mirrors alone. It stands and walks by itself, but the arms are the ones you see in front of you, it looks
// where you look, and its eyes are exactly where yours are.
//
// F leans you in over the sink. The first time, you scream: the jaw drops, the cheeks tear further, and they stay that way.

#pragma once

#include "CoreMinimal.h"
#include "AHInteractable.h"
#include "AHMirror.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class USceneCaptureComponent2D;
class UAHFaceComponent;
class UAHLimbsComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UPoseableMeshComponent;
class UStaticMeshComponent;
class UTextureRenderTarget2D;
class UAnimSequence;
class AMyFPSPawn;

UCLASS()
class MYPROJECT5_API AAHMirror : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHMirror();
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

    /** Size of the glass (cm). */
    UPROPERTY(EditAnywhere, Category = "Mirror")
    FVector2D GlassSize = FVector2D(120.f, 80.f);

    /** Pixels across the part of the glass you can see. */
    UPROPERTY(EditAnywhere, Category = "Mirror", meta = (ClampMin = 256, ClampMax = 4096))
    int32 Sharpness = 2048;

    /** How close your eyes come when you lean in (cm). */
    UPROPERTY(EditAnywhere, Category = "Mirror")
    float LeanTo = 25.f;

    /** ...and how narrow your eyes go (degrees across the screen): you only look at the one thing. */
    UPROPERTY(EditAnywhere, Category = "Mirror", meta = (ClampMin = 30, ClampMax = 110))
    float LeanFOV = 56.f;

    /** Only works with the player this close (cm). */
    UPROPERTY(EditAnywhere, Category = "Mirror")
    float WorksWithin = 450.f;
    /** You can lean in and look. */
    UPROPERTY(EditAnywhere, Category = "Mirror")
    bool bLookCloser = true;

    /** /Game/AnomalyHunter/Hospital/M_AH_Mirror: Reflection (texture), Centre, Right and Up (vectors), glass size. */
    UPROPERTY(EditAnywhere, Category = "Mirror")
    TSoftObjectPtr<UMaterialInterface> GlassMaterial;

    /** Whose body it is (Config/AHMetaHumans.json). */
    UPROPERTY(EditAnywhere, Category = "Mirror")
    FString BodyProfile = TEXT("Operator");

    /** Laid over the skin: blood and dirt. */
    UPROPERTY(EditAnywhere, Category = "Mirror")
    TSoftObjectPtr<UMaterialInterface> BodyOverlay;

    UPROPERTY(EditAnywhere, Category = "Mirror")
    TSoftObjectPtr<UMaterialInterface> FaceOverlay;

    /** The head with the mouth torn open (Tools/build_torn_face_blender.py), instead of the profile's own. */
    UPROPERTY(EditAnywhere, Category = "Mirror")
    TSoftObjectPtr<USkeletalMesh> TornFace;

    /** Between the eyes, in the body mesh as it was modelled (cm). */
    UPROPERTY(EditAnywhere, Category = "Mirror")
    FVector EyesInMesh = FVector(0.f, 10.2f, 161.f);

protected:
    virtual void BeginPlay() override;

private:
    void MakeBody();
    void PoseBody(const AMyFPSPawn* Player);
    void Draw(const AMyFPSPawn* Player, const FVector& Eye);
    void Lean(float DeltaTime);
    void PushFace();

    UPROPERTY(VisibleAnywhere, Category = "Mirror")
    TObjectPtr<UStaticMeshComponent> Glass;

    UPROPERTY(VisibleAnywhere, Category = "Mirror")
    TObjectPtr<USceneCaptureComponent2D> Capture;

    UPROPERTY(VisibleAnywhere, Category = "Mirror")
    TObjectPtr<USkeletalMeshComponent> Body;       // plays the clips, never seen

    UPROPERTY(VisibleAnywhere, Category = "Mirror")
    TObjectPtr<UPoseableMeshComponent> Shown;

    UPROPERTY(Transient)
    TObjectPtr<UTextureRenderTarget2D> Picture;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> GlassLook;

    UPROPERTY(Transient)
    TArray<TObjectPtr<USceneComponent>> BodyParts;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> Idle;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> Walk;

    bool bWalking = false;
    bool bFollows = false;
    // ---- leaning in
    enum class ELean : uint8 { No, In, Looking, Scream, After, Out };
    ELean Leaning = ELean::No;
    int32 Smaller = 0;
    float LeanTime = 0.f;
    TWeakObjectPtr<AMyFPSPawn> Leaner;
    FVector FromEyes = FVector::ZeroVector, FromFeet = FVector::ZeroVector;
    FRotator FromView = FRotator::ZeroRotator;
    float FromFOV = 90.f;
    FVector2D Gaze = FVector2D::ZeroVector;
    bool bHasScreamed = false;
    bool bTorn = false;                 // the sound of it, once
    float Jaw = 0.f, Tear = 0.f;        // the head's two shapes
    float Yours = 0.f;                  // what you've done to it yourself (AHSmile.h)

    UPROPERTY(VisibleAnywhere, Category = "Mirror")
    TObjectPtr<UAHLimbsComponent> Limbs;

    UPROPERTY(VisibleAnywhere, Category = "Mirror")
    TObjectPtr<UAHFaceComponent> HeadMesh;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> HeadBlood;

    TArray<FIntPoint> ArmBones;         // bones below the upper arms: (index in Shown, index in the player's arms)
    TWeakObjectPtr<const UObject> ArmBonesFor;
    FQuat HeadRest = FQuat::Identity;   // the head as modelled, in the mesh's space
    FVector EyesFromHead = FVector::ZeroVector;
};
