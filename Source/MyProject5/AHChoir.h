// AHChoir.h
// The Choir: everybody who was in the ring of chairs. One creature, three bodies, one inside the other.
//
//  1. The Vestment. A robe of skin with their faces in it. It sings, and it glides at you. Take hold of it (both mouse buttons) and pull it off
//     in pieces: but its hands are on you the whole time, and if you hang on too long it has you. Five pieces, and the rest slides off by itself.
//  2. The Bellows. What was wearing it: a ribcage with a pair of lungs. It breathes in for three seconds and then it screams, and the only
//     thing that helps is something solid between you. While they're full the lungs are thin enough to burst.
//  3. The Listeners. The ribcage goes flat and it comes down on its hands. Seven heads and not an eye that works: it hunts by ear, like Teke but
//     faster, and it leaves the room. When it stops singing it's listening. Pull all seven heads off. Each one was an ear.
//
// The song is one loop for each head, all in time. A head comes off and that voice stops.
// No animations: every bone is placed here each frame (AAHTeke, AAHSmile). Meshes: Tools/choir/ + Tools/choir_ue59.py. Without them it's a capsule.

#pragma once

#include "CoreMinimal.h"
#include "AEnemy.h"
#include "AHChoir.generated.h"

class AAHChoir;
class AMyFPSPawn;
class UAudioComponent;
class UMaterialInstanceDynamic;
class UPoseableMeshComponent;
class USphereComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EAHChoirMood : uint8
{
    Singing,        // 1: to itself, in the ring
    Gliding,        // 1: at you
    Holding,        // 1: it has you
    Recoiling,      // 1: a piece has just come off
    Unveiling,      // 1 -> 2
    Walking,        // 2
    Inhaling,       // 2
    Screaming,      // 2
    Winded,         // 2: a lung's gone, or it's getting its breath
    Collapsing,     // 2 -> 3
    Listening,      // 3: not a sound out of it
    Creeping,       // 3: somewhere else to listen from
    Hunting,        // 3
    Feeling,        // 3: it was here
    Reeling,        // 3: a head's just come off
    Finished,
};

/** Bones, where they were modelled, and where they go this frame. Works in the mesh's own space: +Y is ahead, cm. */
struct FAHChoirBody
{
    TWeakObjectPtr<UPoseableMeshComponent> Mesh;
    TArray<FVector> Rest, P, Shift, SetP;
    TArray<FQuat> RestTurn, Q, Extra, SetQ;
    TArray<float> Size;
    TArray<int32> Up;
    TArray<bool> bSet;
    TMap<FName, int32> Index;

    bool Load(UPoseableMeshComponent* Comp, const TCHAR* Path);
    bool IsReady() const { return Rest.Num() > 0; }
    int32 I(const FString& Name) const { const int32* k = Index.Find(*Name); return k ? *k : INDEX_NONE; }
    void Begin();
    /** An extra turn for this bone, on top of what it gets from what it hangs from. */
    void Turn(int32 i, const FQuat& R) { if (i != INDEX_NONE) Extra[i] = R; }
    void Move(int32 i, const FVector& D) { if (i != INDEX_NONE) Shift[i] += D; }
    void Scale(int32 i, float S) { if (i != INDEX_NONE) Size[i] = S; }
    void Put(int32 i, const FQuat& R, const FVector& At) { bSet[i] = true; SetQ[i] = R; SetP[i] = At; }
    void Solve();
    void Apply() const;
};

/** One of its feet, or hands. */
struct FAHChoirLeg
{
    int32 A = INDEX_NONE, B = INDEX_NONE, C = INDEX_NONE;        // hip, knee, ankle
    FVector Home = FVector::ZeroVector;                         // where it stands, in the mesh's space
    FVector At = FVector::ZeroVector, From = FVector::ZeroVector, To = FVector::ZeroVector;
    float Phase = 1.f, Seconds = 0.3f, Lift = 12.f;
};

/** A sheet of it, once it's off: hangs from your hands, then lies where it falls. */
UCLASS()
class MYPROJECT5_API AAHChoirSkin : public AActor
{
    GENERATED_BODY()

public:
    AAHChoirSkin();
    virtual void Tick(float DeltaTime) override;
    /** Straight off the Vestment, exactly where it was. */
    bool Take(int32 Which, const FAHChoirBody& From, const FTransform& Where, const FVector& Going);
    void Hold(const FVector& L, const FVector& R);
    void Drop(const FVector& Vel);

private:
    UPROPERTY(VisibleAnywhere, Category = "Choir")
    TObjectPtr<UPoseableMeshComponent> Mesh;
    FAHChoirBody Body;
    struct FPoint { int32 Bone = 0; FVector Rest, At, Was; FQuat Q = FQuat::Identity; TArray<int32> Near; };
    TArray<FPoint> Points;
    TArray<int32> Follows;
    FVector Hands[2] = { FVector::ZeroVector, FVector::ZeroVector };
    int32 Pins[2] = { INDEX_NONE, INDEX_NONE };
    float Floor = 0.f, Age = 0.f, Still = 0.f;
    bool bHeld = false, bLanded = false;
};

