// AHTeke.h
// The woman who was cut in half. She can't see: her eyes have healed over. She hunts what she hears.
//
// How she works
//  - Listening: up on her arms, dead still, turning her head. This is when you mustn't move.
//  - Something faint: she turns to it and comes to see, slowly, feeling her way.
//  - Something loud: she comes flat out on her hands. She makes such a noise herself that she's half deaf while she
//    does it, so that's when you can move.
//  - Where the noise was she feels about with her hands. Within reach she'll find you however quiet you are.
//  - Close enough and sure enough, she jumps. If you've moved by then she goes past.
//  - She'll go for anything that makes a noise: a door, a bullet hitting a wall, a thrown arm.
//  - Nothing you carry kills her. Enough of it and she lies there for a while, and then she's back.
//    A blast door coming down on her does it (AHBlastDoor.h).
//
// There are no animations. Every bone is placed here each frame: hands that stay where they're put until they have to move, arms
// worked out from the hands, a back that follows them, and spine, gut and hair that hang and drag (Verlet).
// Mesh: Tools/build_teke_blender.py + Tools/teke_ue59.py. Without it she's a capsule that still plays the same.

#pragma once

#include "CoreMinimal.h"
#include "AEnemy.h"
#include "AHTeke.generated.h"

class UPoseableMeshComponent;
class UDecalComponent;
class AAHTornLimb;

UENUM(BlueprintType)
enum class EAHTekeMood : uint8
{
    Listening,
    Creeping,       // somewhere, slowly: either towards something faint or just somewhere else
    Rushing,
    Feeling,        // about with her hands, where the noise was
    Coiled,         // about to jump
    Leaping,
    Reeling,        // hurt, or landed badly
    Broken,         // down, putting herself back together
    Crushed,        // that's it
};

UCLASS()
class MYPROJECT5_API AAHTeke : public AEnemy
{
    GENERATED_BODY()

public:
    AAHTeke();

    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker) override;
    /** The hand that's feeling for you. Or the back of her head. */
    virtual bool GetUnderfoot(const FVector& Near, FVector& OutAt) const override;

    /** Something very heavy has come down across her at Where (its bottom edge, world) and is staying there. */
    void Crush(const FVector& Where, const FVector& Along);

    /** Makes a noise for her at Where (story events, testing). */
    UFUNCTION(BlueprintCallable, Category = "Teke")
    void Lure(const FVector& Where, float Range = 3000.f) { HearNoise(Where, Range, nullptr); }
    UFUNCTION(BlueprintPure, Category = "Teke")
    EAHTekeMood GetMood() const { return Mood; }
    /** What's under a door: from her head to where she ends. */
    FVector GetHeadPoint() const { return HeadAt; }
    FVector GetWaistPoint() const { return Waist; }

protected:
    virtual void BeginPlay() override;
    virtual void HandleState_Patrol(float DeltaTime) override { Think(DeltaTime); }
    virtual void HandleState_Chase(float DeltaTime) override { Think(DeltaTime); }
    virtual void HandleState_Attack(float DeltaTime) override { Think(DeltaTime); }
    virtual void HandleState_Search(float DeltaTime) override { Think(DeltaTime); }
    virtual void OnDeath() override;
public:
    virtual EAHMeat GetMeat() const override { return EAHMeat::Teke; }
    /** While she's broken, too. If you're quick. */
    virtual bool CanEatFrom() const override { return Eaten < 4 && (IsDead() || Mood == EAHTekeMood::Broken); }
protected:

    // ---- Mind
    UPROPERTY(EditAnywhere, Category = "Teke|Hunting")
    float RushSpeed = 560.f;
    UPROPERTY(EditAnywhere, Category = "Teke|Hunting")
    float CreepSpeed = 78.f;
    /** Hearing while she's making all that noise herself (x). */
    UPROPERTY(EditAnywhere, Category = "Teke|Hunting", meta = (ClampMin = 0, ClampMax = 1))
    float RushDeafness = 0.35f;
    /** Louder than this at her ear and she runs at it; quieter and she comes to see. */
    UPROPERTY(EditAnywhere, Category = "Teke|Hunting", meta = (ClampMin = 0, ClampMax = 1))
    float SureLoudness = 0.24f;
    /** While she's feeling about, anybody this close gets found (cm). */
    UPROPERTY(EditAnywhere, Category = "Teke|Hunting")
    float ArmReach = 125.f;
    UPROPERTY(EditAnywhere, Category = "Teke|Hunting")
    float LeapRange = 340.f;
    UPROPERTY(EditAnywhere, Category = "Teke|Hunting")
    float LeapDamage = 34.f;
    UPROPERTY(EditAnywhere, Category = "Teke|Hunting")
    float SwipeDamage = 17.f;
    /** How long she stays down when you've broken her. */
    UPROPERTY(EditAnywhere, Category = "Teke|Hunting")
    float BrokenSeconds = 17.f;
    UPROPERTY(EditAnywhere, Category = "Teke|Look")
    float TrailLife = 45.f;

