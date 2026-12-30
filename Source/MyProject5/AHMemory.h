// AHMemory.h
// What you keep. Going up: what's on you. Dying: how far you'd got, so it isn't the whole floor again (Docs/FLOORS.md, "Dying, and going up").
//
// A floor says when it's worth remembering (Mark): a hole in the card, a hall gone dark, somebody shut in, power to the lock, a fuse. What's kept: where you stood, what
// was on you, what the floor had got to in its own words (Keep and Back in AHQuarters, AHFarm, AHArchive, AHLockdown, AHLift), who was still alive, what was still lying
// about, and which doors weren't locked any more. It lives on the GameInstance: a new Play-In-Editor session starts from nothing, with whatever that floor starts you with.
// Tests: ah.Mark, ah.Kit.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Templates/SubclassOf.h"
#include "AHMemory.generated.h"

class AActor;
class AMeleeWeapon;
class AMyFPSPawn;

/** How far a floor's got, in its own words. */
using FAHSoFar = TMap<FName, int32>;

/** What's on you (AMyFPSPawn::Pack, Unpack). */
/** One of his guns, and what's in it. */
struct FAHGunHad
{
    int32 Which = 0, InGun = 0, Loose = 0;
    bool bRound = true;
    TArray<int32> Mags;
};

struct FAHKit
{
    TArray<FAHGunHad> Guns;        // the others, if he's got any
    int32 InHand = 0;
    bool bGun = true, bTorch = true, bRound = true;
    int32 InGun = 0, Fuses = 0;
    TArray<int32> Mags;
    TArray<TSubclassOf<AMeleeWeapon>> Weapons;
    float Health = 100.f, Food = 80.f, Battery = 1.f;
};

UCLASS()
class MYPROJECT5_API UAHMemory : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    static UAHMemory* Get(const UObject* Context);
    /** That was worth remembering. (On the next frame, when whatever it was is over.) */
    static void Mark(const UObject* Context);

    /** There's somewhere to wake up on this floor, other than where it starts. */
    bool HasMark(const UObject* Context) const;
    /** Every so often, while you're walking about: where you've been is somewhere to wake up, if there's somebody stood where you were. */
    void Passing(const AMyFPSPawn* You);
    /** You've just got here: as you were, or with what you came up with. */
    void Wake(AMyFPSPawn* You);
    /** Up to the next one. */
    void Leave(const AMyFPSPawn* You);
    void Forget();
    /** Seconds since the last Mark in this world, or a lot of them. The HUD shows one heartbeat. */
    float GetMarkAge(const UWorld* World) const;

private:
    struct FPlace
    {
        FVector Feet = FVector::ZeroVector;
        float Yaw = 0.f;
    };
    void Take(UWorld* World);
    void Restore(AMyFPSPawn* You);
    /** Nobody would be on top of you, or looking at you, if you stood there. */
    bool IsClear(const AMyFPSPawn* You, const FPlace& At) const;

    FString Level;                  // where the mark is
    TArray<FPlace> Been, Trail;     // where you've been since you got here; and up to the mark, which is the last of them
    FAHKit Had, Brought;            // at the mark; and up the last lift
    FAHSoFar SoFar;
    TSet<FName> There, Unlocked;
    TWeakObjectPtr<const UWorld> MarkedIn;
    double MarkedAt = -1000.;
    bool bMark = false, bBrought = false, bTaking = false;
};
