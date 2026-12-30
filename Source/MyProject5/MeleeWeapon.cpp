// MeleeWeapon.cpp

#include "MeleeWeapon.h"
#include "AEnemy.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"
#include "Misc/PackageName.h"

// ------------------------------------------------------------------ moves (Tools/meleesim/tunepath.py)
// Camera space, cm: X forward, Y right, Z up. Each key: main hand, which way the head points, which way the edge faces.
// Solved against his real arms as whole paths, not poses: every wrist and forearm stays inside what a person's can do from
// the wind-up to the follow-through, for the pipe and the axe alike, with the blow passing through the crosshair.

const FMeleeMoves& FMeleeMoves::TwoHanded()
{
	static const FMeleeMoves M = []
	{
		FMeleeMoves R;
		R.Rest   = FMeleeKey(FVector(44.1, 12.0, -17.3), FVector(0.320, -0.232, 0.919), FVector(0.947, 0.069, -0.312));
		R.Sprint = FMeleeKey(FVector(37, 11, -24),   FVector(0.10, -0.52, 0.85), FVector(1, 0, 0));
		R.Tuck   = FMeleeKey(FVector(35, 13, -21),   FVector(-0.06, -0.14, 0.99), FVector(1, 0, 0));
		R.Swings[0].Wind = FMeleeKey(FVector(31.6, 23.5, -9.2), FVector(-0.138, 0.500, 0.855), FVector(0.957, -0.155, 0.246));
		R.Swings[0].Hit = FMeleeKey(FVector(48.7, 2.9, -21.5), FVector(0.756, 0.127, 0.642), FVector(0.378, -0.886, -0.270));
		R.Swings[0].End = FMeleeKey(FVector(47.4, -16.6, -30.8), FVector(0.433, -0.888, 0.153), FVector(0.503, 0.097, -0.859));
		R.Swings[1].Wind = FMeleeKey(FVector(34.5, -9.4, -11.2), FVector(-0.043, -0.695, 0.718), FVector(0.994, 0.045, 0.103));
		R.Swings[1].Hit = FMeleeKey(FVector(49.1, 10.1, -19.0), FVector(0.771, -0.258, 0.583), FVector(0.323, 0.946, -0.009));
		R.Swings[1].End = FMeleeKey(FVector(41.4, 25.7, -21.0), FVector(0.212, 0.783, 0.584), FVector(0.578, 0.382, -0.722));
		R.Swings[2].Wind = FMeleeKey(FVector(22.6, 8.7, 6.8), FVector(-0.570, 0.100, 0.815), FVector(0.819, -0.010, 0.574));
		R.Swings[2].Hit = FMeleeKey(FVector(48.8, 4.5, -15.8), FVector(0.780, -0.079, 0.621), FVector(0.612, -0.115, -0.782));
		R.Swings[2].End = FMeleeKey(FVector(45.6, 2.4, -36.0), FVector(0.909, -0.246, 0.335), FVector(0.297, -0.180, -0.938));
		return R;
	}();
	return M;
}

const FMeleeMoves& FMeleeMoves::OneHanded()
{
	static const FMeleeMoves M = []
	{
		FMeleeMoves R;
		R.Rest   = FMeleeKey(FVector(45.2, 15.2, -16.8), FVector(0.380, -0.282, 0.881), FVector(0.918, -0.004, -0.398));
		R.Sprint = FMeleeKey(FVector(38, 17, -25), FVector(0.28, -0.42, 0.86), FVector(1, 0, 0));
		R.Tuck   = FMeleeKey(FVector(36, 17, -20), FVector(0.0, -0.18, 0.98), FVector(1, 0, 0));
		R.Swings[0].Wind = FMeleeKey(FVector(31.7, 27.6, -8.5), FVector(-0.093, 0.478, 0.874), FVector(0.935, -0.259, 0.241));
		R.Swings[0].Hit = FMeleeKey(FVector(52.7, 4.7, -18.1), FVector(0.828, 0.118, 0.549), FVector(0.281, -0.933, -0.223));
		R.Swings[0].End = FMeleeKey(FVector(51.3, -9.7, -29.7), FVector(0.339, -0.935, 0.106), FVector(0.602, 0.129, -0.788));
		R.Swings[1].Wind = FMeleeKey(FVector(37.5, -3.7, -10.4), FVector(-0.038, -0.745, 0.666), FVector(0.997, 0.014, 0.073));
		R.Swings[1].Hit = FMeleeKey(FVector(52.7, 15.3, -17.1), FVector(0.784, -0.326, 0.528), FVector(0.372, 0.928, 0.020));
		R.Swings[1].End = FMeleeKey(FVector(43.7, 31.4, -20.5), FVector(0.206, 0.852, 0.481), FVector(0.930, -0.016, -0.368));
		R.Swings[2].Wind = FMeleeKey(FVector(25.2, 14.9, 5.9), FVector(-0.556, 0.119, 0.822), FVector(0.824, -0.053, 0.565));
		R.Swings[2].Hit = FMeleeKey(FVector(52.8, 8.0, -15.0), FVector(0.756, -0.104, 0.646), FVector(0.635, -0.121, -0.763));
		R.Swings[2].End = FMeleeKey(FVector(47.6, 2.4, -35.2), FVector(0.836, 0.504, -0.215), FVector(0.503, -0.862, -0.062));
		return R;
	}();
	return M;
}

AMeleeWeapon::AMeleeWeapon()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics; // after the pawn has moved/rotated the camera

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Grip"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	CylinderShape = CylinderFinder.Succeeded() ? CylinderFinder.Object : nullptr;
	CubeShape = CubeFinder.Succeeded() ? CubeFinder.Object : nullptr;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); // we do our own sweeps
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->CastShadow = false;
	Parts.Add(Mesh);

	// Optional imported model (see ModelMesh); hidden until one is found.
	ModelComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Model"));
	ModelComp->SetupAttachment(Root);
	ModelComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ModelComp->SetGenerateOverlapEvents(false);
	ModelComp->CastShadow = false;
	ModelComp->SetVisibility(false);
	PartColours.Add(FLinearColor(0.35f, 0.33f, 0.30f));
	PartMaterials.Add(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
		TEXT("/Game/AnomalyHunter/Weapons/Materials/MI_AH_RustSteel.MI_AH_RustSteel"))));
	PartFallbackMaterials.Add(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Generated/Materials/M_RustMetal.M_RustMetal"))));

	// Default look: a 90 cm rusty pipe. Cylinder long axis is local Z, pitch -90 points it along +X.
	if (CylinderShape) Mesh->SetStaticMesh(CylinderShape);
	Mesh->SetRelativeLocation(FVector(45.f, 0.f, 0.f));
	Mesh->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
	Mesh->SetRelativeScale3D(FVector(0.04f, 0.04f, 0.9f));

	// Blade points live in GRIP space (not mesh space), so swapping the mesh or its
	// scale never moves the hitbox. Drag these to the ends of the striking surface.
	BladeBase = CreateDefaultSubobject<USceneComponent>(TEXT("BladeBase"));
	BladeBase->SetupAttachment(Root);
	BladeBase->SetRelativeLocation(FVector(20.f, 0.f, 0.f));

	BladeTip = CreateDefaultSubobject<USceneComponent>(TEXT("BladeTip"));
	BladeTip->SetupAttachment(Root);
	BladeTip->SetRelativeLocation(FVector(90.f, 0.f, 0.f));

	// Generated by Tools/generate_assets.py, imported by Tools/ue_setup_project.py.
	// Missing assets are simply skipped, so the weapon still works silently.
	auto Snd = [](const TCHAR* Name)
	{
		return TSoftObjectPtr<USoundBase>(FSoftObjectPath(FString::Printf(TEXT("/Game/Generated/Audio/%s.%s"), Name, Name)));
	};
	WhooshSounds   = { Snd(TEXT("SW_Melee_Whoosh_01")), Snd(TEXT("SW_Melee_Whoosh_02")) };
	FleshHitSounds = { Snd(TEXT("SW_Melee_HitFlesh_01")), Snd(TEXT("SW_Melee_HitFlesh_02")), Snd(TEXT("SW_Melee_HitFlesh_03")) };
	HardHitSounds  = { Snd(TEXT("SW_Melee_HitMetal_01")), Snd(TEXT("SW_Melee_HitMetal_02")), Snd(TEXT("SW_Melee_HitMetal_03")) };
}

