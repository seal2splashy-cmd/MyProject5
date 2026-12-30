#include "AHFxComponent.h"
#include "AHFlesh.h"
#include "ProceduralMeshComponent.h"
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

void UAHFxComponent::Land(const FVector& Where, const FVector& Normal, const FVector& Vel, float Size)
{
	if (MarkBudget < 1.f || BloodMarks.Num() == 0)
	{
		return;
	}
	MarkBudget -= 1.f;
	const int32 Which = Vel.Size() > 260.f ? BloodMarks.Num() - 1 : 0;
	const float S = Size * FMath::FRandRange(9.f, 17.f) * (Which > 0 ? 1.7f : 1.f);
	const FRotator R = (-Normal).Rotation() + FRotator(0.f, 0.f, FMath::FRandRange(0.f, 360.f));
	if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(GetWorld(), BloodMarks[Which].LoadSynchronous(), FVector(4.f, S, S), Where, R, 150.f))
	{
		D->SetFadeScreenSize(0.002f);
	}
}

void UAHFxComponent::Jet(const UObject* Of, int32 Which, const FVector& Loc, const FVector& Vel, float Radius)
{
	FStream* S = Streams.FindByPredicate([Of, Which](const FStream& One) { return One.Which == Which && One.Of.Get() == Of; });
	if (!S)
	{
		if (Streams.Num() >= 10) return;
		S = &Streams.AddDefaulted_GetRef();
		S->Which = Which;
		S->Of = Of;
		S->Loc = Loc;
	}
	if (!S->bOn)
	{
		S->Loc = Loc;       // a new spurt: it doesn't join on to the last one
		S->Since = 1.f;
	}
	const FVector From = S->Loc;
	S->bOn = true;
	S->R = Radius;
	S->Vel = Vel;
	S->Loc = Loc;
	const bool bFresh = S->Since >= 1.f;
	const float Dt = GetWorld() ? FMath::Clamp(GetWorld()->GetDeltaSeconds(), 0.f, 0.05f) : 0.016f;
	const int32 Num = FMath::Clamp(FMath::CeilToInt(Dt / 0.012f), 1, 4);
	for (int32 i = 0; i < Num && S->Beads.Num() < 64; ++i)
	{
		const float T = (i + 1.f) / Num;
		FBead B;
		// what left a moment ago is already on its way
		const float Gone = Dt * (1.f - T);
		// (it wavers, but one bit of it goes nearly the same way as the one before)
		const float When = static_cast<float>(GetWorld()->GetTimeSeconds()) - Gone + 13.f * Which;
		const FVector Waver(FMath::PerlinNoise1D(When * 9.f), FMath::PerlinNoise1D(When * 9.f + 31.f), FMath::PerlinNoise1D(When * 9.f + 77.f));
		B.V = Vel * (1.f + 0.07f * FMath::PerlinNoise1D(When * 13.f + 50.f)) + Waver * (Vel.Size() * 0.05f);
		B.P = FMath::Lerp(From, Loc, static_cast<double>(T)) + B.V * Gone;
		B.R = Radius * FMath::FRandRange(0.8f, 1.2f);
		B.Age = Gone;
		B.bFirst = bFresh && i == 0;
		B.bThin = (S->Count++ % 3) == 2 || FMath::FRand() < 0.2f;
		S->Beads.Add(B);
	}
	S->Since = 0.f;
}

void UAHFxComponent::Feed(const FVector& Above, float Area)
{
	UWorld* World = GetWorld();
	FHitResult Hit;
	if (!World || !World->LineTraceSingleByObjectType(Hit, Above, Above - FVector(0.f, 0.f, 260.f), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(BloodFeed), false, GetOwner())) || Hit.ImpactNormal.Z < 0.5f)
	{
		return;
	}
	FPool* Best = nullptr;
	for (FPool& P : Fed)
	{
		const float Reach = FMath::Sqrt(P.Area / UE_PI);
		if (P.Decal.IsValid() && FMath::Abs(P.At.Z - Hit.ImpactPoint.Z) < 12. && FVector::Dist2D(P.At, Hit.ImpactPoint) < 22.f + Reach)
		{
			Best = &P;
			break;
		}
	}
	if (!Best)
	{
		UMaterialInterface* Look = PoolMark.LoadSynchronous();
		const FRotator R = (-Hit.ImpactNormal).Rotation() + FRotator(0.f, 0.f, FMath::FRandRange(0.f, 360.f));
		UDecalComponent* D = Look ? UGameplayStatics::SpawnDecalAtLocation(World, Look, FVector(5.f, 1.5f, 1.5f), Hit.ImpactPoint, R, 240.f) : nullptr;
		if (!D)
		{
			return;
		}
		D->SetFadeScreenSize(0.001f);
		if (Fed.Num() >= 24) Fed.RemoveAt(0);
		Best = &Fed.AddDefaulted_GetRef();
		Best->Decal = D;
		Best->At = Hit.ImpactPoint;
	}
	Best->Area = FMath::Min(Best->Area + Area, UE_PI * FMath::Square(74.f));
}

