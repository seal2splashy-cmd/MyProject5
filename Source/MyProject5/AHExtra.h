// AHExtra.h
// The chapel in the quarters (Docs/QUARTERS.md). Four people signed the book. There are five of them in there, with blankets tied over
// their heads so it can't learn their faces, and one of them isn't.
//
//   AAHHooded   one of the five. Talk to them (F), twice; the third time you take the blanket off. All five are the same underneath the wool
//   AAHChapel   who's who (different every time), who's moved in the dark, who's been eaten, and what they give you if you were right
//   AAHExtra    him, once it's off. The face in his chest is the soft part
//
// What gives him away: he doesn't breathe or cough. He turns towards a torch, and they turn away from it. What he says is something one of
// the others said, in nearly their voice. And while the lights are out he changes seats, when you aren't looking.
// Bodies: Tools/quarters_people/ (not in the repo; without them the chapel's empty).

#pragma once

#include "CoreMinimal.h"
#include "AHChoir.h"
#include "AHInteractable.h"
#include "AHTenants.h"
#include "AHExtra.generated.h"

class AAHChapel;
class UBoxComponent;
class UPoseableMeshComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EAHSeat : uint8
{
    Sit,
    Hunch,
    Kneel
};

UCLASS()
class MYPROJECT5_API AAHHooded : public AAHInteractable
{
    GENERATED_BODY()

public:
    AAHHooded();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void Tick(float DeltaTime) override;
    virtual FString GetPrompt(const AMyFPSPawn* User) const override;
    virtual void Interact(AMyFPSPawn* User) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

    void SetSeat(EAHSeat New);
    void Say(int32 Line);
    /** That was a person. */
    void Die();
    /** Only the blanket left. */
    void Empty();
    bool IsAlive() const { return !bDead && !bEmpty; }
    FVector Face() const;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hooded")
    EAHSeat Seat = EAHSeat::Sit;

    /** 0 to 3: Ada, Wilf, Joan, Ted. 4: him. Dealt out by the chapel. */
    int32 Who = 0;
    int32 Said = 0;
    TWeakObjectPtr<AAHChapel> Chapel;

private:
    void Animate(float DeltaTime);

    UPROPERTY(VisibleAnywhere, Category = "Hooded")
    TObjectPtr<UPoseableMeshComponent> Wool;
    UPROPERTY(VisibleAnywhere, Category = "Hooded")
    TObjectPtr<UBoxComponent> Shape;
    /** What's left lying there. */
    UPROPERTY(VisibleAnywhere, Category = "Hooded")
    TObjectPtr<UStaticMeshComponent> Left;
    FAHChoirBody Body;
    int32 Pelvis = INDEX_NONE, Low = INDEX_NONE, High = INDEX_NONE, Neck = INDEX_NONE, Head = INDEX_NONE;
    float Seed = 0.f, Now = 0.f, Flinch = 0.f, Towards = 0.f, Nod = 0.f, Fall = 0.f, Jolt = 0.f, SaidAt = -10.f, NextCough = 8.f, NextSob = 0.f, Side = 1.f;
    bool bDead = false, bEmpty = false;
};

UCLASS()
class MYPROJECT5_API AAHExtra : public AAHTenant
{
    GENERATED_BODY()

public:
    AAHExtra();
    virtual void Tick(float DeltaTime) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
    /** Found out: he takes a moment to stop smiling. Or not: he's been waiting. */
    void Rise(bool bFoundOut);

protected:
    virtual void OnDeath() override;
    /** The face in there: where it is, and which way it's looking (world). */
    FVector Inner(FVector* Out = nullptr) const;
    UPROPERTY(EditAnywhere, Category = "Extra")
    float ChestScale = 2.4f;
    UPROPERTY(EditAnywhere, Category = "Extra")
    float RestScale = 0.55f;

private:
    float Stunned = 0.f, NextLine = 0.f, NextDrip = 0.f;
    bool bHinted = false;
};

UCLASS()
class MYPROJECT5_API AAHChapel : public AActor
{
    GENERATED_BODY()

public:
    AAHChapel();
    virtual void Tick(float DeltaTime) override;
    static AAHChapel* Get(const UObject* World);

    /** The blanket's coming off this one. */
    void Unmask(AAHHooded* It);
    void Hurt(AAHHooded* It);
    void ExtraDied();
    int32 GetLeft() const;
    bool IsOver() const { return Stage == EStage::Over; }
    /** Which of the others' lines he's going to use. */
    int32 Borrow() const;
    /** For testing: who | move | eat | right | wrong. */
    void Try(const FString& What);

    /** Seats nobody's in (world, on the floor, looking along X). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chapel")
    TArray<FTransform> Spare;
    /** Where he can stand up, and what they leave you. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chapel")
    FVector Aisle = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, Category = "Chapel")
    float Reach = 1000.f;

protected:
    virtual void BeginPlay() override;

private:
    enum class EStage : uint8 { Waiting, Loose, Over };
    bool Move(AMyFPSPawn* You);
    void Eat();
    void LetOut(bool bFoundOut);
    bool Sees(const AMyFPSPawn* You, const FVector& Where) const;

    EStage Stage = EStage::Waiting;
    UPROPERTY()
    TArray<TObjectPtr<AAHHooded>> Five;
    TWeakObjectPtr<AAHHooded> Him;
    float NextMove = 0.f, Thanks = 0.f;
    int32 Thanked = 0;
    bool bNight = false, bCameTonight = false, bTold = false, bWarned = false;
};
