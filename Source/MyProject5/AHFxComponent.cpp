#include "AHFxComponent.h"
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

UAHFxComponent::FPiece* UAHFxComponent::Take(TArray<FPiece>& Pool, int32& Next, int32 Max, bool bSpark)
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
		UMaterialInterface* Mat = bSpark ? SparkMaterial.LoadSynchronous() : PuffMaterial.LoadSynchronous();
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, bSpark ? TEXT("/Engine/BasicShapes/Cube.Cube") : TEXT("/Engine/BasicShapes/Plane.Plane"));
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
	FPiece* P = Take(Puffs, NextPuff, MaxPuffs, false);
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
		FPiece* P = Take(SparkPieces, NextSpark, MaxSparks, true);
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

void UAHFxComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.05f);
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