void UAHFxComponent::Bleed(const UObject* Of, const FVector& Loc, const FVector& Dir, const UAHFleshPiece* Stump, float Since, float Lasts, float Big, float& Next, float& FedSoFar, float DeltaTime)
{
	const float Press = FMath::Exp(-Since / FMath::Max(Lasts, 0.5f));
	// The heart: faster the more of it is gone, a push and then a longer rest
	const float Beat = FMath::Frac(Since * FMath::Lerp(1.9f, 1.45f, Press) + 0.88f);
	const float Push = Since < 0.12f ? 1.f : Beat < 0.34f ? FMath::Sin(Beat / 0.34f * UE_PI) : 0.f;
	const int32 Num = Stump ? FMath::Min(Stump->NumVessels(), 2) : 1;
	if (Press > 0.10f && Push > 0.18f)
	{
		for (int32 i = 0; i < Num; ++i)
		{
			const FVector From = Stump ? Stump->GetVessel(i) : Loc;
			// each one points its own way a little, and it wanders
			const FVector Way = (Dir + FVector(FMath::PerlinNoise1D(Since * 0.7f + 11.f * i), FMath::PerlinNoise1D(Since * 0.6f + 31.f + 7.f * i), 0.25f + FMath::PerlinNoise1D(Since * 0.8f + 57.f)) * 0.30).GetSafeNormal();
			Jet(Of, i, From, Way * (FMath::Lerp(60.f, 380.f, FMath::Sqrt(Press)) * FMath::Sqrt(Push) * (i == 0 ? 1.f : 0.7f)), FMath::Lerp(0.10f, 0.30f, Press) * Big * (0.6f + 0.4f * Push));
		}
	}
	// the rest of it just wells up and runs
	Next -= DeltaTime;
	if (Next <= 0.f)
	{
		Next = FMath::Lerp(1.1f, 0.055f, FMath::Sqrt(Press)) * FMath::FRandRange(0.7f, 1.4f);
		Blood(Loc + Dir * 0.6f + FMath::VRand() * 2.2f * Big, Dir * FMath::Lerp(4.f, 34.f, Press) + FVector(0.f, 0.f, -18.f), Press > 0.45f ? 2 : 1, 0.35f);
	}
	if (Since > 0.7f)
	{
		Feed(Loc + FVector(0.f, 0.f, 6.f), DeltaTime * (760.f * Press + 6.f * FMath::Exp(-Since / 30.f)) * Big * Big);
	}
	FedSoFar += DeltaTime;
}