UStaticMeshComponent* AMeleeWeapon::AddPart(FName Name, bool bCube, const FVector& Loc, const FRotator& Rot,
	const FVector& Scale, const FLinearColor& Colour, const TCHAR* MaterialPath)
{
	// Prefix so a part can never collide with the base components (Grip, Mesh, BladeBase, BladeTip) -
	// two subobjects with the same name is a fatal error at startup.
	const FName PartName(*FString::Printf(TEXT("Part_%s"), *Name.ToString()));
	UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(PartName);
	Part->SetupAttachment(Root);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->CastShadow = false;
	if (UStaticMesh* Shape = bCube ? CubeShape.Get() : CylinderShape.Get())
	{
		Part->SetStaticMesh(Shape);
	}
	Part->SetRelativeLocation(Loc);
	Part->SetRelativeRotation(Rot);
	Part->SetRelativeScale3D(Scale);

	Parts.Add(Part);
	PartColours.Add(Colour);
	PartMaterials.Add(MaterialPath
		? TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(MaterialPath))
		: TSoftObjectPtr<UMaterialInterface>());
	PartFallbackMaterials.Add(TSoftObjectPtr<UMaterialInterface>());
	return Part;
}

void AMeleeWeapon::SetMainPart(bool bCube, const FVector& Loc, const FRotator& Rot, const FVector& Scale,
	const FLinearColor& Colour, const TCHAR* MaterialPath)
{
	if (UStaticMesh* Shape = bCube ? CubeShape.Get() : CylinderShape.Get())
	{
		Mesh->SetStaticMesh(Shape);
	}
	Mesh->SetRelativeLocation(Loc);
	Mesh->SetRelativeRotation(Rot);
	Mesh->SetRelativeScale3D(Scale);
	PartColours[0] = Colour;
	PartMaterials[0] = MaterialPath
		? TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(MaterialPath))
		: TSoftObjectPtr<UMaterialInterface>();
}

void AMeleeWeapon::SetPartFallback(int32 PartIndex, const TCHAR* MaterialPath)
{
	if (PartFallbackMaterials.Num() < Parts.Num())
	{
		PartFallbackMaterials.SetNum(Parts.Num());
	}
	if (PartFallbackMaterials.IsValidIndex(PartIndex))
	{
		PartFallbackMaterials[PartIndex] = MaterialPath
			? TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(MaterialPath))
			: TSoftObjectPtr<UMaterialInterface>();
	}
}

void AMeleeWeapon::SetBladePoints(const FVector& Base, const FVector& Tip)
{
	BladeBase->SetRelativeLocation(Base);
	BladeTip->SetRelativeLocation(Tip);
}

void AMeleeWeapon::BeginPlay()
{
	Super::BeginPlay();
	ApplyModel();          // may move the hands and blade points, so before caching them
	CacheBladeLocals();
	ApplyLook();
}

void AMeleeWeapon::ApplyModel()
{
	bUsingModel = false;
	UStaticMesh* Model = nullptr;
	if (!ModelMesh.IsNull())
	{
		Model = ModelMesh.Get();
		if (!Model && FPackageName::DoesPackageExist(ModelMesh.GetLongPackageName()))
		{
			Model = ModelMesh.LoadSynchronous();
		}
	}
	if (!Model || !ModelComp)
	{
		return;   // keep the engine-shape look
	}

	ModelComp->SetStaticMesh(Model);
	ModelComp->SetRelativeTransform(FTransform::Identity);
	ModelComp->SetVisibility(true);
	if (!ModelMaterialOverride.IsNull()
		&& FPackageName::DoesPackageExist(ModelMaterialOverride.ToSoftObjectPath().GetLongPackageName()))
	{
		if (UMaterialInterface* Override = ModelMaterialOverride.LoadSynchronous())
		{
			for (int32 Slot = 0; Slot < ModelComp->GetNumMaterials(); ++Slot)
			{
				ModelComp->SetMaterial(Slot, Override);
			}
		}
	}
	for (UStaticMeshComponent* Part : Parts)
	{
		if (Part)
		{
			Part->SetVisibility(false);
		}
	}

	MainHandOffset = ModelMainHandOffset;
	SecondHandOffset = ModelSecondHandOffset;
	SetBladePoints(ModelBladeBase, ModelBladeTip);
	bUsingModel = true;
}

void AMeleeWeapon::ApplyLook()
{
	// Material per part, best first: the PBR weapon set (Tools/build_metahuman_gear_materials_ue59.py:
	// dark/blade/rusty steel, red paint, wood, rubber, tape), then the older generated material, then
	// the engine's tintable basic-shape material in the part's colour. Package checks first, so a
	// missing asset never logs a load warning.
	auto LoadIfPresent = [](const TSoftObjectPtr<UMaterialInterface>& Soft) -> UMaterialInterface*
	{
		if (Soft.IsNull() || !FPackageName::DoesPackageExist(Soft.ToSoftObjectPath().GetLongPackageName()))
		{
			return nullptr;
		}
		return Soft.LoadSynchronous();
	};
	UMaterialInterface* BasicShapeMat = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	for (int32 i = 0; i < Parts.Num(); ++i)
	{
		UStaticMeshComponent* Part = Parts[i];
		if (!Part) continue;

		UMaterialInterface* Textured = PartMaterials.IsValidIndex(i) ? LoadIfPresent(PartMaterials[i]) : nullptr;
		if (!Textured && PartFallbackMaterials.IsValidIndex(i))
		{
			Textured = LoadIfPresent(PartFallbackMaterials[i]);
		}
		if (Textured)
		{
			Part->SetMaterial(0, Textured);
			continue;
		}
		if (!BasicShapeMat) continue;

		const FLinearColor Colour = PartColours.IsValidIndex(i) ? PartColours[i] : FLinearColor::Gray;
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BasicShapeMat, this);
		MID->SetVectorParameterValue(TEXT("Color"), Colour);
		Part->SetMaterial(0, MID);
	}
}

void AMeleeWeapon::PlayRandom(const TArray<TSoftObjectPtr<USoundBase>>& Sounds, const FVector& Where, float Volume, float Pitch)
{
	if (Sounds.Num() == 0) return;
	if (USoundBase* Sound = AHRealism::Best(Sounds[FMath::RandRange(0, Sounds.Num() - 1)]))
	{
		AHRealism::PlayAt(this, Sound, Where, Volume * SoundVolume, Pitch, 2500.f);
	}
}

