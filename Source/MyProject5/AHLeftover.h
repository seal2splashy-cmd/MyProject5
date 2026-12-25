// AHLeftover.h
// The Leftovers: arms that came off somebody and never stopped. There's no head on it, so there's nothing to aim at.
//
// How it works
//  - Lying about it looks like any other arm on the floor, and some of the ones you leave behind yourself get up later (AAHTornLimb).
//  - It feels you through the floor. Stand still and it has to be nearly on top of you; run and it knows from nine metres.
//    A nervous one waits till you've looked away.
//  - Slowly it hauls itself along and drags its end behind it. After you it runs on its fingers.
//  - Then it jumps for your throat, or takes hold of your ankle and pulls, and climbs from there. Some wait on the ceiling.
//  - Three or more that meet tie themselves together by the nerves and walk on their hands (a knot). A good blow scatters it.
//  - Cut it, shoot it: it lies there for a while and then it's back. It has to be crushed: under your heel, in your fist, under a door,
//    or with something heavy.
//
// No animations: hand, elbow and end are worked out here every frame and the bones put where they belong. The body is the one everybody
// wears (AHLimbs.h) with everything but the arm left out, so its cuts, its skin and its insides are whatever it came off with.

#pragma once

#include "CoreMinimal.h"
#include "AEnemy.h"
#include "AHFlesh.h"
#include "ProceduralMeshComponent.h"
#include "AHLeftover.generated.h"

class AAHTornLimb;
class UAHFleshPiece;
class UCapsuleComponent;
class UPoseableMeshComponent;

UENUM(BlueprintType)
enum class EAHLeftoverMood : uint8
{
    Still,          // just an arm
    Waking,
    Crawling,
    Coiled,
    Leaping,
    OnThroat,
    OnAnkle,
    Climbing,       // from the ankle to the throat
    Overhead,
    Dropping,
    Held,           // in your hand
    Knot,
    Stunned,
    Crushed,
};

/** Nerves and tendons that went on growing out of the end of it. They feel about. */
UCLASS()
class MYPROJECT5_API UAHFeelersComponent : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    UAHFeelersComponent(const FObjectInitializer& Init);
    void Grow(int32 Num, float Longest, int32 Seed);
    /** Root, Out: the end they come out of (world). Towards: what they're interested in, Keen 0-1. */
    void Move(float Dt, const FVector& Root, const FVector& Out, float RootRadius, const FVector& Towards, float Keen, float FloorZ);
private:
    struct FPoint { FVector P = FVector::ZeroVector, Was = FVector::ZeroVector; };
    struct FStrand { TArray<FPoint> Points; FVector2f At = FVector2f::ZeroVector; float Length = 20.f, Thick = 0.15f, Phase = 0.f; int32 Tissue = 3; };
    TArray<FStrand> Strands;
    float Clock = 0.f, Left = 0.f;
    bool bMade = false, bPlaced = false;
    void Draw();
};

UCLASS()
class MYPROJECT5_API AAHLeftover : public AEnemy
{
    GENERATED_BODY()

public:
    AAHLeftover();
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker) override;

    /** That arm on the floor gets up. The limb is used up. */
    static AAHLeftover* GetUp(AAHTornLimb* From);
    /** How many there are that could still come after you. */
    static int32 Count(const UWorld* World);

    virtual EAHMeat GetMeat() const override { return EAHMeat::Leftover; }
    /** The only way it ends. */
    UFUNCTION(BlueprintCallable, Category = "Leftover")
    void Crush(const FVector& Where, const FVector& Dir, AActor* By);
    UFUNCTION(BlueprintPure, Category = "Leftover")
    EAHLeftoverMood GetMood() const { return Mood; }
    /** On you, somewhere. */
    bool IsOnYou() const { return Mood == EAHLeftoverMood::OnThroat || Mood == EAHLeftoverMood::OnAnkle || Mood == EAHLeftoverMood::Climbing; }
    /** The nearest place on it to there. */
    FVector ClosestPoint(const FVector& To) const;

    // ---- In your hand (UGrappleComponent)
    bool CanBeHeld() const { return Mood != EAHLeftoverMood::Held && Mood != EAHLeftoverMood::Crushed && Mood != EAHLeftoverMood::Overhead && Mood != EAHLeftoverMood::Leaping && Mood != EAHLeftoverMood::Dropping; }
    /** Half way up the forearm: where a hand goes round it. */
    FVector GetGripPoint() const;
    /** Along the forearm, from its hand to its elbow. */
    FVector GetAxis() const;
    void TakeInHand();
    /** Every frame while it's held. Squeeze 0-1. */
    void HoldAt(const FVector& Grip, const FVector& View, float Squeeze);
    void LetFly(const FVector& Velocity);
    /** Kicking and clawing at it with no hand free. */
    void Struggle(float Amount);

    /** Hangs from whatever is above it and waits. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leftover")
    bool bOverhead = false;
    /** Lies there till you've turned your back on it. Otherwise it's up as soon as it feels you. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leftover")
    bool bPlayDead = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leftover")
    bool bLeftArm = false;
    /** Where it was cut: 0 the shoulder, 1 the elbow. Below 0: anywhere. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leftover")
    float CutAlong = -1.f;

    /** How far it feels you: standing still, creeping, walking, running (cm). */
    UPROPERTY(EditAnywhere, Category = "Leftover|Hunting")
    FVector4 FeelRange = FVector4(130.f, 330.f, 620.f, 950.f);
    UPROPERTY(EditAnywhere, Category = "Leftover|Hunting")
    float RunSpeed = 265.f;
    UPROPERTY(EditAnywhere, Category = "Leftover|Hunting")
    float HaulSpeed = 62.f;
    UPROPERTY(EditAnywhere, Category = "Leftover|Hunting")
    float KnotSpeed = 315.f;
    UPROPERTY(EditAnywhere, Category = "Leftover|Hunting")
    float LeapRange = 235.f;
    /** Health per second while it has your throat. */
    UPROPERTY(EditAnywhere, Category = "Leftover|Hunting")
    float ChokeDamage = 6.f;
    /** How long it stays down when it's been cut or shot (seconds, between these). */
    UPROPERTY(EditAnywhere, Category = "Leftover|Hunting")
    FVector2D StunSeconds = FVector2D(6.f, 10.f);

