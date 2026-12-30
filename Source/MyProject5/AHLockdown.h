// AHLockdown.h
// The first floor: lockdown (Docs/LOCKDOWN.md). Where they sealed it, from the inside. The big door wants three things: power, a code and an order.
// Then it takes four minutes, and everything hears it.
//
//   UAHStory         what's followed you up from floor to floor: how many arms you've torn off, and what you've eaten
//   AAHLockdown      the floor itself: which rooms can hear you, what the door still wants, the tannoy, and the four minutes
//   AAHBigDoor       the way out. Two leaves, a clock, and four digits to set
//   AAHShutter       across the main road. They stop for you. They don't stop for anybody else
//   AAHDeskSwitch    Control's desk: five shutters, the lights, the rain and the guns
//   AAHOrderKey      two of them, fourteen metres apart. They spring back. Wedge one. A hand will do
//   AAHPowerSwitch   the turbine hall. It spits, then it's quiet. Count
//   AAHPhone         it's you, on the other end. It's how you die, unless you do something else
//   AAHWireBox       cut it, and he can't hear you in that room
//   AAHBarricade     a doorway, and up to five planks. AAHTimber is where the planks are
//   AAHSentry        one of Control's guns
//   AAHLockThing     a wedge, a syringe, a bolt, a paper: small things you press F at
//   AAHGarden        the sun, the birds, and whoever that is on the sky
// Who's here: AHLast.h. Built by Tools/build_lockdown_ue59.py from Tools/lockdown_layout.py.

#pragma once

#include "CoreMinimal.h"
#include "AHBadLights.h"
#include "AHInteractable.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AHLockdown.generated.h"

class AEnemy;
class UBoxComponent;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;

UCLASS()
class MYPROJECT5_API UAHStory : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    static UAHStory* Get(const UObject* Context);
    /** Your own, torn off. All of them, since you woke up. */
    int32 Arms = 0;
    int32 Eaten = 0;
};

UENUM(BlueprintType)
enum class EAHDeskKind : uint8
{
    Shutter,
    Lights,
    Rain,
    Guns
};

UENUM(BlueprintType)
enum class EAHLockThingKind : uint8
{
    Wedge,          // a doorstop. Or a length of the Announcer
    Syringe,        // for your left arm, and then for him
    Bolt,           // on the front door
    Orders,         // papers, in the order they're drawn in Orders.png
    TheLock,
    Calls,
    Rota,
    HoldShut        // the other way it can end
};

UCLASS()
class MYPROJECT5_API AAHLockdown : public AActor
{
    GENERATED_BODY()

public:
    AAHLockdown();
    virtual void Tick(float DeltaTime) override;
    static AAHLockdown* Get(const UObject* Context);
    /** AEnemy::ReportNoise tells it. It tells whoever's listening. */
    static void Overheard(const UObject* Context, const FVector& Where, float Range, const AActor* NoiseMaker);

    // ---- what the door wants
    bool HasPower() const { return bPower; }
    bool HasCode() const { return bCode; }
    bool HasOrder() const { return bOrder; }
    bool IsReady() const { return bPower && bCode && bOrder; }
    void GivePower();
    void GiveOrder();
    /** Four digits. True if they're right. */
    bool TryCode(const int32 (&Set)[4]);
    FString StillWants() const;
    /** For coming back to (AHMemory.h). */
    void Keep(TMap<FName, int32>& Out) const;
    void Back(const TMap<FName, int32>& In);

    // ---- the four minutes
    void Begin();
    bool IsOpening() const { return Left >= 0.f; }
    /** Seconds to go. */
    float GetLeft() const { return FMath::Max(0.f, Left); }
    static constexpr float Minutes = 240.f;
    void WalkOut();
    void HoldShut();

    // ---- who can hear what
    int32 RoomAt(const FVector& Where) const;
    FString RoomName(int32 i) const { return RoomNames.IsValidIndex(i) ? RoomNames[i] : FString(); }
    void CutWire(const FString& Room);
    int32 WiresLeft() const;
    bool HasRoomInside(const FString& Room, const FVector& Where) const { return RoomName(RoomAt(Where)) == Room; }

    // ---- from the desk
    bool IsDark() const { return Dark > 0.f; }
    bool IsRaining() const { return Rain > 0.f; }
    bool AreGunsOn() const { return bGuns; }
    void Throw(EAHDeskKind Which);
    /** How far off a Warden can see just now: the lights are out, or it's raining. */
    float SightScale() const { return IsDark() ? 0.16f : IsRaining() ? 0.6f : 1.f; }