void AMeleeWeapon::CacheBladeLocals()
{
	// Blade points relative to the grip, so we can evaluate them for any
	// sub-step pose without actually moving the actor.
	LocalBase = BladeBase->GetRelativeLocation();
	LocalTip = BladeTip->GetRelativeLocation();
}

void AMeleeWeapon::InitialiseFor(UCameraComponent* InCamera)
{
	Camera = InCamera;
	if (!InCamera)
	{
		return;
	}

	if (AActor* OwnerActor = GetOwner())
	{
		AddTickPrerequisiteActor(OwnerActor);
	}

	// Held in first person: every visible part is drawn as first person (see bFirstPersonRendering)
	TInlineComponentArray<UPrimitiveComponent*> Prims(this);
	for (UPrimitiveComponent* Prim : Prims)
	{
		Prim->SetFirstPersonPrimitiveType(bFirstPersonRendering
			? EFirstPersonPrimitiveType::FirstPerson : EFirstPersonPrimitiveType::None);
	}

	CacheBladeLocals();
	SnapToTarget(InCamera->GetComponentTransform());
}

void AMeleeWeapon::SnapToTarget(const FTransform& CamXf)
{
	LastCameraPos = CamXf.GetLocation();
	HandPos = ComputeTargetWorld(CamXf);
	HandVel = FVector::ZeroVector;
	HandRot = ComputeTargetRotation(CamXf, HandPos, FVector::ZeroVector);
	HandSpin = FVector::ZeroVector;
	bHasPrevLocal = false;
	GatherBladePoints(HandPos, HandRot, PrevBladePoints);
	HitThisSwing.Reset();
	TipSpeed = 0.f;
	SetActorLocationAndRotation(RootFor(HandPos, HandRot), HandRot);
}

void AMeleeWeapon::AddMouseInput(const FVector2D& LookDelta)
{
	Flick += LookDelta;
	if (!bGuarding)
	{
		return; // not guarding: the mouse only turns the camera, sway comes from inertia
	}

	FVector2D D = LookDelta * SwingSensitivity;
	if (bInvertSwingY)
	{
		D.Y = -D.Y;
	}

	GuardOffset += D;
	if (GuardOffset.Size() > ControlRadius)
	{
		GuardOffset = GuardOffset.GetSafeNormal() * ControlRadius;
	}
}

void AMeleeWeapon::BeginGuard()
{
	if (Phase == ESwing::Wind || Phase == ESwing::Held)
	{
		CancelSwing();       // raising a guard out of a wind-up is how you feint
	}
	if (!bGuarding && GetWorld())
	{
		GuardedAt = static_cast<float>(GetWorld()->GetTimeSeconds());
	}
	bGuarding = true;
	GuardOffset = FVector2D::ZeroVector;
}

float AMeleeWeapon::GetGuardAge() const
{
	return bGuarding && GetWorld() ? static_cast<float>(GetWorld()->GetTimeSeconds()) - GuardedAt : 100.f;
}

void AMeleeWeapon::Jar(const FVector& Way, float Hard)
{
	HandVel += Way.GetSafeNormal() * 430.f * Hard;
	HandSpin += (FVector::CrossProduct(FVector::UpVector, Way.GetSafeNormal()) * 5.f + FMath::VRand() * 2.5f) * Hard;
}

void AMeleeWeapon::EndGuard()
{
	bGuarding = false;
	GuardOffset = FVector2D::ZeroVector;
}

// ------------------------------------------------------------------ swinging

AMyFPSPawn* AMeleeWeapon::GetPawnOwner() const
{
	return Cast<AMyFPSPawn>(GetOwner());
}

const FMeleeMoves& AMeleeWeapon::Moves() const
{
	return bTwoHanded && !bOffhandBusy ? FMeleeMoves::TwoHanded() : FMeleeMoves::OneHanded();
}

FMeleeKey AMeleeWeapon::CarryKey() const
{
	const FMeleeMoves& M = Moves();
	FMeleeKey K;
	K.Hand = FMath::Lerp(FMath::Lerp(M.Rest.Hand, M.Sprint.Hand, SprintAlpha), M.Tuck.Hand, TuckAlpha);
	K.Rot = FQuat::Slerp(FQuat::Slerp(M.Rest.Rot, M.Sprint.Rot, SprintAlpha), M.Tuck.Rot, TuckAlpha);
	return K;
}

float AMeleeWeapon::WallAhead(const FTransform& CamXf) const
{
	const UWorld* World = GetWorld();
	if (!World || IsUnarmed())
	{
		return 0.f;
	}
	// from the eye to where the end of it is when you simply carry it
	const FMeleeKey& Rest = Moves().Rest;
	const FVector Butt = RootFor(Rest.Hand, Rest.Rot);
	const FVector End = Butt + Rest.Rot.RotateVector(LocalTip);
	const FVector Reach(End.X + 6.0, End.Y * 0.5, 0.0);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MeleeWallAhead), false, this);
	Params.AddIgnoredActor(GetOwner());
	FCollisionObjectQueryParams Solid;
	Solid.AddObjectTypesToQuery(ECC_WorldStatic);
	Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
	FHitResult Hit;
	if (!World->SweepSingleByObjectType(Hit, CamXf.GetLocation(), CamXf.TransformPosition(Reach), FQuat::Identity, Solid, FCollisionShape::MakeSphere(5.f), Params))
	{
		return 0.f;
	}
	return Hit.bStartPenetrating ? 1.f : FMath::Clamp((1.f - Hit.Time) * 2.2f, 0.f, 1.f);
}

void AMeleeWeapon::PressAttack()
{
	bAttackHeld = true;
	if (bGuarding)
	{
		Thrust();
		return;
	}
	if (Phase == ESwing::None && SinceSwing >= 0.38f * RecoverSeconds)
	{
		StartSwing();
	}
	else if (Phase != ESwing::Wind && Phase != ESwing::Held)
	{
		bQueued = true;          // clicked a bit early: it follows straight on
	}
}

void AMeleeWeapon::ReleaseAttack()
{
	bAttackHeld = false;
}

void AMeleeWeapon::CancelSwing()
{
	bQueued = false;
	bAttackHeld = false;
	if (Phase != ESwing::None)
	{
		EnterPhase(ESwing::None);
	}
}

int32 AMeleeWeapon::PickSwing() const
{
	// flick the mouse the way you want to hit; otherwise carry on from the side the last one finished on
	if (Flick.Size() > 2.2f)
	{
		if (FMath::Abs(Flick.X) >= FMath::Abs(Flick.Y))
		{
			return Flick.X > 0.f ? 1 : 0;
		}
		return 2;
	}
	// an arm that hangs on the right is reached from the right: from the other side the chest is in the way
	if (AimSide != 0)
	{
		return AimSide > 0 ? 0 : 1;
	}
	return SinceSwing > 1.6f || SwingIndex != 0 ? 0 : 1;
}

void AMeleeWeapon::StartSwing()
{
	TakeAim();
	SwingIndex = PickSwing();
	if (AMyFPSPawn* Bends = GetPawnOwner(); Bends && Camera.IsValid() && Camera->GetForwardVector().Z < -0.45)
	{
		// something low down: the knees and the back go with it, from the wind-up on
		const float Short = SteerSwing(Camera->GetComponentTransform());
		if (Short > 4.f) Bends->Stoop(FMath::Min(Short * 0.9f, 38.f), WindSeconds + 0.05f);
	}
	bQueued = false;
	bHeavy = false;
	HoldTime = 0.f;
	Fatigue = 1.f;
	if (const AMyFPSPawn* Pawn = GetPawnOwner())
	{
		const float Left = Pawn->GetStamina() / FMath::Max(Pawn->GetMaxStamina(), 1.f);
		Fatigue = 1.f + 0.35f * (1.f - FMath::SmoothStep(0.f, 0.35f, Left));
	}
	if (bTwoHanded && bOffhandBusy)
	{
		Fatigue *= 1.25f;        // one hand on a two-handed weapon
	}
	EnterPhase(ESwing::Wind);
}

