// MeleeCombatComponent.cpp

#include "MeleeCombatComponent.h"

#include "MeleeWeapon.h"
#include "MeleeWeaponTypes.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Components/DecalComponent.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "UObject/SoftObjectPath.h"
#include "CollisionQueryParams.h"

#include "Camera/CameraComponent.h"
#include "EnhancedInputComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "InputAction.h"

UMeleeCombatComponent::UMeleeCombatComponent()
{
	BloodSpatterDecal = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Hospital/Materials/MI_AH_HospDecal_FreshSpatter.MI_AH_HospDecal_FreshSpatter")));
	BloodDropsDecal = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Hospital/Materials/MI_AH_HospDecal_FreshDrops.MI_AH_HospDecal_FreshDrops")));
	PrimaryComponentTick.bCanEverTick = false; // the weapon ticks itself

	WeaponClasses.Add(AMeleePipe::StaticClass());
	WeaponClasses.Add(AMeleeCrowbar::StaticClass());
	WeaponClasses.Add(AMeleeMachete::StaticClass());
	WeaponClasses.Add(AMeleeFireAxe::StaticClass());
	WeaponClasses.Add(AMeleeFists::StaticClass());
	WeaponClass = WeaponClasses[0];
}

void UMeleeCombatComponent::OnlyFists()
{
	WeaponClasses.Reset();
	WeaponClasses.Add(AMeleeFists::StaticClass());
	WeaponIndex = 0;
	EquipWeapon(WeaponClasses[0]);
}

void UMeleeCombatComponent::Take(TSubclassOf<AMeleeWeapon> Kind)
{
	if (!Kind) return;
	WeaponIndex = WeaponClasses.Find(Kind);
	if (WeaponIndex == INDEX_NONE) WeaponIndex = WeaponClasses.Insert(Kind, 0);
	EquipWeapon(WeaponClasses[WeaponIndex]);
}

void UMeleeCombatComponent::SetWeapons(const TArray<TSubclassOf<AMeleeWeapon>>& Kinds)
{
	if (Kinds.Num() == 0) return;
	WeaponClasses = Kinds;
	WeaponIndex = 0;
	EquipWeapon(WeaponClasses[0]);
}

void UMeleeCombatComponent::CycleWeapon()
{
	if (WeaponClasses.Num() == 0) return;
	WeaponIndex = (WeaponIndex + 1) % WeaponClasses.Num();
	EquipWeapon(WeaponClasses[WeaponIndex]);
}

void UMeleeCombatComponent::BeginPlay()
{
	Super::BeginPlay();

	Camera = FindOwnerCamera();
	if (!Camera.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("MeleeCombatComponent on %s: no camera found, melee disabled."), *GetNameSafe(GetOwner()));
		return;
	}

	if (WeaponClasses.Num() > 0 && WeaponClasses[0])
	{
		WeaponClass = WeaponClasses[0];
	}
	SpawnWeapon(WeaponClass);
	SetMeleeActive(bStartActive);
}

void UMeleeCombatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bInHitStop)
	{
		EndHitStop();
	}
	if (Weapon)
	{
		Weapon->Destroy();
		Weapon = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

UCameraComponent* UMeleeCombatComponent::FindOwnerCamera() const
{
	const AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return nullptr;
	}

	TArray<UCameraComponent*> Cameras;
	OwnerActor->GetComponents(Cameras);

	if (CameraComponentName != NAME_None)
	{
		for (UCameraComponent* Cam : Cameras)
		{
			if (Cam && Cam->GetFName() == CameraComponentName)
			{
				return Cam;
			}
		}
	}

	return Cameras.Num() > 0 ? Cameras[0] : nullptr;
}

void UMeleeCombatComponent::SpawnWeapon(TSubclassOf<AMeleeWeapon> ClassToSpawn)
{
	UWorld* World = GetWorld();
	UCameraComponent* Cam = Camera.Get();
	if (!World || !Cam || !ClassToSpawn)
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.Owner = GetOwner();
	Params.Instigator = Cast<APawn>(GetOwner());
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	Weapon = World->SpawnActor<AMeleeWeapon>(ClassToSpawn, Cam->GetComponentTransform(), Params);
	if (Weapon)
	{
		Weapon->InitialiseFor(Cam);
		Weapon->OnMeleeImpact.AddDynamic(this, &UMeleeCombatComponent::HandleImpact);
		Weapon->SetOffhandBusy(bOffhandBusy, HeldActor.Get());
	}
}

