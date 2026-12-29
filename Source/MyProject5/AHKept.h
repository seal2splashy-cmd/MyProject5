// AHKept.h
// Who's kept in the archive (Docs/ARCHIVE.md). The archive itself is AHArchive.h.
//
//   AAHKept      what the four have in common: you can put them down but not out, they won't touch the iron doors, and they each belong in a vault
//   AAHShuck     Black Shuck. One eye. It only finds what's lit: you, with your torch on, or a lantern on the floor
//   AAHRawhead   made of whatever was left over. Follows blood: yours, or a bucket of somebody's
//   AAHCaller    hasn't a face, has a horn. Comes to sounds, and gives you your own ones back from somewhere you aren't
//   AAHFetch     you, a few seconds behind. It does what you did. If you wait for it, it catches you up. Hurt it and it's you that's hurt
//   AAHBorrowed  a guard. He'll walk round with you. He weighs two
//   AAHHush      in the cage. Nothing near it makes a sound. Let it out and it follows you; or it'll do to eat, once
// Shuck and the Hush have their own bones (FAHChoirBody, AAHBeast). Bodies: Tools/archive_people (not in the repo).

#pragma once

#include "CoreMinimal.h"
#include "AHArchive.h"
#include "AHChoir.h"
#include "AHTenants.h"
#include "AHKept.generated.h"

class UAHSelfBodyComponent;
class UCapsuleComponent;
class UMaterialInterface;
class UPoseableMeshComponent;
class USphereComponent;

/** Something on four legs. +Y is ahead in the mesh. */
UCLASS(Abstract)
class MYPROJECT5_API AAHBeast : public AEnemy
{
    GENERATED_BODY()

public:
    AAHBeast();
    virtual void Tick(float DeltaTime) override;
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker) override {}
    virtual bool CanEatFrom() const override { return false; }
    FVector HeadAt() const;

protected:
    virtual void BeginPlay() override;
    /** What it wants, once a frame, before it's drawn. */
    virtual void Think(float Dt) {}
    void Go(const FVector& To, float Dt, float Speed, float Stop = 60.f);
    void Stand(float Dt);
    AMyFPSPawn* You() const;
    float FloorAt(const FVector& At) const;
    float Now() const { return Clock; }

    FString Bones;
    FString PawSound = TEXT("SW_A_Paw");
    float HalfTall = 80.f, PawLoud = 0.5f, PawPitch = 1.f;

    // ---- how it's holding itself (Think sets these; they're all eased)
    /** Degrees: the neck down (+), the head's pitch, its yaw towards something, the jaw. */
    float NeckDown = 0.f, HeadDown = 0.f, Look = 0.f, Jaw = 0.f;
    /** Cm lower at the front, and all over. */
    float Bow = 0.f, Low = 0.f;
    float TailUp = 0.f, TailWag = 0.f, Pant = 0.f, Flinch = 0.f;
    /** 0..1 over on its side. */
    float Fall = 0.f;
    void LookAt(const FVector& World);
    /** Cm, for anything that has to bend to get through a door: its height (0: it doesn't), the lowest it can go, and how much of that's its knees. */
    float Tall = 0.f, Tightest = 200.f, Knees = 0.f;
    /** 0..1, how far down it is. */
    float Stoop = 0.f;

    UPROPERTY(VisibleAnywhere, Category = "Beast")
    TObjectPtr<UPoseableMeshComponent> Hide;
    /** What a shot or a blow lands on: chest, haunches, head. */
    UPROPERTY(VisibleAnywhere, Category = "Beast")
    TArray<TObjectPtr<USphereComponent>> Hits;
    FAHChoirBody Body;
    bool bReady = false, bDown = false;
    float Clock = 0.f, Seed = 0.f;

    // ---- for things with some other number of legs (AHLast.h)
    int32 LegCount = 4;
    FString FrontBone = TEXT("front"), BackBone = TEXT("back");
    /** How big it is, against how it was made. */
    float Grown = 1.f;
    /** Steps: how long they take, against a dog's; how many feet can be off the floor at once (0: as a dog). */
    float StepScale = 1.f, StepHigh = 1.f;
    int32 FeetUp = 0;
    /** Hip, knee, ankle (1 to 3) of each leg, from 1. */
    virtual FString LegBone(int32 Leg, int32 Part) const { return FString::Printf(TEXT("leg_%d_%d"), Leg, Part); }
    /** Everything but the legs, in the mesh's own space. */
    virtual void Pose(float Dt, const FTransform& W, float V);
    virtual void Animate(float Dt);
    void Walk(float Dt, const FTransform& T, const FVector& Vel);
    void PlaceLegs(const FTransform& T);
    TArray<FAHChoirLeg> Legs;
    int32 Front = INDEX_NONE, Back = INDEX_NONE, Neck = INDEX_NONE, Head = INDEX_NONE, JawBone = INDEX_NONE, Tail[3] = { INDEX_NONE, INDEX_NONE, INDEX_NONE };
    float LegLong = 100.f, FacingYaw = 0.f, FloorZ = 0.f, Turn = 0.f, Side = 1.f;
    float ENeck = 0.f, EHead = 0.f, ELook = 0.f, EJaw = 0.f, EBow = 0.f, ELow = 0.f, ETail = 0.f;
    FVector Lag = FVector::ZeroVector;
};