void AMeleeWeapon::TakeAim()
{
	AimOn = nullptr;
	AimSide = 0;
	Steer = FVector::ZeroVector;
	const UCameraComponent* Cam = Camera.Get();
	const UWorld* World = GetWorld();
	if (!Cam || !World || SwingSteer <= 0.f || IsUnarmed())
	{
		return;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MeleeAim), false, this);
	Params.AddIgnoredActor(GetOwner());
	AEnemy::SeePastCapsules(World, Params);
	FCollisionObjectQueryParams Bodies;
	Bodies.AddObjectTypesToQuery(ECC_Pawn);
	Bodies.AddObjectTypesToQuery(ECC_PhysicsBody);
	const FVector Eye = Cam->GetComponentLocation(), Ahead = Cam->GetForwardVector();
	// exactly what you're looking at; failing that, whatever is nearest to it
	for (const float Radius : { 2.f, 9.f, 22.f })
	{
		TArray<FHitResult> All;
		World->SweepMultiByObjectType(All, Eye + Ahead * (Radius + 5.f), Eye + Ahead * SwingReach, FQuat::Identity, Bodies, FCollisionShape::MakeSphere(Radius), Params);
		const FHitResult* Best = nullptr;
		float Least = 1.e9f;
		for (const FHitResult& Hit : All)
		{
			const AEnemy* Enemy = Cast<AEnemy>(Hit.GetActor());
			if (!Enemy || !Hit.GetComponent() || !Enemy->IsFleshThere(Hit))
			{
				continue;
			}
			const FVector To = Hit.ImpactPoint - Eye;
			const float Off = static_cast<float>(FVector::VectorPlaneProject(To, Ahead).Size() + To.Size() * 0.06f) + (Enemy->IsDead() ? 25.f : 0.f);
			if (Off < Least)
			{
				Least = Off;
				Best = &Hit;
			}
		}
		FHitResult Wall;
		if (Best && !World->LineTraceSingleByObjectType(Wall, Eye, Best->ImpactPoint - Ahead * 3.f, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			const bool bBone = !Best->BoneName.IsNone();
			AimOn = Best->GetComponent();
			AimBone = bBone ? Best->BoneName : NAME_None;
			AimLocal = AimOn->GetSocketTransform(AimBone).InverseTransformPosition(Best->ImpactPoint + Ahead * 3.f);        // the middle of it, more or less
			const double Aside = FVector::DotProduct(Best->ImpactPoint - Best->GetActor()->GetActorLocation(), Cam->GetRightVector());
			AimSide = FMath::Abs(Aside) > 13. ? (Aside > 0. ? 1 : -1) : 0;
			return;
		}
	}
}

bool AMeleeWeapon::GetAim(FVector& OutWorld) const
{
	const USceneComponent* On = AimOn.Get();
	if (!On)
	{
		return false;
	}
	OutWorld = On->GetSocketTransform(AimBone).TransformPosition(AimLocal);
	return true;
}

float AMeleeWeapon::SteerSwing(const FTransform& CamXf)
{
	FVector At;
	if (!GetAim(At))
	{
		return 0.f;
	}
	const FVector Local = CamXf.InverseTransformPosition(At);
	const FMeleeKey& Hit = Moves().Swings[FMath::Clamp(SwingIndex, 0, 2)].Hit;
	// any part of the edge will do, but best with the outer half of it
	auto Edge = [&](float T) { return Hit.Hand + Hit.Rot.RotateVector(FMath::Lerp(LocalBase, LocalTip, T) - FVector(MainHandOffset, 0.f, 0.f)); };
	const FVector P = FMath::ClosestPointOnSegment(Local, Edge(0.35f), Edge(0.88f));
	const FVector Off = Local - P;
	const FVector Aside = FVector(0.f, Off.Y, Off.Z).GetClampedToMaxSize(SwingSteer);
	const float Arm = SwingSteer * 0.7f;       // as far as the arms still go
	Steer = FVector(FMath::Clamp(static_cast<float>(Off.X), -Arm, Arm), Aside.Y, Aside.Z);
	return FMath::Max(0.f, static_cast<float>(Off.X) - Arm);
}

void AMeleeWeapon::EnterPhase(ESwing To)
{
	const bool bEnded = To == ESwing::None && Phase != ESwing::None && Phase != ESwing::Draw;
	Phase = To;
	PhaseTime = 0.f;
	bHasPrevLocal = false;
	if (bEnded)
	{
		UE_LOG(LogTemp, Log, TEXT("[Swing] meant for %s, hit %s"), *AimBone.ToString(), LastHitOn.IsNone() ? TEXT("nothing") : *LastHitOn.ToString());
		SinceSwing = 0.f;
	}
	if (To == ESwing::Strike)
	{
		HitThisSwing.Reset();
		bWhooshed = false;
		DragLeft = 0.f;
		if (AMyFPSPawn* Pawn = GetPawnOwner())
		{
			Pawn->SpendStamina(bHeavy ? SwingStamina.Y : SwingStamina.X);
			if (Pawn->IsOnGround() && !Pawn->IsCrouched())
			{
				const FVector Fwd = Pawn->GetActorForwardVector().GetSafeNormal2D();
				// you step into it: as far as it takes, if that's a step
				TakeAim();
				const float Short = Camera.IsValid() ? SteerSwing(Camera->GetComponentTransform()) : 0.f;
				const float Down = Camera.IsValid() ? FMath::Max(0.f, static_cast<float>(-Camera->GetForwardVector().Z)) : 0.f;
				Pawn->AddBodyPush(Fwd * FMath::Max(bHeavy ? 95.f : 50.f, FMath::Min(Short * 9.f, 430.f) * (1.f - 0.6f * Down)));
				if (Down > 0.3f && Short > 4.f)
				{
					Pawn->Stoop(FMath::Min(Short * 1.1f, 42.f), StrikeSeconds * Fatigue + 0.10f);
				}
				LastHitOn = NAME_None;
				UE_LOG(LogTemp, Log, TEXT("[Swing] %d%s for %s on %s: over %.0f, up %.0f, out %.0f, %.0f short"), SwingIndex, bHeavy ? TEXT(" heavy") : TEXT(""), *AimBone.ToString(), *GetNameSafe(AimOn.IsValid() ? AimOn->GetOwner() : nullptr), Steer.Y, Steer.Z, Steer.X, Short);
			}
		}
	}
}

