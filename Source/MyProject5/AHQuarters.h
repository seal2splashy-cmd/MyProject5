// AHQuarters.h
// The second floor's rules (Docs/FLOORS.md). Four minutes of light, then ninety seconds without: the painted sky goes out from the west end to
// the east, and everybody who lives here gets up. When it comes back they stop where they are. The lift up wants a card with three holes in it.
//
//   AAHRoutine     the timetable. Actors tagged Day go out, those tagged Night come on, in order of where they are along the street. Holds the card.
//   AAHCard        the card, on the desk in arrivals
//   AAHPunchClock  puts a hole in it: bath (once the baths are dry), dinner (once you've eaten), bed (only in the dark)
//   AAHDinner      what you're given
//   AAHBaths       water you can wade in and drown in, and AAHValve, which lets it out. It takes a while and it isn't quiet
//   AAHOnlooker    somebody in one of the windows over the shops
// Meshes and the level: Tools/quarters_props.py, quarters_layout.py, build_quarters_ue59.py.

#pragma once

#include "CoreMinimal.h"
#include "AHBadLights.h"
#include "AHInteractable.h"
#include "AHQuarters.generated.h"

class AEnemy;
class UAudioComponent;
class UBoxComponent;
class UPostProcessComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EAHPunch : uint8
{
    Bath,
    Dinner,
    Bed
};

UCLASS()
class MYPROJECT5_API AAHRoutine : public AActor
{
    GENERATED_BODY()

public:
    AAHRoutine();
    virtual void Tick(float DeltaTime) override;

    /** The one in this level, or nothing (other floors keep other hours). */
    static AAHRoutine* Get(const UObject* World);

    UFUNCTION(BlueprintPure, Category = "Routine")
    bool IsNight() const { return bNight; }
    /** Seconds until it changes. */
    UFUNCTION(BlueprintPure, Category = "Routine")
    float GetTimeLeft() const { return Left; }
    /** Now. For good, if bStay. */
    UFUNCTION(BlueprintCallable, Category = "Routine")
    void LightsOut(bool bStay = false);
    UFUNCTION(BlueprintCallable, Category = "Routine")
    void LightsOn();

    // ---- the card
    bool HasCard() const { return bCard; }
    void TakeCard();
    bool IsPunched(EAHPunch Which) const { return bPunched[static_cast<int32>(Which)]; }
    void Punch(EAHPunch Which);
    bool IsCardFull() const { return bCard && bPunched[0] && bPunched[1] && bPunched[2]; }
    /** "bath, bed" */
    FString StillToDo() const;
    /** For coming back to (AHMemory.h). */
    void Keep(TMap<FName, int32>& Out) const;
    void Back(const TMap<FName, int32>& In);
    bool HasEaten() const { return bAte; }
    void Ate() { bAte = true; }

    /** Over the speakers. */
    void Announce(const FString& Line, float Seconds = 5.f);

protected:
    virtual void BeginPlay() override;

    UPROPERTY(EditAnywhere, Category = "Routine", meta = (ClampMin = 10))
    float DaySeconds = 240.f;
    /** The first one's longer: you've only just got here. */
    UPROPERTY(EditAnywhere, Category = "Routine")
    float FirstDaySeconds = 300.f;
    UPROPERTY(EditAnywhere, Category = "Routine", meta = (ClampMin = 5))
    float NightSeconds = 90.f;
    UPROPERTY(EditAnywhere, Category = "Routine")
    float WarnSeconds = 30.f;
    /** How long the dark takes to get from one end to the other. */
    UPROPERTY(EditAnywhere, Category = "Routine")
    float SweepSeconds = 7.f;
    /** People further off than this don't move, or think, or get drawn (cm). */
    UPROPERTY(EditAnywhere, Category = "Routine")
    float NobodyBeyond = 5200.f;

private:
    struct FLamp { FAHLightSet Set; FVector Where = FVector::ZeroVector; float Along = 0.f; float Level = 1.f; float Seed = 0.f; bool bDay = true; bool bLoud = false; };
    TArray<FLamp> Lamps;
    TArray<TWeakObjectPtr<AEnemy>> People;
    TArray<FVector> Speakers;

    void Change(bool bToNight);
    void UpdatePeople();

    float Left = 0.f, SinceChange = 1000.f, NextLook = 0.f, NextGroan = 0.f;
    bool bNight = false, bForGood = false, bWarned = false, bKnocked = false, bSettled = true;
    bool bCard = false, bAte = false;
    bool bPunched[3] = { false, false, false };
};

UCLASS()
class MYPROJECT5_API AAHCard : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHCard();
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

private:
    UPROPERTY(VisibleAnywhere, Category = "Card")
    TObjectPtr<UStaticMeshComponent> Paper;
    /** What you have to be looking at: the card itself is a millimetre thick. */
    UPROPERTY(VisibleAnywhere, Category = "Card")
    TObjectPtr<UBoxComponent> Reach;
};

