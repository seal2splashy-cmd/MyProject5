// AHTenants.h
// The ones in the quarters who don't keep the hours (Docs/FLOORS.md, Docs/QUARTERS.md). The residents are AHResident.h.
//
//   AAHLodger       lives in the wardrobes. He's in the last one you turned your back on. Shut him in and hurt what he's in
//   AAHWardrobe     the wardrobes: any of them can have him in it, and his is never quite shut
//   AAHDrowned      under the baths. Wade in and she's quick; stand near the edge and she'll have you in. Let the water out and she's nothing much
//   AAHRedBlue      the voice in the next cubicle: which paper would you like? AAHPaper is the two rolls, and the chain
//   AAHKnocker      knee-high, in the crawl ways, on nobody's side but not against you. They knock before something happens
//   AAHHatMan       a man-shaped place where there isn't anything. He's only there when it's dark, and he comes nearer when you look
//   AAHWheeledMirror  on the dance floor. Two mirrors that face each other go on for ever, and that's a long way for him to go
// Bodies: Tools/quarters_people/ (not in the repo; without them these are husks, and nobody has a hat).

#pragma once

#include "CoreMinimal.h"
#include "AEnemy.h"
#include "AHInteractable.h"
#include "AHTenants.generated.h"

class AAHBaths;
class AAHLodger;
class UBoxComponent;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** What they have in common: a body of their own, and a way of being folded up. */
UCLASS(Abstract)
class MYPROJECT5_API AAHTenant : public AEnemy
{
    GENERATED_BODY()

public:
    AAHTenant();
    virtual void PostInitializeComponents() override;

protected:
    /** SKM_AH_Q_<this> */
    FString Wearing;
    FString Folder = TEXT("Quarters/SKM_AH_Q_");

    AMyFPSPawn* You() const;
    /** Within so many degrees of the middle of your view, and nothing in the way. */
    bool IsSeen(const FVector& Where, float Degrees, const AActor* Through = nullptr) const;
    /** 1, 1, 1 = as made. Width, depth, height. */
    void Fold(const FVector& Size);
    /** Out of the world, or back in it. */
    void PutAway(bool bAway, bool bHide);
    void Pace(float Speed);
    /** It knows where you are, and that's that. */
    void Hunt(float Burst);
    void Say(const TCHAR* Sound, const FString& Line, float Seconds, const FVector& Where, float Volume = 1.f);
    float Clock() const;
};

UCLASS()
class MYPROJECT5_API AAHWardrobe : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHWardrobe();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

    void SetAjar(bool bOpen);
    bool IsAjar() const { return bAjar; }
    void Rattle(float Seconds) { Shaking = Seconds; SetActorTickEnabled(true); }
    /** Where somebody inside it stands, and where they'd come out (its floor, cm). */
    FVector Inside() const;
    FVector Outside() const;
    FVector Facing() const;
    /** Two metres of wood, and it was never fixed to the wall. */
    void PullOver(AMyFPSPawn* By);
    bool IsDown() const { return Toppling >= 0.f; }

    UPROPERTY(EditAnywhere, Category = "Wardrobe")
    bool bAjar = false;
    TWeakObjectPtr<AAHLodger> Who;

private:
    UPROPERTY(VisibleAnywhere, Category = "Wardrobe")
    TObjectPtr<UStaticMeshComponent> Wood;
    UPROPERTY()
    TObjectPtr<UStaticMesh> Shut;
    UPROPERTY()
    TObjectPtr<UStaticMesh> Open;
    float Shaking = 0.f, NextBang = 0.f, Toppling = -1.f, TopplingSpeed = 0.f;
    bool bLanded = false;
    /** Somebody'd be under it. */
    bool IsAnybodyUnder() const;
    void TickTopple(float DeltaTime);
};

UCLASS()
class MYPROJECT5_API AAHLodger : public AAHTenant
{
    GENERATED_BODY()

public:
    AAHLodger();
    virtual void Tick(float DeltaTime) override;

    bool IsIn(const AAHWardrobe* It) const { return Stage != EStage::Out && Home.Get() == It; }
    void ShutIn();
    void HurtThrough(float Amount, AController* By, AActor* With);
    /** Now. */
    void ComeOut();
    bool IsShutIn() const { return Stage == EStage::Shut; }

protected:
    virtual void BeginPlay() override;
    virtual void OnTell(const FAHSwing& Swing) override;
    virtual void OnHold(AMyFPSPawn* Player, float DeltaTime) override;

    /** Seconds before he'll move house again. */
    UPROPERTY(EditAnywhere, Category = "Lodger")
    float Restless = 13.f;
    UPROPERTY(EditAnywhere, Category = "Lodger")
    float HoldSeconds = 9.f;

private:
    enum class EStage : uint8 { In, Shut, Out };
    void MoveTo(AAHWardrobe* It);
    AAHWardrobe* Choose(float From, float To, bool bBehind) const;

    EStage Stage = EStage::In;
    TWeakObjectPtr<AAHWardrobe> Home;
    TArray<TWeakObjectPtr<AAHWardrobe>> Rooms;
    float Since = 0.f, NextThink = 0.f, Near = 0.f, Looked = 0.f, Lost = 0.f, Unfold = 1.f, Moved = 0.f, Choked = 0.f, Peeking = -1.f;
};

