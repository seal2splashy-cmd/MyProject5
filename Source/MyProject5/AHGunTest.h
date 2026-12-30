// AHGunTest.h
// For seeing how the gun moves without anyone there to move it: ah.GunTest moves the mouse, aims, shoots, walks, runs and
// reloads by itself, the same way every time, at a steady 60 a second. Every other frame goes to Saved/dev/shots/gun as a
// picture (they make a film), and every frame's angles to track.csv. Not part of the game.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AHGunTest.generated.h"

class AMyFPSPawn;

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

private:
    int32 Frame = 0, Shot = 0;
    float Clock = 0.f;
    bool bWasFixed = false;
    double WasStep = 0.;
    FVector2D Mouse = FVector2D::ZeroVector;        // everywhere it's been, deg
    FString Folder, Track;
    UPROPERTY()
    AMyFPSPawn* You = nullptr;
};
