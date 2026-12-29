// AHFarmers.h
// Who lives on the farm (Docs/FARM.md). The farm itself is AHFarm.h.
//
//   AAHStarved   can't see; can smell, and you smell of dinner. Grow light burns it, so it keeps out of halls that are lit. It eats whatever it finds,
//                and every meal makes it bigger. Stand among the meat and it can't tell you from the rest
//   AAHBloom     slow, and it closes up as fast as you open it, for as long as there's a lamp over it. Put the light out, or freeze it and hit it once
//   AAHRedcap    small, quick, and it'll die if its cap dries out. It wets it with you, or with what's on the line. Fire dries it
//   AAHSheep     the flock. Harmless. They breathe. If one of them panics they all do, straight over you
//   AAHOrchard   the tree in the middle. Asleep under its own lamp, unless you tread on its feet or touch its fruit. The hearts are the soft part
// Bodies: Tools/farm_people/ (not in the repo; without them these are husks, and the last two aren't there).

#pragma once

#include "CoreMinimal.h"
#include "AHChoir.h"
#include "AHTenants.h"
#include "AHFarmers.generated.h"

class UPoseableMeshComponent;
class USphereComponent;
class UStaticMeshComponent;

UCLASS()
class MYPROJECT5_API AAHStarved : public AAHTenant
{
    GENERATED_BODY()

public:
    AAHStarved();
    virtual void Tick(float DeltaTime) override;
    int32 GetMeals() const { return Meals; }
    /** A hall's gone dark: it's worth a look. */
    void Invite(const FVector& Where);
    /** For testing: it's just eaten. */
    void Grow();

protected:
    virtual void BeginPlay() override;
    virtual void PerformAttack() override;
    virtual void StandOver(float DeltaTime, AMyFPSPawn& Dead) override;
    virtual void HandleState_Patrol(float DeltaTime) override;
    virtual void HandleState_Chase(float DeltaTime) override;
    virtual void HandleState_Search(float DeltaTime) override;
    virtual void OnTell(const FAHSwing& Swing) override;
    virtual void OnStrike(const FAHSwing& Swing) override;
    virtual void OnMiss(const FAHSwing& Swing) override;
    virtual void OnHold(AMyFPSPawn* Player, float DeltaTime) override;

    /** How far off it can smell you when you're well and there's nothing else in the air (cm). */
    UPROPERTY(EditAnywhere, Category = "Starved")
    float SmellRange = 1500.f;
    UPROPERTY(EditAnywhere, Category = "Starved")
    float EatSeconds = 5.5f;

private:
    /** 0..2: how strong you are from here. */
    float Smell() const;
    bool FindFood();

    TWeakObjectPtr<AEnemy> Food;
    TWeakObjectPtr<class AAHMeatLine> Line;
    int32 Hook = INDEX_NONE, Meals = 0;
    float Hungry = 0.f, Eating = 0.f, NextSniff = 0.f, NextBurn = 0.f, AtEdge = 0.f, FleeUntil = 0.f, NextBite = 0.f, Usual = 300.f, LastWell = 1.f, Bleeding = 0.f, Bitten = 0.f;
    FVector Dark = FVector::ZeroVector;
};

UCLASS()
class MYPROJECT5_API AAHBloom : public AAHTenant
{
    GENERATED_BODY()

public:
    AAHBloom();
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    virtual EAHMeat GetMeat() const override { return EAHMeat::Bloom; }

protected:
    virtual void PerformAttack() override;
    virtual void OnTell(const FAHSwing& Swing) override;
    /** Health a second under a lamp. */
    UPROPERTY(EditAnywhere, Category = "Bloom")
    float Grows = 34.f;

private:
    float NextRustle = 0.f, Hit = -100.f;
    bool bTold = false, bLit = true;
};

UCLASS()
class MYPROJECT5_API AAHRedcap : public AAHTenant
{
    GENERATED_BODY()

public:
    AAHRedcap();
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    UFUNCTION(BlueprintPure, Category = "Redcap")
    float GetWet() const { return Wet; }

protected:
    virtual void BeginPlay() override;
    virtual void PerformAttack() override;
    virtual const FAHSwing* PickSwing(float Dist) override;
    virtual void OnTell(const FAHSwing& Swing) override;
    UPROPERTY(EditAnywhere, Category = "Redcap")
    float DrySeconds = 55.f;

private:
    float Wet = 1.f, NextDrip = 0.f, NextLaugh = 0.f, Dying = 0.f;
    TWeakObjectPtr<class AAHMeatLine> Line;
    bool bTold = false;
    /** The mesh is Tools/farm_props.py's. It's in his fist, and the fist's in the model. */
    void GiveCleaver();
    /** Whichever way it's going, the edge goes first: it turns in his fist. */
    void LeadEdge(float Dt);
    UPROPERTY(Transient)
    TObjectPtr<class UStaticMeshComponent> Cleaver;
    FQuat AsHeld = FQuat::Identity;
    FVector WasTip = FVector::ZeroVector;
    float Rolled = 0.f;
};

