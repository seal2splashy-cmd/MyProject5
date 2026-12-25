// AHFxComponent.h
// Small pooled world-space effects built from engine shapes, so nothing needs a Niagara asset:
//   - Puff: a camera-facing soft sprite (lit translucent M_AH_SmokePuff) that drifts, grows and fades -
//     muzzle smoke, ejection-port wisps, plaster/concrete dust from melee hits
//   - Sparks: short glowing streaks (additive M_AH_Spark) thrown off a hard hit, falling under gravity
// Materials come from Tools/build_fx_materials_ue59.py; if they're missing the component does nothing.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AHFxComponent.generated.h"

class UDecalComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;

UCLASS(ClassGroup = (Effects), meta = (BlueprintSpawnableComponent))
class MYPROJECT5_API UAHFxComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAHFxComponent();

	/** A soft puff at Loc (world, cm) moving at Vel (cm/s), growing from Size0 to Size1 (cm) over Life (s). */
	void Puff(const FVector& Loc, const FVector& Vel, float Size0, float Size1, float Life, float Opacity,
		const FLinearColor& Tint = FLinearColor(0.55f, 0.55f, 0.55f));

	/** Count sparks thrown off a surface (Normal), Speed cm/s. */
	void Sparks(const FVector& Loc, const FVector& Normal, int32 Count, float Speed,
		const FLinearColor& Glow = FLinearColor(6.f, 2.6f, 0.7f));

	/** Blood: Count drops leaving Loc at about Vel (cm/s), spreading by Spread (0 a jet, 1 all over the place). They fall, and mark what they land on. */
	void Blood(const FVector& Loc, const FVector& Vel, int32 Count, float Spread);
	/** ...and what collects on the floor under something that's bleeding: spreads to Radius (cm) over Seconds. */
	void Pool(const FVector& Above, float Radius, float Seconds);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, Category = "FX")
	TSoftObjectPtr<UMaterialInterface> PuffMaterial;

	UPROPERTY(EditAnywhere, Category = "FX")
	TSoftObjectPtr<UMaterialInterface> SparkMaterial;

	UPROPERTY(EditAnywhere, Category = "FX")
	TSoftObjectPtr<UMaterialInterface> BloodMaterial;

	/** What a drop leaves behind (one of these at random). */
	UPROPERTY(EditAnywhere, Category = "FX")
	TArray<TSoftObjectPtr<UMaterialInterface>> BloodMarks;

	UPROPERTY(EditAnywhere, Category = "FX")
	TSoftObjectPtr<UMaterialInterface> PoolMark;

	UPROPERTY(EditAnywhere, Category = "FX", meta = (ClampMin = 1, ClampMax = 256))
	int32 MaxDrops = 90;

	UPROPERTY(EditAnywhere, Category = "FX", meta = (ClampMin = 1, ClampMax = 64))
	int32 MaxPuffs = 24;

	UPROPERTY(EditAnywhere, Category = "FX", meta = (ClampMin = 1, ClampMax = 128))
	int32 MaxSparks = 48;

	/** Puffs slow down in air and rise a little (warm gas). */
	UPROPERTY(EditAnywhere, Category = "FX")
	float PuffDrag = 4.f;

	UPROPERTY(EditAnywhere, Category = "FX")
	float PuffRise = 12.f;

private:
	enum class EKind : uint8 { Puff, Spark, Blood };
	struct FPiece
	{
		TWeakObjectPtr<UStaticMeshComponent> Comp;
		TWeakObjectPtr<UMaterialInstanceDynamic> MID;
		FVector Pos = FVector::ZeroVector, Vel = FVector::ZeroVector;
		float Age = 0.f, Life = 1.f, Size0 = 1.f, Size1 = 1.f, Opacity = 1.f, Spin = 0.f, Roll = 0.f;
		bool bActive = false;
	};
	TArray<FPiece> Puffs, SparkPieces, Drops;
	int32 NextPuff = 0, NextSpark = 0, NextDrop = 0;
	float MarkBudget = 0.f;      // decals are dear: a few a second
	void TickDrops(float Dt);
	struct FPool { TWeakObjectPtr<UDecalComponent> Decal; float Radius = 20.f, Seconds = 5.f, Age = 0.f; };
	TArray<FPool> Pools;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Owned;

	UStaticMeshComponent* MakePiece(UStaticMesh* Mesh, UMaterialInterface* Mat, UMaterialInstanceDynamic*& OutMID);
	FPiece* Take(TArray<FPiece>& Pool, int32& Next, int32 Max, EKind Kind);
};