void AMeleeWeapon::Drive(const FTransform& CamXf, float H, const FVector& Target, const FVector& RelVel, FDrive& Out)
{
	const AMyFPSPawn* Whose = GetPawnOwner();
	const float Arm = ((bOffhandBusy && bTwoHanded && !IsUnarmed()) ? OneHandedStrength : 1.f) * (Whose ? 1.f - 0.5f * Whose->GetArmLimp(false) : 1.f);
	const float Light = FMath::Pow(1.8f / FMath::Max(MassKg, 0.2f), 0.28f);      // light things answer quicker
	Out.PosRate = FMath::Sqrt(Stiffness * Arm / FMath::Max(MassKg, 0.1f));
	Out.PosDamp = DampingRatio;
	if (IsUnarmed() || (bGuarding && Phase == ESwing::None))
	{
		Out.Pos = Target;
		Out.Rot = ComputeTargetRotation(CamXf, HandPos, RelVel);
		Out.RotRate = RotationSharpness * (IsUnarmed() ? 1.2f : 1.f);
		Out.RotDamp = 0.9f;
		return;
	}

	PhaseTime += H * (Phase == ESwing::Strike && DragLeft > 0.f ? 0.3f : 1.f) / (Phase == ESwing::Strike || Phase == ESwing::Wind ? Fatigue : 1.f);
	DragLeft -= H;
	if (Phase == ESwing::None)
	{
		SinceSwing += H;
	}
	AMyFPSPawn* Pawn = GetPawnOwner();
	const FMeleeMoves& M = Moves();
	const float Side = SwingIndex == 0 ? 1.f : (SwingIndex == 1 ? -1.f : 0.f);    // which shoulder it comes from

	// ---- what happens next
	if (Phase == ESwing::Draw && PhaseTime > 0.32f)
	{
		EnterPhase(ESwing::None);
		SinceSwing = 10.f;
	}
	if (Phase == ESwing::None && bQueued && SinceSwing >= 0.38f * RecoverSeconds)
	{
		StartSwing();
		bHeavy = false;
	}
	if (Phase == ESwing::Wind && PhaseTime >= WindSeconds)
	{
		if (!bAttackHeld)
		{
			EnterPhase(ESwing::Strike);
		}
		else
		{
			HoldTime += H;
			if (HoldTime > HeavyHoldSeconds)
			{
				bHeavy = true;
				SwingIndex = 2;                 // kept holding: it goes up over the head
				EnterPhase(ESwing::Held);
			}
		}
	}
	if (Phase == ESwing::Held && PhaseTime > 0.16f && (!bAttackHeld || PhaseTime > MaxHoldSeconds))
	{
		bAttackHeld = false;
		EnterPhase(ESwing::Strike);
	}
	const float StrikeTime = FMath::Max(StrikeSeconds * (bHeavy ? 0.94f : 1.f), 0.05f);
	if (Phase == ESwing::Strike && PhaseTime >= StrikeTime)
	{
		EnterPhase(ESwing::Follow);
	}
	if (Phase == ESwing::Follow && PhaseTime >= 0.09f)
	{
		EnterPhase(ESwing::None);
	}

	// ---- where that puts the hands
	const FMeleeSwing& S = M.Swings[FMath::Clamp(SwingIndex, 0, 2)];
	FVector LocalPos;
	FQuat LocalRot;
	FVector Lean = FVector::ZeroVector;            // the body goes with it: yaw, pitch, roll of the view (degrees)
	switch (Phase)
	{
	case ESwing::Wind:
	case ESwing::Held:
	{
		LocalPos = S.Wind.Hand;
		LocalRot = S.Wind.Rot;
		if (Phase == ESwing::Held)
		{
			// holding all that up there: it shakes a little, more the longer you wait
			const float Shake = 0.25f + 0.5f * FMath::Clamp(PhaseTime / MaxHoldSeconds, 0.f, 1.f);
			LocalPos += FVector(FMath::PerlinNoise1D(PhaseTime * 7.f), FMath::PerlinNoise1D(PhaseTime * 8.3f + 20.f), FMath::PerlinNoise1D(PhaseTime * 9.1f + 40.f)) * Shake;
		}
		Out.PosRate = 24.f * Light * Arm; Out.PosDamp = 0.8f;
		Out.RotRate = 21.f * Light * Arm; Out.RotDamp = 0.75f;
		Lean = Side != 0.f ? FVector(2.6f * Side, 0.4f, 1.4f * Side) : FVector(0.6f, 2.2f, 0.f);
		break;
	}
	case ESwing::Strike:
	{
		// starts slowly, is fastest as it lands; the head trails the hands, then whips through
		const float U = FMath::Pow(FMath::Clamp(PhaseTime / StrikeTime, 0.f, 1.f), 1.45f);
		const FVector Ctl = 2.f * S.Hit.Hand - (S.Wind.Hand + S.End.Hand) * 0.5f;
		LocalPos = S.Wind.Hand * FMath::Square(1.f - U) + Ctl * (2.f * U * (1.f - U)) + S.End.Hand * FMath::Square(U);
		SteerSwing(CamXf);
		LocalPos += Steer * FMath::SmoothStep(0.f, 0.42f, U) * (1.f - 0.6f * FMath::SmoothStep(0.6f, 1.f, U));
		const float Q = FMath::Pow(U, 1.18f);
		LocalRot = Q <= 0.5f ? FQuat::Slerp(S.Wind.Rot, S.Hit.Rot, Q * 2.f) : FQuat::Slerp(S.Hit.Rot, S.End.Rot, Q * 2.f - 1.f);
		Out.PosRate = 58.f * Light * Arm; Out.PosDamp = 0.9f;
		Out.RotRate = 56.f * Light * Arm; Out.RotDamp = 0.9f;
		if (bHasPrevLocal && H > 1.e-5f)
		{
			const FQuat CamQ = CamXf.GetRotation();
			Out.Vel = CamQ.RotateVector((LocalPos - PrevLocalPos) / H).GetClampedToMaxSize(650.f);
			FQuat Turn = LocalRot * PrevLocalRot.Inverse();
			Turn.Normalize();
			if (Turn.W < 0.f)
			{
				Turn = -Turn;
			}
			Out.Spin = CamQ.RotateVector(Turn.ToRotationVector() / H).GetClampedToMaxSize(bHeavy ? 24.f : 21.f);
		}
		Lean = Side != 0.f ? FVector(-4.2f * Side, -1.0f, -2.2f * Side) * U : FVector(-0.8f, -4.0f, 0.f) * U;
		if (!bWhooshed && U > 0.12f)
		{
			bWhooshed = true;
			const float Pitch = FMath::Clamp(1.25f - 0.12f * MassKg, 0.7f, 1.3f) * FMath::FRandRange(0.94f, 1.06f) * (bHeavy ? 0.88f : 1.f);
			PlayRandom(WhooshSounds, HandPos + HandRot.GetAxisX() * 50.f, bHeavy ? 1.f : 0.75f, Pitch);
		}
		break;
	}
	case ESwing::Follow:
	{
		LocalPos = S.End.Hand + Steer * 0.4f;
		LocalRot = S.End.Rot;
		Out.PosRate = 22.f * Light * Arm; Out.PosDamp = 1.05f;
		Out.RotRate = 25.f * Light * Arm; Out.RotDamp = 1.15f;
		Lean = Side != 0.f ? FVector(-3.0f * Side, -0.8f, -1.6f * Side) : FVector(-0.6f, -3.0f, 0.f);
		break;
	}
	default:
	{
		const FMeleeKey Carry = CarryKey();
		LocalPos = Carry.Hand;
		LocalRot = Carry.Rot;
		// carried in the same hands on the same chest as the gun: the same steps, breaths and turns move it
		if (Pawn)
		{
			FVector SwayLoc;
			FRotator SwayRot;
			Pawn->GetCarrySway(SwayLoc, SwayRot);
			LocalPos += SwayLoc * 0.9f;
			LocalRot = (SwayRot.Quaternion() * LocalRot).GetNormalized();
		}
		const float Back = FMath::SmoothStep(0.f, 1.f, SinceSwing / FMath::Max(RecoverSeconds, 0.05f));
		Out.PosRate = FMath::Lerp(12.f, 19.f, Back) * Light * Arm; Out.PosDamp = 0.85f;
		Out.RotRate = FMath::Lerp(11.f, 13.f, Back) * Light * Arm; Out.RotDamp = 0.8f;
		break;
	}
	}
	Out.Pos = CamXf.TransformPosition(LocalPos);
	Out.Rot = CamXf.GetRotation() * LocalRot;
	PrevLocalPos = LocalPos;
	PrevLocalRot = LocalRot;
	bHasPrevLocal = true;
	if (Pawn)
	{
		Pawn->SetMeleeLean(Lean * (bHeavy ? 1.35f : 1.f) * FMath::Clamp(MassKg / 1.8f, 0.6f, 1.4f));
	}
}

