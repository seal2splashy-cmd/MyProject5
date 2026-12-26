// MeleeWeaponTypes.cpp

#include "MeleeWeaponTypes.h"
#include "MyFPSPawn.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"

namespace MeleeLook
{
	// PBR weapon set built by Tools/build_metahuman_gear_materials_ue59.py (Megascans textures when
	// they're in the project, measured flat PBR values otherwise)...
	// Models and textures made by Tools/build_melee_weapons_blender.py, imported by Tools/import_melee_weapons_ue59.py
	TSoftObjectPtr<UStaticMesh> Model(const TCHAR* Name)
	{
		return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(FString::Printf(TEXT("/Game/AnomalyHunter/Weapons/Melee/%s.%s"), Name, Name)));
	}

	const TCHAR* RustSteelMat = TEXT("/Game/AnomalyHunter/Weapons/Materials/MI_AH_RustSteel.MI_AH_RustSteel");
	const TCHAR* DarkSteelMat = TEXT("/Game/AnomalyHunter/Weapons/Materials/MI_AH_DarkSteel.MI_AH_DarkSteel");
	const TCHAR* BladeSteelMat = TEXT("/Game/AnomalyHunter/Weapons/Materials/MI_AH_BladeSteel.MI_AH_BladeSteel");
	const TCHAR* RedPaintMat = TEXT("/Game/AnomalyHunter/Weapons/Materials/MI_AH_RedPaintSteel.MI_AH_RedPaintSteel");
	const TCHAR* HandleWoodMat = TEXT("/Game/AnomalyHunter/Weapons/Materials/MI_AH_HandleWood.MI_AH_HandleWood");
	const TCHAR* RubberMat = TEXT("/Game/AnomalyHunter/Weapons/Materials/MI_AH_RubberGrip.MI_AH_RubberGrip");
	const TCHAR* TapeMat = TEXT("/Game/AnomalyHunter/Weapons/Materials/MI_AH_ClothTape.MI_AH_ClothTape");
	// ...and the older generated materials as fallbacks
	const TCHAR* RustMat = TEXT("/Game/Generated/Materials/M_RustMetal.M_RustMetal");
	const TCHAR* WoodMat = TEXT("/Game/Generated/Materials/M_Wood.M_Wood");

	const FLinearColor Steel(0.55f, 0.56f, 0.58f);
	const FLinearColor DarkSteel(0.18f, 0.18f, 0.2f);
	const FLinearColor Rust(0.35f, 0.18f, 0.08f);
	const FLinearColor Wood(0.32f, 0.19f, 0.09f);
	const FLinearColor Rubber(0.03f, 0.03f, 0.03f);
	const FLinearColor FireRed(0.6f, 0.04f, 0.03f);

	// Engine cylinder: 100 cm tall along its local Z, 100 cm across, centred.
	// Engine cube: 100 cm, centred. Pitch -90 lays a cylinder along +X.
	const FRotator AlongX(-90.f, 0.f, 0.f);

	FVector Rod(float LengthCm, float DiameterCm)
	{
		return FVector(DiameterCm / 100.f, DiameterCm / 100.f, LengthCm / 100.f);
	}
	FVector Box(float X, float Y, float Z)
	{
		return FVector(X / 100.f, Y / 100.f, Z / 100.f);
	}
}

// ------------------------------------------------------------------ pipe

