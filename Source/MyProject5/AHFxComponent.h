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
	/** Blood under pressure: call it every tick while it lasts. The points it's made of fly on by themselves, drawn as one stream till it breaks up.
	 *  Of, Which: whose it is, one stream each. */
	void Jet(const UObject* Of, int32 Which, const FVector& Loc, const FVector& Vel, float Radius);
	/** The end of a limb (or a neck), from the moment it's cut: every artery in it goes with the heart, less and less, and what runs out collects underneath.
	 *  Since: seconds; Lasts: how long till it's nearly done; Big: how much there is of it. Next and Fed are kept by whoever calls. */
	void Bleed(const UObject* Of, const FVector& Loc, const FVector& Dir, const class UAHFleshPiece* Stump, float Since, float Lasts, float Big, float& Next, float& Fed, float DeltaTime);
	/** This much more blood (square cm of floor) under here: makes the pool that's there bigger, or starts one. */
	void Feed(const FVector& Above, float Area);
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
	struct FPool { TWeakObjectPtr<UDecalComponent> Decal; float Radius = 20.f, Seconds = 5.f, Age = 0.f, Area = 0.f, Now = 0.f; FVector At = FVector::ZeroVector; };
	TArray<FPool> Fed;            // the ones that go on growing
	struct FBead { FVector P, V; float R, Age; bool bFirst, bThin; };
	struct FStream { TWeakObjectPtr<const UObject> Of; int32 Which = 0; TArray<FBead> Beads; float Since = 0.f; FVector Loc = FVector::ZeroVector, Vel = FVector::ZeroVector; float R = 0.f; int32 Count = 0; bool bOn = false; };
	TArray<FStream> Streams;
	UPROPERTY(Transient)
	TObjectPtr<class UProceduralMeshComponent> StreamMesh;
	void TickStreams(float Dt);
	void Land(const FVector& Where, const FVector& Normal, const FVector& Vel, float Size);
	TArray<FPool> Pools;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Owned;

	UStaticMeshComponent* MakePiece(UStaticMesh* Mesh, UMaterialInterface* Mat, UMaterialInstanceDynamic*& OutMID);
	FPiece* Take(TArray<FPiece>& Pool, int32& Next, int32 Max, EKind Kind);
};