    // ---- in your pockets
    int32 Wedges = 0, Planks = 0;
    bool bPoisoned = false;
    /** The Wardens put a plate over wherever the last one was killed. 0 head, 1 body, 2 limbs: how many times. */
    int32 Plates[3] = { 0, 0, 0 };
    void Learned(int32 Where);

    void Tannoy(const TCHAR* Sound, const FString& Line, float Seconds, float Volume = 1.f) const;
    void Say(const FString& Line, float Seconds) const;
    void Paper(EAHLockThingKind Which, TArray<FString>& Lines) const;
    void Try(const TArray<FString>& Args);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lockdown")
    TArray<FString> RoomNames;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lockdown")
    TArray<FVector> RoomMin;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lockdown")
    TArray<FVector> RoomMax;
    /** Where more Wardens come in from, once it's opening. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lockdown")
    TArray<FVector> WaysIn;
    /** The voice that reads the numbers. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lockdown")
    FVector Reader = FVector::ZeroVector;
    /** The lift she comes up in, at the floor, and the middle of the way out. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lockdown")
    FVector Cargo = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lockdown")
    FVector WayOut = FVector::ZeroVector;

protected:
    virtual void BeginPlay() override;

private:
    void TickNumbers(float T);
    void TickSiege(float Dt, float T);
    void TickCargo(float Dt);
    void Finish(const TArray<FString>& Lines);
    UPROPERTY(VisibleAnywhere, Category = "Lockdown")
    TObjectPtr<UStaticMeshComponent> Platform;
    UPROPERTY(VisibleAnywhere, Category = "Lockdown")
    TObjectPtr<UStaticMeshComponent> Gate;
    FAHLightSet Power, Alarm, Road;
    TSet<FString> Cut;
    TArray<FString> Ending;
    int32 Code[4] = { 0, 0, 0, 0 };
    float Left = -1.f, Dark = 0.f, Rain = 0.f, NextNumber = 0.f, NextWave = 0.f, NextDrop = 0.f, NextTell = 0.f, NextTrip = 0.f, NextLine = 0.f, Lift = 0.f, NextBang = 0.f, PowerUp = 0.f;
    int32 Number = 0, Waves = 0, EndLine = 0;
    bool bPower = false, bCode = false, bOrder = false, bGuns = false, bGreeted = false, bCargo = false, bBoss = false, bOver = false, bWentOut = false, bYours = false;
};

/** Origin: the middle of the opening, on the floor. Local +X is into the lock. */
UCLASS()
class MYPROJECT5_API AAHBigDoor : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHBigDoor();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;
    /** The gap (cm). */
    float GetGap() const { return Gap; }
    /** For good. */
    void Shut() { bHeld = true; }

private:
    void Show(int32 A, int32 B, int32 C, int32 D);
    UPROPERTY(VisibleAnywhere, Category = "Door")
    TObjectPtr<USceneComponent> Root;
    UPROPERTY(VisibleAnywhere, Category = "Door")
    TArray<TObjectPtr<UStaticMeshComponent>> Leaves;
    UPROPERTY(VisibleAnywhere, Category = "Door")
    TArray<TObjectPtr<UStaticMeshComponent>> Clock;
    UPROPERTY(VisibleAnywhere, Category = "Door")
    TObjectPtr<UPointLightComponent> Glow;
    UPROPERTY()
    TArray<TObjectPtr<class UStaticMesh>> Digits;
    int32 Shown[4] = { -1, -1, -1, -1 };
    float Gap = 0.f, NextGroan = 0.f;
    bool bHeld = false;
};

/** One of the four digits: F turns it on by one. */
UCLASS()
class MYPROJECT5_API AAHDial : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHDial();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dial")
    int32 Place = 0;
    int32 Value = 0;

private:
    void Show();
    UPROPERTY(VisibleAnywhere, Category = "Dial")
    TObjectPtr<UBoxComponent> Reach;
    UPROPERTY(VisibleAnywhere, Category = "Dial")
    TObjectPtr<UStaticMeshComponent> Digit;
};

