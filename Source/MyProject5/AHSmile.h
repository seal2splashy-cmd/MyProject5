// AHSmile.h
// The smiling woman. Black suit, white gloves, a surgical mask, and a question.
//
// How she works
//  - First she's only in the glass: behind you in the mirrors, never in the room. Every time you look away and back she's nearer.
//  - Then she isn't in the glass any more. She's in the room, and she asks if she's beautiful.
//  - You answer with your head. Shake it and she comes for you with the shears. Nod, and she takes the mask off and asks again.
//    Nod again and she makes your mouth match hers. Say nothing, run or hurt her, and it's the shears.
//  - What she wants is somebody like her. Hold X with her in front of you and pull your own mouth open: she stops, she laughs, she goes.
//  - Nothing kills her. Hurting her only makes her quicker. She never blinks.
//  - She remembers what you told her for as long as the game runs (Remembers()), and she's a bit bloodier every time.
//
// There are no animations: every bone is placed here each frame, like AAHTeke. Feet stay where they're put, arms are worked out from the
// hands, the head and eyes are always on you, and the hair hangs and swings (Verlet).
// Mesh: Tools/smile/ + Tools/smile_ue59.py. Without it she's a capsule that still plays the same.

#pragma once

#include "CoreMinimal.h"
#include "AEnemy.h"
#include "AHSmile.generated.h"

class AAHMirror;
class AMyFPSPawn;
class UMaterialInstanceDynamic;
class UPoseableMeshComponent;

UENUM(BlueprintType)
enum class EAHSmileMood : uint8
{
    Away,           // not here at all
    InGlass,        // only in the mirrors
    Standing,       // in the room, waiting for you to look at her
    Asking,         // masked: "Am I beautiful?"
    Unmasking,
    AskingAgain,    // "Even like this?"
    Cutting,        // the shears
    Marking,        // she has your face in her hands
    Watching,       // you're pulling your mouth open: she's seen it
    Pleased,        // and now you're the same
};

UENUM(BlueprintType)
enum class EAHSmileAnswer : uint8 { None, Yes, No, Same };

/** What passed between you, for as long as the game's running. */
struct FAHSmileMemory
{
    int32 Met = 0;
    EAHSmileAnswer Said = EAHSmileAnswer::None;
    bool bMarkedYou = false;
};

UCLASS()
class MYPROJECT5_API AAHSmile : public AEnemy
{
    GENERATED_BODY()

public:
    AAHSmile();

    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker) override {}

    /** Half the size of the room she keeps to (cm), round where she was placed. */
    UPROPERTY(EditAnywhere, Category = "Smile")
    FVector RoomHalf = FVector(185.f, 285.f, 200.f);
    /** Where she likes to be when she steps out of the glass (from where she was placed, cm): between you and the way out. */
    UPROPERTY(EditAnywhere, Category = "Smile")
    FVector DoorPoint = FVector(-90.f, 225.f, 0.f);
    /** Starts with the mirrors when you come in. Off: only when something calls Come(). */
    UPROPERTY(EditAnywhere, Category = "Smile")
    bool bWaitsInGlass = true;
    /** Not in the glass after this long in the room with her: she comes out anyway. */
    UPROPERTY(EditAnywhere, Category = "Smile")
    float Patience = 32.f;

    UFUNCTION(BlueprintPure, Category = "Smile")
    EAHSmileMood GetMood() const { return Mood; }
    /** Straight into the room, in front of you (story, testing). */
    UFUNCTION(BlueprintCallable, Category = "Smile")
    void Come(bool bThroughTheGlass = false);
    UFUNCTION(BlueprintCallable, Category = "Smile")
    void Leave(bool bPleased);
    /** For testing: answers for you. */
    UFUNCTION(BlueprintCallable, Category = "Smile")
    void Answer(EAHSmileAnswer What);
    static FAHSmileMemory& Remembers();
    FVector GetFacePoint() const { return FaceAt; }

    UPROPERTY(EditAnywhere, Category = "Smile")
    float WalkingSpeed = 95.f;
    UPROPERTY(EditAnywhere, Category = "Smile")
    float CuttingSpeed = 250.f;
    /** Added for every hurt you do her. */
    UPROPERTY(EditAnywhere, Category = "Smile")
    float AngerSpeed = 38.f;
    UPROPERTY(EditAnywhere, Category = "Smile")
    float ShearsDamage = 24.f;
    UPROPERTY(EditAnywhere, Category = "Smile")
    float MarkingDamage = 48.f;
    /** How long you have to answer. */
    UPROPERTY(EditAnywhere, Category = "Smile")
    float AnswerSeconds = 9.f;

