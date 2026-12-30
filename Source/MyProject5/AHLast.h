// AHLast.h
// Who's on the last floor (Docs/LOCKDOWN.md). The floor itself is AHLockdown.h.
//
//   AAHWarden      armoured, and it learns (ASmartEnemy). Kill one and the rest put a plate over wherever you did it. Their visors are no good in the dark
//   AAHOmen        never touches anybody. Where it's looking, something terrible happens within the minute
//   AAHAnnouncer   hears through every speaker, and tells the Wardens. Cut every wire and he comes down to look for himself
//   AAHZero        Patient Zero. Whatever touches him, he keeps. Give him an arm with something in it
//   AAHLooker      they're all looking at the same spot (AAHGaze), and it moves. Stand in it and it's you they're looking at
//   AAHVisitor     outside the front door. They ask very nicely. Don't
//   AAHBehind      what you left behind: as many arms as you've torn off. It wants putting back together
// Bodies: Tools/lockdown_people (not in the repo). The Omen, the Announcer, Zero and what you left behind have their own bones (AAHBeast).

#pragma once

#include "CoreMinimal.h"
#include "AHKept.h"
#include "AHTenants.h"
#include "ASmartEnemy.h"
#include "AHLast.generated.h"

class AAHTornLimb;
class USpotLightComponent;
class UStaticMeshComponent;

UCLASS()
class MYPROJECT5_API AAHWarden : public ASmartEnemy
{
    GENERATED_BODY()

public:
    AAHWarden();
    virtual void PostInitializeComponents() override;
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    /** Over the radio: he's there. */
    void Told(const FVector& Where);

    /** Its beat (world, cm). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warden")
    TArray<FVector> Beat;

protected:
    virtual void BeginPlay() override;
    virtual void HandleState_Patrol(float DeltaTime) override;
    virtual void OnDeath() override;
    virtual FString GetQTablePath() const override;
    virtual const FAHSwing* PickSwing(float Dist) override;
    virtual bool GetPlace(FVector& OutWhere) const override;
    virtual void OnTell(const FAHSwing& Swing) override;

private:
    /** The other one that's after you, if there is one. */
    AAHWarden* Mate() const;
    void GiveBaton();
    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> Baton;
    float Sight = 2500.f, NextRadio = 0.f, NextWord = 0.f, Pause = 0.f;
    int32 Leg = 0, LastWhere = 1;
};

UCLASS()
class MYPROJECT5_API AAHOmen : public AAHBeast
{
    GENERATED_BODY()

public:
    AAHOmen();
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    /** Now, under wherever it is. */
    void Doom();

    /** Where it can sit (its feet, world, cm). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Omen")
    TArray<FVector> Perches;

protected:
    virtual void BeginPlay() override;
    virtual void Think(float Dt) override;
    virtual void Animate(float Dt) override;
    virtual FString LegBone(int32 Leg, int32 Part) const override { return FString::Printf(TEXT("leg_%s_%d"), Leg == 1 ? TEXT("l") : TEXT("r"), Part); }

private:
    void Fly(int32 To);
    int32 Choose() const;
    FVector From = FVector::ZeroVector, Goal = FVector::ZeroVector, Feet = FVector::ZeroVector;
    float Wings = 0.f, Flap = 0.f, Way = 1.f, Long = 1.f, DoomAt = 1.e9f, NextFall = 0.f, Leave = 0.f;
    int32 On = INDEX_NONE;
    bool bTold = false, bWarned = false;
};

UCLASS()
class MYPROJECT5_API AAHAnnouncer : public AAHBeast
{
    GENERATED_BODY()

public:
    AAHAnnouncer();
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker) override;
    void HeardInRoom(const FVector& Where, const FString& Room, const FString& Said);
    void ComeDown();

protected:
    virtual void BeginPlay() override;
    virtual void Think(float Dt) override;
    virtual void Pose(float Dt, const FTransform& W, float V) override;
    virtual void Animate(float Dt) override;
    virtual FString LegBone(int32 Leg, int32 Part) const override { return FString::Printf(TEXT("leg_%s_%d"), Leg == 1 ? TEXT("l") : TEXT("r"), Part); }

private:
    void Shout(AMyFPSPawn* Player);
    float Up = 0.f, Health = 420.f, NextSay = 0.f, Swing = -1.f, Winding = -1.f, NextShout = 0.f, NextBlow = 0.f, HeardAt = -100.f, NextHum = 0.f, Neckward = 0.f;
    FVector Heard = FVector::ZeroVector, Going = FVector::ZeroVector;
    bool bComing = false, bHit = false;
};

UCLASS()
class MYPROJECT5_API AAHZero : public AAHBeast
{
    GENERATED_BODY()

public:
    AAHZero();
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

protected:
    virtual void Think(float Dt) override;
    virtual void Pose(float Dt, const FTransform& W, float V) override;
    virtual FString LegBone(int32 Leg, int32 Part) const override { return FString::Printf(TEXT("leg_%s_%d"), Leg == 1 ? TEXT("l") : TEXT("r"), Part); }

private:
    void Take(AMyFPSPawn* Player);
    /** Open arms, all four of them; two on your shoulders; and then the other two find something to do. Seconds in, below 0: not yet. */
    float Taking = -1.f, Wide = 0.f, Tug = 0.f;
    bool bHas = false, bToldHold = false;
    void Embrace(AMyFPSPawn* Player, float Dist, float Dt);
    float Reach = 0.f, NextTake = 0.f, Sick = -1.f, NextMoan = 0.f, SeenAt = -100.f, Chewing = 0.f;
    FVector Last = FVector::ZeroVector, Bed = FVector::ZeroVector;
    int32 Kept = 0;
};

