// AHTestSpawner.h
// Keeps one enemy on its spot in the test arena: puts it there, and puts a fresh one there a few seconds after it
// dies or is dragged off. The label says what it's for. Docs/TEST_ARENA.md

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AHTestSpawner.generated.h"

class AEnemy;
class UTextRenderComponent;

UCLASS()
class MYPROJECT5_API AAHTestSpawner : public AActor
{
	GENERATED_BODY()

public:
	AAHTestSpawner();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	/** What to put here. */
	UPROPERTY(EditAnywhere, Category = "Test")
	TSubclassOf<AEnemy> EnemyClass;

	/** Its hits shove you but take no health. */
	UPROPERTY(EditAnywhere, Category = "Test")
	bool bHarmless = true;

	/** Stands still like a training dummy. */
	UPROPERTY(EditAnywhere, Category = "Test")
	bool bPassive = false;

	/** Seconds between it dying and the next one. */
	UPROPERTY(EditAnywhere, Category = "Test", meta = (ClampMin = 0.5))
	float RespawnSeconds = 4.f;

	UPROPERTY(EditAnywhere, Category = "Test")
	FString Label = TEXT("Dummy");

	UFUNCTION(BlueprintCallable, Category = "Test")
	AEnemy* GetEnemy() const;

	/** A fresh one, now. */
	UFUNCTION(BlueprintCallable, Category = "Test")
	void Respawn();

private:
	UPROPERTY(VisibleAnywhere, Category = "Test")
	TObjectPtr<UTextRenderComponent> Text;

	TWeakObjectPtr<AEnemy> Current;
	float GoneFor = 0.f;
};