void UAHFxComponent::TickStreams(float Dt)
{
	UWorld* World = GetWorld();
	if (!World || (Streams.Num() == 0 && !StreamMesh))
	{
		return;
	}
	TArray<FVector> V, N;
	TArray<int32> I;
	constexpr int32 Sides = 5;
	for (int32 s = Streams.Num() - 1; s >= 0; --s)
	{
		FStream& S = Streams[s];
		S.bOn = S.Since < 0.001f;       // fed since the last tick
		S.Since += Dt;
		int32 LastRing = INDEX_NONE;
		FVector LastP = FVector::ZeroVector;
		for (int32 i = 0; i < S.Beads.Num(); ++i)
		{
			FBead& B = S.Beads[i];
			const FVector Was = B.P;
			if (B.Age > 0.f || Dt > 0.f)
			{
				B.V.Z -= 980. * Dt;
				B.P += B.V * Dt;
				B.Age += Dt;
			}
			bool bGone = B.Age > 1.6f;
			if (!bGone && (i & 1) == 0)
			{
				FHitResult Hit;
				if (World->LineTraceSingleByObjectType(Hit, Was, B.P + B.V * Dt, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(BloodJet), false, GetOwner())))
				{
					Land(Hit.ImpactPoint, Hit.ImpactNormal, B.V, FMath::Clamp(B.R * 3.2f, 0.35f, 0.9f));
					if (Hit.ImpactNormal.Z > 0.7f) Feed(Hit.ImpactPoint + FVector(0.f, 0.f, 5.f), 5.f);
					bGone = true;
				}
			}
			if (bGone)
			{
				if (i + 1 < S.Beads.Num()) S.Beads[i + 1].bFirst = true;
				S.Beads.RemoveAt(i--);
				LastRing = INDEX_NONE;
				continue;
			}
			// It gets thinner as it's drawn out, then it necks into beads, and those are what lands
			const float Break = FMath::Clamp((B.Age - 0.10f) / 0.22f, 0.f, 1.f);
			const float R = B.R * FMath::Max(0.f, 1.f - 0.30f * Break + (B.bThin ? -1.f : 0.9f) * Break);
			const FVector Way = B.V.GetSafeNormal(UE_SMALL_NUMBER, FVector::DownVector);
			const FVector U = FVector::CrossProduct(Way, FMath::Abs(Way.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal(), W = FVector::CrossProduct(Way, U);
			const int32 Ring = V.Num();
			for (int32 k = 0; k < Sides; ++k)
			{
				const float A = 2.f * UE_PI * k / Sides;
				const FVector D = U * FMath::Cos(A) + W * FMath::Sin(A);
				V.Add(B.P + D * R);
				N.Add(D);
			}
			if (LastRing != INDEX_NONE && !B.bFirst && FVector::DistSquared(LastP, B.P) < FMath::Square(16.f) && FMath::Abs(FVector::DotProduct((LastP - B.P).GetSafeNormal(), Way)) > 0.72)
			{
				for (int32 k = 0; k < Sides; ++k)
				{
					const int32 n = (k + 1) % Sides;
					I.Append({ LastRing + k, LastRing + n, Ring + n, LastRing + k, Ring + n, Ring + k });
				}
			}
			LastRing = Ring;
			LastP = B.P;
		}
		if (S.Beads.Num() == 0 && S.Since > 1.2f)
		{
			Streams.RemoveAtSwap(s);
		}
	}
	if (!StreamMesh)
	{
		StreamMesh = NewObject<UProceduralMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		StreamMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		StreamMesh->SetCanEverAffectNavigation(false);
		StreamMesh->SetUsingAbsoluteLocation(true);
		StreamMesh->SetUsingAbsoluteRotation(true);
		StreamMesh->SetUsingAbsoluteScale(true);
		StreamMesh->SetMaterial(0, BloodMaterial.LoadSynchronous());
		StreamMesh->RegisterComponent();
		StreamMesh->SetWorldTransform(FTransform::Identity);
	}
	if (I.Num() == 0)
	{
		StreamMesh->ClearMeshSection(0);
		return;
	}
	StreamMesh->CreateMeshSection_LinearColor(0, V, I, N, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false, false);
}

void UAHFxComponent::TickDrops(float Dt)
{
	TickStreams(Dt);
	for (int32 i = Fed.Num() - 1; i >= 0; --i)
	{
		// it creeps out from under, always a little behind what's been spilled
		FPool& P = Fed[i];
		UDecalComponent* D = P.Decal.Get();
		if (!D)
		{
			Fed.RemoveAt(i);
			continue;
		}
		const float Want = FMath::Sqrt(P.Area / UE_PI) * 1.25f;       // (the picture doesn't reach the edge of its square)
		if (Want > P.Now + 0.05f)
		{
			P.Now = FMath::FInterpTo(P.Now, Want, Dt, 0.8f);
			D->DecalSize = FVector(5.f, FMath::Max(P.Now, 1.5f), FMath::Max(P.Now, 1.5f));
			D->MarkRenderStateDirty();
		}
	}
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
			if (bLanded && P.Size0 > 0.3f)
			{
				Land(Hit.ImpactPoint, Hit.ImpactNormal, P.Vel, P.Size0);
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
