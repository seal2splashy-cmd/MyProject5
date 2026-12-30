// AEnemy.h
// Base enemy: hand-written FSM (Patrol / Chase / Attack / Search / Dead), senses that work
// like a person's (vision cone, needs light to see far, an awareness meter that takes time to
// fill, hearing through walls), predictive chase with a self-correcting bias, NavMesh path
// following, point damage, and ragdoll death.
// [Rebuilt Oct 2026 from coursework excerpts - same design, names and tuning as the original;
//  Search state, senses and hearing added Nov 2026 - Docs/REALISM.md]

#pragma once

#include "CoreMinimal.h"
#include <initializer_list>
#include "GameFramework/Character.h"
#include "AHArmForm.h"
#include "AEnemy.generated.h"

class UAnimationAsset;
class AAHTornLimb;
class UAHLimbsComponent;
class UAHWoundsComponent;
class UAHMetaHumanBodyComponent;
enum class EAHLimb : uint8;
struct FAHCut;
struct FCollisionQueryParams;
class UPhysicalAnimationComponent;
class AMyFPSPawn;
struct FAHSwing;
struct FAHManners;
enum class EAHMet : uint8;

/** Hitting you: the warning, the hit, and off balance afterwards. */
enum class EAHBlow : uint8
{
    None,
    Tell,
    Strike,
    Open
};

/** Where on the body something landed (or which part a hand has hold of). */
UENUM(BlueprintType)
enum class EAHHitZone : uint8
{
    None,
    Head,
    Neck,
    Torso,
    ArmL,
    ArmR,
    LegL,
    LegR
};

/** Who is moving the body: the animation, somebody's hand, gravity, or itself on the way back up. */
UENUM(BlueprintType)
enum class EAHBodyState : uint8
{
    Animated,
    Held,
    Down,
    GettingUp
};

UENUM(BlueprintType)
enum class EAIState : uint8
{
    Patrol,
    Chase,
    Attack,
    /** Heard something / half-saw something / lost the player: go and look around there. */
    Search,
    Dead
};

UCLASS()
class MYPROJECT5_API AEnemy : public ACharacter
{
    GENERATED_BODY()

public:
    AEnemy();

