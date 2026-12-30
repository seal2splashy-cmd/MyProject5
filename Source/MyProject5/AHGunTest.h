// AHGunTest.h
// For seeing how the gun moves without anyone there to move it: ah.GunTest moves the mouse, aims, shoots, walks, runs and
// reloads by itself, the same way every time, at a steady 60 a second. Every other frame goes to Saved/dev/shots/gun as a
// picture (they make a film), and every frame's angles to track.csv. Not part of the game.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "GameFramework/Actor.h"
#include "AHGunTest.generated.h"

class AMyFPSPawn;

/** Looks at the hands from somewhere he can't: still his own view as far as the engine's concerned, so his own arms are there to be seen. */
UCLASS()
class MYPROJECT5_API UAHGunLook : public UCameraModifier
{
    GENERATED_BODY()

public:
    /** From, and at, both from the eye (forward, right, up; cm). */
    FVector From = FVector::ZeroVector, At = FVector::ZeroVector;
    float Wide = 38.f;
    virtual void ModifyCamera(float DeltaTime, FVector ViewLocation, FRotator ViewRotation, float FOV, FVector& NewViewLocation, FRotator& NewViewRotation, float& NewFOV) override;
};

UCLASS(NotPlaceable)
class MYPROJECT5_API AAHGunTest : public AActor
{
    GENERATED_BODY()

public:
    AAHGunTest();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaTime) override;

    bool bFilm = true;
    /** ah.GunTest 2: the hands from the left, the right, in front and underneath, a shot at each, then a reload; every frame. */
    bool bClose = false;
    /** ...and with which gun (ah.GunTest 1 2 = the film, with the shotgun). */
    int32 Which = 0;
    /** ah.GunTest 3 20: hands off, just twenty seconds of film of whatever's going on. */
    bool bJustFilm = false;

private:
    int32 Frame = 0, Shot = 0;
    float Clock = 0.f;
    FVector2D Mouse = FVector2D::ZeroVector;        // everywhere it's been, deg
    FString Folder, Track;
    UPROPERTY()
    AMyFPSPawn* You = nullptr;
    UPROPERTY()
    TObjectPtr<UAHGunLook> Look;
};
