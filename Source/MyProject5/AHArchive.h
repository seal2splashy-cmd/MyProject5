// AHArchive.h
// The fourth floor: the archive (Docs/ARCHIVE.md). A hundred vaults, each with something in it and a bit of where it came from. Four stand open and
// empty, and the lift won't move until three of them have been shut on whoever lives there.
//
//   AAHArchive     who's home, who isn't, the lamps on the register's board, which card's a lie, and where you've been (the Fetch wants to know)
//   AAHVault       one of the four doors. It takes five seconds to shut, it can be heard all over the floor, and anybody in the way gets a shoulder in it
//   AAHVaultLever  shuts it. There's one by the door and one in the passage behind: go in the front, out of the back, and pull it
//   AAHLure        what they like: a lantern, a bucket, a bell. One at a time, in your left hand. F puts it down, V throws it
//   AAHNote       cards on the doors, and what the old registrar wrote. Hers are signed
//   AAHScale       how many people you weigh
// Who lives here: AHKept.h. Built by Tools/build_archive_ue59.py from Tools/archive_layout.py.

#pragma once

#include "CoreMinimal.h"
#include "AHInteractable.h"
#include "AHArchive.generated.h"

class AAHVault;
class AAHKept;
class AEnemy;
class UBoxComponent;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EAHOwner : uint8
{
    Shuck,
    Rawhead,
    Caller,
    Fetch,
    None
};

UENUM(BlueprintType)
enum class EAHLureKind : uint8
{
    Lantern,
    Blood,
    Bell
};

UENUM(BlueprintType)
enum class EAHNoteKind : uint8
{
    Shuck,          // the cards on the doors, in the order of EAHOwner
    Rawhead,
    Caller,
    Fetch,
    Hush,
    Ledger,         // on the register's desk: whose signature to look for
    Index,          // a drawer left open: the true card, whichever that is tonight
    Yours           // in the reading room
};

UCLASS()
class MYPROJECT5_API AAHArchive : public AActor
{
    GENERATED_BODY()

public:
    AAHArchive();
    virtual void Tick(float DeltaTime) override;

    static AAHArchive* Get(const UObject* Context);
    static constexpr int32 Wanted = 3;

    UFUNCTION(BlueprintPure, Category = "Archive")
    int32 CountHome() const;
    UFUNCTION(BlueprintPure, Category = "Archive")
    bool IsHome(EAHOwner Who) const { return Home[static_cast<int32>(Who) & 3]; }
    void Shut(EAHOwner Who, bool bIn);
    /** For coming back to (AHMemory.h). */
    void Keep(TMap<FName, int32>& Out) const;
    void Back(const TMap<FName, int32>& In);
    /** Three of them are in. */
    UFUNCTION(BlueprintPure, Category = "Archive")
    bool CanLeave() const { return CountHome() >= Wanted; }

    AAHVault* VaultOf(EAHOwner Who) const;
    /** What a paper says, a line at a time. */
    void Read(EAHNoteKind Which, TArray<FString>& Lines) const;
    EAHOwner GetLiar() const { return Liar; }

    struct FStep { float When = 0.f; FVector Feet = FVector::ZeroVector; float Yaw = 0.f, Pitch = 0.f, Tall = 161.f; };
    /** Where you were, this many seconds ago. False if you hadn't got here yet. */
    bool Ago(float Seconds, FStep& Out) const;
    /** For testing: everything it can do. */
    void Try(const TArray<FString>& Args);

protected:
    virtual void BeginPlay() override;

    /** Where the board's four lamps are, in the order of EAHOwner (world, cm). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Archive")
    TArray<FVector> BoardLamps;

private:
    void Tannoy(const TCHAR* Sound, const FString& Line, float Seconds) const;
    void ShowLamps();
    UPROPERTY(VisibleAnywhere, Category = "Archive")
    TArray<TObjectPtr<UPointLightComponent>> Lamps;
    UPROPERTY(VisibleAnywhere, Category = "Archive")
    TArray<TObjectPtr<UStaticMeshComponent>> Bulbs;
    TArray<FStep> Path;
    bool Home[4] = { false, false, false, false };
    EAHOwner Liar = EAHOwner::Rawhead;
    float NextStep = 0.f, Blink = 0.f, NextThump = 0.f;
    bool bGreeted = false;
};

/** Origin: the middle of the doorway, on the floor. The hall's on local -Y. */
UCLASS()
class MYPROJECT5_API AAHVault : public AActor
{
    GENERATED_BODY()

public:
    AAHVault();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;