/** One of the seven, in your hands and then on the floor. It makes a noise when it lands. */
UCLASS()
class MYPROJECT5_API AAHChoirHead : public AActor
{
    GENERATED_BODY()

public:
    AAHChoirHead();
    bool Take(int32 Which);
    void Hold(const FVector& At, const FQuat& Turned);
    void Throw(const FVector& Vel, AActor* By);

private:
    UFUNCTION()
    void OnHit(UPrimitiveComponent* Comp, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit);
    UPROPERTY(VisibleAnywhere, Category = "Choir")
    TObjectPtr<UStaticMeshComponent> Mesh;
    TWeakObjectPtr<AActor> Thrower;
    float LastNoise = -10.f;
    int32 Noises = 0;
};

UCLASS()
class MYPROJECT5_API AAHChoir : public AEnemy
{
    GENERATED_BODY()

public:
    AAHChoir();

    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;
    virtual void HearNoise(const FVector& Location, float Range, AActor* NoiseMaker) override;
    virtual FVector GetPawnViewLocation() const override { return FaceAt; }

    UFUNCTION(BlueprintPure, Category = "Choir")
    EAHChoirMood GetMood() const { return Mood; }
    UFUNCTION(BlueprintPure, Category = "Choir")
    int32 GetStage() const { return Stage; }
    UFUNCTION(BlueprintPure, Category = "Choir")
    int32 GetHeadsLeft() const;
    UFUNCTION(BlueprintPure, Category = "Choir")
    bool IsFinished() const { return Mood == EAHChoirMood::Finished; }
    /** Straight to a stage (testing). */
    void Skip(int32 To);
    /** For testing: takes a piece / bursts a lung / takes a head, whichever's next. */
    void TakeOne();

    // ---- your hands on it (the pawn calls these; both mouse buttons)
    /** There's something of it you could take hold of from there. */
    bool CanGrip(const AMyFPSPawn* You) const;
    bool Grip(AMyFPSPawn* You);
    /** The mouse, while you've got hold: right and up. */
    void Pull(const FVector2D& Mouse);
    void LetGo();
    bool IsGripped() const { return Gripped != INDEX_NONE; }
    /** How nearly it's off, and how nearly it has you. */
    float GetTorn01() const;
    float GetClutch01() const { return Clutch; }
    /** Where your hands are (world). Left, right. */
    void GetHands(FVector& L, FVector& R) const;

    /** Half of the room it was put in (cm). Its first two bodies are too big for the door. */
    UPROPERTY(EditAnywhere, Category = "Choir")
    FVector RoomHalf = FVector(310.f, 310.f, 260.f);
    /** The middle of that room, from where it was put. */
    UPROPERTY(EditAnywhere, Category = "Choir")
    FVector RoomMiddle = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, Category = "Choir")
    int32 PiecesToTake = 5;
    /** Two good hands and all your weight, for this long. */
    UPROPERTY(EditAnywhere, Category = "Choir")
    float PieceSeconds = 1.15f;
    UPROPERTY(EditAnywhere, Category = "Choir")
    float HeadSeconds = 0.95f;
    UPROPERTY(EditAnywhere, Category = "Choir")
    float GlideSpeed = 95.f;
    /** How long you can hang on before it's got you. */
    UPROPERTY(EditAnywhere, Category = "Choir")
    float ClutchSeconds = 2.7f;
    UPROPERTY(EditAnywhere, Category = "Choir")
    float HoldDamage = 26.f;
    UPROPERTY(EditAnywhere, Category = "Choir")
    float InhaleSeconds = 3.0f;
    UPROPERTY(EditAnywhere, Category = "Choir")
    float ScreamSeconds = 1.5f;
    /** All of it, with nothing in the way, up close. */
    UPROPERTY(EditAnywhere, Category = "Choir")
    float ScreamDamage = 62.f;
    UPROPERTY(EditAnywhere, Category = "Choir")
    float LungHealth = 50.f;
    UPROPERTY(EditAnywhere, Category = "Choir")
    float HuntSpeed = 640.f;
    UPROPERTY(EditAnywhere, Category = "Choir")
    float StrikeDamage = 20.f;
    UPROPERTY(EditAnywhere, Category = "Choir")
    float HeadHealth = 100.f;

protected:
    virtual void BeginPlay() override;
    virtual void HandleState_Patrol(float DeltaTime) override { Think(DeltaTime); }
    virtual void HandleState_Chase(float DeltaTime) override { Think(DeltaTime); }
    virtual void HandleState_Attack(float DeltaTime) override { Think(DeltaTime); }
    virtual void HandleState_Search(float DeltaTime) override { Think(DeltaTime); }