/** Origin: the middle of the hole, on the floor. The road goes along local X. */
UCLASS()
class MYPROJECT5_API AAHShutter : public AActor
{
    GENERATED_BODY()

public:
    AAHShutter();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    void Go(bool bDown, bool bFast = false);
    bool IsDown() const { return bWantDown; }
    /** Let go of: it comes down in a third of a second, on whatever's there. The third call. */
    void Drop();
    void SetTrap(bool bOn) { bTrap = bOn; Near = 0.f; }

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shutter")
    FString Named = TEXT("Bay_B");
    /** Of the hole (cm). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shutter")
    float Width = 696.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shutter")
    bool bStartDown = false;

protected:
    virtual void BeginPlay() override;

private:
    void Place();
    void Settle();
    void Crush();
    UPROPERTY(VisibleAnywhere, Category = "Shutter")
    TObjectPtr<USceneComponent> Root;
    UPROPERTY(VisibleAnywhere, Category = "Shutter")
    TObjectPtr<UStaticMeshComponent> Curtain;
    float Up = 1.f, NextRattle = 0.f, Near = 0.f, Speed = 0.f, BackUp = 0.f;
    bool bWantDown = false, bTrap = false, bFalling = false, bHurt = false;
};

UCLASS()
class MYPROJECT5_API AAHDeskSwitch : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHDeskSwitch();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch")
    EAHDeskKind What = EAHDeskKind::Shutter;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch")
    TObjectPtr<AAHShutter> Shutter;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch")
    FString Named = TEXT("the road");

private:
    bool IsOn() const;
    UPROPERTY(VisibleAnywhere, Category = "Switch")
    TObjectPtr<UBoxComponent> Reach;
    UPROPERTY(VisibleAnywhere, Category = "Switch")
    TObjectPtr<UStaticMeshComponent> Stick;
    UPROPERTY(VisibleAnywhere, Category = "Switch")
    TObjectPtr<UPointLightComponent> Lamp;
    float Lean = 0.f;
};

/** Origin: on the wall at the lock itself, facing local -Y. */
UCLASS()
class MYPROJECT5_API AAHOrderKey : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHOrderKey();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;
    bool IsTurned() const { return Turned > 0.f || bWedged; }

private:
    UPROPERTY(VisibleAnywhere, Category = "Key")
    TObjectPtr<UBoxComponent> Reach;
    UPROPERTY(VisibleAnywhere, Category = "Key")
    TObjectPtr<UStaticMeshComponent> Key;
    UPROPERTY(VisibleAnywhere, Category = "Key")
    TObjectPtr<UPointLightComponent> Lamp;
    float Turned = 0.f, Angle = 0.f;
    int32 Tries = 0;
    bool bWedged = false, bHand = false;
};

/** Origin: the blades' hinge, on the board, facing local -Y. */
UCLASS()
class MYPROJECT5_API AAHPowerSwitch : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHPowerSwitch();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;
    void WasThrown() { bOn = true; }

private:
    bool IsSpitting() const;
    UPROPERTY(VisibleAnywhere, Category = "Switch")
    TObjectPtr<UBoxComponent> Reach;
    UPROPERTY(VisibleAnywhere, Category = "Switch")
    TObjectPtr<UStaticMeshComponent> Blades;
    UPROPERTY(VisibleAnywhere, Category = "Switch")
    TObjectPtr<UPointLightComponent> Arc;
    float Clock = 0.f, Thrown = 0.f, NextSpark = 0.f;
    bool bOn = false;
};

/** Origin: on the desk. */
UCLASS()
class MYPROJECT5_API AAHPhone : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHPhone();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;
    void Ring();
    bool IsRinging() const { return Ringing > 0.f; }
    /** That one's been and gone. */
    void HasRung();

    /** 0: the shutter. 1: the lamp. 2: the switch. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Phone")
    int32 Call = 0;
    /** What's going to do it: the shutter, or the lamp. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Phone")
    TObjectPtr<AActor> Doing;

private:
    void Arm();
    void TickLamp(float Dt);
    UPROPERTY(VisibleAnywhere, Category = "Phone")
    TObjectPtr<UStaticMeshComponent> Body;
    UPROPERTY(VisibleAnywhere, Category = "Phone")
    TObjectPtr<UStaticMeshComponent> Handset;
    UPROPERTY(VisibleAnywhere, Category = "Phone")
    TObjectPtr<UPointLightComponent> Lamp;
    TWeakObjectPtr<AMyFPSPawn> Listener;
    float Ringing = 0.f, NextRing = 0.f, NextLine = 0.f, Under = 0.f, Falling = -1.f, FallFrom = 0.f;
    int32 Line = -1;
    bool bRung = false, bArmed = false, bFell = false;
};

UCLASS()
class MYPROJECT5_API AAHWireBox : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHWireBox();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wire")
    FString Room;
    bool IsCut() const { return bCut; }
    void WasCut();

private:
    UPROPERTY(VisibleAnywhere, Category = "Wire")
    TObjectPtr<UStaticMeshComponent> Box;
    UPROPERTY(VisibleAnywhere, Category = "Wire")
    TObjectPtr<UPointLightComponent> Lamp;
    bool bCut = false;
};

/** Origin: the middle of the doorway, on the floor, on the lock's face of the wall. Local -Y is into the lock. */
UCLASS()
class MYPROJECT5_API AAHBarricade : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHBarricade();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;
    int32 GetPlanks() const { return Up; }
    void Lose(AActor* By);