UCLASS()
class MYPROJECT5_API AAHPunchClock : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHPunchClock();
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Card")
    EAHPunch Which = EAHPunch::Dinner;

private:
    /** Why it won't, or nothing. */
    FString Refusal() const;

    UPROPERTY(VisibleAnywhere, Category = "Card")
    TObjectPtr<UStaticMeshComponent> Machine;
};

UCLASS()
class MYPROJECT5_API AAHDinner : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHDinner();
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

private:
    UPROPERTY(VisibleAnywhere, Category = "Card")
    TObjectPtr<UStaticMeshComponent> Plate;
};

/** Origin: the middle of the surface, full. */
UCLASS()
class MYPROJECT5_API AAHBaths : public AActor
{
    GENERATED_BODY()

public:
    AAHBaths();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;

    static AAHBaths* Get(const UObject* World);
    UFUNCTION(BlueprintCallable, Category = "Baths")
    void Drain();
    UFUNCTION(BlueprintPure, Category = "Baths")
    bool IsDry() const { return Down >= 1.f; }
    /** The surface, world z. */
    UFUNCTION(BlueprintPure, Category = "Baths")
    float GetSurface() const { return GetActorLocation().Z - Down * Deep; }
    /** In the water's rectangle, whatever the height. */
    bool IsOver(const FVector& Where) const;

    /** Half the size of it (cm). */
    UPROPERTY(EditAnywhere, Category = "Baths")
    FVector2D HalfSize = FVector2D(900.f, 600.f);
    UPROPERTY(EditAnywhere, Category = "Baths")
    float Deep = 240.f;
    UPROPERTY(EditAnywhere, Category = "Baths")
    float DrainSeconds = 44.f;
    /** How long you can hold it. */
    UPROPERTY(EditAnywhere, Category = "Baths")
    float BreathSeconds = 22.f;
    UPROPERTY(EditAnywhere, Category = "Baths")
    float NoiseRange = 3200.f;

private:
    UPROPERTY(VisibleAnywhere, Category = "Baths")
    TObjectPtr<UStaticMeshComponent> Water;
    UPROPERTY(VisibleAnywhere, Category = "Baths")
    TObjectPtr<UPostProcessComponent> Under;
    UPROPERTY(Transient)
    TObjectPtr<UAudioComponent> Roar;

    float Down = 0.f, Breath = 1.f, NextNoise = 0.f, Sway = 0.f;
    bool bDraining = false, bWasUnder = false;
};

/** The wheel. Its origin is the wheel's middle, it turns about local Y, and you stand on +Y... or anywhere you can reach it. */
UCLASS()
class MYPROJECT5_API AAHValve : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHValve();
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

private:
    UPROPERTY(VisibleAnywhere, Category = "Baths")
    TObjectPtr<UStaticMeshComponent> Wheel;
    float Turned = 0.f, Wanted = 0.f;
};

/** Nobody lives over the shops: the windows are a picture with a light behind it. But some of the time there's somebody in one of them. It's never in the one you
    saw it in last, it's there at lights out as well (when it's the only one lit), and if you look for too long the light goes out.
    Which windows: Tools/quarters_layout.py. `ah.Onlooker` puts it in the nearest one you aren't looking at. */
UCLASS()
class MYPROJECT5_API AAHOnlooker : public AActor
{
    GENERATED_BODY()

public:
    AAHOnlooker();
    virtual void Tick(float DeltaTime) override;

    /** Every lit window: its middle, turned so that local -Y is out into the street. */
    UPROPERTY(EditAnywhere, Category = "Onlooker")
    TArray<FTransform> Windows;

    /** Which one it's in, or -1. */
    UFUNCTION(BlueprintPure, Category = "Onlooker")
    int32 GetWhich() const { return bOut ? INDEX_NONE : Which; }
    UFUNCTION(BlueprintCallable, Category = "Onlooker")
    void Hurry() { if (Which == INDEX_NONE || bOut) Gone(0.f); }

private:
    /** How straight you're looking at it (1 = dead on), or -1 if something's in the way. Far: in cm. */
    double Seen(int32 One, double& Far) const;
    void Gone(float Until);

    UPROPERTY(VisibleAnywhere, Category = "Onlooker")
    TObjectPtr<UStaticMeshComponent> Somebody;
    UPROPERTY(VisibleAnywhere, Category = "Onlooker")
    TObjectPtr<UStaticMeshComponent> LightOut;
    int32 Which = INDEX_NONE, Last = INDEX_NONE;
    float Since = 0.f, Next = 25.f, Looked = 0.f, Patience = 2.f;
    bool bOut = false;
};
