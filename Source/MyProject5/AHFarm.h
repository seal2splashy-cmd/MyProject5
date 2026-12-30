// AHFarm.h
// The third floor: the farm (Docs/FARM.md). Four halls of people, a part at a time, under grow lamps.
//
//   AAHFarm      the lamps, hall by hall, and what's still lit. The lift gets what the lamps leave, which is nothing until all four are off
//   AAHBreaker   one hall's lamps. Each is in a room behind some other hall
//   AAHCrops     what's growing in one hall. Lit it's awake, and your torch is a light too:
//                  hands take hold of you, hearts go faster and louder the nearer you are, ears pass on whatever they hear
//   AAHMeatLine  the carcasses, still going round. Stand among them and nothing can smell you
//   AAHJet       F: a few seconds of liquid nitrogen, or of gas flame. Frozen things break
// Who lives here: AHFarmers.h. Built by Tools/build_farm_ue59.py from Tools/farm_layout.py.

#pragma once

#include "CoreMinimal.h"
#include "AHBadLights.h"
#include "AHInteractable.h"
#include "AHFarm.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class MYPROJECT5_API AAHFarm : public AActor
{
    GENERATED_BODY()

public:
    AAHFarm();
    virtual void Tick(float DeltaTime) override;

    static AAHFarm* Get(const UObject* Context);
    /** A grow lamp is on over this spot. */
    static bool IsUnderLamps(const UObject* Context, const FVector& Where);
    /** 0..1: how well the meat (or the rot) round here covers what you smell of. */
    static float Smother(const UObject* Context, const FVector& Where);

    int32 HallAt(const FVector& Where) const;
    UFUNCTION(BlueprintPure, Category = "Farm")
    bool IsOn(int32 Hall) const { return Halls.IsValidIndex(Hall) && Halls[Hall].bOn; }
    UFUNCTION(BlueprintPure, Category = "Farm")
    int32 CountOn() const;
    /** Off, or back on. */
    UFUNCTION(BlueprintCallable, Category = "Farm")
    void Throw(int32 Hall);
    /** For coming back to (AHMemory.h). */
    void Keep(TMap<FName, int32>& Out) const;
    void Back(const TMap<FName, int32>& In);

    /** The halls' corners (world, cm): A, B, C, D. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farm")
    TArray<FVector> HallMin;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farm")
    TArray<FVector> HallMax;
    /** The tree's own lamp: nobody's found the switch for that one. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farm")
    FVector Tree = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farm")
    float TreeLight = 780.f;

protected:
    virtual void BeginPlay() override;

private:
    struct FLamp { FAHLightSet Set; FVector Where = FVector::ZeroVector; float Late = 0.f, Level = 1.f; };
    struct FHall { TArray<FLamp> Lamps; bool bOn = true, bMoving = false; float Since = 0.f, NextClunk = 0.f; };
    TArray<FHall> Halls;
    TArray<FVector> Meat;                      // what doesn't move
    TArray<TWeakObjectPtr<AActor>> Fans;
    float Clock = 0.f;
    void Tannoy(const FString& Sound, const FString& Line, float Seconds) const;
};

UCLASS()
class MYPROJECT5_API AAHBreaker : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHBreaker();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

    /** 0..3 = halls A..D */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Farm")
    int32 Hall = 0;

private:
    UPROPERTY(VisibleAnywhere, Category = "Farm")
    TObjectPtr<UStaticMeshComponent> Box;
    UPROPERTY(VisibleAnywhere, Category = "Farm")
    TObjectPtr<UStaticMeshComponent> Lever;
    UPROPERTY(VisibleAnywhere, Category = "Farm")
    TObjectPtr<UPointLightComponent> Lamp;
    float Angle = 0.f;
};

UENUM(BlueprintType)
enum class EAHCropKind : uint8
{
    Hands,
    Hearts,
    Ears
};

UCLASS()
class MYPROJECT5_API AAHCrops : public AActor
{
    GENERATED_BODY()

public:
    AAHCrops();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;