private:
    // ---- mind
    void Think(float Dt);
    void ThinkRobe(float Dt, AMyFPSPawn* You);
    void ThinkBellows(float Dt, AMyFPSPawn* You);
    void ThinkListeners(float Dt, AMyFPSPawn* You);
    void SetMood(EAHChoirMood New);
    float MoodTime() const;
    void SetStage(int32 New);
    void SetShape(float Radius, float Half);
    void FaceTo(const FVector& Where, float Dt, float Rate);
    void GoTo(const FVector& Target, float Dt, float StopDist);
    FVector KeepInRoom(const FVector& Where) const;
    bool InRoom(const FVector& Where, float Spare) const;
    /** ...and not through a wall. */
    bool Touches(const AMyFPSPawn* You, float Reach) const;
    void TakePiece(int32 Which, AMyFPSPawn* InHands, const FVector& Going);
    void Burst(int32 Lung, const FVector& Going);
    void TakeHead(int32 Which, AMyFPSPawn* InHands, const FVector& Going);
    void TickGrip(float Dt);
    void Scream(float Dt, AMyFPSPawn* You);
    void Sing(float Dt);
    int32 PiecesOff() const;
    int32 PickPiece(const FVector& Eye, const FVector& Dir, float Reach, FVector& Where) const;
    int32 PickHead(const FVector& Eye, const FVector& Dir, float Reach, FVector& Where) const;
    FVector HeadPoint(int32 Which) const;

    UPROPERTY(VisibleInstanceOnly, Category = "Choir")
    EAHChoirMood Mood = EAHChoirMood::Singing;
    UPROPERTY(VisibleInstanceOnly, Category = "Choir")
    int32 Stage = 1;
    float MoodSince = 0.f, MoodFor = 4.f, Clock = 0.f, SeenFor = 0.f, TouchFor = 0.f, NextHold = 0.f, NextCreak = 1.f, StageAt = -100.f;
    FVector Room = FVector::ZeroVector, RoamTo = FVector::ZeroVector;
    float Torn[8] = {}, LungLeft[2] = {}, HeadLeft[7] = {}, HeadTorn[7] = {}, Fill = 0.f, Heard01 = 0.f;
    bool bOff[8] = {}, bBurst[2] = {}, bLost[7] = {}, bGoLeft = false, bSaid = false, bBlow = false;
    FVector HeardAt = FVector::ZeroVector;
    float HeardTime = -100.f, Interest = 0.f, NextStrike = 0.f, StuckFor = 0.f, NextBlood = 0.f, StruckAt = -10.f, LostAt[7] = {};
    int32 Striking = INDEX_NONE;

    // ---- your hands
    TWeakObjectPtr<AMyFPSPawn> Gripper;
    int32 Gripped = INDEX_NONE;
    FVector GripLocal = FVector::ZeroVector;        // where, in the mesh's own space
    FVector2D PullOff = FVector2D::ZeroVector;
    FVector PullDir = FVector::ZeroVector;          // where your hands have got to from there (world, cm)
    float Clutch = 0.f, NextRip = 0.f;
    int32 GripBone = INDEX_NONE;

    // ---- body
    bool BuildBody();
    void Animate(float Dt);
    void PoseRobe(float Dt);
    void PoseBellows(float Dt);
    void PoseListeners(float Dt);
    /** Feet stay where they're put until they have to go somewhere else. */
    void Walk(FAHChoirBody& B, TArray<FAHChoirLeg>& L, float Dt, const FVector& Vel, int32 AtOnce, float Slack, float Lift, bool bWalls);
    void Legs(FAHChoirBody& B, const TArray<FAHChoirLeg>& L);
    /** Turns a head towards a point, as far as it goes, and opens its mouth. */
    void Look(FAHChoirBody& B, const TCHAR* Letter, const FVector& Fwd, const FVector& Up, int32 Joints, const FVector& ToLocal, float Far, float Tilt, float Jaw, float Rate, int32 Slot, float Dt);
    float FloorUnder(const FVector& P) const;
    /** 0 = all there, 1 = not. */
    void SetGone(int32 Which, float How);

    UPROPERTY(VisibleAnywhere, Category = "Choir")
    TArray<TObjectPtr<UPoseableMeshComponent>> Meshes;
    UPROPERTY(VisibleAnywhere, Category = "Choir")
    TArray<TObjectPtr<USphereComponent>> Hits;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> Looks;         // the three bodies' own
    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> Pieces;        // the eight that come off
    UPROPERTY(Transient)
    TArray<TObjectPtr<UAudioComponent>> Voices;
    UPROPERTY(Transient)
    TObjectPtr<AAHChoirSkin> LastSheet;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UObject>> Kept;           // what's going to come off it: loaded before it does

    FAHChoirBody Bodies[3];
    TArray<FAHChoirLeg> RobeFeet, BellowsLegs, ListenerLegs;
    TArray<FVector> Gaze;                                       // which way each head has got to, in the mesh's space
    TArray<float> JawNow, Push, PushTo, PushFor, Reach01, Loud;
    FVector FaceAt = FVector::ZeroVector, Lag = FVector::ZeroVector, Knock = FVector::ZeroVector;
    float FloorZ = 0.f, High = 0.f, Flinch = 0.f, FacingYaw = 0.f, GoneNow[3] = { -1.f, -1.f, -1.f }, LungNow[2] = { 1.f, 1.f };
    bool bPlaced = false;
};