AMeleePipe::AMeleePipe()
{
	using namespace MeleeLook;

	DisplayName = TEXT("Pipe");

	SetMainPart(false, FVector(45.f, 0.f, 0.f), AlongX, Rod(90.f, 4.f), Rust, RustSteelMat);
	SetPartFallback(0, RustMat);
	AddPart(TEXT("Tape"), false, FVector(9.f, 0.f, 0.f), AlongX, Rod(18.f, 4.4f), Rubber, TapeMat);
	AddPart(TEXT("Elbow"), false, FVector(90.f, 0.f, 0.f), AlongX, Rod(4.f, 5.4f), DarkSteel, DarkSteelMat);
	SetPartFallback(2, RustMat);

	SetBladePoints(FVector(25.f, 0.f, 0.f), FVector(92.f, 0.f, 0.f));

	MainHandOffset = 12.f;     // both hands on the taped end
	SecondHandOffset = 2.f;
	GripRadiusCm = 2.2f;       // 4.4 cm over the tape

	// 88 cm of 3/4 inch steel pipe with an elbow on the end, 2-33 cm taped
	ModelMesh = Model(TEXT("SM_AH_Pipe"));
	ModelMainHandOffset = 25.f;
	ModelSecondHandOffset = 12.5f;
	ModelBladeBase = FVector(40.f, 0.f, 0.f);
	ModelBladeTip = FVector(88.f, 0.f, 3.f);
	ModelGripRadiusCm = 1.56f;
	GripSlip = 0.7f;                 // round: the hands sit wherever suits the wrists
	WindSeconds = 0.20f; StrikeSeconds = 0.150f; RecoverSeconds = 0.42f;

	MassKg = 1.8f;
	Stiffness = 950.f;
	DampingRatio = 0.55f;
	DamagePerMomentum = 0.03f;
	HardSurfaceRestitution = 0.4f;
	FleshVelocityKeep = 0.3f;
}

// ------------------------------------------------------------------ crowbar

AMeleeCrowbar::AMeleeCrowbar()
{
	using namespace MeleeLook;

	DisplayName = TEXT("Crowbar");

	SetMainPart(false, FVector(37.5f, 0.f, 0.f), AlongX, Rod(75.f, 2.6f), DarkSteel, DarkSteelMat);
	SetPartFallback(0, RustMat);
	AddPart(TEXT("GripWrap"), false, FVector(8.f, 0.f, 0.f), AlongX, Rod(16.f, 3.2f), Rubber, RubberMat);
	// Hook: 14 cm, angled 60 degrees up from the shaft towards +Z
	// (cylinder axis = (-sin p, 0, cos p); p = -30 gives (0.5, 0, 0.87))
	AddPart(TEXT("Hook"), false, FVector(78.5f, 0.f, 6.f), FRotator(-30.f, 0.f, 0.f), Rod(14.f, 2.6f), DarkSteel, DarkSteelMat);
	SetPartFallback(2, RustMat);
	// Flattened claw at the other end
	AddPart(TEXT("Claw"), true, FVector(-1.5f, 0.f, -1.f), FRotator(20.f, 0.f, 0.f), Box(5.f, 3.2f, 1.f), DarkSteel, DarkSteelMat);

	SetBladePoints(FVector(18.f, 0.f, 0.f), FVector(84.f, 0.f, 11.f));

	MainHandOffset = 11.f;
	SecondHandOffset = 2.f;
	GripRadiusCm = 1.6f;       // 3.2 cm rubber wrap

	// 75 cm wrecking bar, 3.5-32 cm taped; it lands on the outside of the goose-neck
	ModelMesh = Model(TEXT("SM_AH_Crowbar"));
	ModelMainHandOffset = 25.f;
	ModelSecondHandOffset = 12.5f;
	ModelBladeBase = FVector(38.f, 0.f, 0.f);
	ModelBladeTip = FVector(66.f, 0.f, 5.f);
	ModelGripRadiusCm = 1.22f;
	GripSlip = 0.6f;
	WindSeconds = 0.17f; StrikeSeconds = 0.135f; RecoverSeconds = 0.36f;

	MassKg = 1.4f;
	Stiffness = 850.f;
	DampingRatio = 0.5f;
	DamagePerMomentum = 0.034f;
	HardSurfaceRestitution = 0.45f;
	FleshVelocityKeep = 0.35f;
}

// ------------------------------------------------------------------ machete

