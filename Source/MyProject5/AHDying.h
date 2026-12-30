// AHDying.h
// The end of you, from inside (Docs/ATTACKS.md, "The end of you").
//
// The knees go first, then the rest of you goes over sideways: your head is the last thing to get there, and the quickest. You finish on your side with your cheek on the
// floor, facing whatever did it if there's room to fall that way, or sat against the wall if there's no room at all. What was in your hand isn't any more (AAHDropped).
// Then the eyes: a blink as you land, a slow one, from whoever it is to your own hand, and shut. Unless whoever it is comes over for a look (AEnemy::StandOver): then
// the last thing you see is them, down on their haunches, and a hand. Your heart goes on for four beats, further and further apart, and does one more after it's dark.
//
// None of it is an animation. It's a weight on two hinges: the knees giving way, and a pole the length of you from the knees up, going over. The hands are
// UOperatorArmsComponent::HandsToFloor, the lids are the HUD's, and coming back is AHMemory.h.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "AHDying.generated.h"

class UBoxComponent;
class UCameraComponent;

/** What was in your hand, on its way to the floor. */
UCLASS(NotBlueprintable)
class MYPROJECT5_API AAHDropped : public AActor
{
    GENERATED_BODY()

public:
    AAHDropped();
    /** Everything there is to see of that, let go of. From: where your eyes are, so it doesn't start out inside a wall. */
    static AAHDropped* Let(AActor* Held, const FVector& From, const FVector& Speed, const FVector& SpinDegrees, float Kilos);

private:
    UFUNCTION()
    void OnLand(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* Theirs, FVector Impulse, const FHitResult& Hit);

    UPROPERTY(VisibleAnywhere, Category = "Dropped")
    TObjectPtr<UBoxComponent> Box;
    float Weight = 1.f;
    double LastHeard = -1.;
};

UCLASS(ClassGroup = (Operator))
class MYPROJECT5_API UAHDyingComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UAHDyingComponent();

    /** That was the last of you. By: whose doing it is, if it's anybody's. Rising: how fast you're going up already (cm/s). */
    void Begin(AActor* By, float Rising);
    /** Where your eyes are this frame. The pawn calls it instead of everything else it does. True: that's all, get on with it. */
    bool Drive(float DeltaTime);
    bool IsGoing() const { return Stage != EStage::No; }
    /** You've seen it. A click's enough. */
    bool CanSkip() const { return Age > 1.7f; }
    /** 1 wide open, 0 shut. */
    float GetEyes() const;
    /** Seconds since they shut for good; less than nothing till then. */
    float GetSinceShut() const { return Stage == EStage::Down ? Since - ShutAfter : -1.f; }
    /** You're down: where your eyes are, and which way your face is (flat). False: not yet. */
    bool GetLying(FVector& OutEye, FVector& OutAhead) const;
    /** How much of what your body does by itself is still going (1, and then 0). */
    float GetStill() const { return Stage == EStage::Down ? FMath::Clamp(1.f - Since / 0.9f, 0.f, 1.f) : 1.f; }
    /** Something's got hold of you: your head goes with it (degrees a second). */
    void Tug(float Hard) { RockSpeed += Hard; BounceSpeed += 0.12f * FMath::Abs(Hard); }
    /** For whoever draws your hands. Side: which one you're lying on (1 right, -1 left). Over: how far there you are (0..1). High: your eyes off the floor (cm). Since: how long you've been down. */
    bool GetFall(float& OutSide, float& OutOver, float& OutHigh, float& OutSince) const;

    /** How long you've got, on the floor. */
    UPROPERTY(EditAnywhere, Category = "Dying")
    float EyesShutAfter = 3.7f;
    /** ...if there's somebody coming to have a look at you. */
    UPROPERTY(EditAnywhere, Category = "Dying")
    float EyesShutAfterThem = 4.6f;
    /** ...and how long it's dark after that. */
    UPROPERTY(EditAnywhere, Category = "Dying")
    float DarkFor = 1.5f;
    /** Eyes off the floor: on your knees, and with your cheek on it (cm). */
    UPROPERTY(EditAnywhere, Category = "Dying")
    float Kneeling = 92.f;
    UPROPERTY(EditAnywhere, Category = "Dying")
    float Lying = 12.5f;

private:
    enum class EStage : uint8 { No, Knees, Over, Sliding, Down };

    float FloorUnder(const FVector& At) const;
    /** How far you could go over that way (cm). */
    float Room(const FVector& From, const FVector& Way) const;
    void ChooseSide();
    void Land(float Speed);
    void Look(class AMyFPSPawn* You, float Dt);
    struct FCollisionQueryParams Ignoring() const;

    UPROPERTY(Transient)
    TObjectPtr<UCameraComponent> Eyes;
    TWeakObjectPtr<AActor> Who;
    EStage Stage = EStage::No;
    FVector Eye = FVector::ZeroVector, Hinge = FVector::ZeroVector, Way = FVector::RightVector, Drift = FVector::ZeroVector, Ahead = FVector::ForwardVector;
    float Age = 0.f, Since = 0.f, Side = 1.f, Fall = 0.f, Floor = 0.f, High = 160.f, Length = 90.f, Angle = 0.f, Turn = 0.f, Begun = 0.f;
    float YawFrom = 0.f, YawTo = 0.f, Pitch = 0.f, Roll = 0.f, RollFrom = 0.f, RollEnd = 93.f, Rock = 0.f, RockSpeed = 0.f, Bounce = 0.f, BounceSpeed = 0.f, NextDull = 0.f;
    float KeepZ = 0.f, ShutAfter = 3.7f, Near = 0.f, FaceFar = 220.f;
    bool bStood = true, bSat = false;
    int32 Beats = 0;
};