void UMeleeCombatComponent::HandleImpact(const FHitResult& Hit, float ImpactSpeed, bool bHitFlesh)
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner)
	{
		return;
	}
	if (!Fx)
	{
		Fx = AHLimbs::Fx(this);              // not just any: his breath's one of these as well
		if (!Fx)
		{
			Fx = NewObject<UAHFxComponent>(Owner, TEXT("MeleeFx"));
			Fx->RegisterComponent();
			Fx->Activate(true);
		}
	}
	const FVector P = Hit.ImpactPoint;
	const FVector N = Hit.ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const float Hard = FMath::Clamp(ImpactSpeed / 1200.f, 0.f, 1.5f);

	// the blow comes back through the arms into the view
	if (AMyFPSPawn* Pawn = Cast<AMyFPSPawn>(Owner))
	{
		Pawn->AddViewKick(FMath::Min(ImpactSpeed * ViewKickPerSpeed, MaxViewKick));
	}

	// hit-stop: a few hundredths of a second of near-freeze sells the weight of a solid blow
	if (ImpactSpeed >= HitStopMinSpeed && !bInHitStop && HitStopSeconds > 0.f)
	{
		bInHitStop = true;
		UGameplayStatics::SetGlobalTimeDilation(this, HitStopDilation);
		World->GetTimerManager().SetTimer(HitStopTimer, this, &UMeleeCombatComponent::EndHitStop,
			HitStopSeconds * HitStopDilation * (bHitFlesh ? 1.f : 0.7f), false);
	}

	if (Fx)
	{
		const AHRealism::ESurface Surface = bHitFlesh ? AHRealism::ESurface::Flesh : AHRealism::SurfaceFromHit(Hit);
		switch (Surface)
		{
		case AHRealism::ESurface::Metal:
			Fx->Sparks(P, N, FMath::Clamp(FMath::RoundToInt(ImpactSpeed / 70.f), 3, 20), 250.f + 300.f * Hard);
			Fx->Puff(P + N * 1.f, N * 30.f, 1.5f, 8.f, 0.6f, 0.15f, FLinearColor(0.45f, 0.45f, 0.45f));
			break;
		case AHRealism::ESurface::Concrete:
			if (ImpactSpeed > 700.f)
			{
				Fx->Sparks(P, N, 3, 220.f, FLinearColor(4.f, 2.2f, 0.8f));
			}
			for (int32 i = 0; i < 2 + FMath::RoundToInt(2.f * Hard); ++i)
			{
				Fx->Puff(P + N * 1.f, N * FMath::FRandRange(40.f, 110.f) + FMath::VRand() * 25.f, 3.f, 14.f + 12.f * Hard,
					FMath::FRandRange(0.8f, 1.5f), 0.35f, FLinearColor(0.62f, 0.6f, 0.56f));
			}
			break;
		case AHRealism::ESurface::Wood:
		case AHRealism::ESurface::Dirt:
		case AHRealism::ESurface::Grass:
			for (int32 i = 0; i < 2; ++i)
			{
				Fx->Puff(P + N * 1.f, N * FMath::FRandRange(30.f, 90.f) + FMath::VRand() * 20.f, 2.5f, 12.f + 8.f * Hard,
					FMath::FRandRange(0.7f, 1.2f), 0.3f, Surface == AHRealism::ESurface::Wood
					? FLinearColor(0.42f, 0.33f, 0.24f) : FLinearColor(0.3f, 0.26f, 0.2f));
			}
			break;
		case AHRealism::ESurface::Flesh:
			Fx->Puff(P, N * 60.f + FMath::VRand() * 20.f, 1.5f, 7.f + 6.f * Hard, 0.45f, 0.5f, FLinearColor(0.16f, 0.01f, 0.01f));
			break;
		default:
			break;
		}
	}

	// blood: spatter on whatever is just behind the target, drips on the floor under it
	if (bHitFlesh && ImpactSpeed > 300.f)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MeleeBlood), false, Owner);
		Q.AddIgnoredActor(Hit.GetActor());
		if (Weapon)
		{
			Q.AddIgnoredActor(Weapon);
		}
		auto Splat = [&](UMaterialInterface* Mat, const FVector& From, const FVector& Dir, float Range, float Size)
		{
			FHitResult H;
			if (Mat && World->LineTraceSingleByChannel(H, From, From + Dir * Range, ECC_Visibility, Q))
			{
				const FRotator R = (-H.ImpactNormal).Rotation() + FRotator(0.f, 0.f, FMath::FRandRange(0.f, 360.f));
				if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(World, Mat, FVector(6.f, Size, Size), H.ImpactPoint, R, 120.f))
				{
					D->SetFadeScreenSize(0.002f);
				}
			}
		};
		const FVector Through = (-N + FVector(0.f, 0.f, -0.2f)).GetSafeNormal();
		Splat(BloodSpatterDecal.LoadSynchronous(), P, Through, 180.f, FMath::Lerp(10.f, 28.f, FMath::Min(Hard, 1.f)));
		Splat(BloodDropsDecal.LoadSynchronous(), P, FVector(0.f, 0.f, -1.f), 260.f, FMath::FRandRange(8.f, 16.f));
	}
}

