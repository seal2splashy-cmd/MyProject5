// AHTable.h
// The Table (Docs/QUARTERS.md): eight people who sat down to a birthday dinner and never got up. In the canteen, where one of the tables should be.
//
// It stands there like a table until you eat what's on the next one, or stand about, or it's dark. Then it gets up on its hands and comes over the
// others at you. From across the room it runs, in a straight line, and doesn't stop for walls: when it's hit one is when to hurt it.
// The heads are the soft part. Halfway through it comes apart down the middle, and that isn't better: now there are two, and each has five arms.
// No animations: every bone's placed each frame, like the Choir's (FAHChoirBody). Rig: Tools/quarters_people/tablerig.py

#pragma once

#include "CoreMinimal.h"
#include "AEnemy.h"
#include "AHChoir.h"
#include "AHTable.generated.h"

UENUM(BlueprintType)
enum class EAHTableMood : uint8
{
    Table,          // just a table
    Rising,
    Coming,
    Bracing,        // about to run
    Running,
    Reeling,        // that was a wall
    Parting,        // whole -> two
    Finished
};

UCLASS()
class MYPROJECT5_API AAHTable : public AEnemy
{
    GENERATED_BODY()

public:
    AAHTable();
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker) override {}

    UFUNCTION(BlueprintPure, Category = "Table")
    EAHTableMood GetMood() const { return Mood; }
    UFUNCTION(BlueprintPure, Category = "Table")
    bool IsFinished() const { return Mood == EAHTableMood::Finished; }
    UFUNCTION(BlueprintCallable, Category = "Table")
    void GetUp();
    UFUNCTION(BlueprintCallable, Category = "Table")
    void Part();

    /** 0: all of it. 1, -1: only its left, or its right. */
    int32 Half = 0;
    /** The room it's in (world, cm): it doesn't fit through the doors. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Table")
    FVector RoomMiddle = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Table")
    FVector2D RoomHalf = FVector2D(1040.f, 740.f);

protected:
    virtual void BeginPlay() override;

    UPROPERTY(EditAnywhere, Category = "Table")
    float WholeHealth = 620.f;
    UPROPERTY(EditAnywhere, Category = "Table")
    float HalfHealth = 230.f;
    UPROPERTY(EditAnywhere, Category = "Table")
    float WalkSpeed = 235.f;
    UPROPERTY(EditAnywhere, Category = "Table")
    float RunSpeed = 720.f;
    UPROPERTY(EditAnywhere, Category = "Table")
    float SlapDamage = 19.f;
    UPROPERTY(EditAnywhere, Category = "Table")
    float RunDamage = 34.f;

private:
    void Think(float Dt);
    void SetMood(EAHTableMood New, float For);
    void Go(const FVector& Way, float Speed, float Dt);
    void FaceTo(const FVector& Where, float Dt, float Rate);
    bool InRoom(const FVector& Where, float Spare) const;
    float FloorAt(const FVector& At) const;
    void Animate(float Dt);
    void Walk(float Dt, const FTransform& T, const FVector& Vel);
    void PlaceArms(const FTransform& T);
    void Voices(float Dt);
    float MoodTime() const { return Clock - MoodSince; }

    UPROPERTY(VisibleAnywhere, Category = "Table")
    TArray<TObjectPtr<UPoseableMeshComponent>> Meshes;         // its left, its right
    UPROPERTY(VisibleAnywhere, Category = "Table")
    TArray<TObjectPtr<USphereComponent>> Hits;                 // 8 heads, 2 halves, 10 forearms
    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> Looks;

    FAHChoirBody Bodies[2];
    TArray<FAHChoirLeg> Arms;
    int32 Neck[8] = {}, Head[8] = {}, Side[2] = {}, Loop[2] = {};

    EAHTableMood Mood = EAHTableMood::Table;
    float Clock = 0.f, MoodSince = 0.f, MoodFor = 0.f, Health = 0.f, FloorZ = 0.f, FacingYaw = 0.f, Up01 = 0.f, Flinch = 0.f, Near = 0.f;
    float NextRun = 0.f, NextSlap = 0.f, NextVoice = 0.f, NextMark = 0.f, TornNow = 0.f, HeadHurt[8] = {}, Seed = 0.f, Still = 0.f;
    int32 Slapping = INDEX_NONE;
    bool bRanInto = false, bReady = false, bSlapped = false;
    FVector RunWay = FVector::ForwardVector, Lag = FVector::ZeroVector, SlapAt = FVector::ZeroVector, Knock = FVector::ZeroVector;
};
