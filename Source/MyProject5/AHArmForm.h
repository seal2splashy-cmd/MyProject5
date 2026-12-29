// AHArmForm.h
// Your left arm doesn't have to come back the way it was.
//
// Two things have to be true. Your body has to know how (the skill tree unlocks it), and you have to have eaten something that does it
// already: what you had last decides what grows. Ordinary meat gives you an ordinary arm again.
//   a crushed Leftover   FGF8 (what keeps a limb bud growing): the arm comes back, and then it goes on. Reaches half as far again
//   Teke Teke            RUNX2 (what turns cartilage into bone): a blade of bone with your finger bones down the back of it
//   Bloom                ACVR1 (the gene that turns muscle to bone when it's hurt): a fist of bone that never stopped healing
// The last two have no hand: V stabs or swings, and there's no grabbing, carrying or two-handed anything. Tear it off (hold X) to start again.
//
// The bone is part of the stump (AHLimbs.h draws it, so mirrors have it too). This decides, holds it up, and hits things with it.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MeleeWeapon.h"
#include "AHArmForm.generated.h"

class AEnemy;
class AMyFPSPawn;

UENUM(BlueprintType)
enum class EAHArmForm : uint8
{
    Normal,
    Long,
    Spike,
    Club,
};

/** What's in it when you eat it. */
UENUM(BlueprintType)
enum class EAHMeat : uint8
{
    Plain,
    Leftover,
    Teke,
    Bloom,
    Hush,           // not an arm: from then on you don't make much noise (AHKept.h)
};

namespace AHArmForm
{
    inline bool IsBone(EAHArmForm F) { return F == EAHArmForm::Spike || F == EAHArmForm::Club; }
    inline EAHArmForm From(EAHMeat Meat) { return Meat == EAHMeat::Hush ? EAHArmForm::Normal : static_cast<EAHArmForm>(Meat); }
}

/** What the damage says did it: your own arm. Nothing to see, nothing to hold. */
UCLASS(NotPlaceable)
class MYPROJECT5_API AMeleeBoneArm : public AMeleeWeapon
{
    GENERATED_BODY()
public:
    AMeleeBoneArm();
    virtual void Tick(float DeltaSeconds) override {}
    void Is(EAHArmForm Form, const FVector& Along, const FVector& Flat);
};

UCLASS(ClassGroup = (Combat))
class MYPROJECT5_API UAHArmFormComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UAHArmFormComponent();
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    /** The skill tree. */
    UFUNCTION(BlueprintCallable, Category = "Arm")
    void Unlock(EAHArmForm Form);
    UFUNCTION(BlueprintPure, Category = "Arm")
    bool IsUnlocked(EAHArmForm Which) const { return Which == EAHArmForm::Normal || (Unlocked & (1 << static_cast<int32>(Which))) != 0; }
    /** You ate some of that. */
    UFUNCTION(BlueprintCallable, Category = "Arm")
    void Swallow(EAHMeat Meat);
    /** You've eaten some of the Hush. */
    bool IsQuiet() const { return bQuiet; }

    /** What it is now, or is turning into. */
    UFUNCTION(BlueprintPure, Category = "Arm")
    EAHArmForm GetForm() const { return Form; }
    /** What it would grow back as. */
    UFUNCTION(BlueprintPure, Category = "Arm")
    EAHArmForm GetNext() const { return Next; }
    /** There's a blade or a club on the end of it, grown and ready. */
    bool HasBone() const;
    /** How much longer it's got (0-1). */
    float GetLonger() const { return Longer; }

    UFUNCTION(BlueprintCallable, Category = "Arm")
    bool Strike();
    bool IsStriking() const { return Phase >= 0.f; }
    /** Where the bone arm is held (camera space): the hand that isn't there, the way it points, the thumb's side, and where the elbow goes. */
    bool GetHand(FVector& OutHand, FVector& OutFwd, FVector& OutThumb, FVector& OutElbow) const;

    /** The arm's gone again, whatever it was. */
    void Lost();
    /** It's back (UAHLimbsComponent::TakeGrown). */
    void Grown();

    /** Something to tell you, and how solid it still is. */
    const FString& GetNote(float& OutAlpha) const;

    /** For testing: it's that, now. */
    void Set(EAHArmForm New);

    UPROPERTY(EditAnywhere, Category = "Arm")
    float LongerSeconds = 9.f;
    /** How far a blow lands from your eyes (cm): spike, club. */
    UPROPERTY(EditAnywhere, Category = "Arm")
    FVector2D BlowReach = FVector2D(142.f, 128.f);
    UPROPERTY(EditAnywhere, Category = "Arm")
    FVector2D BlowDamage = FVector2D(36.f, 44.f);
    UPROPERTY(EditAnywhere, Category = "Arm")
    FVector2D BlowStamina = FVector2D(9.f, 17.f);

private:
    bool bQuiet = false;
    struct FTimes { float Load, Out, Stay, Back; };
    FTimes Times() const { return Form == EAHArmForm::Club ? FTimes{ 0.24f, 0.13f, 0.10f, 0.42f } : FTimes{ 0.13f, 0.085f, 0.17f, 0.30f }; }
    AMyFPSPawn* GetPawn() const;
    void Choose();
    void Land();
    void Say(const FString& Line);

    UPROPERTY(Transient)
    TObjectPtr<AMeleeBoneArm> Blow;
    UPROPERTY(EditAnywhere, Category = "Arm")
    int32 Unlocked = 0;

    EAHArmForm Form = EAHArmForm::Normal, Next = EAHArmForm::Normal;
    float Longer = 0.f, NextCrack = 0.f, Phase = -1.f, Cooldown = 0.f, Clock = 0.f, NoteAt = -100.f, Sunk = 0.f;
    bool bLanded = false;
    FString Note;
    TWeakObjectPtr<AEnemy> Target;
    FName TargetBone;
    FVector TargetAt = FVector::ZeroVector;     // in that bone's space, or the world if there's nobody
    bool bTarget = false;
    FVector SpotNow() const;
};