    virtual void Tick(float DeltaTime) override;

    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent,
        class AController* EventInstigator, AActor* DamageCauser) override;

    bool IsDead() const { return bDead; }
    /** World time of the last attack swing (the MetaHuman body plays its attack clip from it). */
    float GetLastAttackTime() const { return LastAttackTime; }
    EAIState GetState() const { return State; }
    /** 0 = hasn't noticed anything, 1 = knows exactly where you are. */
    float GetAwareness() const { return Awareness; }

    /**
     * Something made a noise. Every enemy within Range (halved-ish through walls) hears it and
     * comes to look. Gunshots ~45 m, sprinting ~11 m, walking ~4.5 m, crouching silent, bullet
     * impacts / melee hits / landing / heavy breathing in between. `ah.DebugNoise 1` shows them.
     */
    static void ReportNoise(const UObject* WorldContext, const FVector& Location, float Range, AActor* NoiseMaker = nullptr);

    /** Called by ReportNoise. */
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker);

    // ---- Ambush (Docs/A07_EXPANSION.md)
    /** Wakes every dormant enemy whose WakeEvent is Event (the mission director sends "Extraction"). */
    static void SendWakeEvent(const UObject* WorldContext, FName Event);
    /** Still waiting in its ambush spot (stands / lies in the idle pose, doesn't patrol). */
    bool IsDormant() const { return bDormantNow; }
    /** Screaming after it woke up (the body plays the scream clip). */
    bool IsScreaming() const;
    /** Moves on all fours (the body plays the crawl clips). */
    bool IsCrawler() const { return bCrawler; }
    bool IsHarmless() const { return bHarmless; }
    /** What's in it, for anybody who eats some (AHArmForm.h). */
    virtual EAHMeat GetMeat() const { return EAHMeat::Plain; }
    /** It'll let you. */
    virtual bool CanEatFrom() const { return IsDead() && Eaten < 4; }
    int32 Eaten = 0;
    void SetTestMode(bool bInHarmless, bool bInPassive) { bHarmless = bInHarmless; bPassive = bInPassive; }
    /** Lying on the floor in its ambush (and while it gets up). */
    bool IsLying() const { return bLying && (bDormantNow || IsScreaming()); }
    float GetScreamTime() const { return ScreamTime; }
    /** World time it was last hurt (the body plays its flinch). */
    float GetLastHitTime() const { return LastHitTime; }
    /** Wake up now: scream (if it has a scream), then charge at the player. */
    void Wake(bool bScream);

    // ---- Hitting you (AEnemyBlows.cpp, AHMoves.h, Docs/ATTACKS.md) ----
    /** Whose walk and whose blows it has (AHMoves.cpp). None: it's got its own way of doing things. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Attack")
    FName MovesLike = TEXT("Husk");
    const FAHManners* GetManners() const;
    int32 GetOwnSeed() const { return OwnSeed; }
    EAHBlow GetBlow() const { return Hitting.What ? Hitting.Stage : EAHBlow::None; }
    bool IsInBlow() const { return Hitting.What != nullptr; }
    /** Still at it: past that it's got its balance back, even if it can't hit you again yet. */
    bool IsSwinging() const { return Hitting.What && !IsSwingSpent(); }
    /** Where its weight is: -1 all of it drawn back, 1 all of it thrown at you. OutSide 1: it's the right arm that's coming, -1 the left, 0 both. */
    float GetWeight(float& OutSide, float& OutHow) const;
    /** It's got a hand up, or it's on its way: there's something to get out of the way of. */
    UFUNCTION(BlueprintPure, Category = "Enemy")
    bool IsHittingOut() const { return Hitting.What != nullptr && Hitting.Stage != EAHBlow::Open; }
    /** Off balance, after one: it can't do anything about you, and it hurts more. */
    bool IsOpen() const { return GetBlow() == EAHBlow::Open; }
    /** Do that, now (testing). */
    void Try(const FAHSwing& Swing);
    /** Get him. */
    void Sic();
    /** What it's doing, for whoever has to draw it: which go this is, which way round, and how far into the move it should be (seconds). Null: nothing. */
    const FAHSwing* GetSwing(int32& OutSerial, bool& bOutMirror, float& OutSeconds) const;
    /** Where the hands are going, once it's made its mind up (world). 0..1: how sure. */
    float GetAim(FVector& OutAt, uint8& OutWith) const;
    /** That arm's on its way, or as good as. */
    bool IsArmComing(bool bLeft) const;
    /** Caught, shoved, or met with something harder. Rest: how long before it'll try again. */
    void CancelBlow(float Rest = 0.4f);
    /** Knocked off its stride. */
    void Stagger(float Seconds, const FVector& Push);
    float GetStaggerLeft() const;
    /** What it's got its eye on. False: nothing. */
    virtual bool GetGaze(FVector& OutAt) const;
    /** Where its face is, or whatever it's got there. */
    FVector GetFaceAt() const;
    /** You're dead, and it did it: how far down it's got, having a look at you (0..1). AHDying.h. */
    float GetBentOver() const { return FMath::Max(BentOver, OverLean); }
    /** It's got hold of you: how far down it's come to put its face in yours, 0..1. */
    float GetHoldDown() const { return HoldDown; }
    /** The last thing that hit it: where, which way that was going, how hard. */
    EAHHitZone HurtZone = EAHHitZone::None;
    FVector HurtDir = FVector::ZeroVector;
    float HurtAmount = 0.f;
    /** Something of it on the floor, near there, if you wanted to put your foot on it (AHStampComponent.h). */
    virtual bool GetUnderfoot(const FVector& Near, FVector& OutAt) const { return false; }
    /** Hunting you, as opposed to getting on with its day. */
    bool IsOnToYou() const { return State == EAIState::Chase || State == EAIState::Attack; }

    // ---- Body: weak points, broken limbs, being grabbed (AEnemyBody.cpp, Docs/GRAPPLE.md) ----
    static EAHHitZone ZoneFromBone(FName Bone);
    static const TCHAR* ZoneName(EAHHitZone Zone);
    /** The part a hit landed on: by bone if the hit has one, else the limb nearest the line of the blow
     *  (a standing enemy is hit on its capsule, which has no bones). */
    EAHHitZone ResolveZone(const FHitResult& Hit, const FVector& Dir) const;

    UFUNCTION(BlueprintPure, Category = "Enemy|Body")
    EAHBodyState GetBodyState() const { return BodyState; }
    bool IsHeld() const { return BodyState == EAHBodyState::Held; }
    /** On the way back up off the floor (the body component plays the stand-up clip). */
    bool IsGettingUpFromFloor() const { return BodyState == EAHBodyState::GettingUp && !bRecoverStanding; }
    bool IsStaggered() const;
    /** Has a ragdoll and isn't something nobody could hold (the Gaunt). Fresh corpses count. */
    bool CanBeGrabbed() const;
    /** Nearest bone at or above Bone that has a physics body (MetaHumans don't have one on every bone). */
    FName FindBodyBone(FName Bone) const;
    /** First of Names that exists on the mesh. */
    FName FindBone(std::initializer_list<const TCHAR*> Names) const;

    /** Goes limp-but-fighting in somebody's hand: full ragdoll whose joints still pull towards the animation. */
    bool BeginHeld(AActor* Holder);
    /** Let go / thrown. bRecover = it was still on its feet: straight back to standing. */
    void EndHeld(const FVector& ThrowVelocity, float DownSeconds, bool bRecover);
    /** Off its feet for a while (a heavy head blow, a broken leg, something thrown into it). */
    void KnockDown(float Seconds, const FVector& Velocity);
    /** Where the holder's hand is, so its own hands can claw at it. */
    void SetHolderHand(const FVector& World, bool bClaw) { HolderHand = World; bClawAtHand = bClaw; }
    /** 0 = limp, 1 = fighting with everything it has. */
    UFUNCTION(BlueprintPure, Category = "Enemy|Body")
    float GetMuscleTone() const { return MuscleTone; }
    UFUNCTION(BlueprintPure, Category = "Enemy|Body")
    float GetHealth01() const { return MaxHealth > 0.f ? CurrentHealth / MaxHealth : 0.f; }
    void AddStun(float Seconds) { Stun = FMath::Min(Stun + Seconds, 2.5f); }
    float GetStun() const { return Stun; }
    /** Total mass of its physics bodies (kg), kept in a human range. */
    float GetBodyMass() const;
    /** Head above hips and hips off the floor: it could just stand there if you let go. */
    bool IsBodyUpright() const;
    float GetAttackDamage() const { return AttackDamage; }
    bool IsArmBroken(bool bLeft) const { return bArmBroken[bLeft ? 0 : 1]; }
    bool IsLegBroken(bool bLeft) const { return bLegBroken[bLeft ? 0 : 1]; }

    // ---- Coming apart (AHLimbs.h, AEnemyLimbs.cpp) ----
    /** Has this piece and could lose it. */
    bool CanLose(EAHLimb Limb) const;
    bool HasLost(EAHLimb Limb) const;
    /** Takes an arm or a leg off. Pull: which way it goes (cm/s). By: whoever did it. Null if there's nothing there to take. */
    AAHTornLimb* TakeLimb(EAHLimb Limb, const FVector& Pull, AActor* By, const FAHCut* Cut = nullptr, const FVector* Near = nullptr);
    /** For testing (ah.Cut): opens a limb this far along it (0 shoulder / hip, 1 elbow / knee, 2 wrist / ankle), leaning this much, this deep. */
    void CutAt(int32 LimbIndex, float Along, float LeanDegrees, float Depth, AActor* By);
    void CutBelly(float High, float LeanDegrees, float Depth, AActor* By);
    /** A blow just took something off it: there was nothing left to stop the blade. */
    bool JustCameApart() const;

    // ---- Being hit: on the body, not on the capsule round it (which is 30 cm out from the ribs and has no arms) ----
    /** Its body has shapes a trace can find: then the capsule doesn't count. */
    bool HasBodyShapes() const;
    // ---- Cold (AAHJet) ----
    /** This much colder: at 1 it's frozen solid for a while, and anything that hits it then goes a lot deeper. */
    virtual void Chill(float Amount);
    UFUNCTION(BlueprintPure, Category = "Enemy|Body")
    bool IsFrozen() const;
    float GetCold() const { return Cold; }
    /** For anything that wants to know what it really hit. */
    static void SeePastCapsules(const UWorld* World, FCollisionQueryParams& Params);
    /** That hit is on a part that's still there. */
    bool IsFleshThere(const FHitResult& Hit) const;
    /** One leg or none: it's staying on the floor until that grows back. */
    bool CanStand() const;
    UAHLimbsComponent* GetLimbs() const { return Limbs; }