void AMeleeWeapon::Thrust()
{
	if (const UCameraComponent* Cam = Camera.Get())
	{
		HandVel += Cam->GetForwardVector() * (ThrustImpulse / MassKg);
	}
}

FVector AMeleeWeapon::ComputeTargetWorld(const FTransform& CamXf) const
{
	const FVector Local = bGuarding ? RestOffset + GuardPose + FVector(0.f, GuardOffset.X, GuardOffset.Y)
		: CarryKey().Hand;
	return CamXf.TransformPosition(Local);
}

FQuat AMeleeWeapon::ComputeTargetRotation(const FTransform& CamXf, const FVector& Hand, const FVector& RelVel) const
{
	if (!bGuarding)
	{
		return CamXf.GetRotation() * CarryKey().Rot;
	}
	const FVector CamFwd = CamXf.GetUnitAxis(EAxis::X);
	const FVector CamUp = CamXf.GetUnitAxis(EAxis::Z);
	const FVector Shoulder = CamXf.TransformPosition(ShoulderOffset);

	// Blade leans out along the shoulder->hand line (pendulum), tilted up so it reads as "held".
	const FVector Out = (Hand - Shoulder).GetSafeNormal(UE_SMALL_NUMBER, CamFwd);
	const FVector BladeDir = (Out + CamUp * BladeUpBias).GetSafeNormal(UE_SMALL_NUMBER, CamFwd);

	// Edge faces forward at rest, and turns into the direction of travel when you actually swing.
	const float W = FMath::Clamp(RelVel.Size() / EdgeAlignSpeed, 0.f, 1.f);
	FVector EdgeHint = FMath::Lerp(CamFwd, RelVel.GetSafeNormal(), W);
	EdgeHint -= FVector::DotProduct(EdgeHint, BladeDir) * BladeDir;
	if (EdgeHint.SizeSquared() < 1e-4f)
	{
		EdgeHint = CamUp - FVector::DotProduct(CamUp, BladeDir) * BladeDir;
	}

	return FRotationMatrix::MakeFromXZ(BladeDir, EdgeHint.GetSafeNormal()).ToQuat();
}

void AMeleeWeapon::GatherBladePoints(const FVector& Pos, const FQuat& Rot, TArray<FVector>& Out) const
{
	const FTransform Xf(Rot, RootFor(Pos, Rot), GetActorScale3D());
	const FVector A = Xf.TransformPosition(LocalBase);
	const FVector B = Xf.TransformPosition(LocalTip);

	const int32 N = FMath::Max(2, BladeSamples);
	Out.Reset(N);
	for (int32 i = 0; i < N; ++i)
	{
		Out.Add(FMath::Lerp(A, B, static_cast<float>(i) / static_cast<float>(N - 1)));
	}
}

void AMeleeWeapon::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const UCameraComponent* Cam = Camera.Get();
	if (!Cam || DeltaSeconds <= 0.f)
	{
		return;
	}

	const FTransform CamXf = Cam->GetComponentTransform();
	const FVector CamPos = CamXf.GetLocation();

	// Holstered: just follow the hand, never sweep, so idle sway can't hurt anything
	if (IsHidden() || FVector::DistSquared(CamPos, LastCameraPos) > FMath::Square(TeleportSnapDistance))
	{
		bWasHidden = IsHidden();
		CancelSwing();
		SnapToTarget(CamXf);
		return;
	}
	if (bWasHidden)
	{
		// taken out: it comes up from the belt, on the same springs as everything else
		bWasHidden = false;
		if (!IsUnarmed())
		{
			EnterPhase(ESwing::Draw);
			HandPos = CamXf.TransformPosition(FVector(30.f, 20.f, -58.f));
			HandRot = CamXf.GetRotation() * FRotationMatrix::MakeFromXZ(FVector(0.62f, -0.2f, 0.2f), FVector::ForwardVector).ToQuat();
			HandVel = HandSpin = FVector::ZeroVector;
			GatherBladePoints(HandPos, HandRot, PrevBladePoints);
		}
	}

	const float Dt = FMath::Min(DeltaSeconds, 0.1f); // don't explode on hitches
	Flick *= FMath::Exp(-9.f * Dt);
	{
		const AMyFPSPawn* Pawn = GetPawnOwner();
		SprintAlpha = FMath::FInterpTo(SprintAlpha, Pawn && Pawn->IsSprinting() && Phase == ESwing::None && !bGuarding ? 1.f : 0.f, Dt, 6.f);
		TuckAlpha = FMath::FInterpTo(TuckAlpha, WallAhead(CamXf), Dt, 7.f);
	}
	const FVector CamVel = (CamPos - LastCameraPos) / Dt;
	LastCameraPos = CamPos;

	const FVector Target = ComputeTargetWorld(CamXf);
	if (PrevBladePoints.Num() == 0)
	{
		GatherBladePoints(HandPos, HandRot, PrevBladePoints);
	}
	const FVector FrameStartTip = PrevBladePoints.Last();
	SimulateHand(CamXf, CamVel, Dt, Target);

	TipSpeed = FVector::Dist(FrameStartTip, PrevBladePoints.Last()) / Dt;
	if (TipSpeed < SwingResetSpeed && (Phase == ESwing::None || IsUnarmed()))
	{
		HitThisSwing.Reset();
	}

	// Whoosh when the hand (relative to the camera, so walking doesn't count) gets fast.
	// Heavier weapons whoosh lower.
	const float RelHandSpeed = (HandVel - CamVel).Size();
	const bool bFast = RelHandSpeed > WhooshSpeed;
	const float NowTime = GetWorld()->GetTimeSeconds();
	if (bFast && !bWasFastLastFrame && Phase == ESwing::None && NowTime - LastWhooshTime > 0.25f)
	{
		LastWhooshTime = NowTime;
		const float Pitch = FMath::Clamp(1.25f - 0.12f * MassKg, 0.7f, 1.3f) * FMath::FRandRange(0.94f, 1.06f);
		const float Volume = FMath::Clamp(RelHandSpeed / (WhooshSpeed * 2.5f), 0.3f, 1.f);
		PlayRandom(WhooshSounds, PrevBladePoints.Last(), Volume, Pitch);
	}
	bWasFastLastFrame = bFast;

	SetActorLocationAndRotation(RootFor(HandPos, HandRot), HandRot);
}