protected:
    virtual void BeginPlay() override;
    virtual void HandleState_Patrol(float DeltaTime) override { Think(DeltaTime); }
    virtual void HandleState_Chase(float DeltaTime) override { Think(DeltaTime); }
    virtual void HandleState_Attack(float DeltaTime) override { Think(DeltaTime); }
    virtual void HandleState_Search(float DeltaTime) override { Think(DeltaTime); }

private:
    void SetMood(EAHLeftoverMood New);
    float MoodTime() const;
    void Think(float DeltaTime);
    void ThinkKnot(float DeltaTime);
    /** 0 it can't tell you're there, up to 1. */
    float Feels() const;
    void Latch(bool bThroat);
    void Loose(bool bSolid);
    void PutDown(float Seconds, const FVector& Shove);
    void Scatter(const FVector& From, float Hard);
    void Tap(float Loud);

    // ---- Mind
    EAHLeftoverMood Mood = EAHLeftoverMood::Still;
    float MoodSince = 0.f, MoodFor = 1.f, LostFor = 0.f, NextLeap = 0.f, NextTwitch = 1.f, NextTap = 0.f, NextChoke = 0.f, NextDrip = 1.f, NextKnot = 4.f, StruggleLeft = 1.f;
    bool bWantsThroat = true, bSeen = false, bTripped = false;
    FVector Goal = FVector::ZeroVector;
    float CeilingZ = 0.f;
    TWeakObjectPtr<AAHLeftover> Leader;             // of the knot; itself if it's the one
    TArray<TWeakObjectPtr<AAHLeftover>> Tied;       // leader only
    float Rise = 0.f;
    int32 Slot = 0;

    // ---- Body
    bool Wear(AAHTornLimb* From);
    void Animate(float Dt);
    float FloorAt(const FVector& P) const;
    void Burst(const FVector& Where, const FVector& Dir);

    UPROPERTY(VisibleAnywhere, Category = "Leftover")
    TObjectPtr<UPoseableMeshComponent> Body;
    /** What a weapon can hit besides the hand. */
    UPROPERTY(VisibleAnywhere, Category = "Leftover")
    TObjectPtr<UCapsuleComponent> HitFore;
    UPROPERTY(VisibleAnywhere, Category = "Leftover")
    TObjectPtr<UCapsuleComponent> HitUpper;
    UPROPERTY(Transient)
    TObjectPtr<UAHFeelersComponent> Feelers;
    UPROPERTY(Transient)
    TObjectPtr<UAHFleshPiece> Opening;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UAHFleshPiece>> Splits;
    /** Both bones of the forearm, on the outside. */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UProceduralMeshComponent>> Shards;
    void Splinter(int32 Bone, const FVector& From, const FVector& Way, float Long, float Radius);
    TWeakObjectPtr<AAHTornLimb> Was;

    TArray<FVector> Rest;                   // as modelled
    TArray<FQuat> RestTurn;
    TArray<int32> Up;
    int32 BoneA = INDEX_NONE, BoneB = INDEX_NONE, BoneC = INDEX_NONE;       // shoulder, elbow, wrist
    int32 Finger[5][3];                                                     // thumb first
    int32 Twist[2] = { INDEX_NONE, INDEX_NONE };
    FVector RestPalm = FVector::ForwardVector, RestFingers = FVector::DownVector;
    float LengthUpper = 27.f, LengthFore = 25.f;       // elbow to the cut (0: it was cut below that), wrist to the elbow (or the cut)
    bool bHasElbow = true;
    FAHCut Cut;
    FVector CutMiddle = FVector::ZeroVector;

    // where it all is now (world)
    FVector Wrist = FVector::ZeroVector, Elbow = FVector::ZeroVector, End = FVector::ZeroVector, EndVel = FVector::ZeroVector, Pole = FVector::UpVector;
    FQuat HandTurn = FQuat::Identity;
    FVector Facing = FVector::ForwardVector;
    FVector StepFrom = FVector::ZeroVector, StepTo = FVector::ZeroVector, Contact = FVector::ZeroVector;
    float StepPhase = 1.f, StepSeconds = 0.3f;
    float Curl[5] = { 0.3f, 0.3f, 0.35f, 0.4f, 0.45f }, Clock = 0.f, Gait = 0.f, FloorZ = 0.f, SqueezeNow = 0.f, Broken = 0.f, BreakTurn = 20.f;
    FVector GripAt = FVector::ZeroVector, GripView = FVector::ForwardVector;
    bool bPlaced = false;
};