protected:
    virtual void BeginPlay() override;

    // ---- State machine ----
    void SwitchState(EAIState NewState);
    virtual void HandleState_Patrol(float DeltaTime);
    virtual void HandleState_Chase(float DeltaTime);
    virtual void HandleState_Attack(float DeltaTime);
    virtual void HandleState_Search(float DeltaTime);

    /** How loud that is from here: 1 right next to it, 0 at the edge of hearing, below 0 = didn't hear it. Walls muffle. */
    float LoudnessHere(const FVector& Location, float Range, const AActor* NoiseMaker) const;
    /** Go to Center and look around it for SearchDuration. Urgent = hurry there (gunshot, lost a target). */
    void BeginSearch(const FVector& Center, bool bUrgent);

    // ---- Helpers shared with ASmartEnemy ----
    /** In Chase/Attack: can it perceive the player right now (and remember where they are)? */
    bool CanDetectPlayer(bool bUpdateMemory = true);
    /**
     * Raw eyesight this frame: within range for the light the player is in, inside the vision
     * cone (wider when alert, any direction when right next to it or dazzled by their torch),
     * and nothing solid in the way. OutCloseness: 1 right next to it, 0 at the edge of sight.
     */
    bool SeesPlayer(float* OutCloseness = nullptr) const;
    /** True if nothing solid is between the eyes and the player's head or chest (their own gun/arms don't count). */
    bool HasLineOfSightToPlayer() const;
    /** Patrol/Search: fill or drain the awareness meter; switches to Search/Chase. True if it switched state. */
    bool UpdateAwareness(float DeltaTime);
    void UpdatePlayerObservation(float DeltaTime);
    FVector PredictPlayerLocation();
    /** Walks towards Target: along a NavMesh path when the level has one, else in a straight line.
     *  Stops once the remaining distance (along the path) is within StopDist. */
    void MoveTowards(const FVector& Target, float DeltaTime, float StopDist, float SpeedScale = 1.f);
    void FacePlayer(float DeltaTime);
    FVector PickNewPatrolPoint() const;
    /** Random point it can walk to within Radius of Center (NavMesh), or a random point in the circle. */
    FVector RandomReachablePoint(const FVector& Center, float Radius) const;

    /** Called when an attack lands. Override to add rewards etc.: if bBlowHurt isn't set, you got something in the way of it. */
    virtual void PerformAttack();
    bool bBlowHurt = true;
    /** Against AttackDamage, this time. */
    float BlowShare = 1.f;

    // ---- One blow
    struct FBlow
    {
        const FAHSwing* What = nullptr;
        EAHBlow Stage = EAHBlow::None;
        /** Seconds into that stage, and how long this one takes over the first and the last. */
        float In = 0.f, Tell = 0.6f, Open = 0.8f;
        bool bMirror = false, bLocked = false, bMet = false, bWas = false, bWall = false, bForced = false, bHolding = false;
        FVector Way = FVector::ForwardVector, Aim = FVector::ZeroVector;
        float Rush = 0.f, Pace = 0.f;
        /** Never twice the same: how much of itself it puts into it, and where it drifts to once it's done (to its front, to its right, cm/s). */
        float How = 1.f;
        FVector2D After = FVector2D::ZeroVector;
        /** For the log: how near it came, when, and where that was (its own space). */
        float Nearest = 1.e4f, NearestIn = 0.f;
        FVector NearestAt = FVector::ZeroVector;
        /** Where each part and the end of whatever's in it was. */
        FVector Was[5][2];
        int32 Serial = 0;
    } Hitting;
    void StartBlow(const FAHSwing& Swing);
    void TickBlow(float DeltaTime);
    void EndBlow(float Rest);
    bool IsSwingSpent() const;
    void LockOn();
    /** Going where it's thrown itself: the floor doesn't slow it down until it's there. */
    void Glide(bool bOn);
    bool bGliding = false;
    float GlideFriction = 0.f, GlideBraking = 950.f;
    bool bGlideSeparate = false;
    /** Has any of it touched you? */
    bool SweepBlow(AMyFPSPawn* Player, float DeltaTime, FVector& OutAt);
    void Land(AMyFPSPawn* Player, const FVector& At);
    /** Nothing solid between those two (you, it, and anybody's capsule don't count). */
    bool IsWayClear(const FVector& From, const FVector& To, struct FHitResult* OutWall = nullptr) const;
    /** One of its own was in the way: and that's who got it. */
    bool HitFriend(const FVector& A, const FVector& B, float Radius);
    /** For anything with a body of its own. Has that (both ends of it, world) got to you? */
    bool Reaches(const FVector& A, const FVector& B, float Radius, FVector& OutAt) const;
    /** ...and then this is what comes of it: stopped, turned away, caught, or it hurts. The damage and the shove (cm/s) are seen to. */
    EAHMet Give(const FVector& At, const FVector& Way, float Damage, float Push, bool bThrough = false);
    /** It's got you by the arms: it goes where you turn. */
    void Hug(AMyFPSPawn* Player, float Near, float DeltaTime);
    /** Every frame that it's off balance. */
    virtual void OnOpen(float DeltaTime) {}
    /** Every frame it's got hold of you. */
    virtual void OnHold(AMyFPSPawn* Player, float DeltaTime) {}
    /** Where it'd sooner be while it waits its turn. False: anywhere. */
    virtual bool GetPlace(FVector& OutWhere) const { return false; }
    /** It's about to: the noise it makes, and anything else you'd notice. */
    virtual void OnTell(const FAHSwing& Swing);
    virtual void OnStrike(const FAHSwing& Swing);
    /** It got you, and you've felt it: whatever else that does. */
    virtual void OnLand(const FAHSwing& Swing, AMyFPSPawn* Player, const FVector& At);
    virtual void OnMiss(const FAHSwing& Swing) {}
    /** What it'll try next, from here. Null: nothing it has would reach. */
    virtual const FAHSwing* PickSwing(float Dist);
    const FAHSwing* NextSwing = nullptr;
    FName LastSwing;
    /** How big it is, against somebody ordinary. */
    float Big() const { return FMath::Clamp(AttackRange / 160.f, 0.75f, 1.6f); }
    /** From how far off it starts. */
    float EngageRange() const;
    /** They don't all pile in at once: two at a time, and not in step. */
    bool MayStart() const;
    float RestUntil = -1.f;
    /** Eyes on you, going round you or out of the way. */
    void Hover(float DeltaTime, float Dist, bool bWaiting);
    /** It can see you and it can't get to you: whatever you're behind isn't going to save you. True = it's dealing with it. */
    bool Barge(const FVector& Target, float DeltaTime, float StopDist);
    bool Scramble(const FVector& Dir);
    float HeldUp = 0.f, PushedFor = 0.f, StraightUntil = -1.f, OverUntil = -1.f, OverLean = 0.f;
    void Sidle(const FVector& Dir, float Speed, float DeltaTime);
    void FaceAt(const FVector& Where, float DegreesPerSecond, float DeltaTime);
    /** There you are, on the floor. Whoever did it comes over and has a look; everybody else stops where they are. */
    virtual void StandOver(float DeltaTime, AMyFPSPawn& You);
    /** ...and gets down to do it. Off for anything that couldn't get up again. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Attack")
    bool bBends = true;
    float BentOver = 0.f, StoodOver = 0.f;
    /** How fast that is, on these legs. */
    float SpeedFor(float SpeedScale) const;