AMeleeMachete::AMeleeMachete()
{
	Sever = 1.f;
	using namespace MeleeLook;

	DisplayName = TEXT("Machete");

	// Handle is the main part, blade is a thin box with its edge facing +Z
	SetMainPart(false, FVector(7.f, 0.f, 0.f), AlongX, Rod(14.f, 3.2f), Wood, HandleWoodMat);
	SetPartFallback(0, WoodMat);
	AddPart(TEXT("Guard"), true, FVector(14.5f, 0.f, 0.5f), FRotator::ZeroRotator, Box(1.2f, 3.6f, 6.5f), DarkSteel, DarkSteelMat);
	AddPart(TEXT("Blade"), true, FVector(40.f, 0.f, 1.f), FRotator::ZeroRotator, Box(50.f, 0.35f, 6.f), Steel, BladeSteelMat);
	// Clipped tip: a small box rotated 45 degrees to fake the curve
	AddPart(TEXT("Tip"), true, FVector(65.f, 0.f, 2.f), FRotator(45.f, 0.f, 0.f), Box(4.2f, 0.35f, 4.2f), Steel, BladeSteelMat);

	SetBladePoints(FVector(17.f, 0.f, 3.f), FVector(67.f, 0.f, 3.f));

	bTwoHanded = false;        // one-handed: the left hand stays free
	MainHandOffset = 7.f;
	GripRadiusCm = 1.6f;

	// 64 cm: 50 cm blade, edge towards +Z
	ModelMesh = Model(TEXT("SM_AH_Machete"));
	ModelMainHandOffset = MainHandOffset;
	ModelBladeBase = FVector(18.f, 0.f, 2.4f);
	ModelBladeTip = FVector(62.f, 0.f, 1.2f);
	ModelGripRadiusCm = 1.25f;
	ModelGripDeepCm = 1.66f;
	GripSlip = 0.4f;
	WindSeconds = 0.13f; StrikeSeconds = 0.115f; RecoverSeconds = 0.28f;
	SwingStamina = FVector2D(2.5f, 7.f);

	MassKg = 0.9f;
	Stiffness = 700.f;
	DampingRatio = 0.6f;
	MinDamageSpeed = 220.f;
	DamagePerMomentum = 0.055f;      // sharp: light but it cuts
	HardSurfaceRestitution = 0.25f;
	FleshVelocityKeep = 0.15f;       // bites and sticks
	TraceRadius = 2.f;
}

// ------------------------------------------------------------------ fire axe

AMeleeFireAxe::AMeleeFireAxe()
{
	Sever = 1.5f;
	using namespace MeleeLook;

	DisplayName = TEXT("Fire Axe");

	SetMainPart(false, FVector(42.5f, 0.f, 0.f), AlongX, Rod(85.f, 3.6f), Wood, HandleWoodMat);
	SetPartFallback(0, WoodMat);
	// Head straddles the shaft end; the blade side points +Z, the spike points -Z
	AddPart(TEXT("Head"), true, FVector(80.f, 0.f, 3.f), FRotator::ZeroRotator, Box(7.f, 3.2f, 14.f), FireRed, RedPaintMat);
	AddPart(TEXT("Edge"), true, FVector(80.f, 0.f, 12.f), FRotator::ZeroRotator, Box(9.5f, 1.2f, 4.f), Steel, BladeSteelMat);
	AddPart(TEXT("Spike"), true, FVector(80.f, 0.f, -7.f), FRotator(0.f, 0.f, 0.f), Box(3.f, 2.2f, 7.f), FireRed, RedPaintMat);

	SetBladePoints(FVector(60.f, 0.f, 4.f), FVector(82.f, 0.f, 14.f));

	MainHandOffset = 20.f;     // dominant hand choked up, other hand near the end of the haft
	SecondHandOffset = 4.f;
	GripRadiusCm = 1.8f;       // 3.6 cm hickory haft

	// 85 cm pick-head axe; the lead hand sits a third of the way up and the other near the swell
	ModelMesh = Model(TEXT("SM_AH_FireAxe"));
	ModelMainHandOffset = 33.f;
	ModelSecondHandOffset = 12.f;
	ModelBladeBase = FVector(58.f, 0.f, 2.f);
	ModelBladeTip = FVector(81.f, 0.f, 15.f);
	ModelGripRadiusCm = 1.27f;
	ModelGripDeepCm = 1.88f;
	GripSlip = 0.4f;
	WindSeconds = 0.27f; StrikeSeconds = 0.180f; RecoverSeconds = 0.52f;
	SwingStamina = FVector2D(6.f, 15.f);

	MassKg = 2.8f;
	Stiffness = 1300.f;
	DampingRatio = 0.48f;
	MinDamageSpeed = 200.f;
	DamagePerMomentum = 0.04f;
	HardSurfaceRestitution = 0.3f;
	FleshVelocityKeep = 0.12f;
	ThrustImpulse = 1200.f;          // not a stabbing tool
	SoundVolume = 1.1f;
}