void UMeleeCombatComponent::SetOffhandBusy(bool bBusy, AActor* InHeldActor)
{
	bOffhandBusy = bBusy;
	HeldActor = InHeldActor;
	if (Weapon)
	{
		Weapon->SetOffhandBusy(bBusy, InHeldActor);
	}
}

void UMeleeCombatComponent::EndHitStop()
{
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	bInHitStop = false;
}

void UMeleeCombatComponent::EquipWeapon(TSubclassOf<AMeleeWeapon> NewWeaponClass)
{
	if (Weapon)
	{
		Weapon->Destroy();
		Weapon = nullptr;
	}
	WeaponClass = NewWeaponClass;
	SpawnWeapon(WeaponClass);
	SetMeleeActive(bMeleeActive);
}

void UMeleeCombatComponent::SetMeleeActive(bool bActive)
{
	bMeleeActive = bActive;
	if (Weapon)
	{
		Weapon->EndGuard();
		Weapon->CancelSwing();
		Weapon->SetActorHiddenInGame(!bActive);
	}
}

void UMeleeCombatComponent::BindInput(UInputComponent* PlayerInputComponent)
{
	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EIC)
	{
		return; // legacy input: the pawn calls StartGuard/StopGuard/DoThrust itself
	}

	if (GuardAction)
	{
		EIC->BindAction(GuardAction, ETriggerEvent::Started, this, &UMeleeCombatComponent::OnGuardStarted);
		EIC->BindAction(GuardAction, ETriggerEvent::Completed, this, &UMeleeCombatComponent::OnGuardEnded);
		EIC->BindAction(GuardAction, ETriggerEvent::Canceled, this, &UMeleeCombatComponent::OnGuardEnded);
	}

	if (ThrustAction)
	{
		EIC->BindAction(ThrustAction, ETriggerEvent::Started, this, &UMeleeCombatComponent::OnThrust);
	}
}

FVector2D UMeleeCombatComponent::FilterLook(const FVector2D& RawLookDelta)
{
	if (!Weapon || !bMeleeActive)
	{
		return RawLookDelta;
	}

	Weapon->AddMouseInput(RawLookDelta);
	return RawLookDelta * Weapon->GetLookScale();
}

void UMeleeCombatComponent::StartGuard()
{
	if (Weapon && bMeleeActive)
	{
		Weapon->BeginGuard();
	}
}

void UMeleeCombatComponent::StopGuard()
{
	if (Weapon)
	{
		Weapon->EndGuard();
	}
}

void UMeleeCombatComponent::DoThrust()
{
	if (Weapon && bMeleeActive)
	{
		Weapon->PressAttack();
	}
}

void UMeleeCombatComponent::ReleaseAttack()
{
	if (Weapon)
	{
		Weapon->ReleaseAttack();
	}
}

void UMeleeCombatComponent::OnGuardStarted(const FInputActionValue& /*Value*/) { StartGuard(); }
void UMeleeCombatComponent::OnGuardEnded(const FInputActionValue& /*Value*/)   { StopGuard(); }
void UMeleeCombatComponent::OnThrust(const FInputActionValue& /*Value*/)       { DoThrust(); }