public:
    /** Everything that walks goes this much of its own speed: the same share he was slowed down by, so the chases are what they were. */
    static constexpr float WorldPace = 0.78f;
protected:
    bool bSidling = false, bOriented = true, bSideStill = false;
    float SideWay = 1.f, SideUntil = -1.f;
    int32 OwnSeed = 0, StepsHeard[2] = { -1, -1 };
    float ScrapeAt = 0.f;
    /** Called whenever this enemy actually takes damage (after health is reduced). */
    virtual void OnDamaged(float Amount) {}
    virtual void OnDeath();

    // ---- Tuning ----
    UPROPERTY(EditAnywhere, Category = "Enemy|Health")
    float MaxHealth = 100.f;

    UPROPERTY(VisibleInstanceOnly, Category = "Enemy|Health")
    float CurrentHealth = 100.f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Movement")
    float MoveSpeed = 450.f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Patrol")
    float PatrolRadius = 1200.f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Patrol")
    float PatrolAcceptRadius = 120.f;

    /** Seconds before it gives up on a patrol point it can't reach and picks another. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Patrol")
    float PatrolGiveUpTime = 15.f;

    // ---- Ambush: placed for a scare, not a patrol ----
    /** Waits where it was placed until you come close, make a loud noise, hurt it, or WakeEvent fires. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush")
    bool bDormant = false;

    /** Wakes when you're this close (cm). 0 = never by distance. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush", meta = (ClampMin = 0))
    float WakeRadius = 450.f;

    /** ...and only if it can see you then (a husk facing the wall wakes from your torch, not through it). */
    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush")
    bool bWakeNeedsSight = false;

    /** A noise at least this loud at its ear (0..1, 1 = right next to it) wakes it. > 1 = noise never does. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush", meta = (ClampMin = 0))
    float WakeNoiseLoudness = 0.4f;

    /** Named event that wakes it (AEnemy::SendWakeEvent). None = no event. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush")
    FName WakeEvent;

    /** Seconds it stands and screams before the charge (0 = no scream). */
    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush", meta = (ClampMin = 0))
    float ScreamTime = 1.3f;

    /** Speed multiplier for the first seconds of the charge. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush", meta = (ClampMin = 0.5))
    float ChargeSpeedScale = 1.35f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush", meta = (ClampMin = 0))
    float ChargeTime = 3.5f;

    /** While dormant, turns its head and body to watch you whenever it can see you. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush")
    bool bStareWhileDormant = false;

    /** > 0: when you look straight at it for this long while it's dormant, it slips away to RetreatPoint
     *  instead of attacking, and hunts from there. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush", meta = (ClampMin = 0))
    float RetreatWhenWatched = 0.f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush")
    FVector RetreatPoint = FVector::ZeroVector;

    /** Waits lying on the floor (face down in the water); gets up when it wakes (set ScreamTime ~ the get-up). */
    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush")
    bool bLying = false;

    /** On all fours: slower (CrawlSpeedScale), crawl clips. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush")
    bool bCrawler = false;

    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush", meta = (ClampMin = 0.1, ClampMax = 1.5))
    float CrawlSpeedScale = 0.6f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush")
    FString ScreamSound = TEXT("SW_Gaunt_Scream");

    UPROPERTY(EditAnywhere, Category = "Enemy|Ambush", meta = (ClampMin = 0.3, ClampMax = 2.0))
    float ScreamPitch = 0.72f;

    // ---- Eyes ----
    /** How far it can see you when you're well lit (or your torch is on). */
    UPROPERTY(EditAnywhere, Category = "Enemy|Detection")
    float DetectionRadius = 2500.f;

    /** How far it can see you in the dark (no light on you, torch off). */
    UPROPERTY(EditAnywhere, Category = "Enemy|Detection")
    float DarkSightRange = 700.f;

    /** Uses the light the player is standing in (AMyFPSPawn::GetVisibility01). Off = always DetectionRadius. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Detection")
    bool bUseLighting = true;

    /** Half-angle of the vision cone while patrolling / searching (degrees). */
    UPROPERTY(EditAnywhere, Category = "Enemy|Detection", meta = (ClampMin = 10, ClampMax = 180))
    float VisionHalfAngle = 60.f;

    /** Half-angle once it's hunting you (looking about more). */
    UPROPERTY(EditAnywhere, Category = "Enemy|Detection", meta = (ClampMin = 10, ClampMax = 180))
    float AlertVisionHalfAngle = 90.f;

    /** Closer than this it notices you whichever way it's facing. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Detection")
    float CloseSenseRadius = 220.f;

    /** Awareness per second when it can see you (x up to 2 when you're close). 1 = spotted. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Detection", meta = (ClampMin = 0.1))
    float AwarenessGain = 1.8f;

    /** Awareness lost per second when it can't see you. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Detection", meta = (ClampMin = 0.0))
    float AwarenessDecay = 0.3f;

    /** Awareness at which a patrolling enemy stops and comes to check ("what was that?"). */
    UPROPERTY(EditAnywhere, Category = "Enemy|Detection", meta = (ClampMin = 0.05, ClampMax = 0.95))
    float SuspicionLevel = 0.4f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Detection")
    float LoseSightRadius = 3000.f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Detection")
    float GiveUpTime = 4.f;

    /** Needs a clear view of the player to spot them (walls, crates and doors block it).
     *  Untick for the old radius-only detection. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Detection")
    bool bUseLineOfSight = true;

    UPROPERTY(EditAnywhere, Category = "Enemy|Detection")
    float EyeHeight = 60.f;

    // ---- Ears ----
    /** x every noise's range. 0 = deaf. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = 0.0))
    float HearingScale = 1.f;

    /** Noise range through a wall (fraction). */
    UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = 0.0, ClampMax = 1.0))
    float WallMuffle = 0.45f;

    /** It can't pinpoint a sound exactly: error as a fraction of the distance to it. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = 0.0, ClampMax = 0.5))
    float NoiseLocationError = 0.1f;

    // ---- Searching ----
    UPROPERTY(EditAnywhere, Category = "Enemy|Search")
    float SearchDuration = 14.f;

    /** How far from the spot it pokes around. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Search")
    float SearchRadius = 550.f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Search", meta = (ClampMin = 0.1, ClampMax = 1.5))
    float SearchSpeedScale = 0.55f;

    // ---- Attack ----
    UPROPERTY(EditAnywhere, Category = "Enemy|Attack")
    float AttackRange = 160.f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Attack")
    float AttackDamage = 15.f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Attack")
    float AttackCooldown = 1.2f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Prediction")
    float PredictionTime = 0.5f;

    /** How fast the prediction bias corrects towards its own error. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Prediction")
    float LearningRate = 1.5f;

    // ---- Pathfinding ----
    /** Follow NavMesh paths around walls. Without a NavMesh in the level (or unticked) it walks
     *  straight at its target like before. Add one with Tools/add_navmesh_ue58.py. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Pathfinding")
    bool bUseNavMesh = true;

    /** Re-plan when the target has moved this far since the last plan... */
    UPROPERTY(EditAnywhere, Category = "Enemy|Pathfinding", meta = (ClampMin = 10))
    float RepathDistance = 120.f;

    /** ...but not more often than this (seconds)... */
    UPROPERTY(EditAnywhere, Category = "Enemy|Pathfinding", meta = (ClampMin = 0.05))
    float MinRepathInterval = 0.25f;

    /** ...and always at least this often, in case something moved into the way. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Pathfinding", meta = (ClampMin = 0.1))
    float MaxRepathInterval = 1.5f;

    /** A path corner counts as reached within this distance. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Pathfinding", meta = (ClampMin = 10))
    float WaypointAcceptRadius = 60.f;

    /** Draws the current path in the world (green) - handy for testing evidence. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Pathfinding")
    bool bDrawDebugPath = false;

    // ---- Its own footsteps (so you can hear it coming, muffled through walls) ----
    UPROPERTY(EditAnywhere, Category = "Enemy|Audio")
    bool bPlayFootsteps = true;

    UPROPERTY(EditAnywhere, Category = "Enemy|Audio", meta = (ClampMin = 0.0))
    float FootstepVolume = 0.8f;

    /** Lower = heavier. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Audio", meta = (ClampMin = 0.3, ClampMax = 2.0))
    float FootstepPitch = 0.85f;

    /** Distance it can be heard walking (cm). */
    UPROPERTY(EditAnywhere, Category = "Enemy|Audio")
    float FootstepAudibleRange = 2200.f;

    // ---- Its voice (recorded sounds SW_Enemy_Idle/Alert/Attack/Hurt/Death; silent without them) ----
    UPROPERTY(EditAnywhere, Category = "Enemy|Audio")
    bool bHasVoice = true;

    /** 1 = as recorded, lower = bigger. Each one also gets its own small random difference. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Audio", meta = (ClampMin = 0.4, ClampMax = 2.0))
    float VoicePitch = 1.f;

    /** Seconds between noises while it wanders. Hunting, it's about three times as often. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Audio")
    FVector2D VoiceInterval = FVector2D(7.f, 18.f);

    /** Optional death animation (played before ragdoll takes over). */
    UPROPERTY(EditAnywhere, Category = "Enemy|Animation")
    TSoftObjectPtr<UAnimationAsset> DyingAnim;

    /** Which pieces of it are still on. */
    UPROPERTY(VisibleAnywhere, Category = "Enemy|Body")
    TObjectPtr<UAHLimbsComponent> Limbs;
    /** Cuts, holes and bruises (AHWounds.h). */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Body")
    TObjectPtr<UAHWoundsComponent> Wounds;

    /** How far a blade goes in for each point of damage it does (cm); a limb comes off when it's three quarters through. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float BladeDepth = 0.20f;
    /** How much of itself it can grow back: an arm is 1, a leg 1.4, half of one 0.6 of that. Picked between these; when it's gone, what comes off stays off. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    FVector2D RegrowReserve = FVector2D(0.9f, 2.3f);
    /** Where the exact cuts can't be made (no flesh to look at): blade damage one arm / leg takes before it comes off. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float LimbSeverDamage = 24.f;

    /** On the floor without its legs: how hard it drags itself along (cm/s a pull), and how often. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float DragSpeed = 175.f;
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float DragInterval = 1.05f;

    /** MetaHuman body (Husk / Rogue Operator) when one is assembled - visual only (AHMetaHumanBodyComponent.h). */
    UPROPERTY(VisibleAnywhere, Category = "Enemy|Visual")
    TObjectPtr<UAHMetaHumanBodyComponent> HumanBody;

    // ---- Testing (Docs/TEST_ARENA.md) ----
    /** Its hits shove you and knock your aim but never take health. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Testing")
    bool bHarmless = false;

    /** Stands there and takes it: no chasing, no hitting. Still flinches, breaks, gets grabbed and gets up. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Testing")
    bool bPassive = false;

    // ---- Weak points (melee only: bullets have their own zone multipliers, ABullet) ----
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float HeadDamageScale = 2.f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float NeckDamageScale = 1.6f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float LimbDamageScale = 0.65f;

    /** Damage one arm / leg takes before it breaks. A broken arm hangs loose and can't hit; a broken leg
     *  drops it, and it limps from then on. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float LimbBreakDamage = 30.f;

    /** A single blow to the head this hard takes it off its feet. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float HeadKnockdownDamage = 34.f;

    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float BrokenLegSpeedScale = 0.55f;

    /** Can be grabbed, staggered and knocked down. Off for things far too strong for that. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    bool bGrabbable = true;

    /** Joint strength of the living ragdoll at full tone (angular drive towards the animation). */
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float MuscleStrength = 900.f;

    /** Hitting a wall / floor / table slower than this (cm/s) does nothing. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float SlamMinSpeed = 230.f;

    /** Damage per 100 cm/s above that, for the torso (head x2.2, limbs x0.35). */
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float SlamDamagePer100 = 6.f;

    /** Yaw of the head from the hips in the stand-up clip's first frame, relative to the way the actor faces. */
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float GetUpHeadYaw = 170.f;

    EAHBodyState BodyState = EAHBodyState::Animated;
    float StaggerUntil = -1.f;
    float LastStaggerTime = -1000.f;
    float Stun = 0.f;
    float MuscleTone = 1.f;
    float ArmInjury[2] = { 0.f, 0.f };   // left, right
    float LegInjury[2] = { 0.f, 0.f };
    bool bArmBroken[2] = { false, false };
    bool bLegBroken[2] = { false, false };

    /** Joints of the living ragdoll pulling towards the animated pose (made when it's needed). */
    UPROPERTY(Transient)
    TObjectPtr<UPhysicalAnimationComponent> Muscles;

    void TickBody(float DeltaTime);
    void TickLimbs(float DeltaTime);
    void DragAlong(float DeltaTime);
    void Smear(const FVector& From, const FVector& Way);
    float DragPhase = 0.f, DragFront = 0.f, DragUp = 0.f, DragBite = -1.f;
    bool bDragTucked = false;
    FVector DragPlant = FVector::ZeroVector, LastSmear = FVector(1.e6f);
    /** Bodies of whatever is missing touch nothing. After every change of what's simulating. */
    void ApplyMissingLimbs();
    /** A blade goes in, just there: opens it up (AHWounds.h). False if it can't be done here. */
    struct FSliced { bool bThrough = false, bHead = false; EAHLimb Limb = static_cast<EAHLimb>(0); FVector N = FVector::ZeroVector, Near = FVector::ZeroVector; float D = 0.f; };
    bool Slice(const FHitResult& Hit, const FVector& Dir, float Raw, const class AMeleeWeapon* Blade, FSliced& Out);
    bool FinishCut(const FSliced& Cut, const FVector& Dir, AActor* By);
    /** The belly's open and it isn't staying in there. */
    void SpillGuts(int32 Which, const FVector& Along, float Half, AActor* By);
    /** Clean through the neck. That one it doesn't live through. */
    bool LoseHead(const FAHCut& Cut, const FVector& Near, const FVector& Dir, AActor* By);
    void TickNeck(float DeltaTime);
    UPROPERTY(Transient)
    TObjectPtr<class UAHFleshPiece> NeckStump;
    float NeckSince = 0.f, NeckSpurt = 0.f, NeckFed = 0.f;
    UPROPERTY(Transient)
    TObjectPtr<class UAHGutsComponent> Guts;
    float CameApartAt = -100.f;
    /** What a blow leaves on the skin, and in the air. */
    void Mark(const FHitResult& Hit, const FVector& Dir, float Amount, AActor* By);
    /** A blade in an arm or a leg: does it go through? True if that took it off. */
    bool Chop(EAHHitZone Zone, float Amount, float Sever, const FHitResult& Hit, const FVector& Dir, AActor* By);
    float ChopInjury[4] = { 0.f, 0.f, 0.f, 0.f };     // arm l, arm r, leg l, leg r
    float NextDrag = 0.f;
    int32 DragSide = 0;
    void ReactToBlow(EAHHitZone Zone, float Amount, const FVector& Dir, bool bMelee);
    bool StartBodyPhysics();
    void GiveMuscles();
    void SlackenJoints(float Drag);
    /** Seconds since it went. */
    float SlackFor = 10.f, HoldDown = 0.f, FallFrom = 0.f;
