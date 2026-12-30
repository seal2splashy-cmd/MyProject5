// AHWalkTest.h
// For finding what you can't get past: ah.WalkTest walks the real player pawn, with its real movement, through every door both
// ways, along the routes to everywhere that matters, and into one of every kind of thing on the floor. It writes down what
// stopped it ([walk] in the log). Takes everybody who lives there away first. Not part of the game.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AHWalkTest.generated.h"

class AMyFPSPawn;
class AAHDoor;

UCLASS(NotPlaceable)
class MYPROJECT5_API AAHWalkTest : public AActor
{
    GENERATED_BODY()

public:
    AAHWalkTest();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaTime) override;

private:
    struct FTry
    {
        FString What;
        FVector From = FVector::ZeroVector, To = FVector::ZeroVector;       // on the floor
        TWeakObjectPtr<AActor> Thing;
        int32 Kind = 0;                                                     // 0 a door, 1 a route, 2 a thing in the way
    };
    void Begin();
    void Collect();
    bool OnFloor(const FVector& Near, FVector& Out, float Reach = 60.f) const;
    void Start();
    void Finish(const TCHAR* How, bool bBad);
    void Walk(const FVector& Towards);
    FString Blocker(const FVector& Towards) const;

    TArray<FTry> Tries;
    TArray<FVector> Route;
    int32 Now = -1, Leg = 0, Bad = 0, Done = 0;
    float Age = 0.f, Stuck = 0.f, Highest = 0.f, StartZ = 0.f;
    FVector Last = FVector::ZeroVector;
    /** The last place it got to by a route: somewhere that's joined to everywhere else. */
    FVector Home = FVector::ZeroVector;
    bool bClimbed = false, bBegun = false;
    float Waited = 0.f;
    UPROPERTY()
    AMyFPSPawn* You = nullptr;
};
