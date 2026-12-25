#include "AHFxComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/SoftObjectPath.h"

UAHFxComponent::UAHFxComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	bAutoActivate = true;   // after the camera has moved: sprites face it
	PuffMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/FX/M_AH_SmokePuff.M_AH_SmokePuff")));
	SparkMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/FX/M_AH_Spark.M_AH_Spark")));
	BloodMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Parts/M_AH_BloodDrop.M_AH_BloodDrop")));
	PoolMark = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Hospital/Materials/MI_AH_HospDecal_FreshPool.MI_AH_HospDecal_FreshPool")));
	for (const TCHAR* Mark : { TEXT("/Game/AnomalyHunter/Hospital/Materials/MI_AH_HospDecal_FreshDrops.MI_AH_HospDecal_FreshDrops"), TEXT("/Game/AnomalyHunter/Hospital/Materials/MI_AH_HospDecal_FreshSpatter.MI_AH_HospDecal_FreshSpatter") })
	{
		BloodMarks.Add(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(Mark)));
	}
}

UStaticMeshComponent* UAHFxComponent::MakePiece(UStaticMesh* Mesh, UMaterialInterface* Mat, UMaterialInstanceDynamic*& OutMID)
{
	AActor* Owner = GetOwner();
	if (!Owner || !Mesh || !Mat)
	{
		return nullptr;
	}
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
	C->SetStaticMesh(Mesh);
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetUsingAbsoluteScale(true);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->bReceivesDecals = false;
	C->SetVisibility(false);
	OutMID = UMaterialInstanceDynamic::Create(Mat, C);
	C->SetMaterial(0, OutMID);
	C->RegisterComponent();
	Owned.Add(C);
	return C;
}

UAHFxComponent::FPiece* UAHFxComponent::Take(TArray<FPiece>& Pool, int32& Next, int32 Max, EKind Kind)
{
	for (FPiece& P : Pool)
	{
		if (!P.bActive && P.Comp.IsValid())
		{
			return &P;
		}
	}
	if (Pool.Num() < Max)
	{
		UMaterialInterface* Mat = (Kind == EKind::Spark ? SparkMaterial : Kind == EKind::Blood ? BloodMaterial : PuffMaterial).LoadSynchronous();
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Kind == EKind::Spark ? TEXT("/Engine/BasicShapes/Cube.Cube")
			: Kind == EKind::Blood ? TEXT("/Engine/BasicShapes/Sphere.Sphere") : TEXT("/Engine/BasicShapes/Plane.Plane"));
		UMaterialInstanceDynamic* MID = nullptr;
		if (UStaticMeshComponent* C = MakePiece(Mesh, Mat, MID))
		{
			FPiece& P = Pool.AddDefaulted_GetRef();
			P.Comp = C;
			P.MID = MID;
			return &P;
		}
		return nullptr;
	}
	if (Pool.Num() == 0)
	{
		return nullptr;
	}
	FPiece& P = Pool[Next % Pool.Num()];   // all busy: recycle the oldest-ish
	Next = (Next + 1) % Pool.Num();
	return &P;
}

void UAHFxComponent::Puff(const FVector& Loc, const FVector& Vel, float Size0, float Size1, float Life, float Opacity, const FLinearColor& Tint)
{
	FPiece* P = Take(Puffs, NextPuff, MaxPuffs, EKind::Puff);
	if (!P)
	{
		return;
	}
	P->Pos = Loc;
	P->Vel = Vel;
	P->Age = 0.f;
	P->Life = FMath::Max(Life, 0.05f);
	P->Size0 = Size0;
	P->Size1 = Size1;
	P->Opacity = Opacity;
	P->Roll = FMath::FRandRange(0.f, 360.f);
	P->Spin = FMath::FRandRange(-40.f, 40.f);
	P->bActive = true;
	if (UMaterialInstanceDynamic* M = P->MID.Get())
	{
		M->SetVectorParameterValue(TEXT("Tint"), Tint);
		M->SetScalarParameterValue(TEXT("Seed"), FMath::FRand() * 100.f);
		M->SetScalarParameterValue(TEXT("Opacity"), 0.f);
	}
	if (UStaticMeshComponent* C = P->Comp.Get())
	{
		C->SetWorldLocation(Loc);
		C->SetVisibility(true);
	}
}

