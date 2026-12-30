// MeleeCombatComponent.h
// Glue between AMyFPSPawn and AMeleeWeapon.
//
// - Spawns the melee weapon on BeginPlay (holstered/hidden unless bStartActive)
// - FilterLook(): feed the raw look delta through this BEFORE turning the camera.
//   While guarding it steals most of the mouse to steer the blade.
// - StartGuard / StopGuard / DoThrust: call from your own input handlers
//   (MyProject5 uses legacy BindKey input, so the pawn drives these directly).
// - BindInput(): optional Enhanced Input route if you move to Input Actions later.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "MeleeCombatComponent.generated.h"

class AMeleeWeapon;
class UAHFxComponent;
class UMaterialInterface;
class UCameraComponent;
class UInputAction;
class UInputComponent;
struct FInputActionValue;

UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class MYPROJECT5_API UMeleeCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMeleeCombatComponent();

	/** Optional: bind GuardAction/ThrustAction through Enhanced Input. */
	void BindInput(UInputComponent* PlayerInputComponent);

	/** Pass the raw look delta through this before applying yaw/pitch. */
	FVector2D FilterLook(const FVector2D& RawLookDelta);

	void StartGuard();
	void StopGuard();
	UFUNCTION(BlueprintCallable, Category = "Melee")
	void DoThrust();          // the attack button, down...
	UFUNCTION(BlueprintCallable, Category = "Melee")
	void ReleaseAttack();     // ...and up (a held button winds up a heavy blow)

	/** The left hand is holding somebody: the weapon is one-handed until it's back, and doesn't snag on them. */
	void SetOffhandBusy(bool bBusy, AActor* InHeldActor);

	/** View jolt, hit-stop and blood for a blow that didn't come from the weapon (a body slam). */
	void PlayImpact(const FHitResult& Hit, float ImpactSpeed) { HandleImpact(Hit, ImpactSpeed, true); }

	/** Show/hide the weapon. Hidden = no sweeps, no damage, mouse untouched. */
	void SetMeleeActive(bool bActive);

	/** Nothing to hold: bare hands until something is picked up. */
	void OnlyFists();
	/** Another one to go round (key 2), and it's in your hand. */
	void Take(TSubclassOf<AMeleeWeapon> Kind);
	const TArray<TSubclassOf<AMeleeWeapon>>& GetWeapons() const { return WeaponClasses; }
	void SetWeapons(const TArray<TSubclassOf<AMeleeWeapon>>& Kinds);
	bool IsMeleeActive() const { return bMeleeActive; }

	UFUNCTION(BlueprintPure, Category = "Melee")
	AMeleeWeapon* GetWeapon() const { return Weapon; }

	/** Swap weapons at runtime (pipe -> axe etc). Destroys the current one. */
	UFUNCTION(BlueprintCallable, Category = "Melee")
	void EquipWeapon(TSubclassOf<AMeleeWeapon> NewWeaponClass);

	/** Next weapon in WeaponClasses (wraps round). */
	UFUNCTION(BlueprintCallable, Category = "Melee")
	void CycleWeapon();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** The weapons you can cycle through with the melee key. First one is equipped at start. */
	UPROPERTY(EditAnywhere, Category = "Melee")
	TArray<TSubclassOf<AMeleeWeapon>> WeaponClasses;

	/** Currently spawned weapon class. */
	UPROPERTY(VisibleInstanceOnly, Category = "Melee")
	TSubclassOf<AMeleeWeapon> WeaponClass;

	UPROPERTY(EditAnywhere, Category = "Melee")
	bool bStartActive = false;

	UPROPERTY(EditAnywhere, Category = "Melee|Input")
	TObjectPtr<UInputAction> GuardAction;

	UPROPERTY(EditAnywhere, Category = "Melee|Input")
	TObjectPtr<UInputAction> ThrustAction;

	/** Leave empty to use the first camera found on the owner. */
	UPROPERTY(EditAnywhere, Category = "Melee")
	FName CameraComponentName = NAME_None;

	// ---- Impact feel (every weapon's OnMeleeImpact): view jolt, a hit-stop on solid blows, sparks off metal,
	//      dust off concrete/plaster/wood/dirt, blood spatter on the walls/floor behind flesh hits.
	UPROPERTY(EditAnywhere, Category = "Melee|Impact")
	float ViewKickPerSpeed = 0.0028f;      // degrees per cm/s of impact speed

	UPROPERTY(EditAnywhere, Category = "Melee|Impact")
	float MaxViewKick = 3.5f;

	UPROPERTY(EditAnywhere, Category = "Melee|Impact")
	float HitStopMinSpeed = 650.f;

	UPROPERTY(EditAnywhere, Category = "Melee|Impact", meta = (ClampMin = 0.01, ClampMax = 1))
	float HitStopDilation = 0.12f;

	UPROPERTY(EditAnywhere, Category = "Melee|Impact", meta = (ClampMin = 0, ClampMax = 0.2))
	float HitStopSeconds = 0.055f;

	UPROPERTY(EditAnywhere, Category = "Melee|Impact")
	TSoftObjectPtr<UMaterialInterface> BloodSpatterDecal;

	UPROPERTY(EditAnywhere, Category = "Melee|Impact")
	TSoftObjectPtr<UMaterialInterface> BloodDropsDecal;

private:
	UFUNCTION()
	void HandleImpact(const FHitResult& Hit, float ImpactSpeed, bool bHitFlesh);
	void EndHitStop();
	FTimerHandle HitStopTimer;
	bool bInHitStop = false;

	UPROPERTY(Transient)
	TObjectPtr<UAHFxComponent> Fx;

	UPROPERTY(Transient)
	TObjectPtr<AMeleeWeapon> Weapon;

	TWeakObjectPtr<UCameraComponent> Camera;
	bool bMeleeActive = false;
	bool bOffhandBusy = false;
	TWeakObjectPtr<AActor> HeldActor;
	int32 WeaponIndex = 0;

	UCameraComponent* FindOwnerCamera() const;
	void SpawnWeapon(TSubclassOf<AMeleeWeapon> ClassToSpawn);

	void OnGuardStarted(const FInputActionValue& Value);
	void OnGuardEnded(const FInputActionValue& Value);
	void OnThrust(const FInputActionValue& Value);
};