/** One of the flock. Every bone's placed each frame (FAHChoirBody). */
UCLASS()
class MYPROJECT5_API AAHSheep : public AEnemy
{
    GENERATED_BODY()

public:
    AAHSheep();
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker) override;
    virtual bool CanEatFrom() const override { return false; }

    /** Run, from there, and tell the others. */
    void Panic(const FVector& From, bool bPassOn);
    bool IsPanicking() const { return Running > 0.f; }

protected:
    virtual void BeginPlay() override;

private:
    void Animate(float Dt);
    void Walk(float Dt, const FTransform& T, const FVector& Vel);
    void PlaceLegs(const FTransform& T);
    float FloorAt(const FVector& At) const;
    void Bleat(float Loud, float Pitch);

    UPROPERTY(VisibleAnywhere, Category = "Flock")
    TObjectPtr<UPoseableMeshComponent> Wool;
    FAHChoirBody Body;
    TArray<FAHChoirLeg> Legs;
    int32 Front = 0, Back = 0, Neck = 0, Head = 0;
    float Clock = 0.f, Seed = 0.f, Running = 0.f, Health = 45.f, NextGo = 0.f, NextBleat = 0.f, FacingYaw = 0.f, FloorZ = 0.f, Graze = 0.f, Turn = 0.f, Fall = 0.f, NextTrample = 0.f, Flinch = 0.f, Side = 1.f;
    FVector From = FVector::ZeroVector, Going = FVector::ZeroVector, Home = FVector::ZeroVector, Lag = FVector::ZeroVector;
    bool bReady = false, bDown = false;
};

UENUM(BlueprintType)
enum class EAHTreeMood : uint8
{
    Asleep,
    Stirring,
    Awake,
    Rearing,        // a side of it, or both, going up
    Striking,
    Finished
};

UCLASS()
class MYPROJECT5_API AAHOrchard : public AEnemy
{
    GENERATED_BODY()

public:
    AAHOrchard();
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker) override {}
    virtual void Chill(float Amount) override {}
    virtual bool CanEatFrom() const override { return false; }

    UFUNCTION(BlueprintCallable, Category = "Orchard")
    void Stir();
    UFUNCTION(BlueprintPure, Category = "Orchard")
    EAHTreeMood GetMood() const { return Mood; }
    UFUNCTION(BlueprintPure, Category = "Orchard")
    int32 GetHeartsLeft() const { return Hearts; }

protected:
    virtual void BeginPlay() override;

    UPROPERTY(EditAnywhere, Category = "Orchard")
    float Big = 1.5f;
    UPROPERTY(EditAnywhere, Category = "Orchard")
    float TreeHealth = 560.f;
    /** This close to the middle is on its feet (cm). */
    UPROPERTY(EditAnywhere, Category = "Orchard")
    float FeetRange = 430.f;
    UPROPERTY(EditAnywhere, Category = "Orchard")
    float BoughRange = 640.f;
    UPROPERTY(EditAnywhere, Category = "Orchard")
    float RootRange = 1150.f;

private:
    void SetMood(EAHTreeMood New, float For);
    void Think(float Dt);
    void Animate(float Dt);
    void Root(const FVector& Where);
    void TickRoots(float Dt);

    UPROPERTY(VisibleAnywhere, Category = "Orchard")
    TObjectPtr<UPoseableMeshComponent> Tree;
    UPROPERTY(VisibleAnywhere, Category = "Orchard")
    TArray<TObjectPtr<USphereComponent>> Hits;             // twenty hearts, the face, the trunk three times
    UPROPERTY(VisibleAnywhere, Category = "Orchard")
    TArray<TObjectPtr<UStaticMeshComponent>> Roots;
    struct FRoot { float Age = -1.f; FVector At = FVector::ZeroVector; float Yaw = 0.f; bool bHit = false; };
    FRoot Ups[5];
    FAHChoirBody Body;
    int32 Bough[10][3] = {}, Trunk = 0, Face = 0;
    EAHTreeMood Mood = EAHTreeMood::Asleep;
    float Clock = 0.f, MoodSince = 0.f, MoodFor = 0.f, Health = 0.f, Trodden = 0.f, NextRoot = 0.f, NextGroan = 0.f, Flinch = 0.f, Reach[2] = {}, Lift[2] = {}, FaceYaw = 0.f, Seed = 0.f;
    int32 Hearts = 20, NextUp = 0;
    int32 HeartBone[20] = {};
    float HeartLeft[20] = {};
    bool bStruck = false, bReady = false, bUse[2] = { false, false };
    /** Where the boughs are coming down. */
    FVector StrikeAt = FVector::ZeroVector;
};
