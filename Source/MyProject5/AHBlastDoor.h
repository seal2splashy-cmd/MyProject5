// AHBlastDoor.h
// A drop door: half a ton of steel in two rails, and a button on the wall some way off (AAHBlastPanel).
// Down is a clunk and then it falls. Up is a motor: slow, and so loud that everything on the floor comes to see.
// That's the point of it. Anything under it when it lands is finished, and it's the only thing that finishes AAHTeke.
//
// The actor's origin is on the floor in the middle of the doorway; the door spans local X, you walk through along local Y.
// Meshes: Tools/build_hospital_props_blender.py (blastdoor, blastframe, blastpanel). Plain blocks stand in without them.

#pragma once

#include "CoreMinimal.h"
#include "AHInteractable.h"
#include "GameFramework/Actor.h"
#include "AHBlastDoor.generated.h"

class UAHFxComponent;
class UPointLightComponent;
class UStaticMeshComponent;

UCLASS()
class MYPROJECT5_API AAHBlastDoor : public AActor
{
    GENERATED_BODY()

public:
    AAHBlastDoor();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;

    /** Drops it, or starts it up again. */
    UFUNCTION(BlueprintCallable, Category = "Blast door")
    void Toggle(AActor* By);
    /** Up, or on its way up: the button drops it. */
    bool WouldDrop() const { return Going != EGoing::Falling && (Going == EGoing::Rising || Height > 1.f); }
    bool IsFalling() const { return Going == EGoing::Falling; }
    /** The bottom edge, cm off the floor. */
    UFUNCTION(BlueprintPure, Category = "Blast door")
    float GetHeight() const { return Height; }

protected:
    virtual void BeginPlay() override;

    UPROPERTY(EditAnywhere, Category = "Blast door")
    bool bStartUp = true;
    UPROPERTY(EditAnywhere, Category = "Blast door")
    float UpHeight = 216.f;
    UPROPERTY(EditAnywhere, Category = "Blast door")
    float HalfWidth = 86.f;
    /** Seconds from the button to it letting go. */
    UPROPERTY(EditAnywhere, Category = "Blast door")
    float ReleaseDelay = 0.14f;
    /** It's let go of with a shove: a spring behind the catch (cm/s). */
    UPROPERTY(EditAnywhere, Category = "Blast door")
    float ThrowSpeed = 260.f;
    /** The motor, cm/s. */
    UPROPERTY(EditAnywhere, Category = "Blast door")
    float RiseSpeed = 38.f;
    /** How far off the motor and the slam are heard (cm). */
    UPROPERTY(EditAnywhere, Category = "Blast door")
    float MotorNoiseRange = 2800.f;
    UPROPERTY(EditAnywhere, Category = "Blast door")
    float SlamNoiseRange = 4500.f;

private:
    enum class EGoing : uint8 { Still, Falling, Rising };

    void Place();
    void Under();
    void Land(float At);

    UPROPERTY(VisibleAnywhere, Category = "Blast door")
    TObjectPtr<USceneComponent> Root;
    UPROPERTY(VisibleAnywhere, Category = "Blast door")
    TObjectPtr<UStaticMeshComponent> Frame;
    UPROPERTY(VisibleAnywhere, Category = "Blast door")
    TObjectPtr<UStaticMeshComponent> Leaf;
    UPROPERTY(VisibleAnywhere, Category = "Blast door")
    TObjectPtr<UPointLightComponent> Lamps[2];
    UPROPERTY(VisibleAnywhere, Category = "Blast door")
    TObjectPtr<UAHFxComponent> Fx;

    EGoing Going = EGoing::Still;
    float Height = 0.f, Speed = 0.f, Release = 0.f, NextNoise = 0.f, Rest = 0.f, Judder = 0.f;
    TArray<TWeakObjectPtr<AActor>> Done;        // already been under it this time
};

/** The button. */
UCLASS()
class MYPROJECT5_API AAHBlastPanel : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHBlastPanel();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blast door")
    TObjectPtr<AAHBlastDoor> Door;

private:
    UPROPERTY(VisibleAnywhere, Category = "Blast door")
    TObjectPtr<UStaticMeshComponent> Box;
};