void AMeleeWeapon::SimulateHand(const FTransform& CamXf, const FVector& CamVel, float Dt, const FVector& Target)
{
	if (PrevBladePoints.Num() == 0)
	{
		GatherBladePoints(HandPos, HandRot, PrevBladePoints);
	}
	// never coarser than 4 ms: a strike is over in 120-180
	const int32 Steps = FMath::Clamp(FMath::Max(SubSteps, FMath::CeilToInt(Dt / 0.004f)), 1, 25);
	const float H = Dt / static_cast<float>(Steps);

	TArray<FVector> CurrPoints;
	CurrPoints.Reserve(PrevBladePoints.Num());

	for (int32 Step = 0; Step < Steps; ++Step)
	{
		FDrive D;
		Drive(CamXf, H, Target, HandVel - CamVel, D);

		// Spring-damper towards the target. Damping is relative to the camera's velocity (and to the swing's own),
		// so walking doesn't make the weapon trail miles behind - only turning and swinging do.
		HandVel += ((D.Pos - HandPos) * (D.PosRate * D.PosRate) - (HandVel - CamVel - D.Vel) * (2.f * D.PosDamp * D.PosRate)) * H;
		HandPos += HandVel * H;            // semi-implicit Euler: velocity first, then position. Stable at these step sizes.

		// The head has weight as well: turning it takes a moment, and it swings past.
		FQuat Off = D.Rot * HandRot.Inverse();
		Off.Normalize();
		if (Off.W < 0.f)
		{
			Off = -Off;
		}
		HandSpin += (Off.ToRotationVector() * (D.RotRate * D.RotRate) - (HandSpin - D.Spin) * (2.f * D.RotDamp * D.RotRate)) * H;
		HandSpin = HandSpin.GetClampedToMaxSize(40.f);
		HandRot = (FQuat::MakeFromRotationVector(HandSpin * H) * HandRot).GetNormalized();
		HandVelRel = HandVel - CamVel;

		GatherBladePoints(HandPos, HandRot, CurrPoints);

		if (CanTouch() && SweepBlade(PrevBladePoints, CurrPoints, H))
		{
			// The hit changed our position/velocity; re-sample so next step sweeps from the right place.
			GatherBladePoints(HandPos, HandRot, CurrPoints);
		}

		if (bDrawDebug)
		{
			const float Speed01 = FMath::Clamp(HandVel.Size() / 1500.f, 0.f, 1.f);
			const FColor Col = FLinearColor::LerpUsingHSV(FLinearColor::Green, FLinearColor::Red, Speed01).ToFColor(true);
			DrawDebugLine(GetWorld(), CurrPoints[0], CurrPoints.Last(), Col, false, 0.4f, 0, 0.6f);
		}

		PrevBladePoints = CurrPoints;
	}

}

bool AMeleeWeapon::SweepFlesh(const FVector& A0, const FVector& B0, const FVector& A1, const FVector& B1, const FCollisionQueryParams& Params, float StepDt)
{
	// The whole edge at once. (Points along it, 15 cm from one to the next, let an arm through between them.)
	const FVector M0 = (A0 + B0) * 0.5f, M1 = (A1 + B1) * 0.5f;
	const FVector Axis = ((B0 - A0) + (B1 - A1)).GetSafeNormal();
	const float Half = static_cast<float>(FVector::Dist(A1, B1)) * 0.5f;
	if (Axis.IsNearlyZero() || (M1.Equals(M0, 0.01f) && B1.Equals(B0, 0.01f)))
	{
		return false;
	}
	FCollisionObjectQueryParams Bodies;
	Bodies.AddObjectTypesToQuery(ECC_Pawn);
	Bodies.AddObjectTypesToQuery(ECC_PhysicsBody);
	TArray<FHitResult> All;
	GetWorld()->SweepMultiByObjectType(All, M0, M1 + (M1 - M0) * 0.15f, FRotationMatrix::MakeFromZ(Axis).ToQuat(), Bodies, FCollisionShape::MakeCapsule(FleshRadius, Half + FleshRadius), Params);
	const FHitResult* Best = nullptr;
	float Least = 1.e9f;
	FVector Way = (M1 - M0).GetSafeNormal();
	FVector Eye = Camera.IsValid() ? Camera->GetComponentLocation() : M0;
	for (const FHitResult& Hit : All)
	{
		const APawn* Who = Cast<APawn>(Hit.GetActor());
		const AEnemy* Enemy = Cast<AEnemy>(Who);
		if (!Who || !Who->CanBeDamaged() || (Enemy && !Enemy->IsFleshThere(Hit)))
		{
			continue;
		}
		// several at once (it's all one body): what it reached first, and of those the one you meant
		float Score = Hit.Time * 10.f + (Hit.bStartPenetrating ? Hit.PenetrationDepth * 0.1f : 0.f);
		if (AimOn == Hit.GetComponent() && AimBone == Hit.BoneName) Score -= 5.f;
		if (Score < Least)
		{
			Least = Score;
			Best = &Hit;
		}
	}
	if (!Best)
	{
		return false;
	}
	FHitResult Hit = *Best;
	if (Hit.bStartPenetrating)
	{
		// it was already as near as that when this step began: take it as touching there
		FVector Near;
		const FVector Middle = Hit.GetComponent()->GetSocketLocation(Hit.BoneName);
		const FVector On = FMath::ClosestPointOnSegment(Middle, A1, B1);
		if (Hit.GetComponent()->GetClosestPointOnCollision(On, Near, Hit.BoneName) <= 0.f)
		{
			Near = On;
		}
		Hit.ImpactPoint = Near;
		Hit.ImpactNormal = Hit.Normal = -Way;
		Hit.bStartPenetrating = false;
	}
	// nothing solid in between
	FHitResult Wall;
	if (GetWorld()->LineTraceSingleByObjectType(Wall, Eye, Hit.ImpactPoint, FCollisionObjectQueryParams(ECC_WorldStatic), Params) && Wall.Distance < FVector::Dist(Eye, Hit.ImpactPoint) - 6.f)
	{
		return false;
	}
	const float T = FMath::Clamp(static_cast<float>(FVector::DotProduct(Hit.ImpactPoint - A1, (B1 - A1).GetSafeNormal())) / FMath::Max(2.f * Half, 1.f), 0.f, 1.f);
	HandleHit(Hit, (FMath::Lerp(A1, B1, T) - FMath::Lerp(A0, B0, T)) / StepDt);
	return true;
}