private:
    void Show();
    UPROPERTY(VisibleAnywhere, Category = "Planks")
    TObjectPtr<UBoxComponent> Reach;
    UPROPERTY(VisibleAnywhere, Category = "Planks")
    TObjectPtr<UStaticMeshComponent> Wood;
    UPROPERTY(VisibleAnywhere, Category = "Planks")
    TObjectPtr<UBoxComponent> Block;
    int32 Up = 0;
    float NextShove = 0.f, Shoved = 0.f, Shake = 0.f;
};

UCLASS()
class MYPROJECT5_API AAHTimber : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHTimber();
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

private:
    UPROPERTY(VisibleAnywhere, Category = "Planks")
    TObjectPtr<UBoxComponent> Reach;
};

/** Looks along local +X to begin with. */
UCLASS()
class MYPROJECT5_API AAHSentry : public AActor
{
    GENERATED_BODY()

public:
    AAHSentry();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    UPROPERTY(EditAnywhere, Category = "Gun")
    int32 Rounds = 260;
    UPROPERTY(EditAnywhere, Category = "Gun")
    float Range = 2400.f;

private:
    void Fire(AEnemy* At);
    UPROPERTY(VisibleAnywhere, Category = "Gun")
    TObjectPtr<UStaticMeshComponent> Legs;
    UPROPERTY(VisibleAnywhere, Category = "Gun")
    TObjectPtr<UStaticMeshComponent> Gun;
    UPROPERTY(VisibleAnywhere, Category = "Gun")
    TObjectPtr<UPointLightComponent> Flash;
    TWeakObjectPtr<AEnemy> Mark;
    float Yaw = 0.f, Pitch = 0.f, NextLook = 0.f, NextShot = 0.f, Clock = 0.f;
    int32 Burst = 0;
};

UCLASS()
class MYPROJECT5_API AAHLockThing : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHLockThing();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Thing")
    EAHLockThingKind What = EAHLockThingKind::Wedge;
    /** The front door, for its bolt. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Thing")
    TObjectPtr<AActor> Of;

private:
    UPROPERTY(VisibleAnywhere, Category = "Thing")
    TObjectPtr<UBoxComponent> Reach;
    UPROPERTY(VisibleAnywhere, Category = "Thing")
    TObjectPtr<UStaticMeshComponent> Mesh;
    TArray<FString> Lines;
    TWeakObjectPtr<AMyFPSPawn> User_;
    int32 Next = 0;
    float NextLine = 0.f;
};

UCLASS()
class MYPROJECT5_API AAHGarden : public AActor
{
    GENERATED_BODY()

public:
    AAHGarden();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    /** Its rail, from one end to the other. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Garden")
    TArray<FVector> Rail;
    /** Where he is on the sky, further off to nearer (his feet). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Garden")
    TArray<FVector> ManAt;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Garden")
    float ManYaw = -90.f;
    /** The tape machine, and the boxes the birds are in. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Garden")
    FVector Tape = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Garden")
    TArray<FVector> Boxes;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Garden")
    float Day = 150.f;

protected:
    virtual void BeginPlay() override;

private:
    void Place();
    UPROPERTY(VisibleAnywhere, Category = "Garden")
    TObjectPtr<UStaticMeshComponent> Sun;
    UPROPERTY(VisibleAnywhere, Category = "Garden")
    TObjectPtr<USpotLightComponent> Shine;
    UPROPERTY(VisibleAnywhere, Category = "Garden")
    TObjectPtr<UStaticMeshComponent> Man;
    UPROPERTY()
    TArray<TObjectPtr<class UStaticMesh>> Men;
    float Along = 0.3f, NextBird = 0.f, NextLoop = 0.f, Unseen = 0.f, Clock = 0.f, NextSqueak = 0.f;
    int32 Step = 0, Bird = 0;
    bool bSeen = false, bBack = false, bTold = false;
};