// ------------------------------------------------------------------ fists

AMeleeFists::AMeleeFists()
{
	DisplayName = TEXT("Fists");

	// Nothing to draw: the operator's own hands are the weapon
	Mesh->SetVisibility(false);
	Mesh->SetHiddenInGame(true);

	bTwoHanded = true;
	MainHandOffset = 0.f;
	SecondHandOffset = 0.f;

	// Boxer's guard: right (rear) fist by the chin, left (lead) fist a little further out
	RestOffset = FVector(31.f, 11.f, -13.f);       // by the chin, forearm up, elbow in to the ribs
	GuardPose = FVector(-3.f, -3.f, 5.f);          // RMB: tighter, higher guard
	ShoulderOffset = FVector(-8.f, 18.f, -22.f);

	// Fist + forearm ~1.6 kg moving mass; the guard is held on a w ~ 19 rad/s spring, punches drive it (Drive).
	MassKg = 1.6f;
	Stiffness = 600.f;
	DampingRatio = 0.7f;
	RotationSharpness = 25.f;
	LookScaleWhileGuarding = 0.5f;
	SwingSensitivity = 3.f;
	ControlRadius = 25.f;

	// Index + middle knuckles (the striking surface): ~1.8 cm behind the palm line, ~1.4 cm forward,
	// across the two knuckles along the fist axis (local X = pinky->index, Z = forward, -Y = back of the hand)
	SetBladePoints(FVector(-0.5f, -1.8f, 1.4f), FVector(2.5f, -1.8f, 1.4f));
	TraceRadius = 2.5f;
	BladeSamples = 3;

	MinDamageSpeed = 300.f;
	DamagePerMomentum = 0.017f;   // jab and cross ~20 together, a fire axe swing ~40
	ImpulseScale = 4.5f;
	HardSurfaceRestitution = 0.15f;
	FleshVelocityKeep = 0.15f;
	WhooshSpeed = 420.f;
	SwingResetSpeed = 150.f;

	HardHitSounds = FleshHitSounds;   // knuckles on a wall thud, they don't clang
}

FVector AMeleeFists::ComputeTargetWorld(const FTransform& CamXf) const
{
	if (bHelping && !bSimLeft)
	{
		return HelpAt;
	}
	FVector Local = bSimLeft ? LeftRestOffset : RestOffset;
	if (bGuarding)
	{
		FVector Guard = GuardPose;
		if (bSimLeft)
		{
			Guard.Y = -Guard.Y;
		}
		else
		{
			Guard += FVector(0.f, GuardOffset.X, GuardOffset.Y);   // the mouse steers the rear fist
		}
		Local += Guard;
	}
	// the other hand is out: this one comes in to the cheek, out of its way
	Local += FVector(-10.f, bSimLeft ? -5.f : 5.f, 2.f) * Cover[bSimLeft ? 1 : 0];
	return CamXf.TransformPosition(Local);
}

FVector AMeleeFists::AxisFor(bool bLeft, const FTransform& CamXf, const FVector& Hand) const
{
	const FVector Rest = bLeft ? LeftRestOffset : RestOffset;
	const float Forward = static_cast<float>(CamXf.InverseTransformPosition(Hand).X - Rest.X);
	const float Turn = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(Forward / FMath::Max(PunchTurnCm, 1.f), 0.f, 1.f));
	FVector Guard = RightAxisGuard.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	FVector Punch = RightAxisPunch.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	if (bLeft)
	{
		Guard.Y = -Guard.Y;
		Punch.Y = -Punch.Y;
	}
	const FVector Local = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Guard, Punch), Turn).RotateVector(Guard);
	return CamXf.TransformVectorNoScale(Local).GetSafeNormal();
}