void UAHFxComponent::Sparks(const FVector& Loc, const FVector& Normal, int32 Count, float Speed, const FLinearColor& Glow)
{
	const FVector N = Normal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	for (int32 i = 0; i < Count; ++i)
	{
		FPiece* P = Take(SparkPieces, NextSpark, MaxSparks, EKind::Spark);
		if (!P)
		{
			return;
		}
		P->Pos = Loc + N * 0.5f;
		P->Vel = FMath::VRandCone(N, FMath::DegreesToRadians(70.f)) * Speed * FMath::FRandRange(0.4f, 1.2f);
		P->Age = 0.f;
		P->Life = FMath::FRandRange(0.15f, 0.45f);
		P->Opacity = 1.f;
		P->bActive = true;
		if (UMaterialInstanceDynamic* M = P->MID.Get())
		{
			M->SetVectorParameterValue(TEXT("Glow"), Glow * FMath::FRandRange(0.6f, 1.3f));
		}
		if (UStaticMeshComponent* C = P->Comp.Get())
		{
			C->SetWorldLocation(P->Pos);
			C->SetVisibility(true);
		}
	}
}

void UAHFxComponent::Blood(const FVector& Loc, const FVector& Vel, int32 Count, float Spread)
{
	const float Speed = static_cast<float>(Vel.Size());
	const FVector Way = Vel.GetSafeNormal(UE_SMALL_NUMBER, FVector::DownVector);
	for (int32 i = 0; i < Count; ++i)
	{
		FPiece* P = Take(Drops, NextDrop, MaxDrops, EKind::Blood);
		if (!P)
		{
			return;
		}
		P->Pos = Loc + FMath::VRand() * 0.8f;
		P->Vel = FMath::VRandCone(Way, FMath::DegreesToRadians(8.f + 80.f * Spread)) * Speed * FMath::FRandRange(0.45f, 1.15f) + FMath::VRand() * 12.f;
		P->Age = 0.f;
		P->Life = 2.5f;
		// most of a spray is mist you hardly see, with a few heavy drops in it
		P->Size0 = FMath::Lerp(0.16f, 0.85f, FMath::Pow(FMath::FRand(), 2.6f));
		P->bActive = true;
		if (UStaticMeshComponent* C = P->Comp.Get())
		{
			C->SetWorldLocation(P->Pos);
			C->SetWorldScale3D(FVector(P->Size0 * 0.01f));
			C->SetVisibility(true);
		}
	}
}

void UAHFxComponent::Pool(const FVector& Above, float Radius, float Seconds)
{
	UWorld* World = GetWorld();
	UMaterialInterface* Look = PoolMark.LoadSynchronous();
	FHitResult Hit;
	if (!World || !Look || !World->LineTraceSingleByObjectType(Hit, Above, Above - FVector(0.f, 0.f, 220.f), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(BloodPool), false, GetOwner())))
	{
		return;
	}
	const FRotator R = (-Hit.ImpactNormal).Rotation() + FRotator(0.f, 0.f, FMath::FRandRange(0.f, 360.f));
	if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(World, Look, FVector(5.f, 2.f, 2.f), Hit.ImpactPoint, R, 240.f))
	{
		D->SetFadeScreenSize(0.001f);
		FPool& P = Pools.AddDefaulted_GetRef();
		P.Decal = D;
		P.Radius = Radius;
		P.Seconds = FMath::Max(Seconds, 0.1f);
	}
}