UCLASS()
class MYPROJECT5_API AAHShuck : public AAHBeast
{
    GENERATED_BODY()

public:
    AAHShuck();
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    bool IsHome() const { return bHome; }
    void GoHome();

protected:
    virtual void BeginPlay() override;
    virtual void Think(float Dt) override;

    /** How far off it sees something that's lit (cm). */
    UPROPERTY(EditAnywhere, Category = "Shuck")
    float SightRange = 3800.f;
    UPROPERTY(EditAnywhere, Category = "Shuck")
    float RunSpeed = 610.f;

private:
    /** You've a light on you, or you're standing in one. */
    bool IsLit(const AMyFPSPawn* Player) const;
    void Bite(const FVector& At);
    /** Head down, a growl you can feel in your knees, and then its teeth. */
    void Snap(bool bThenHunt);
    enum class EMood : uint8 { Prowl, Lamp, Stare, Hunt, Snap, Leap, Away };
    void Set(EMood New, float InFor);
    UPROPERTY(VisibleAnywhere, Category = "Shuck")
    TObjectPtr<class UPointLightComponent> Eye;
    EMood Mood = EMood::Prowl;
    TWeakObjectPtr<AAHLure> Lamp;
    FVector Going = FVector::ZeroVector, LastLit = FVector::ZeroVector, LeapTo = FVector::ZeroVector;
    float Since = 0.f, For = 0.f, NextLook = 0.f, NextBreath = 0.f, NextBite = 0.f, NextHowl = 0.f, LitAt = -100.f, Hurt = 0.f, Bump = 0.f, LeapAt = -1.f;
    bool bHome = false, bSees = false, bBit = false, bTold = false, bThenHunts = false;
};

UCLASS()
class MYPROJECT5_API AAHHush : public AAHBeast
{
    GENERATED_BODY()

public:
    AAHHush();
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    virtual bool CanEatFrom() const override { return bDown && Eaten < 4; }
    virtual EAHMeat GetMeat() const override { return EAHMeat::Hush; }

    /** How far a noise made there really carries: nothing gets out of the quiet round it, and nothing you do is loud once you've eaten it. */
    static float Overheard(const UObject* Context, const FVector& Where, float Range, const AActor* NoiseMaker);
    bool IsOut() const { return bOut; }

    UPROPERTY(EditAnywhere, Category = "Hush")
    float QuietRange = 700.f;

protected:
    virtual void Think(float Dt) override;

private:
    FVector Going = FVector::ZeroVector, Cage = FVector::ZeroVector;
    float NextGo = 0.f, Health = 55.f, Shy = 0.f, Trust = 0.f, NextTell = 0.f, Low01 = 0.f;
    bool bOut = false, bTold = false;
};