/** The spot. */
UCLASS()
class MYPROJECT5_API AAHGaze : public AActor
{
    GENERATED_BODY()

public:
    AAHGaze();
    virtual void Tick(float DeltaTime) override;
    FVector Spot() const { return GetActorLocation(); }
    bool IsOnYou() const { return OnYou > 0.f; }
    void Provoke();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gaze")
    FVector AreaMin = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gaze")
    FVector AreaMax = FVector::ZeroVector;

private:
    UPROPERTY(VisibleAnywhere, Category = "Gaze")
    TObjectPtr<USpotLightComponent> Pale;
    FVector Going = FVector::ZeroVector;
    float OnYou = 0.f, Rest = 0.f, In = 0.f;
};

UCLASS()
class MYPROJECT5_API AAHLooker : public AAHTenant
{
    GENERATED_BODY()

public:
    AAHLooker();
    virtual void PostInitializeComponents() override;
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker) override {}
    /** 0 a man, 1 a woman, 2 somebody old. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Looker")
    int32 Kind = 0;
    virtual bool GetGaze(FVector& OutAt) const override;

protected:
    virtual void BeginPlay() override;
    virtual void OnTell(const FAHSwing& Swing) override;

private:
    FVector Stood = FVector::ZeroVector;
    bool bOn = false;
    float NextSigh = 0.f;
};

UCLASS()
class MYPROJECT5_API AAHVisitor : public AAHTenant
{
    GENERATED_BODY()

public:
    AAHVisitor();
    virtual void PostInitializeComponents() override;
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker) override;
    /** If it isn't bolted. */
    void LetYourselfIn();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visitor")
    bool bWoman = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visitor")
    TObjectPtr<AActor> Door;

protected:
    virtual void BeginPlay() override;
    virtual void OnTell(const FAHSwing& Swing) override;
    virtual void OnHold(AMyFPSPawn* Player, float DeltaTime) override;

private:
    float NextAsk = 0.f, Thanks = -1.f, Squeezed = 0.f;
    int32 Line = 0;
    bool bIn = false, bOffered = false;
};

UCLASS()
class MYPROJECT5_API AAHBehind : public AAHBeast
{
    GENERATED_BODY()

public:
    AAHBehind();
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

protected:
    virtual void BeginPlay() override;
    virtual void Think(float Dt) override;
    virtual void Pose(float Dt, const FTransform& W, float V) override;
    virtual void Animate(float Dt) override;

private:
    AAHTornLimb* FindArm(float Within) const;
    void Slam();
    void DropLeg();
    TWeakObjectPtr<AAHTornLimb> Arm;
    float Health = 700.f, Whole = 700.f, Blow = -1.f, NextBlow = 0.f, Putting = 0.f, NextVoice = 0.f, NextRepath = 0.f;
    int32 Gone = 0;
    TArray<bool> bLost;
    bool bTold = false, bLanded = false;
};
