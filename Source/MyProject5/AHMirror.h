// AHMirror.h
// A real mirror with you in it. The glass faces the actor's +X, z up, with the actor at its centre.
//
// It draws the room from where your eye would be behind the glass, through exactly the rectangle of the glass, so
// the reflection lines up from any angle. Only while you're near and in front of it: it costs a second view of the room.
// The game itself has no body for you to see, only arms, so the mirror brings its own: the player's MetaHuman,
// visible to mirrors alone. It stands and walks by itself, but the arms are the ones you see in front of you, it looks
// where you look, and its eyes are exactly where yours are.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AHMirror.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class USceneCaptureComponent2D;
class USkeletalMesh;
class USkeletalMeshComponent;
class UPoseableMeshComponent;
class UStaticMeshComponent;
class UTextureRenderTarget2D;
class UAnimSequence;
class AMyFPSPawn;

UCLASS()
class MYPROJECT5_API AAHMirror : public AActor
{
    GENERATED_BODY()

public:
    AAHMirror();
    virtual void Tick(float DeltaTime) override;

    /** Size of the glass (cm). */
    UPROPERTY(EditAnywhere, Category = "Mirror")
    FVector2D GlassSize = FVector2D(120.f, 80.f);

    /** Pixels per cm of glass. */
    UPROPERTY(EditAnywhere, Category = "Mirror", meta = (ClampMin = 1, ClampMax = 20))
    float Sharpness = 9.f;

    /** Only works with the player this close (cm). */
    UPROPERTY(EditAnywhere, Category = "Mirror")
    float WorksWithin = 450.f;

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
    void Draw(const FVector& Eye);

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
    TArray<FIntPoint> ArmBones;         // bones below the upper arms: (index in Shown, index in the player's arms)
    TWeakObjectPtr<const UObject> ArmBonesFor;
    FQuat HeadRest = FQuat::Identity;   // the head as modelled, in the mesh's space
    FVector EyesFromHead = FVector::ZeroVector;
};