void UAHFxComponent::TickDrops(float Dt)
{
	UWorld* World = GetWorld();
	for (int32 i = Pools.Num() - 1; i >= 0; --i)
	{
		// spreads fast, then crawls
		FPool& P = Pools[i];
		P.Age += Dt;
		const float T = FMath::Min(P.Age / P.Seconds, 1.f);
		if (UDecalComponent* D = P.Decal.Get())
		{
			const float Size = FMath::Max(2.f, P.Radius * FMath::Sqrt(T));
			D->DecalSize = FVector(5.f, Size, Size);
			D->MarkRenderStateDirty();
		}
		if (T >= 1.f || !P.Decal.IsValid())
		{
			Pools.RemoveAtSwap(i);
		}
	}
	MarkBudget = FMath::Min(MarkBudget + Dt * 14.f, 9.f);
	for (FPiece& P : Drops)
	{
		if (!P.bActive)
		{
			continue;
		}
		UStaticMeshComponent* C = P.Comp.Get();
		P.Age += Dt;
		const FVector From = P.Pos;
		P.Vel += FVector(0.f, 0.f, -980.f) * Dt;
		P.Vel *= FMath::Exp(-(0.25f / P.Size0) * Dt);      // small drops stop in the air, big ones don't notice it
		P.Pos += P.Vel * Dt;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(BloodDrop), false, GetOwner());
		FCollisionObjectQueryParams Solid(ECC_WorldStatic);
		const bool bLanded = World && World->LineTraceSingleByObjectType(Hit, From, P.Pos + P.Vel.GetSafeNormal() * 0.5f, Solid, Q);
		if (!C || bLanded || P.Age >= P.Life)
		{
			P.bActive = false;
			if (C) { C->SetVisibility(false); }
			if (bLanded && P.Size0 > 0.3f && MarkBudget >= 1.f && BloodMarks.Num() > 0)
			{
				MarkBudget -= 1.f;
				const int32 Which = P.Vel.Size() > 260.f ? BloodMarks.Num() - 1 : 0;
				const float Size = P.Size0 * FMath::FRandRange(9.f, 17.f) * (Which > 0 ? 1.7f : 1.f);
				const FRotator R = (-Hit.ImpactNormal).Rotation() + FRotator(0.f, 0.f, FMath::FRandRange(0.f, 360.f));
				if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(World, BloodMarks[Which].LoadSynchronous(), FVector(4.f, Size, Size), Hit.ImpactPoint, R, 150.f))
				{
					D->SetFadeScreenSize(0.002f);
				}
			}
			continue;
		}
		const float Stretch = 1.f + FMath::Min(static_cast<float>(P.Vel.Size()) * 0.006f, 3.5f);     // what a drop looks like at this speed
		C->SetWorldLocationAndRotation(P.Pos, FRotationMatrix::MakeFromX(P.Vel.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)).ToQuat());
		C->SetWorldScale3D(FVector(P.Size0 * Stretch, P.Size0 / FMath::Sqrt(Stretch), P.Size0 / FMath::Sqrt(Stretch)) * 0.01f);
	}
}

void UAHFxComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.05f);
	TickDrops(Dt);
	FVector CamLoc = FVector::ZeroVector;
	if (APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		CamLoc = PCM->GetCameraLocation();
	}

	for (FPiece& P : Puffs)
	{
		if (!P.bActive)
		{
			continue;
		}
		UStaticMeshComponent* C = P.Comp.Get();
		P.Age += Dt;
		if (!C || P.Age >= P.Life)
		{
			P.bActive = false;
			if (C) { C->SetVisibility(false); }
			continue;
		}
		P.Vel = P.Vel * FMath::Exp(-PuffDrag * Dt) + FVector(0.f, 0.f, PuffRise * Dt);
		P.Pos += P.Vel * Dt;
		P.Roll += P.Spin * Dt;
		const float T = P.Age / P.Life;
		const float Size = FMath::Lerp(P.Size0, P.Size1, 1.f - FMath::Square(1.f - T));   // fast then slow growth
		const float Fade = FMath::SmoothStep(0.f, 0.08f, T) * FMath::Square(1.f - T);
		const FVector ToCam = (CamLoc - P.Pos).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		// the engine plane faces +Z: point Z at the camera, then roll it so puffs don't all look alike
		const FQuat Face = FRotationMatrix::MakeFromZ(ToCam).ToQuat() * FQuat(FVector::UpVector, FMath::DegreesToRadians(P.Roll));
		C->SetWorldLocationAndRotation(P.Pos, Face);
		C->SetWorldScale3D(FVector(Size / 100.f));
		if (UMaterialInstanceDynamic* M = P.MID.Get())
		{
			M->SetScalarParameterValue(TEXT("Opacity"), P.Opacity * Fade);
		}
	}

	for (FPiece& P : SparkPieces)
	{
		if (!P.bActive)
		{
			continue;
		}
		UStaticMeshComponent* C = P.Comp.Get();
		P.Age += Dt;
		if (!C || P.Age >= P.Life)
		{
			P.bActive = false;
			if (C) { C->SetVisibility(false); }
			continue;
		}
		P.Vel += FVector(0.f, 0.f, -980.f) * Dt;
		P.Vel *= FMath::Exp(-1.5f * Dt);
		P.Pos += P.Vel * Dt;
		const float Speed = static_cast<float>(P.Vel.Size());
		const float Len = FMath::Clamp(Speed * 0.012f, 0.4f, 3.5f);   // motion streak, cm
		const float T = P.Age / P.Life;
		C->SetWorldLocationAndRotation(P.Pos, FRotationMatrix::MakeFromX(P.Vel.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)).ToQuat());
		C->SetWorldScale3D(FVector(Len / 100.f, 0.06f / 100.f, 0.06f / 100.f) * (1.f - 0.5f * T));
		if (UMaterialInstanceDynamic* M = P.MID.Get())
		{
			M->SetScalarParameterValue(TEXT("Fade"), 1.f - T);
		}
	}
}