public:
    /** For ah.DieTest: which of the things that happen to the dead are left out (1 the speed limit on turning, 2 what's done to the legs, 4 the drag, 8 the push, 16 shins that don't collide). */
    int32 DieWithout = 0;
protected:
    /** How it was going when it died. */
    FVector DyingWay = FVector::ZeroVector;
    void BeginGetUp(bool bStanding);
    void FinishGetUp();
    void ApplyBrokenArms();
    float ZoneDamageScale(EAHHitZone Zone) const;
    void SetMuscleTone(float Tone);

    void FeelForStops(float DeltaTime);
    void TakeSlam(const FHitResult& Hit, float Into, EAHHitZone Zone, FName Bone);
    UFUNCTION()
    void OnBodyHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
        FVector NormalImpulse, const FHitResult& Hit);

    bool bBodyPhysics = false;
    bool bRecoverStanding = false;
    bool bClawAtHand = false;
    float HeldFacing = 1.f;      // +1: it was taken from the front and turns to face you, -1: from behind
    FVector HolderHand = FVector::ZeroVector;
    TWeakObjectPtr<AActor> BodyHolder;
    FTransform MeshRest = FTransform::Identity;
    float DownUntil = 0.f;
    float GetUpUntil = 0.f;
    float AppliedTone = -1.f;
    float NextThrash = 0.f;
    float LastSlamTime = -1000.f;
    float LastBowlTime = -1000.f;
    FName HeadBone, ChestBone, PelvisBone, HandBone[2];
    float BodyPhysicsSince = -100.f;     // going limp jolts every joint: no slam counts for a moment after
    FVector PeakVel[3] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };      // the same, a frame or two ago
    FVector TrackedVel[3] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };   // head, chest, hips

    // ---- Runtime ----
    UPROPERTY()
    APawn* PlayerPawn = nullptr;

    EAIState State = EAIState::Patrol;
    bool bDead = false;

    FVector SpawnLocation = FVector::ZeroVector;
    FVector CurrentPatrolTarget = FVector::ZeroVector;
    float PatrolTargetTime = 0.f;

    FVector LastSeenPlayerLocation = FVector::ZeroVector;
    float LastSeenTime = -1000.f;
    float LastAttackTime = -1000.f;

    FVector LastObservedPlayerPos = FVector::ZeroVector;
    FVector PlayerVelocityEstimate = FVector::ZeroVector;
    FVector PredictionBias = FVector::ZeroVector;
    FVector LastPrediction = FVector::ZeroVector;
    bool bHasObservation = false;

    float Awareness = 0.f;

    // Search state
    FVector SearchCenter = FVector::ZeroVector;
    FVector SearchPoint = FVector::ZeroVector;
    bool bSearchUrgent = false;
    bool bSearchReachedCenter = false;
    float SearchEndTime = 0.f;
    float SearchLegStartTime = 0.f;
    float SearchLookUntil = 0.f;
    float SearchLookYaw = 0.f;
    float LastHeardTime = -1000.f;
    float LastHeardLoudness = 0.f;

    // ambush runtime
    bool bDormantNow = false;
    float ScreamUntil = -1.f;
    float ChargeUntil = -1.f;
    float WatchedTime = 0.f;
    float BaseMoveSpeed = 0.f;
    float LastHitTime = -1000.f;
    void TickDormant(float DeltaTime);

    // cold
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float FrozenSeconds = 8.f;
    UPROPERTY(EditAnywhere, Category = "Enemy|Body")
    float FrozenDamageScale = 2.6f;
    float Cold = 0.f, FrozenUntil = -1.f;
    /** Stiff as it is, or not any more. */
    virtual void SetStiff(bool bStiff);
    void TickCold(float DeltaTime);
    /** Its head can come right up to your eyes, but not through them. */
    void KeepOutOfYourHead(float DeltaTime);
    UPROPERTY(Transient)
    TObjectPtr<class UMaterialInterface> WornBefore;

private:
    void EnableRagdoll();
    FTimerHandle TimerHandle_Ragdoll;

    void UpdateFootsteps(float DeltaTime);
    void UpdateVoice();
    /** Says one of <Prefix>_01... from its mouth. Unless bInterrupt, only if it isn't already making a noise. */
    void Voice(const TCHAR* Prefix, float Volume, float Range, bool bInterrupt = false);
    float NextVoiceTime = -1.f;
    float VoiceBusyUntil = -1.f;
    float VoiceOwnPitch = 1.f;
    void DrawDebugSenses() const;
    float StepDistance = 0.f;

    // ---- Path following (see MoveTowards) ----
    /** Plans a path to Target into PathPoints. False = no NavMesh / no route (caller goes direct). */
    bool PlanPath(const FVector& Target);
    void ClearPath();
    /** Remaining distance along the path from MyLoc, via PathPoints[PathIndex]. */
    float RemainingPathLength(const FVector& MyLoc) const;

    TArray<FVector> PathPoints;
    int32 PathIndex = 0;
    FVector PathGoal = FVector::ZeroVector;
    float PathPlannedTime = -1000.f;
    bool bHasPath = false;
    bool bWarnedNoNavMesh = false;
};