FQuat AMeleeFists::ComputeTargetRotation(const FTransform& CamXf, const FVector& Hand, const FVector& /*RelVel*/) const
{
	const FVector Axis = AxisFor(bSimLeft, CamXf, Hand);
	FVector Fwd = CamXf.GetUnitAxis(EAxis::X);
	Fwd -= FVector::DotProduct(Fwd, Axis) * Axis;
	if (!Fwd.Normalize())
	{
		Fwd = CamXf.GetUnitAxis(EAxis::Z);
	}
	return FRotationMatrix::MakeFromXZ(Axis, Fwd).ToQuat();
}

void AMeleeFists::SwapLeft()
{
	Swap(HandPos, LPos);
	Swap(HandVel, LVel);
	Swap(HandRot, LRot);
	Swap(HandSpin, LSpin);
	Swap(PrevBladePoints, LPrev);
	Swap(HitThisSwing, LHits);
	Swap(LocalBase, LBase);
	Swap(LocalTip, LTip);
}

void AMeleeFists::SnapToTarget(const FTransform& CamXf)
{
	Super::SnapToTarget(CamXf);   // right fist (also places the actor)

	// The left knuckles mirror the right ones across the fist's palm plane (see SetBladePoints above)
	LBase = FVector(LocalBase.X, -LocalBase.Y, LocalBase.Z);
	LTip = FVector(LocalTip.X, -LocalTip.Y, LocalTip.Z);

	SwapLeft();
	bSimLeft = true;
	HandPos = ComputeTargetWorld(CamXf);
	HandVel = HandSpin = FVector::ZeroVector;
	HandRot = ComputeTargetRotation(CamXf, HandPos, FVector::ZeroVector);
	GatherBladePoints(HandPos, HandRot, PrevBladePoints);
	HitThisSwing.Reset();
	bSimLeft = false;
	SwapLeft();
	LeftLastCam = CamXf.GetLocation();
	Punches[0] = Punches[1] = FPunch();
	Cover[0] = Cover[1] = 0.f;
	ElbowLift[0] = ElbowLift[1] = 0.f;
}

void AMeleeFists::Tick(float DeltaSeconds)
{
	if (bQueued && CanPunch() && !IsHidden())
	{
		StartPunch();
		bAttackHeld = false;
	}
	for (int32 i = 0; i < 2; ++i)
	{
		// from the moment the other shoulder loads until that fist is nearly home (a hook crosses the most)
		const FPunch& Other = Punches[1 - i];
		const bool bOther = Other.Time >= 0.f && Other.Time < LoadSeconds + ExtendSeconds + LandSeconds + 0.6f * ReturnSeconds;
		Cover[i] = FMath::FInterpTo(Cover[i], bOther ? (Other.Kind == EPunch::Hook ? 1.f : 0.55f) : 0.f, DeltaSeconds, bOther ? 22.f : 8.f);
	}
	Super::Tick(DeltaSeconds);   // right fist (snaps both when holstered or teleported)

	const UCameraComponent* Cam = Camera.Get();
	if (!Cam || DeltaSeconds <= 0.f || IsHidden())
	{
		return;
	}
	const FTransform CamXf = Cam->GetComponentTransform();
	const FVector CamPos = CamXf.GetLocation();
	if (FVector::DistSquared(CamPos, LeftLastCam) > FMath::Square(TeleportSnapDistance))
	{
		LeftLastCam = CamPos;
		return;
	}
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	const FVector CamVel = (CamPos - LeftLastCam) / Dt;
	LeftLastCam = CamPos;

	if (bOffhandBusy)
	{
		// the left hand is holding somebody: it isn't a fist right now, just keep its state near the guard
		SwapLeft();
		bSimLeft = true;
		HandPos = ComputeTargetWorld(CamXf);
		HandVel = CamVel;
		HandSpin = FVector::ZeroVector;
		HandRot = ComputeTargetRotation(CamXf, HandPos, FVector::ZeroVector);
		GatherBladePoints(HandPos, HandRot, PrevBladePoints);
		bSimLeft = false;
		SwapLeft();
		return;
	}

	SwapLeft();
	bSimLeft = true;
	const FVector Target = ComputeTargetWorld(CamXf);
	const FVector StartTip = PrevBladePoints.Num() > 0 ? PrevBladePoints.Last() : HandPos;
	SimulateHand(CamXf, CamVel, Dt, Target);
	const float LeftTipSpeed = PrevBladePoints.Num() > 0 ? FVector::Dist(StartTip, PrevBladePoints.Last()) / Dt : 0.f;
	if (LeftTipSpeed < SwingResetSpeed)
	{
		HitThisSwing.Reset();
	}
	const float RelSpeed = (HandVel - CamVel).Size();
	const bool bFast = RelSpeed > WhooshSpeed;
	if (bFast && !bLeftFast && PrevBladePoints.Num() > 0)
	{
		PlayRandom(WhooshSounds, PrevBladePoints.Last(), FMath::Clamp(RelSpeed / (WhooshSpeed * 2.5f), 0.3f, 1.f),
			1.15f * FMath::FRandRange(0.94f, 1.06f));
	}
	bLeftFast = bFast;
	bSimLeft = false;
	SwapLeft();
}

