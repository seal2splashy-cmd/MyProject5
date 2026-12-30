// AHPickup.h
// Things to scavenge, picked up with F: a loaded 9 mm magazine, a bandage (heals slowly - you
// can't patch yourself up instantly), a torch battery, food, or something to hit with. Built from engine
// shapes so it works without imported assets. Docs/DOORS_PICKUPS.md

#pragma once

#include "CoreMinimal.h"
#include "AHInteractable.h"
#include "AHPickup.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class USceneComponent;
class USpotLightComponent;

UENUM(BlueprintType)
enum class EAHPickupType : uint8
{
    Magazine,
    Bandage,
    Battery,
    Torch,          // lying where somebody dropped it, still on
    BloodBag,       // food, of a kind: growing an arm back takes a lot out of you
    Tin,
    Organ,          // in a steel dish, for somebody who never came
    Fuse,           // the lift wants two (AHLift.h)
    Pipe,           // things to hit with. You keep them (AHMemory.h)
    Crowbar,
    Machete,
    FireAxe,
    Gun             // with Rounds in it
};

UCLASS()
class MYPROJECT5_API AAHPickup : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHPickup();

    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;

    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

    EAHPickupType GetType() const { return Type; }
    /** One of them, there on the floor. */
    static AAHPickup* Drop(UWorld* World, EAHPickupType What, const FVector& Where);

protected:
    UPROPERTY(EditAnywhere, Category = "Pickup")
    EAHPickupType Type = EAHPickupType::Magazine;

    /** Which gun, or whose rounds: 0 the pistol, 1 revolver, 2 shotgun, 3 submachine gun, 4 sawn-off, 5 carbine (EAHGun). */
    UPROPERTY(EditAnywhere, Category = "Pickup", meta = (ClampMin = 0, ClampMax = 5))
    int32 GunKind = 0;

    /** Rounds in the magazine. */
    UPROPERTY(EditAnywhere, Category = "Pickup", meta = (EditCondition = "Type == EAHPickupType::Magazine", ClampMin = 1))
    int32 Rounds = 12;

    /** Health a bandage restores (over a few seconds). */
    UPROPERTY(EditAnywhere, Category = "Pickup", meta = (EditCondition = "Type == EAHPickupType::Bandage", ClampMin = 1))
    float HealAmount = 35.f;

    /** Fraction of a full torch battery. */
    UPROPERTY(EditAnywhere, Category = "Pickup", meta = (EditCondition = "Type == EAHPickupType::Battery", ClampMin = 0.05, ClampMax = 1))
    float BatteryAmount = 0.7f;

    /** How full it makes you (0-100). Below 0: what that sort of thing usually does. */
    UPROPERTY(EditAnywhere, Category = "Pickup")
    float FoodAmount = -1.f;

private:
    void LayDownGun();
    bool bHung = false;
    float GetFood() const;
    bool IsWeapon() const { return Type >= EAHPickupType::Pipe; }
    void LayDown();
    bool IsFood() const { return Type == EAHPickupType::BloodBag || Type == EAHPickupType::Tin || Type == EAHPickupType::Organ; }
    void BuildLook();

    UPROPERTY(VisibleAnywhere)
    USceneComponent* Root;

    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* Body;

    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* Detail;

    /** The gun's in three pieces. */
    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* Third;

    UPROPERTY(VisibleAnywhere)
    USpotLightComponent* Beam;

    UPROPERTY()
    UStaticMesh* CubeMesh = nullptr;

    UPROPERTY()
    UStaticMesh* CylinderMesh = nullptr;

    UPROPERTY()
    UStaticMesh* SphereMesh = nullptr;
};