private:
    void Think(float DeltaTime);
    void SetMood(EAHTekeMood New);
    void Rush(const FVector& To, float Loudness);
    /** She's right there, whether you made a noise or not. */
    bool Touches(float Reach) const;
    /** False: you had something in the way, or you'd got hold of her. */
    bool Hit(const FVector& At, float Damage, float Push, const TCHAR* Sound);
    /** One hand goes along the floor till it finds a boot; and then the other one knows where you are. */
    void Feel(float DeltaTime);
    float MoodTime() const;

    UPROPERTY(VisibleInstanceOnly, Category = "Teke")
    EAHTekeMood Mood = EAHTekeMood::Listening;
    float MoodSince = 0.f, MoodFor = 3.f;
    FVector HeardAt = FVector::ZeroVector;
    float Interest = 0.f, HeardTime = -100.f, HeardLoudness = 0.f;
    bool bFaint = false;            // creeping to something she heard, not just about
    FVector CreepTo = FVector::ZeroVector;
    float StuckFor = 0.f, NextSwipe = 0.f, LastScream = -100.f, NextRasp = 1.f;
    int32 SwipeHand = 0;
    enum class EGrope : uint8 { None, Sweep, Found, Strike };
    EGrope Grope = EGrope::None;
    float GropeFor = 0.f, GropeFrom = 0.f, GropeTo = 0.f, GropeFar = 50.f, NextScrape = 0.f;
    /** Where that hand's going, where the other one is, and where your foot was. */
    FVector GropeAt = FVector::ZeroVector, StrikeAt = FVector::ZeroVector, FootWas = FVector::ZeroVector;
    /** Her arm's been knocked from under her. */
    bool bFlat = false, bToldHand = false;
    bool bLeapHit = false, bDoorKill = false;
    TWeakObjectPtr<AAHTornLimb> Found;
    float NextBite = 0.f;

    // ---- Body
    UPROPERTY(VisibleAnywhere, Category = "Teke")
    TObjectPtr<UPoseableMeshComponent> Body;

    struct FChain
    {
        TArray<int32> Bones;
        int32 From = INDEX_NONE;            // the bone it hangs off
        TArray<FVector> P, Was;             // one more than there are bones
        TArray<float> Length;
        float Keep = 0.f;                   // how much it holds the shape it was made in
        float Radius = 1.f;
        float Drag = 0.02f;
        FVector Hook = FVector::ZeroVector; // where it hung from at the end of the last step
        bool bHair = false;
    };
    struct FHandState
    {
        FVector At = FVector::ZeroVector, From = FVector::ZeroVector, To = FVector::ZeroVector;
        float Phase = 1.f, Seconds = 0.2f, Curl = 0.3f, Wait = 0.f, Arc = 8.f;
        bool bDown = true;
    };
    bool BuildBody();
    void Animate(float DeltaTime);
    void MoveHands(float DeltaTime, const FVector& Foot, const FVector& Fwd, const FVector& Side, const FVector& Vel);
    void StepHand(int32 k, const FVector& To, float Seconds, float Arc);
    void Tap(int32 k, float Strength);
    /** Along: how far through this frame's movement this step is (0-1). */
    void Hang(FChain& C, float Dt, float Along, const TArray<FQuat>& Q, const TArray<FVector>& P);
    void Trail();
    float FloorAt(const FVector& P) const;

    TArray<FVector> Rest;                   // component space, as modelled
    TArray<FQuat> RestTurn;
    TArray<int32> Up;                       // parents
    TMap<FName, int32> Index;
    TArray<FChain> Chains;
    FHandState Hands[2];                    // 0 left, 1 right
    FVector Shoulders = FVector::ZeroVector, ShouldersVel = FVector::ZeroVector;     // between them, world
    FVector Waist = FVector::ZeroVector, HeadAt = FVector::ZeroVector;
    FVector Facing = FVector::ForwardVector, Look = FVector::ForwardVector;
    float Pitch = 20.f, Roll = 0.f, RollVel = 0.f, Sway = 0.f, SwayVel = 0.f, HeadTilt = 0.f, HeadTiltTo = 0.f, NextTilt = 0.f, Jaw = 4.f;
    float FloorZ = 0.f, Clock = 0.f, Shiver = 0.f, NextTwitch = 1.f;
    bool bPlaced = false;
    FVector PinAt = FVector::ZeroVector, PinAlong = FVector::RightVector, LastTrail = FVector(1.e6f), LastFoot = FVector::ZeroVector;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UDecalComponent>> TrailMarks;
    int32 NextMark = 0;
};
