// AHLift.h
// The way off the first floor: a bed lift with no power (AAHLift) and its fuse box (AAHFuseBox).
// Two of the box's three fuses are gone. They're in the washroom and the tissue bank (AHPickup.h, Fuse). Put them back and throw the switch,
// and the lift comes: it takes its time, and everything on the floor can hear it.
// It goes up. The next floor has one you arrive in (Arrive) and one that wants a full card (NeedsCard, AHQuarters.h) and turns the lights out as it comes.
//
// The lift's origin is on the floor in the middle of its doorway. The doors span local X, the lobby is on the -Y side, the car on the +Y side.
// What's on you comes with you (AHMemory.h).
// The box's origin is the middle of its back, facing local -Y. Meshes: Tools/hospital_props_two.py (lift, liftleaf, liftcar, fusebox, fuseswitch).

#pragma once

#include "CoreMinimal.h"
#include "AHInteractable.h"
#include "AHLift.generated.h"

class UPointLightComponent;
class URectLightComponent;
class UStaticMeshComponent;

/** Interacting with it is the button inside, once you're in. */
UCLASS()
class MYPROJECT5_API AAHLift : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHLift();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

    /** It's got power: it starts on its way. */
    UFUNCTION(BlueprintCallable, Category = "Lift")
    void Call();
    /** 0 shut, 1 open. */
    UFUNCTION(BlueprintPure, Category = "Lift")
    float GetOpen() const { return Open; }
    UFUNCTION(BlueprintPure, Category = "Lift")
    bool IsHere() const { return State >= EState::Opening; }
    /** You're in it, and it's only waiting to be told. */
    bool IsWaitingFor(const AMyFPSPawn* User) const { return !bArrive && State == EState::Waiting && IsInside(User); }

protected:
    virtual void BeginPlay() override;

    /** How long you have to last once it's been called (seconds). */
    UPROPERTY(EditAnywhere, Category = "Lift")
    float Journey = 38.f;
    UPROPERTY(EditAnywhere, Category = "Lift")
    float DoorSeconds = 3.4f;
    /** How far off it's heard coming (cm). */
    UPROPERTY(EditAnywhere, Category = "Lift")
    float NoiseRange = 2600.f;
    /** Where it takes you. If there's no such level yet, LastLine, and this one again. */
    UPROPERTY(EditAnywhere, Category = "Lift")
    FName NextLevel = TEXT("/Game/Maps/AH_Quarters");
    UPROPERTY(EditAnywhere, Category = "Lift")
    FString LastLine = TEXT("That's as far as it goes, for now");
    /** You're in it when the level starts. It opens, waits for you to get out, and shuts for good. */
    UPROPERTY(EditAnywhere, Category = "Lift")
    bool bArrive = false;
    /** No fuses: it wants your card, with all its holes in. */
    UPROPERTY(EditAnywhere, Category = "Lift")
    bool bNeedsCard = false;
    /** No fuses either: the grow lamps have all the power there is (AHFarm.h). */
    UPROPERTY(EditAnywhere, Category = "Lift")
    bool bNeedsPower = false;
    /** It won't answer until three of them are home (AHArchive.h). */
    UPROPERTY(EditAnywhere, Category = "Lift")
    bool bNeedsRegister = false;

private:
    enum class EState : uint8 { Dead, Coming, Arriving, Opening, Waiting, Closing, Down, Gone };
    void Go(EState New);
    void Place();
    bool IsInside(const AActor* Who) const;
    void Clunk(float Loud, float Pitch) const;

    UPROPERTY(VisibleAnywhere, Category = "Lift")
    TObjectPtr<USceneComponent> Root;
    UPROPERTY(VisibleAnywhere, Category = "Lift")
    TObjectPtr<UStaticMeshComponent> Leaves[2];
    UPROPERTY(VisibleAnywhere, Category = "Lift")
    TObjectPtr<UStaticMeshComponent> Car;
    UPROPERTY(VisibleAnywhere, Category = "Lift")
    TObjectPtr<URectLightComponent> CarLight;
    UPROPERTY(VisibleAnywhere, Category = "Lift")
    TObjectPtr<UPointLightComponent> CallLight;

    EState State = EState::Dead;
    float Time = 0.f, Open = 0.f, NextNoise = 0.f, NextClunk = 0.f, Shake = 0.f;
    float Outside = 0.f;
    float CarLumens = 0.f;
};

UCLASS()
class MYPROJECT5_API AAHFuseBox : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHFuseBox();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

    /** For coming back to (AHMemory.h). */
    void Keep(TMap<FName, int32>& Out) const { Out.Add(TEXT("FusesIn"), In); }
    void Back(const TMap<FName, int32>& Was);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lift")
    TObjectPtr<AAHLift> Lift;

private:
    UPROPERTY(VisibleAnywhere, Category = "Lift")
    TObjectPtr<UStaticMeshComponent> Box;
    UPROPERTY(VisibleAnywhere, Category = "Lift")
    TObjectPtr<UStaticMeshComponent> Fuses[2];
    UPROPERTY(VisibleAnywhere, Category = "Lift")
    TObjectPtr<UStaticMeshComponent> Handle;
    UPROPERTY(VisibleAnywhere, Category = "Lift")
    TObjectPtr<UPointLightComponent> Lamp;

    void Place();
    int32 In = 0;
    bool bOn = false;
    float Thrown = 0.f, Push = 1.f;
};
