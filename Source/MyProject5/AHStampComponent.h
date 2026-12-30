// AHStampComponent.h
// Your heel. What's on the floor in front of you gets it: a crawling arm (AHLeftover.h) is finished by it, somebody who's down gets hurt.
// You see your own leg do it (AHSelfBody.h): the knee comes up, the foot goes where the thing is at that moment, and then it's committed.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AHStampComponent.generated.h"

class AAHLeftover;
class AEnemy;
class AMyFPSPawn;
class UAHSelfBodyComponent;

UCLASS(ClassGroup = (Combat))
class MYPROJECT5_API UAHStampComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UAHStampComponent();
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    /** There's something to put your foot on. */
    bool CanStamp() const;
    /** What to say about it. */
    FString GetPrompt() const;
    UFUNCTION(BlueprintCallable, Category = "Stamp")
    bool Stamp();
    bool IsStamping() const { return Phase >= 0.f; }

    UPROPERTY(EditAnywhere, Category = "Stamp")
    float Reach = 92.f;
    UPROPERTY(EditAnywhere, Category = "Stamp")
    float RaiseSeconds = 0.27f;
    UPROPERTY(EditAnywhere, Category = "Stamp")
    float DownSeconds = 0.085f;
    UPROPERTY(EditAnywhere, Category = "Stamp")
    float Damage = 26.f;
    UPROPERTY(EditAnywhere, Category = "Stamp")
    float Stamina = 11.f;

private:
    AMyFPSPawn* GetPawn() const;
    /** Something on the floor within reach of your foot; At: where to put it. */
    AEnemy* Find(FVector& At, float Range) const;
    void Land();
    void PoseLeg(const FVector& Sole);

    UPROPERTY(Transient)
    TObjectPtr<UAHSelfBodyComponent> Leg;
    mutable TWeakObjectPtr<AEnemy> Under;
    float LookTimer = 0.f, Phase = -1.f, Cooldown = 0.f;
    FVector Aim = FVector::ZeroVector, FootAt = FVector::ZeroVector;
    bool bLanded = false, bWorn = false;
};