    /** The lever. */
    void Throw();
    /** For testing: shut, this moment. */
    void SlamNow();
    /** It was shut already, with whoever it's for in it. */
    void WasDone();
    bool IsShut() const { return Alpha <= 0.f; }
    bool IsMoving() const { return !FMath::IsNearlyEqual(Alpha, Goal); }
    bool IsWantedShut() const { return Goal <= 0.f; }
    /** The right one's in there. It stays shut. */
    bool IsDone() const { return bDone; }
    bool Holds(const FVector& Where) const;
    FVector Middle() const { return (RoomMin + RoomMax) * 0.5; }
    /** The step outside it. */
    FVector Doorstep(float Out = 260.f) const { return GetActorLocation() - GetActorRightVector() * Out; }

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vault")
    EAHOwner Whose = EAHOwner::Shuck;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vault")
    int32 Number = 9;
    /** The room behind it (world, cm). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vault")
    FVector RoomMin = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vault")
    FVector RoomMax = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vault")
    bool bStartShut = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vault")
    float OpenAngle = 104.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vault")
    float ShutSeconds = 5.f;

protected:
    virtual void BeginPlay() override;

private:
    void Place();
    void Settle();
    UPROPERTY(VisibleAnywhere, Category = "Vault")
    TObjectPtr<USceneComponent> Root;
    UPROPERTY(VisibleAnywhere, Category = "Vault")
    TObjectPtr<UStaticMeshComponent> Leaf;
    UPROPERTY(VisibleAnywhere, Category = "Vault")
    TObjectPtr<UPointLightComponent> Lamp;
    float Alpha = 1.f, Goal = 1.f, NextGroan = 0.f, NextThump = 0.f, Forced = 0.f;
    bool bDone = false;
};

UCLASS()
class MYPROJECT5_API AAHVaultLever : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHVaultLever();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vault")
    TObjectPtr<AAHVault> Vault;

private:
    UPROPERTY(VisibleAnywhere, Category = "Vault")
    TObjectPtr<UStaticMeshComponent> Box;
    UPROPERTY(VisibleAnywhere, Category = "Vault")
    TObjectPtr<UStaticMeshComponent> Arm;
    UPROPERTY(VisibleAnywhere, Category = "Vault")
    TObjectPtr<UPointLightComponent> Lamp;
    float Angle = 0.f;
};

UCLASS()
class MYPROJECT5_API AAHLure : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHLure();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

    // ---- in your hand (the pawn calls these)
    void Hold(const FVector& At, const FRotator& Turned);
    void LetGo(const FVector& Vel, AActor* By);
    /** Where your fingers go: the handle. */
    FVector Handle() const;
    bool IsHeld() const { return bHeld; }

    /** It's still worth coming for: lit, or not licked clean. */
    bool IsGood() const { return Kind == EAHLureKind::Lantern ? bLit : Kind == EAHLureKind::Blood ? Full > 0.f : true; }
    /** Somebody's drinking it. */
    void Drink(float Amount) { Full = FMath::Max(0.f, Full - Amount); }
    void Ring(float Loud);
    void PutOut();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lure")
    EAHLureKind Kind = EAHLureKind::Lantern;
    /** A lantern nobody's lit yet. Picking it up does. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lure")
    bool bStartOut = false;

protected:
    virtual void BeginPlay() override;

private:
    UFUNCTION()
    void OnHit(UPrimitiveComponent* Comp, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit);
    void SetLoose(bool bLoose);
    void ShowFlame();
    UPROPERTY()
    TObjectPtr<UMaterialInterface> Burning;
    int32 FlameSlot = 0;
    /** All that shows of it: what collides is a box. */
    UPROPERTY(VisibleAnywhere, Category = "Lure")
    TObjectPtr<UBoxComponent> Shape;
    UPROPERTY(VisibleAnywhere, Category = "Lure")
    TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(VisibleAnywhere, Category = "Lure")
    TObjectPtr<UPointLightComponent> Flame;
    TWeakObjectPtr<AActor> Holder;
    FVector Was = FVector::ZeroVector, Swing = FVector::ZeroVector, SwingVel = FVector::ZeroVector;
    float Full = 1.f, NextDrip = 0.f, NextRing = 0.f, LastNoise = -10.f, Seed = 0.f, Lumens = 900.f;
    bool bHeld = false, bLit = true, bSpilt = false;
};

UCLASS()
class MYPROJECT5_API AAHNote : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHNote();
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Paper")
    EAHNoteKind Which = EAHNoteKind::Shuck;
    UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Paper")
    TObjectPtr<UBoxComponent> Reach;

private:
    TArray<FString> Lines;
    TWeakObjectPtr<AMyFPSPawn> Reader;
    int32 Next = 0;
    float NextLine = 0.f;
};

/** Origin: the middle of the platform, on the floor. The dial's on local +Y, facing -Y. */
UCLASS()
class MYPROJECT5_API AAHScale : public AActor
{
    GENERATED_BODY()

public:
    AAHScale();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    float GetReading() const { return Shown; }

private:
    UPROPERTY(VisibleAnywhere, Category = "Scale")
    TObjectPtr<USceneComponent> Root;
    UPROPERTY(VisibleAnywhere, Category = "Scale")
    TObjectPtr<UStaticMeshComponent> Needle;
    float Shown = 0.f, Vel = 0.f, Before = 0.f;
};