// ------------------------------------------------------------------ punches

bool AMeleeFists::CanPunch() const
{
	// one-two: the next hand goes as soon as this one is on its way back
	const FPunch& Last = Punches[LastHand];
	return Last.Time < 0.f || Last.Time > LoadSeconds + ExtendSeconds + LandSeconds + 0.02f;
}

void AMeleeFists::PressAttack()
{
	bAttackHeld = true;
	if (CanPunch())
	{
		StartPunch();
	}
	else
	{
		bQueued = true;
	}
}

void AMeleeFists::StartPunch()
{
	bQueued = false;
	EPunch Kind = EPunch::Straight;
	bool bLeft = bNextLeft;
	if (Flick.Size() > 2.2f)
	{
		// flick the mouse the way you want to hit: across = a hook from the other side, up or down = an uppercut
		if (FMath::Abs(Flick.X) >= FMath::Abs(Flick.Y))
		{
			Kind = EPunch::Hook;
			bLeft = Flick.X > 0.f;
		}
		else
		{
			Kind = EPunch::Uppercut;
		}
	}
	if (bOffhandBusy)
	{
		bLeft = false;           // only the one fist while the other hand holds them
	}
	const int32 Hand = bLeft ? 1 : 0;
	bNextLeft = !bLeft;
	LastHand = Hand;
	FPunch& P = Punches[Hand];
	P = FPunch();
	P.Kind = Kind;
	P.Time = 0.f;
	if (AMyFPSPawn* Pawn = GetPawnOwner())
	{
		const float Left = Pawn->GetStamina() / FMath::Max(Pawn->GetMaxStamina(), 1.f);
		P.Tired = 1.f + 0.35f * (1.f - FMath::SmoothStep(0.f, 0.35f, Left));
	}
}

FVector AMeleeFists::PunchAxis(EPunch Kind, bool bLeft, float Turn) const
{
	// which way the fist's thumb side faces, for the right hand (mirrored for the left)
	const FVector Guard = RightAxisGuard.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	FVector Land = RightAxisPunch;                                     // straight: turned over, palm down
	if (Kind == EPunch::Hook)
	{
		Land = FVector(0.15f, -0.25f, 1.f);                            // hook: thumb up, like holding a mug
	}
	else if (Kind == EPunch::Uppercut)
	{
		Land = FVector(0.1f, 1.f, 0.15f);                              // uppercut: palm towards you
	}
	Land = Land.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	FVector Axis = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Guard, Land), Turn).RotateVector(Guard);
	if (bLeft)
	{
		Axis.Y = -Axis.Y;
	}
	return Axis;
}

