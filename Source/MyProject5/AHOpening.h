// AHOpening.h
// Waking up on the operating table. Put one at the foot of the table's centre column, on the floor, turned like
// the table (its head end is this actor's -X).
//
//  1. Black. Breathing, a drip, something in pain that turns out to be you.
//  2. Your eyes come open a few times before they stay open: the theatre lamp, straight above, out of focus.
//  3. One wrist is still strapped down. Click to pull; it gives after a few.
//  4. The lamp dies. You sit up, it sputters back long enough for you to look at yourself, and then you get your
//     legs over the side and your knees nearly go.
//  5. You're standing, barefoot, with nothing but your hands.
//
// Lights and glowing meshes tagged AH_OpeningLamp are the lamp. ah.SkipOpening 1 starts standing up instead.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AHBadLights.h"
#include "AHOpening.generated.h"

class AMyFPSPawn;
class UAHSelfBodyComponent;

UCLASS()
class MYPROJECT5_API AAHOpening : public AActor
{
    GENERATED_BODY()

public:
    AAHOpening();
    virtual void Tick(float DeltaTime) override;

    /** 0 = eyes shut, 1 = wide open. */
    float GetEyesOpen() const { return EyesOpen; }
    FString GetPrompt() const;

    /** The one that's running in this world, or nullptr. */
    static AAHOpening* Running(const UObject* WorldContext);

    UPROPERTY(EditAnywhere, Category = "Opening")
    bool bEnabled = true;

    /** Where the eyes are while lying down (cm, from this actor). */
    UPROPERTY(EditAnywhere, Category = "Opening")
    FVector EyesLying = FVector(-73.f, 0.f, 98.f);

    /** Where you end up standing (cm, from this actor; z is the floor). */
    UPROPERTY(EditAnywhere, Category = "Opening")
    FVector StandAt = FVector(36.f, -94.f, 0.f);

    /** Pulls it takes to break the strap. */
    UPROPERTY(EditAnywhere, Category = "Opening", meta = (ClampMin = 1))
    int32 PullsNeeded = 6;

    /** You start with bare hands: no gun until one is found. */
    UPROPERTY(EditAnywhere, Category = "Opening")
    bool bStartUnarmed = true;

private:
    enum class EPart : uint8 { Waiting, Dark, Opening, Strapped, GettingUp, Done };

    void Begin(AMyFPSPawn* Player);
    void Finish();
    void Pull();
    void UpdateLamp(float DeltaTime);
    void Say(const TCHAR* Sound, float Volume = 1.f, float Pitch = 1.f) const;

    /** What you see when you look down. */
    UPROPERTY(VisibleAnywhere, Category = "Opening")
    TObjectPtr<UAHSelfBodyComponent> Body;
    void PoseBody(const FVector& Eyes, float T);

    TWeakObjectPtr<AMyFPSPawn> Pawn;
    EPart Part = EPart::Waiting;
    float PartTime = 0.f;
    float EyesOpen = 0.f;
    int32 Pulls = 0;
    int32 Cue = 0;                      // how many of the timed sounds of this part have played
    float LastPull = -10.f;
    float Jerk = 0.f, JerkVel = 0.f;    // the body straining against the strap, a spring
    FVector2D Look = FVector2D::ZeroVector;

    FAHLightSet Lamp;
    float LampLevel = 1.f;
    float LampNoise = 0.f;
    bool bLampDead = false;
};