    /** Something was heard there: how far it really carries, with these listening. */
    static float Overheard(const UWorld* World, const FVector& Where, float Range);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crops")
    EAHCropKind Kind = EAHCropKind::Hands;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crops")
    int32 Hall = 0;
    /** The top of the soil in the middle of each rack (world, cm). They're 2 m long, along X. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crops")
    TArray<FVector> Racks;
    /** How well each is doing, 0..1. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crops")
    TArray<float> Vigour;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crops")
    TArray<TObjectPtr<UStaticMesh>> Good;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crops")
    TArray<TObjectPtr<UStaticMesh>> Poor;
    /** Along the rack, across it. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crops")
    FIntPoint PerRack = FIntPoint(5, 2);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crops")
    FVector2D Sizes = FVector2D(0.85f, 1.15f);
    /** Turn any way at all, or only front to back. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crops")
    float Turned = 180.f;

protected:
    virtual void BeginPlay() override;

private:
    struct FRack { float Wake = 0.f, Shown = -1.f; TArray<TPair<int32, int32>> Plants; };        // which component, which of it
    void Plant();
    void Grab(class AMyFPSPawn* You, int32 Rack, float DeltaTime);
    TArray<FRack> Each;
    UPROPERTY(VisibleAnywhere, Category = "Crops")
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> Beds;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> Looks;
    float NextScratch = 0.f, NextRustle = 0.f, NextBeat = 0.f, HeardUntil = 0.f;
    FVector Heard = FVector::ZeroVector, Toward = FVector::ZeroVector;
    bool bTold = false;
    friend class AAHFarm;
};

UCLASS()
class MYPROJECT5_API AAHMeatLine : public AActor
{
    GENERATED_BODY()

public:
    AAHMeatLine();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaTime) override;

    /** The nearest one to there (its middle), or false. */
    bool Nearest(const FVector& Where, float Within, FVector& Out, int32& Which) const;
    /** Somebody's had it. */
    void Take(int32 Which);

    /** Corners of the loop (world, cm), at the height of the rail. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Meat")
    FVector Low = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Meat")
    FVector High = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Meat")
    float Apart = 220.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Meat")
    float Speed = 34.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Meat")
    TObjectPtr<UStaticMesh> CarrierMesh;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Meat")
    TObjectPtr<UStaticMesh> MeatMesh;

private:
    void At(float S, FVector& Where, float& Yaw) const;
    float Length() const;
    void Place(float DeltaTime);
    void Hang();
    struct FHung { FVector2D Swing = FVector2D::ZeroVector, Vel = FVector2D::ZeroVector; float Yaw = 0.f; bool bGone = false; FVector Now = FVector::ZeroVector; };
    TArray<FHung> Hung;
    UPROPERTY(VisibleAnywhere, Category = "Meat")
    TObjectPtr<UInstancedStaticMeshComponent> Carriers;
    UPROPERTY(VisibleAnywhere, Category = "Meat")
    TObjectPtr<UInstancedStaticMeshComponent> Bodies;
    float Along = 0.f, NextClank = 0.f, NextShove = 0.f;
};

UENUM(BlueprintType)
enum class EAHJetKind : uint8
{
    Cold,
    Fire
};

UCLASS()
class MYPROJECT5_API AAHJet : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHJet();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

    bool IsFire() const { return Kind == EAHJetKind::Fire; }
    bool IsRunning() const { return Left > 0.f; }
    /** In the way of it. */
    bool Reaches(const FVector& Where) const;

protected:
    virtual void BeginPlay() override;

public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jet")
    EAHJetKind Kind = EAHJetKind::Cold;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jet")
    float RunSeconds = 7.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jet")
    float RestSeconds = 9.f;

private:
    FVector Nozzle() const;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> Mist;
    FVector Facing() const { return -GetActorRightVector(); }
    UPROPERTY(VisibleAnywhere, Category = "Jet")
    TObjectPtr<UStaticMeshComponent> Pipe;
    UPROPERTY(VisibleAnywhere, Category = "Jet")
    TArray<TObjectPtr<UStaticMeshComponent>> Flames;
    UPROPERTY(VisibleAnywhere, Category = "Jet")
    TObjectPtr<UPointLightComponent> Glow;
    float Left = 0.f, Rest = 0.f, NextPuff = 0.f, NextHurt = 0.f, NextSound = 0.f, NextNoise = 0.f, Level = 0.f;
};