bool AMeleeWeapon::SweepBlade(const TArray<FVector>& From, const TArray<FVector>& To, float StepDt)
{
	UWorld* World = GetWorld();
	if (!World || From.Num() != To.Num() || StepDt <= 0.f)
	{
		return false;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(MeleeSweep), /*bTraceComplex*/ false, this);
	Params.AddIgnoredActor(GetOwner());
	if (AActor* InHand = HeldActor.Get(); InHand && HandVelRel.SizeSquared() < FMath::Square(260.f))
	{
		Params.AddIgnoredActor(InHand);   // just resting against the one you're holding isn't a hit
	}
	Params.bReturnPhysicalMaterial = true; // so you can do metal vs wood vs flesh sounds later
	for (const TWeakObjectPtr<AActor>& Already : HitThisSwing)
	{
		if (Already.IsValid())
		{
			Params.AddIgnoredActor(Already.Get()); // one bite per enemy per swing
		}
	}

	AEnemy::SeePastCapsules(World, Params);

	if (SweepFlesh(From[0], From.Last(), To[0], To.Last(), Params, StepDt))
	{
		return true;
	}

	FCollisionObjectQueryParams ObjQuery;
	if (HitObjectTypes.Num() > 0)
	{
		for (const TEnumAsByte<EObjectTypeQuery>& Type : HitObjectTypes)
		{
			ObjQuery.AddObjectTypesToQuery(UEngineTypes::ConvertToCollisionChannel(Type));
		}
	}
	else
	{
		ObjQuery.AddObjectTypesToQuery(ECC_Pawn);
		ObjQuery.AddObjectTypesToQuery(ECC_WorldStatic);
		ObjQuery.AddObjectTypesToQuery(ECC_WorldDynamic);
		ObjQuery.AddObjectTypesToQuery(ECC_PhysicsBody);
	}

	const FCollisionShape Sphere = FCollisionShape::MakeSphere(TraceRadius);

	// Scan all blade samples so a tip wall graze doesn't swallow a simultaneous flesh hit
	// on the mid-blade. Prefer the first flesh hit; otherwise apply the first hard hit.
	bool bHasHardHit = false;
	FHitResult BestHardHit;
	FVector BestHardVel = FVector::ZeroVector;
	for (int32 i = To.Num() - 1; i >= 0; --i)
	{
		if (From[i].Equals(To[i], 0.01f))
		{
			continue;
		}

		FHitResult Hit;
		if (World->SweepSingleByObjectType(Hit, From[i], To[i], FQuat::Identity, ObjQuery, Sphere, Params))
		{
			const FVector SampleVel = (To[i] - From[i]) / StepDt;
			AActor* HitActor = Hit.GetActor();
			if (HitActor && HitActor->CanBeDamaged() && HitActor->IsA<APawn>())
			{
				continue;       // that's what SweepFlesh is for
			}
			if (!bHasHardHit)
			{
				bHasHardHit = true;
				BestHardHit = Hit;
				BestHardVel = SampleVel;
			}
		}
	}
	if (bHasHardHit)
	{
		HandleHit(BestHardHit, BestHardVel);
		return true;
	}
	return false;
}

float AMeleeWeapon::HitScale() const
{
	return Phase == ESwing::Strike || Phase == ESwing::Follow ? SwingDamage * (bHeavy ? HeavyDamage : 1.f) : 1.f;
}

void AMeleeWeapon::OnHardHit()
{
	if (Phase == ESwing::Strike || Phase == ESwing::Follow)
	{
		HandSpin *= -HardSurfaceRestitution;      // it rings and jumps back in your hands: that swing is over
		EnterPhase(ESwing::None);
	}
}

void AMeleeWeapon::HandleHit(const FHitResult& Hit, const FVector& PointVel)
{
	// Blade started inside something (resting against a wall etc.) — just push out, no damage.
	if (Hit.bStartPenetrating)
	{
		HandPos += Hit.Normal * (Hit.PenetrationDepth + 0.5f);
		const float Into = FVector::DotProduct(HandVel, Hit.Normal);
		if (Into < 0.f)
		{
			HandVel -= Into * Hit.Normal;
		}
		return;
	}

	const FVector N = Hit.ImpactNormal;

	// Only the component of velocity going INTO the surface counts. Glancing blows do little.
	float ImpactSpeed = FMath::Max(0.f, -FVector::DotProduct(PointVel, N));

	AActor* HitActor = Hit.GetActor();
	const bool bFlesh = HitActor && HitActor->CanBeDamaged() && HitActor->IsA<APawn>();
	if (bFlesh)
	{
		// An edge drawn across somebody opens them even if it doesn't go straight at them; something blunt slides off more
		const float Speed = static_cast<float>(PointVel.Size());
		ImpactSpeed = FMath::Lerp(Sever > 0.f ? Speed * 0.72f : Speed * 0.45f, Speed, FMath::Clamp(ImpactSpeed / FMath::Max(Speed, 1.f), 0.f, 1.f));
	}

	if (bFlesh)
	{
		HitThisSwing.Add(HitActor);
		LastHitOn = Hit.BoneName.IsNone() ? FName(TEXT("capsule")) : Hit.BoneName;

		if (ImpactSpeed >= MinDamageSpeed)
		{
			AController* InstigatorController = nullptr;
			if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
			{
				InstigatorController = OwnerPawn->GetController();
			}

			const float Damage = (ImpactSpeed - MinDamageSpeed) * MassKg * DamagePerMomentum
				* HitScale();
			UGameplayStatics::ApplyPointDamage(HitActor, Damage, PointVel.GetSafeNormal(), Hit,
				InstigatorController, this, UDamageType::StaticClass());
		}

		// The blade bites and drags rather than bouncing. Unless there's nothing left to bite into
		const AEnemy* Enemy = Cast<AEnemy>(HitActor);
		const bool bThrough = Enemy && Enemy->JustCameApart();
		const float Keep = bThrough ? FMath::Max(FleshVelocityKeep, 0.62f) : FleshVelocityKeep;
		HandVel *= Keep;
		HandSpin *= Keep;
		DragLeft = bThrough ? 0.f : 0.07f;                 // and the rest of the swing has to be pulled through it
	}
	else
	{
		// Hard surface: reflect the into-surface part of the velocity. This is the "clang".
		const float Into = FVector::DotProduct(HandVel, N);
		if (Into < 0.f)
		{
			HandVel -= (1.f + HardSurfaceRestitution) * Into * N;
		}
		HandPos += N * FMath::Max(0.5f, Hit.PenetrationDepth + 0.5f);
		OnHardHit();
	}

	// Shove physics props and ragdolls (BoneName means you can knock a specific limb).
	if (UPrimitiveComponent* Comp = Hit.GetComponent(); Comp && Comp->IsSimulatingPhysics(Hit.BoneName))
	{
		Comp->AddImpulseAtLocation(PointVel * MassKg * ImpulseScale, Hit.ImpactPoint, Hit.BoneName);
	}

	// Impact audio: louder for harder hits, lower for heavier weapons, rate-limited so a
	// blade grinding along a wall doesn't machine-gun clangs.
	const float NowTime = GetWorld()->GetTimeSeconds();
	if (ImpactSpeed >= MinImpactSoundSpeed && NowTime - LastImpactSoundTime > 0.08f)
	{
		LastImpactSoundTime = NowTime;
		const float Volume = FMath::Clamp(ImpactSpeed / 1200.f, 0.2f, 1.f);
		const float Pitch = FMath::Clamp(1.2f - 0.1f * MassKg, 0.7f, 1.25f) * FMath::FRandRange(0.92f, 1.08f);
		const AHRealism::ESurface Surface = AHRealism::SurfaceFromHit(Hit);
		USoundBase* SurfaceSound = nullptr;
		if (!bFlesh && Surface != AHRealism::ESurface::Metal)
		{
			// Only metal clangs: wood knocks, concrete thuds, dirt/grass thump.
			const AHRealism::FSurfaceInfo& Info = AHRealism::Info(Surface);
			SurfaceSound = AHRealism::RandomVariant(Info.ImpactSound, Info.ImpactVariants);
		}
		if (SurfaceSound)
		{
			AHRealism::PlayAt(this, SurfaceSound, Hit.ImpactPoint, Volume * SoundVolume, Pitch * 0.9f, 2500.f);
		}
		else
		{
			PlayRandom(bFlesh ? FleshHitSounds : HardHitSounds, Hit.ImpactPoint, Volume, Pitch);
		}

		// A pipe ringing off a wall carries; a soft hit doesn't.
		AEnemy::ReportNoise(this, Hit.ImpactPoint, FMath::Lerp(400.f, 1600.f, Volume) * (bFlesh ? 0.6f : 1.f), GetOwner());
	}

	OnMeleeImpact.Broadcast(Hit, ImpactSpeed, bFlesh);
}