void AMeleeFists::Drive(const FTransform& CamXf, float H, const FVector& Target, const FVector& RelVel, FDrive& Out)
{
	const int32 Hand = bSimLeft ? 1 : 0;
	const float Mirror = bSimLeft ? -1.f : 1.f;
	FPunch& P = Punches[Hand];
	AMyFPSPawn* Pawn = GetPawnOwner();
	auto LiftTo = [&](float Want, float Speed) { ElbowLift[Hand] = FMath::FInterpTo(ElbowLift[Hand], Want, H, Speed); };
	if (P.Time < 0.f)
	{
		Super::Drive(CamXf, H, Target, RelVel, Out);
		if (Pawn && !bGuarding)
		{
			FVector SwayLoc;
			FRotator SwayRot;
			Pawn->GetCarrySway(SwayLoc, SwayRot);
			Out.Pos += CamXf.TransformVectorNoScale(SwayLoc * 0.8f);
		}
		LiftTo(0.f, 7.f);
		return;
	}

	// ---- where in the punch are we
	const float Load = LoadSeconds * (P.Kind == EPunch::Straight ? 1.f : 1.3f);
	const float Extend = ExtendSeconds * (P.Kind == EPunch::Straight ? 1.f : 1.2f);
	P.Time += H * (P.bOut && DragLeft > 0.f ? 0.3f : 1.f) / P.Tired;
	if (P.bOut)
	{
		DragLeft -= H;
	}
	if (P.Time >= Load && !P.bOut && bAttackHeld && Hand == LastHand && P.Held < 1.f)
	{
		P.Held += H;                 // held back: everything goes into this one
		P.Time = Load;
	}
	const bool bHard = P.Held > 0.12f;
	if (P.Time > Load && !P.bOut && P.Time < Load + Extend)
	{
		P.bOut = true;
		DragLeft = 0.f;
		HitThisSwing.Reset();
		if (Pawn)
		{
			const float Cost = (P.Kind == EPunch::Straight ? (bSimLeft ? 1.5f : 2.5f) : 3.5f) * (bHard ? 2.f : 1.f);
			Pawn->SpendStamina(Cost);
			if (Pawn->IsOnGround() && !Pawn->IsCrouched())
			{
				Pawn->AddBodyPush(Pawn->GetActorForwardVector().GetSafeNormal2D() * (bHard ? 85.f : 45.f));
			}
		}
	}
	const float Landed = Load + Extend + LandSeconds;
	if (P.Time >= Landed)
	{
		P.bOut = false;
	}
	if (P.Time >= Landed + ReturnSeconds)
	{
		P.Time = -1.f;
		P.bHasPrev = false;
		Super::Drive(CamXf, H, Target, RelVel, Out);
		return;
	}

	// ---- the path, for the right hand: drawn back a little, through the middle, out to where the crosshair is
	const FVector Guard = CamXf.InverseTransformPosition(Target);
	const FVector G(Guard.X, Guard.Y * Mirror, Guard.Z);
	const float Deep = 1.f + 1.2f * FMath::Clamp(P.Held / 0.4f, 0.f, 1.f);
	FVector From, Via, To, Lean;
	float Lift = 0.f;
	switch (P.Kind)
	{
	case EPunch::Hook:
		From = FVector(30.f, 18.f, -11.f) + FVector(-3.f, 3.f, 0.f) * (Deep - 1.f);
		Via = FVector(45.f, 16.f, -6.f);
		To = FVector(48.f, -8.f, -5.f);
		Lean = FVector(-6.5f, -0.6f, -2.6f);
		Lift = 1.f;
		break;
	case EPunch::Uppercut:
		From = FVector(30.f, 12.f, -27.f) + FVector(-1.f, 1.f, -4.f) * (Deep - 1.f);
		Via = FVector(43.f, 8.f, -21.f);
		To = FVector(47.f, 1.f, -1.f);
		Lean = FVector(-3.f, 3.4f, -1.2f);
		break;
	default:
		From = G + FVector(-4.f, 1.5f, -1.f) * Deep;
		To = FVector(bSimLeft ? 60.f : 58.f, -1.5f, -4.5f);
		Via = (From + To) * 0.5f + FVector(0.f, 1.f, -1.f);
		Lean = FVector(bSimLeft ? -2.6f : -4.8f, -0.8f, bSimLeft ? -0.9f : -1.7f);
		Lift = 0.25f;
		break;
	}
	FVector Local;
	float Turn = 0.f, Body = 0.f;
	if (P.Time <= Load)
	{
		Local = From;
		Out.PosRate = 27.f; Out.PosDamp = 0.85f;
		Out.RotRate = 24.f; Out.RotDamp = 0.9f;
		Turn = P.Kind == EPunch::Straight ? 0.f : 0.5f;
		Body = -0.4f * Deep;
		LiftTo(Lift * 0.7f, 22.f);
	}
	else if (P.Time < Landed)
	{
		// slow off the shoulder, fastest as it lands; the fist turns over in the last half
		const float X = FMath::Clamp((P.Time - Load) / Extend, 0.f, 1.f);
		const float U = FMath::Pow(X, 1.6f);
		const FVector Ctl = 2.f * Via - (From + To) * 0.5f;
		Local = From * FMath::Square(1.f - U) + Ctl * (2.f * U * (1.f - U)) + To * FMath::Square(U);
		Turn = P.Kind == EPunch::Straight ? FMath::SmoothStep(0.3f, 0.95f, X) : FMath::Lerp(0.5f, 1.f, X);
		Out.PosRate = 72.f; Out.PosDamp = 0.9f;
		Out.RotRate = 45.f; Out.RotDamp = 0.9f;
		if (P.bHasPrev && H > 1.e-5f)
		{
			FVector V = (Local - P.PrevPos) / H;
			V.Y *= Mirror;
			Out.Vel = CamXf.TransformVectorNoScale(V.GetClampedToMaxSize(900.f));
		}
		P.PrevPos = Local;
		P.bHasPrev = true;
		Body = U;
		LiftTo(Lift, 30.f);
	}
	else
	{
		Local = G;                   // home again, to the chin
		Out.PosRate = 20.f; Out.PosDamp = 0.95f;
		Out.RotRate = 16.f; Out.RotDamp = 0.95f;
		Body = 0.f;
		LiftTo(0.f, 9.f);
	}
	Local.Y *= Mirror;
	Out.Pos = CamXf.TransformPosition(Local);

	const FVector Axis = CamXf.TransformVectorNoScale(PunchAxis(P.Kind, bSimLeft, Turn)).GetSafeNormal();
	FVector Knuckles = CamXf.GetUnitAxis(EAxis::X);
	if (P.Kind == EPunch::Hook)
	{
		Knuckles = CamXf.TransformVectorNoScale(FVector(0.45f, -0.9f * Mirror, 0.f));
	}
	else if (P.Kind == EPunch::Uppercut)
	{
		Knuckles = CamXf.TransformVectorNoScale(FVector(0.35f, 0.f, 0.94f));
	}
	Knuckles = (Knuckles - Axis * FVector::DotProduct(Knuckles, Axis)).GetSafeNormal(UE_SMALL_NUMBER, CamXf.GetUnitAxis(EAxis::Z));
	Out.Rot = FRotationMatrix::MakeFromXZ(Axis, Knuckles).ToQuat();

	if (Pawn && P.Time < Landed)
	{
		// hips and shoulders: it's thrown with the body, not the arm
		Pawn->SetMeleeLean(FVector(Lean.X * Mirror, Lean.Y, Lean.Z * Mirror) * (Body * (bHard ? 1.35f : 1.f)));
	}
}

float AMeleeFists::HitScale() const
{
	const FPunch& P = Punches[bSimLeft ? 1 : 0];
	if (!P.bOut)
	{
		return 1.f;
	}
	const double Kind = P.Kind == EPunch::Hook ? PunchDamage.Z : (P.Kind == EPunch::Uppercut ? PunchDamage.W : (bSimLeft ? PunchDamage.X : PunchDamage.Y));
	return static_cast<float>(Kind) * (P.Held > 0.12f ? HeavyDamage : 1.f);
}

void AMeleeFists::OnHardHit()
{
	FPunch& P = Punches[bSimLeft ? 1 : 0];
	if (P.bOut)
	{
		P.bOut = false;              // that's going to hurt: straight back
		P.Time = FMath::Max(P.Time, LoadSeconds * 1.3f + ExtendSeconds * 1.2f + LandSeconds);
	}
}

bool AMeleeFists::GetHandGrip(bool bRightHand, FVector& OutPos, FVector& OutAxis) const
{
	if (bRightHand)
	{
		OutPos = HandPos;
		OutAxis = HandRot.GetForwardVector();
	}
	else
	{
		OutPos = LPos;
		OutAxis = LRot.GetForwardVector();
	}
	return true;
}