/** On the husks' bones. */
UCLASS(Abstract)
class MYPROJECT5_API AAHKept : public AAHTenant
{
    GENERATED_BODY()

public:
    AAHKept();
    virtual void Tick(float DeltaTime) override;
    bool IsHome() const { return bHome; }
    virtual void GoHome();
    EAHOwner WhoAmI() const { return Who; }

protected:
    virtual void BeginPlay() override;
    /** It doesn't. It lies there for a while. */
    virtual void OnDeath() override;
    /** A lure of this kind it could get to, the nearest. */
    AAHLure* FindLure(EAHLureKind Kind, float Within) const;

    EAHOwner Who = EAHOwner::Rawhead;
    UPROPERTY(EditAnywhere, Category = "Kept")
    float LiesFor = 18.f;
    bool bHome = false;
    float NextBang = 0.f;
};

UCLASS()
class MYPROJECT5_API AAHRawhead : public AAHKept
{
    GENERATED_BODY()

public:
    AAHRawhead();
    virtual void Tick(float DeltaTime) override;

protected:
    virtual void PerformAttack() override;
    virtual void HandleState_Patrol(float DeltaTime) override;
    virtual void OnTell(const FAHSwing& Swing) override;
    virtual void OnLand(const FAHSwing& Swing, AMyFPSPawn* Player, const FVector& At) override;
    virtual void OnMiss(const FAHSwing& Swing) override;
    virtual void OnOpen(float DeltaTime) override;
    virtual const FAHSwing* PickSwing(float Dist) override;
    /** How far off it can smell a cut (cm). */
    UPROPERTY(EditAnywhere, Category = "Rawhead")
    float BloodRange = 4200.f;

private:
    TWeakObjectPtr<AAHLure> Bucket;
    float Bleeding = 0.f, LastWell = 1.f, NextSniff = 0.f, NextLick = 0.f, NextLaugh = 0.f, Spinning = 0.f;
    bool bTold = false, bToldBack = false, bReeled = false;
};

UCLASS()
class MYPROJECT5_API AAHCaller : public AAHKept
{
    GENERATED_BODY()

public:
    AAHCaller();
    virtual void Tick(float DeltaTime) override;
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker) override;

protected:
    virtual void PerformAttack() override;
    virtual void OnTell(const FAHSwing& Swing) override;

private:
    void Call(bool bLoud);
    void Shout();
    FVector Horn() const;
    float NextCall = 0.f, NextShout = 0.f, HeardShot = -100.f, HeardStep = -100.f, HeardBell = -100.f, HeardDoor = -100.f, Winding = 0.f;
    bool bTold = false;
};

UCLASS()
class MYPROJECT5_API AAHFetch : public AAHKept
{
    GENERATED_BODY()

public:
    AAHFetch();
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker) override {}
    virtual void GoHome() override;
    virtual bool CanEatFrom() const override { return false; }
    bool IsUp() const { return bUp; }
    /** It gets off the table. */
    void GetUp();

protected:
    virtual void BeginPlay() override;
    /** Seconds behind you. */
    UPROPERTY(EditAnywhere, Category = "Fetch")
    float Behind = 8.f;

private:
    /** It walks the way you do. There's no clip for that, so it's worked out. */
    void Stride(float Dt, const FVector& Vel);
    UPROPERTY(VisibleAnywhere, Category = "Fetch")
    TObjectPtr<UAHSelfBodyComponent> Self;
    UPROPERTY(VisibleAnywhere, Category = "Fetch")
    TObjectPtr<UCapsuleComponent> Flesh;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> Worn;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> OwnSkin;
    FVector Carry = FVector::ZeroVector;
    float Phase = 0.f, Tall = 161.f, Nod = 0.f, WantTall = 161.f, WantNod = 0.f;
    bool bUp = false, bTold = false;
    float Away = 0.f, NextBreath = 0.f, Touched = -100.f, NextDoor = 0.f;
};

UCLASS()
class MYPROJECT5_API AAHBorrowed : public AAHTenant
{
    GENERATED_BODY()

public:
    AAHBorrowed();
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker) override;
    /** He weighs two. */
    void Found();
    bool IsFound() const { return bFound; }

protected:
    virtual void BeginPlay() override;

private:
    float NextLine = 0.f, BackTurned = 0.f, Walked = 0.f, NextStep = 0.f;
    int32 Line = 0;
    bool bMet = false, bFound = false, bTold = false;
};
