// AHTestSpawner.cpp

#include "AHTestSpawner.h"

#include "AEnemy.h"

#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"

AAHTestSpawner::AAHTestSpawner()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Text = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Text"));
	Text->SetupAttachment(RootComponent);
	Text->SetRelativeLocation(FVector(0.f, 0.f, 240.f));
	Text->SetHorizontalAlignment(EHTA_Center);
	Text->SetWorldSize(22.f);
	Text->SetTextRenderColor(FColor(30, 30, 30));
	EnemyClass = AEnemy::StaticClass();
}

void AAHTestSpawner::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Text->SetText(FText::FromString(Label));
}

void AAHTestSpawner::BeginPlay()
{
	Super::BeginPlay();
	Text->SetText(FText::FromString(Label));
	Respawn();
}

AEnemy* AAHTestSpawner::GetEnemy() const
{
	return Current.Get();
}

void AAHTestSpawner::Respawn()
{
	UWorld* World = GetWorld();
	if (!World || !EnemyClass)
	{
		return;
	}
	if (AEnemy* Old = Current.Get())
	{
		Old->Destroy();
	}
	GoneFor = 0.f;
	const FTransform At(FRotator(0.f, GetActorRotation().Yaw, 0.f), GetActorLocation() + FVector(0.f, 0.f, 95.f));
	AEnemy* Fresh = World->SpawnActorDeferred<AEnemy>(EnemyClass, At, this, nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (Fresh)
	{
		Fresh->SetTestMode(bHarmless, bPassive);
		Fresh->FinishSpawning(At);
		if (!Fresh->GetController())
		{
			Fresh->SpawnDefaultController();
		}
		Current = Fresh;
	}
}

void AAHTestSpawner::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const AEnemy* Enemy = Current.Get();
	const bool bGone = !Enemy || Enemy->IsDead();
	if (!bGone)
	{
		GoneFor = 0.f;
		return;
	}
	GoneFor += DeltaTime;
	if (GoneFor >= RespawnSeconds && !(Enemy && Enemy->IsHeld()))
	{
		Current.Reset();      // the old body stays where you left it until its own clean-up takes it
		Respawn();
	}
}