UCLASS()
class MYPROJECT5_API AAHDrowned : public AAHTenant
{
    GENERATED_BODY()

public:
    AAHDrowned();
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

protected:
    /** How far from the edge she can reach (cm). */
    UPROPERTY(EditAnywhere, Category = "Drowned")
    float Reach = 165.f;
    UPROPERTY(EditAnywhere, Category = "Drowned")
    float WetSpeed = 330.f;
    UPROPERTY(EditAnywhere, Category = "Drowned")
    float DrySpeed = 85.f;

private:
    /** That place, but in the water. */
    FVector InWater(const AAHBaths* Baths, const FVector& Where, float Margin) const;

    /** The top of her this far over the surface (below 0: under it), as far as the floor lets her. */
    void Rise(float Over, float Deep, float DeltaTime);

    float Wind = 0.f, Pull = 0.f, NextGrab = 0.f, NextStroll = 0.f, NextRipple = 0.f, NextFall = 0.f, Sunk = 0.f;
    FVector Stroll = FVector::ZeroVector, PullTo = FVector::ZeroVector;
    bool bBeached = false;
};

UENUM(BlueprintType)
enum class EAHPaperKind : uint8
{
    Red,
    Blue,
    Chain
};

/** Nothing to look at: the rolls and the chain are part of the cubicle. This is what you reach for. */
UCLASS()
class MYPROJECT5_API AAHPaper : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHPaper();
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Paper")
    EAHPaperKind Which = EAHPaperKind::Red;

private:
    UPROPERTY(VisibleAnywhere, Category = "Paper")
    TObjectPtr<UBoxComponent> Box;
};

/** Place him where he'd come out: in front of the cubicle that's shut. */
UCLASS()
class MYPROJECT5_API AAHRedBlue : public AAHTenant
{
    GENERATED_BODY()

public:
    AAHRedBlue();
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

    static AAHRedBlue* Get(const UObject* World);
    bool IsAsking() const { return Stage == EStage::Asking; }
    void Answer(EAHPaperKind What);

    /** The cubicles where he asks (world, on the floor). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Paper")
    TArray<FVector> AskIn;

protected:
    virtual void BeginPlay() override;
    UPROPERTY(EditAnywhere, Category = "Paper")
    float WaitSeconds = 15.f;

private:
    enum class EStage : uint8 { Quiet, Asking, Paying, Coming, Out, Done };
    void Go(EStage New);

    EStage Stage = EStage::Quiet;
    EAHPaperKind Took = EAHPaperKind::Red;
    float Since = 0.f, In = 0.f, NextCut = 0.f, Unfold = 1.f;
    bool bAgain = false, bSoaked = false, bLeft = false;
    FVector Ask = FVector::ZeroVector;
};

UCLASS()
class MYPROJECT5_API AAHKnocker : public AAHTenant
{
    GENERATED_BODY()

public:
    AAHKnocker();
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

    /** Knock so many times in the wall nearest you: the one closest does it, if any of them are left. */
    static void Warn(const UObject* World, int32 Knocks);

    /** The other end of its run. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knocker")
    FVector FarEnd = FVector::ZeroVector;

protected:
    virtual void BeginPlay() override;

private:
    UPROPERTY(VisibleAnywhere, Category = "Knocker")
    TObjectPtr<UPointLightComponent> Flame;
    FVector NearEnd = FVector::ZeroVector, Going = FVector::ZeroVector, KnockAt = FVector::ZeroVector;
    float NextKnock = 0.f, NextIdle = 6.f, FlameSeed = 0.f;
    int32 KnocksLeft = 0;
    bool bRunning = false, bOut = false;
};

UCLASS()
class MYPROJECT5_API AAHWheeledMirror : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHWheeledMirror();
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;
    FVector Facing() const;

private:
    UPROPERTY(VisibleAnywhere, Category = "Mirror")
    TObjectPtr<UStaticMeshComponent> Glass;
    float ToYaw = 0.f;
    bool bTurning = false;
};

UCLASS()
class MYPROJECT5_API AAHHatMan : public AActor
{
    GENERATED_BODY()

public:
    AAHHatMan();
    virtual void Tick(float DeltaTime) override;
    /** Come and stand somewhere now (for testing). */
    void Appear();
    bool IsHere() const { return bHere; }

protected:
    virtual void BeginPlay() override;
    UPROPERTY(EditAnywhere, Category = "Hat")
    float Damage = 38.f;
    /** How long you can look before he's nearer. */
    UPROPERTY(EditAnywhere, Category = "Hat")
    float LookSeconds = 0.75f;

private:
    void Leave(float Rest);
    void Step(AMyFPSPawn* You);
    bool Stand(AMyFPSPawn* You);
    /** Between two mirrors that face each other. */
    bool IsCaught() const;
    void TickCaught(float DeltaTime);

    UPROPERTY(VisibleAnywhere, Category = "Hat")
    TObjectPtr<UStaticMeshComponent> Him;
    /** And him, and him, and him. */
    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> Again;

    TArray<FVector> Doorways;
    bool bHere = false, bCaught = false, bGone = false, bHinted = false;
    float Rest = 9.f, Looked = 0.f, Ignored = 0.f, Blink = 0.f, CaughtFor = 0.f;
    FVector Along = FVector::ForwardVector;
};