protected:
    virtual void BeginPlay() override;
    virtual void HandleState_Patrol(float DeltaTime) override { Think(DeltaTime); }
    virtual void HandleState_Chase(float DeltaTime) override { Think(DeltaTime); }
    virtual void HandleState_Attack(float DeltaTime) override { Think(DeltaTime); }
    virtual void HandleState_Search(float DeltaTime) override { Think(DeltaTime); }

private:
    void Think(float DeltaTime);
    void ThinkInGlass(float DeltaTime, AMyFPSPawn* You);
    void SetMood(EAHSmileMood New);
    float MoodTime() const;
    void Say(const TCHAR* Sound, const FString& Line, float Seconds, float Volume = 1.f);
    /** Which way she can be seen: not at all, only in mirrors, or properly. */
    void Show(int32 How);
    bool InRoom(const FVector& Where, float Spare = 0.f) const;
    /** Inside the room, and not in the furniture. */
    FVector KeepInRoom(const FVector& Where) const;
    /** How squarely you're looking at her face: 1 = right at it. */
    float YouFace(const AMyFPSPawn* You) const;
    /** Her face would be in one of the mirrors, from where your eyes are, with her feet there. */
    bool SeenInGlass(const AMyFPSPawn* You, const FVector& Feet, const AAHMirror** Which = nullptr) const;
    void PlaceAt(const FVector& Feet, float Yaw);
    /** The room's lights go for this long. */
    void Dark(float Seconds);
    void Snip(float Volume);
    /** Straight to you, round what's in the way and over what's come down. */
    void GoTo(const FVector& Target, float DeltaTime, float StopDist);
    void Stab(AMyFPSPawn* You, const FVector& At);

    UPROPERTY(VisibleInstanceOnly, Category = "Smile")
    EAHSmileMood Mood = EAHSmileMood::Away;
    float MoodSince = 0.f;
    FVector Home = FVector::ZeroVector;
    float InRoomFor = 0.f, SeenFor = 0.f, UnseenFor = 0.f, AwayUntil = 0.f, FacedFor = 0.f;
    int32 Nearer = 0, Asked = 0, Hurts = 0;
    bool bSaid = false, bHinted = false, bStruck = false;
    float NextSnip = 0.f, StabAt = -10.f, NextStab = 0.f, LostFor = 0.f, DarkUntil = -1.f, WatchedFrom = 0.f, UnmaskFrom = 0.f;
    bool bGoLeft = false;
    struct FLit { TWeakObjectPtr<class ULightComponent> Light; bool bWas = true; };
    TArray<FLit> Lit;
    UPROPERTY(Transient)
    TArray<TObjectPtr<AAHMirror>> Mirrors;

    // ---- Body
    UPROPERTY(VisibleAnywhere, Category = "Smile")
    TObjectPtr<UPoseableMeshComponent> Body;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> SuitLook;

    struct FStrand
    {
        TArray<int32> Bones;
        TArray<FVector> P, Was;             // one more than there are bones
        TArray<float> Length;
        TArray<float> Room;                 // how big each thing it lies against may be, for this one
        FVector Hook = FVector::ZeroVector;
    };
    struct FFoot
    {
        FVector At = FVector::ZeroVector, From = FVector::ZeroVector, To = FVector::ZeroVector;
        float Phase = 1.f, Seconds = 0.5f, Yaw = 0.f, YawFrom = 0.f, YawTo = 0.f;
    };
    bool BuildBody();
    void Animate(float DeltaTime);
    void MoveFeet(float DeltaTime, const FVector& Ground, const FVector& Fwd, const FVector& Left, const FVector& Vel);
    void Swing(FStrand& S, float Dt, float Part, const TArray<FQuat>& Q, const TArray<FVector>& P);
    float FloorUnder(const FVector& P) const;

    TArray<FVector> Rest;
    TArray<FQuat> RestTurn;
    TArray<int32> Up;
    TMap<FName, int32> Index;
    TArray<FStrand> Strands;
    FFoot Feet[2];                          // 0 left, 1 right
    FVector Facing = FVector::ForwardVector, Gaze = FVector::ForwardVector, FaceAt = FVector::ZeroVector, LastGround = FVector::ZeroVector;
    FVector HandAt[2] = { FVector::ZeroVector, FVector::ZeroVector };       // in her own space: forward, left, up from between her shoulders
    float FloorZ = 0.f, Clock = 0.f, Jaw = 0.f, Tilt = 0.f, Blades = 0.f, SnipAt = -10.f, MaskOff = 0.f, Lean = 0.f, HipSway = 0.f, Bob = 0.f, Grip = 0.f;
    int32 LastFoot = 0;
    bool bPlaced = false, bMasked = true;
};
