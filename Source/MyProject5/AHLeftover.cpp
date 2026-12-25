// AHLeftover.cpp

#include "AHLeftover.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "AHMetaHumanBodyComponent.h"
#include "AHMetaHumanSetup.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "MeleeWeapon.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"
#include "ReferenceSkeleton.h"

namespace
{
    constexpr float LeftoverHalf = 14.f;
    constexpr int32 FeelerPoints = 10, FeelerSides = 5;
    constexpr float FeelerStep = 1.f / 90.f;

    float LeftEase(float A, float B, float X)
    {
        const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f);
        return T * T * (3.f - 2.f * T);
    }
    FQuat LeftTurn(const FVector& From, const FVector& FromSide, const FVector& To, const FVector& ToSide)
    {
        return FRotationMatrix::MakeFromXZ(To, ToSide).ToQuat() * FRotationMatrix::MakeFromXZ(From, FromSide).ToQuat().Inverse();
    }

    // ah.Leftover [n] [ceiling]: puts n of them down in front of you
    FAutoConsoleCommandWithWorldAndArgs CmdLeftover(TEXT("ah.Leftover"), TEXT("Puts crawling arms in front of you: how many, and 'ceiling' to hang them up"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            const APawn* Player = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
            if (!Player) return;
            const int32 Num = Args.Num() > 0 ? FMath::Clamp(FCString::Atoi(*Args[0]), 1, 12) : 1;
            for (int32 i = 0; i < Num; ++i)
            {
                const FVector Ahead = Player->GetActorForwardVector().GetSafeNormal2D();
                const FVector At = Player->GetActorLocation() + Ahead * (320.f + 40.f * (i % 3)) + FVector::CrossProduct(FVector::UpVector, Ahead) * ((i - (Num - 1) * 0.5f) * 65.f) - FVector(0.f, 0.f, 60.f);
                AAHLeftover* New = World->SpawnActorDeferred<AAHLeftover>(AAHLeftover::StaticClass(), FTransform(FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), At), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
                New->bLeftArm = (i & 1) != 0;
                New->bPlayDead = false;
                New->bOverhead = Args.Contains(TEXT("ceiling"));
                New->FinishSpawning(FTransform(FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), At));
                if (!New->GetController()) New->SpawnDefaultController();
            }
        }));
}

// ------------------------------------------------------------------ the feelers

UAHFeelersComponent::UAHFeelersComponent(const FObjectInitializer& Init) : Super(Init)
{
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetCanEverAffectNavigation(false);
    SetGenerateOverlapEvents(false);
    PrimaryComponentTick.bCanEverTick = false;
    SetUsingAbsoluteLocation(true);
    SetUsingAbsoluteRotation(true);
    SetUsingAbsoluteScale(true);
}

void UAHFeelersComponent::Grow(int32 Num, float Longest, int32 Seed)
{
    FRandomStream Rand(Seed);
    for (int32 i = 0; i < Num; ++i)
    {
        FStrand& S = Strands.AddDefaulted_GetRef();
        const float A = Rand.FRandRange(0.f, 2.f * UE_PI), R = Rand.FRandRange(0.15f, 0.8f);
        S.At = FVector2f(FMath::Cos(A) * R, FMath::Sin(A) * R);
        S.Length = Longest * Rand.FRandRange(0.35f, 1.f);
        S.Thick = Rand.FRandRange(0.10f, 0.24f);
        S.Phase = Rand.FRandRange(0.f, 30.f);
        S.Tissue = i % 4 == 3 ? 1 : 3;          // a tendon among the nerves
        S.Points.SetNum(FeelerPoints);
    }
}

void UAHFeelersComponent::Move(float Dt, const FVector& Root, const FVector& Out, float RootRadius, const FVector& Towards, float Keen, float FloorZ)
{
    const FVector X = FVector::CrossProduct(Out, FMath::Abs(Out.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal(), Y = FVector::CrossProduct(Out, X);
    Clock += Dt;
    Left = FMath::Min(Left + Dt, FeelerStep * 5.f);
    const bool bFar = !bPlaced || (Strands.Num() > 0 && FVector::DistSquared(Strands[0].Points[0].P, Root) > FMath::Square(90.f));
    int32 Steps = 0;
    while ((Left >= FeelerStep || bFar) && Steps++ < 5)
    {
        Left -= FeelerStep;
        for (FStrand& S : Strands)
        {
            const FVector Base = Root + (X * S.At.X + Y * S.At.Y) * RootRadius;
            const double Rest = S.Length / (FeelerPoints - 1);
            if (bFar)
            {
                for (int32 k = 0; k < FeelerPoints; ++k)
                {
                    S.Points[k].P = S.Points[k].Was = Base + Out * (Rest * k) + FVector(0.f, 0.f, -0.4f * k);
                }
                continue;
            }
            const FVector To = (Towards - Base).GetSafeNormal();
            for (int32 k = 1; k < FeelerPoints; ++k)
            {
                FPoint& P = S.Points[k];
                const float T = static_cast<float>(k) / (FeelerPoints - 1);
                const FVector V = (P.P - P.Was) * 0.93;
                P.Was = P.P;
                // they hang, and they lift and taste the air in the direction of whatever it is
                const FVector Wave = X * FMath::Sin(Clock * 3.1f + S.Phase - T * 5.f) + Y * FMath::Sin(Clock * 2.3f + S.Phase * 1.7f - T * 4.f);
                const FVector Pull = FVector(0.f, 0.f, -980.f * (1.f - 0.92f * Keen)) + (To * 520.f * Keen + Wave * (90.f + 420.f * Keen)) * T;
                P.P += V.GetClampedToMaxSize(9.) + Pull * (FeelerStep * FeelerStep);
            }
            S.Points[0].P = Base;
            for (int32 Pass = 0; Pass < 5; ++Pass)
            {
                for (int32 k = 1; k < FeelerPoints; ++k)
                {
                    FPoint& P = S.Points[k];
                    const FVector Prev = S.Points[k - 1].P;
                    // stiff where it comes out
                    if (Pass == 0) P.P = FMath::Lerp(P.P, Prev + (k > 1 ? (Prev - S.Points[k - 2].P).GetSafeNormal(UE_SMALL_NUMBER, Out) : Out) * Rest, 0.34 * FMath::Pow(1.f - static_cast<float>(k) / FeelerPoints, 2.f) + 0.03);
                    P.P = Prev + (P.P - Prev).GetSafeNormal(UE_SMALL_NUMBER, Out) * Rest;
                    if (P.P.Z < FloorZ + S.Thick)
                    {
                        P.P.Z = FloorZ + S.Thick;
                        P.Was = FMath::Lerp(P.Was, P.P, 0.3);
                    }
                }
            }
        }
        if (bFar) break;
    }
    bPlaced = true;
    Draw();
}

void UAHFeelersComponent::Draw()
{
    TArray<FVector> V, N;
    TArray<int32> I;
    TArray<FVector2D> UV0, UV1, UV2;
    TArray<FLinearColor> C;
    for (const FStrand& S : Strands)
    {
        const int32 First = V.Num();
        FVector U = FVector::UpVector;
        for (int32 k = 0; k < FeelerPoints; ++k)
        {
            const FVector Way = (S.Points[FMath::Min(k + 1, FeelerPoints - 1)].P - S.Points[FMath::Max(k - 1, 0)].P).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
            U = FVector::VectorPlaneProject(U, Way).GetSafeNormal(UE_SMALL_NUMBER, FVector::CrossProduct(Way, FVector::RightVector).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector));
            const FVector W = FVector::CrossProduct(Way, U);
            const float T = static_cast<float>(k) / (FeelerPoints - 1);
            // thick where it leaves, a thread at the tip, and knots along it
            const float R = S.Thick * FMath::Lerp(1.15f, 0.22f, T) * (1.f + 0.22f * FMath::Sin(k * 2.7f + S.Phase));
            for (int32 s = 0; s <= FeelerSides; ++s)
            {
                const float A = 2.f * UE_PI * s / FeelerSides;
                const FVector D = U * FMath::Cos(A) + W * FMath::Sin(A);
                V.Add(S.Points[k].P + D * R);
                N.Add(D);
                if (!bMade)
                {
                    UV0.Add(FVector2D(FMath::Cos(A) * S.Thick, FMath::Sin(A) * S.Thick));
                    UV1.Add(FVector2D(T * S.Length, S.Tissue));
                    UV2.Add(FVector2D(FMath::FloorToFloat(S.Phase), 0.));
                    C.Add(FLinearColor(FMath::Lerp(0.62f, 0.12f, T), 0.f, 0.5f, 1.f));
                }
            }
        }
        if (!bMade)
        {
            for (int32 k = 0; k + 1 < FeelerPoints; ++k)
            {
                for (int32 s = 0; s < FeelerSides; ++s)
                {
                    const int32 a = First + k * (FeelerSides + 1) + s, b = a + FeelerSides + 1;
                    I.Append({ a, a + 1, b + 1, a, b + 1, b });
                }
            }
        }
    }
    if (V.Num() == 0)
    {
        return;
    }
    if (!bMade)
    {
        CreateMeshSection_LinearColor(0, V, I, N, UV0, UV1, UV2, TArray<FVector2D>(), C, TArray<FProcMeshTangent>(), false, false);
        bMade = true;
    }
    else
    {
        UpdateMeshSection_LinearColor(0, V, N, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>());
    }
}

// ------------------------------------------------------------------ made of

AAHLeftover::AAHLeftover()
{
    if (HumanBody)
    {
        HumanBody->ProfileName = TEXT("None");
    }
    GetCapsuleComponent()->InitCapsuleSize(LeftoverHalf, LeftoverHalf);
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->bOrientRotationToMovement = true;
        Move->RotationRate = FRotator(0.f, 540.f, 0.f);
        Move->MaxAcceleration = 1600.f;
        Move->BrakingDecelerationWalking = 1400.f;
        Move->GroundFriction = 7.f;
        Move->MaxStepHeight = 24.f;
        Move->AirControl = 0.f;
    }
    Body = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("LeftoverBody"));
    Body->SetupAttachment(GetCapsuleComponent());
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetUsingAbsoluteLocation(true);
    Body->SetUsingAbsoluteRotation(true);
    Body->SetBoundsScale(2.f);
    auto Shape = [this](const TCHAR* Name, float Radius)
    {
        UCapsuleComponent* C = CreateDefaultSubobject<UCapsuleComponent>(Name);
        C->SetupAttachment(GetCapsuleComponent());
        C->InitCapsuleSize(Radius, 15.f);
        C->SetUsingAbsoluteLocation(true);
        C->SetUsingAbsoluteRotation(true);
        C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        C->SetCollisionObjectType(ECC_Pawn);
        C->SetCollisionResponseToAllChannels(ECR_Ignore);
        C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        C->SetGenerateOverlapEvents(false);
        C->SetCanEverAffectNavigation(false);
        return C;
    };
    HitFore = Shape(TEXT("HitFore"), 6.f);
    HitUpper = Shape(TEXT("HitUpper"), 7.f);
    for (int32 (&F)[3] : Finger) for (int32& B : F) B = INDEX_NONE;

    MaxHealth = 26.f;
    MoveSpeed = RunSpeed;
    DetectionRadius = DarkSightRange = CloseSenseRadius = 0.f;
    HearingScale = 0.8f;
    EyeHeight = 8.f;
    AttackRange = 60.f;
    AttackDamage = 5.f;
    bPlayFootsteps = false;
    bHasVoice = false;
    bGrabbable = false;         // not like a person: UGrappleComponent has its own way of holding these
    WakeRadius = 0.f;
    ScreamTime = 0.f;
}

int32 AAHLeftover::Count(const UWorld* World)
{
    int32 Num = 0;
    for (TActorIterator<AAHLeftover> It(World); It; ++It)
    {
        Num += It->IsDead() ? 0 : 1;
    }
    return Num;
}

AAHLeftover* AAHLeftover::GetUp(AAHTornLimb* From)
{
    UWorld* World = From ? From->GetWorld() : nullptr;
    if (!World || !From->CanGetUp())
    {
        return nullptr;
    }
    const bool bLeft = AHLimbs::IsLeft(From->GetLimb());
    const FVector Hand = From->GetMesh()->GetSocketLocation(bLeft ? TEXT("hand_l") : TEXT("hand_r"));
    const FTransform At(FRotator(0.f, (Hand - From->GetMesh()->GetSocketLocation(bLeft ? TEXT("lowerarm_l") : TEXT("lowerarm_r"))).Rotation().Yaw, 0.f), Hand + FVector(0.f, 0.f, LeftoverHalf));
    AAHLeftover* New = World->SpawnActorDeferred<AAHLeftover>(StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!New)
    {
        return nullptr;
    }
    New->Was = From;
    New->bLeftArm = bLeft;
    New->FinishSpawning(At);
    if (!New->GetController())
    {
        New->SpawnDefaultController();
    }
    From->Destroy();
    return New;
}

bool AAHLeftover::Wear(AAHTornLimb* From)
{
    USkeletalMesh* Parts = AHLimbs::Parts();
    const FAHFlesh* Flesh = FAHFlesh::Get();
    if (!Parts || !Flesh)
    {
        return false;
    }
    Body->SetSkinnedAssetAndUpdate(Parts);
    const FReferenceSkeleton& Ref = Parts->GetRefSkeleton();
    TArray<FTransform> Whole = Ref.GetRefBonePose();
    Up.SetNum(Whole.Num());
    for (int32 i = 0; i < Whole.Num(); ++i)
    {
        Up[i] = Ref.GetParentIndex(i);
        if (Up[i] != INDEX_NONE) Whole[i] = Whole[i] * Whole[Up[i]];
        Rest.Add(Whole[i].GetTranslation());
        RestTurn.Add(Whole[i].GetRotation());
    }
    const TCHAR* const S = bLeftArm ? TEXT("_l") : TEXT("_r");
    auto Bone = [&](const FString& Name) { return Ref.FindBoneIndex(FName(*(Name + S))); };
    BoneA = Bone(TEXT("upperarm"));
    BoneB = Bone(TEXT("lowerarm"));
    BoneC = Bone(TEXT("hand"));
    static const TCHAR* const Names[5] = { TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
    bool bAll = BoneA != INDEX_NONE && BoneB != INDEX_NONE && BoneC != INDEX_NONE;
    for (int32 f = 0; f < 5; ++f)
    {
        for (int32 j = 0; j < 3; ++j)
        {
            Finger[f][j] = Bone(FString::Printf(TEXT("%s_0%d"), Names[f], j + 1));
            bAll &= Finger[f][j] != INDEX_NONE;
        }
    }
    if (!bAll)
    {
        UE_LOG(LogTemp, Warning, TEXT("[Leftover] that body has no such arm"));
        Rest.Reset();
        return false;
    }
    Twist[0] = Bone(TEXT("lowerarm_twist_01"));
    Twist[1] = Bone(TEXT("lowerarm_twist_02"));
    RestFingers = (Rest[Finger[2][0]] - Rest[BoneC]).GetSafeNormal();
    RestPalm = FVector::CrossProduct(Rest[Finger[1][0]] - Rest[Finger[4][0]], RestFingers).GetSafeNormal();
    // (a relaxed hand is curled a little: the tips are on the side the palm is on)
    if (FVector::DotProduct(Rest[Finger[2][2]] - Rest[Finger[2][0]], RestPalm) < 0.) RestPalm = -RestPalm;

    const EAHRegion Region = bLeftArm ? EAHRegion::ArmL : EAHRegion::ArmR;
    EAHLimb Limb = AHLimbs::Make(true, bLeftArm, true);
    if (From && From->GetCut(Cut, CutMiddle))
    {
        Limb = From->GetLimb();
        AHLimbs::ShowWhole(Body);
        AHCut::Copy(Body, From->GetMesh());
        AHLimbs::ShowLimb(Body, Limb, false, false, false, true);
        AHCut::SetOnly(Body, Region, Cut);
    }
    else if (From)
    {
        // it was torn off in the old way, at one of the places the mesh comes apart
        Limb = From->GetLimb();
        AHLimbs::SetSkin(Body, From->GetSkin());
        AHLimbs::ShowLimb(Body, Limb, false, true, false);
        Body->SetOverlayMaterial(From->GetMesh()->GetOverlayMaterial());
        CutMiddle = Flesh->OnLimb(Region, AHLimbs::TearsAt(Limb));
    }
    else
    {
        FAHMetaHumanProfile Profile;
        const USkeletalMesh* Own = AHMetaHuman::FindProfile(TEXT("Husk"), Profile) ? AHMetaHuman::LoadSkeletalMesh(Profile.Body) : nullptr;
        AHLimbs::SetSkin(Body, Own && Own->GetMaterials().Num() > 0 ? Own->GetMaterials()[0].MaterialInterface : nullptr);
        Body->SetOverlayMaterial(AHMetaHuman::LoadMaterial(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Materials/MI_AH_BloodGrime.MI_AH_BloodGrime"))));
        AHLimbs::ShowWhole(Body);
        const float Along = CutAlong >= 0.f ? CutAlong : FMath::FRandRange(0.32f, 0.72f);
        CutMiddle = Flesh->OnLimb(Region, Along);
        Cut.N = (Flesh->LimbDir(Region, CutMiddle) + FMath::VRand() * 0.28).GetSafeNormal();         // towards what came off, and that's this
        Cut.D = static_cast<float>(FVector::DotProduct(Cut.N, CutMiddle));
        Cut.Rag = FMath::RandBool() ? 1.f : 0.f;
        AHLimbs::ShowLimb(Body, Limb, false, false, false, true);
        AHCut::SetOnly(Body, Region, Cut);
    }
    const float Along = Flesh->AlongLimb(Region, CutMiddle);
    bHasElbow = Along < 0.93f;
    LengthFore = static_cast<float>(FVector::Dist(bHasElbow ? Rest[BoneB] : CutMiddle, Rest[BoneC]));
    LengthUpper = bHasElbow ? static_cast<float>(FVector::Dist(Rest[BoneB], CutMiddle)) : 0.f;
    if (Cut.IsOn())
    {
        Opening = UAHFleshPiece::Stump(Body, Cut, Region, CutMiddle, true, FMath::Rand() % 1000);
    }
    Feelers = NewObject<UAHFeelersComponent>(this, NAME_None, RF_Transient);
    Feelers->SetupAttachment(Body);
    static const TSoftObjectPtr<UMaterialInterface> Look(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Parts/M_AH_CutFlesh.M_AH_CutFlesh")));
    Feelers->SetMaterial(0, Look.LoadSynchronous());
    Feelers->RegisterComponent();
    Feelers->SetWorldTransform(FTransform::Identity);
    Feelers->Grow(FMath::RandRange(6, 9), From ? 17.f : 34.f, FMath::Rand());        // the longer it's been lying about, the further they've got

    if (From)
    {
        // it starts exactly as it lay
        const USkeletalMeshComponent* M = From->GetMesh();
        Wrist = M->GetSocketLocation(Ref.GetBoneName(BoneC));
        Elbow = M->GetSocketLocation(Ref.GetBoneName(BoneB));
        End = bHasElbow ? Elbow + (M->GetSocketLocation(Ref.GetBoneName(BoneA)) - Elbow).GetSafeNormal() * LengthUpper : Wrist + (Elbow - Wrist).GetSafeNormal() * LengthFore;
        const FVector Knuckles = M->GetSocketLocation(Ref.GetBoneName(Finger[2][0])) - Wrist;
        const FVector Across = M->GetSocketLocation(Ref.GetBoneName(Finger[1][0])) - M->GetSocketLocation(Ref.GetBoneName(Finger[4][0]));
        FVector Palm = FVector::CrossProduct(Across, Knuckles).GetSafeNormal();
        if (FVector::DotProduct(FVector::CrossProduct(Rest[Finger[1][0]] - Rest[Finger[4][0]], RestFingers), RestPalm) < 0.) Palm = -Palm;
        HandTurn = LeftTurn(RestFingers, RestPalm, Knuckles.GetSafeNormal(), Palm);
        Pole = (Elbow - (Wrist + End) * 0.5).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
        bPlaced = true;
    }
    return true;
}

void AAHLeftover::BeginPlay()
{
    Super::BeginPlay();
    GetCapsuleComponent()->SetHiddenInGame(true);
    // people step over it
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    Facing = GetActorForwardVector().GetSafeNormal2D();
    if (!Wear(Was.Get()))
    {
        GetCapsuleComponent()->SetHiddenInGame(false);
    }
    const FVector Foot = GetActorLocation() - FVector(0.f, 0.f, LeftoverHalf);
    FloorZ = FloorAt(Foot);
    Goal = GetActorLocation();
    bWantsThroat = FMath::FRand() < 0.6f;
    NextKnot = static_cast<float>(GetWorld()->GetTimeSeconds()) + FMath::FRandRange(2.f, 5.f);
    if (bOverhead)
    {
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(LeftoverCeiling), false, this);
        if (GetWorld()->LineTraceSingleByObjectType(Hit, GetActorLocation(), GetActorLocation() + FVector(0.f, 0.f, 700.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
        {
            CeilingZ = static_cast<float>(Hit.ImpactPoint.Z);
            SetMood(EAHLeftoverMood::Overhead);
            return;
        }
    }
    SetMood(Was.IsValid() ? EAHLeftoverMood::Waking : EAHLeftoverMood::Still);
}

// ------------------------------------------------------------------ mind

float AAHLeftover::MoodTime() const
{
    return static_cast<float>(GetWorld()->GetTimeSeconds()) - MoodSince;
}

void AAHLeftover::SetMood(EAHLeftoverMood New)
{
    Mood = New;
    MoodSince = static_cast<float>(GetWorld()->GetTimeSeconds());
    UCharacterMovementComponent* Move = GetCharacterMovement();
    const bool bCarried = New == EAHLeftoverMood::Overhead || IsOnYou() || New == EAHLeftoverMood::Held || New == EAHLeftoverMood::Crushed || (New == EAHLeftoverMood::Knot && Leader.Get() != this);
    if (Move)
    {
        Move->bOrientRotationToMovement = New == EAHLeftoverMood::Crawling || New == EAHLeftoverMood::Knot;
        if (bCarried)
        {
            Move->StopMovementImmediately();
            Move->SetMovementMode(MOVE_None);
        }
        else if (Move->MovementMode == MOVE_None)
        {
            Move->SetMovementMode(MOVE_Falling);
        }
    }
    GetCapsuleComponent()->SetCollisionEnabled(bCarried ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
    switch (New)
    {
    case EAHLeftoverMood::Waking:   MoodFor = 1.5f; SwitchState(EAIState::Search); break;
    case EAHLeftoverMood::Crawling: LostFor = 0.f; SwitchState(EAIState::Chase); break;
    case EAHLeftoverMood::Coiled:   MoodFor = 0.36f; SwitchState(EAIState::Attack); break;
    case EAHLeftoverMood::OnThroat: NextChoke = 0.45f; StruggleLeft = 1.f; SwitchState(EAIState::Attack); break;
    case EAHLeftoverMood::OnAnkle:  bTripped = false; StruggleLeft = 0.8f; SwitchState(EAIState::Attack); break;
    case EAHLeftoverMood::Still:    SwitchState(EAIState::Patrol); break;
    default: break;
    }
}

float AAHLeftover::Feels() const
{
    const AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn);
    if (!You || You->IsDead())
    {
        return 0.f;
    }
    const FVector Feet = You->GetFeetLocation(), Me = GetActorLocation();
    const float Far = static_cast<float>(FVector::Dist2D(Feet, Me));
    if (FMath::Abs(Feet.Z - Me.Z) > 260. || !You->IsOnGround())
    {
        return 0.f;
    }
    const float V = You->GetPlanarSpeed();
    float Range = V < 25.f ? FeelRange.X : You->IsCrouched() ? FeelRange.Y : You->IsSprinting() ? FeelRange.W : FeelRange.Z;
    if (!HasLineOfSightToPlayer())
    {
        Range *= 0.45f;
    }
    return FMath::Clamp(1.f - Far / FMath::Max(Range, 1.f), 0.f, 1.f);
}

void AAHLeftover::HearNoise(const FVector& Location, float Range, AActor* NoiseMaker)
{
    if (IsDead() || NoiseMaker == this || Cast<AAHLeftover>(NoiseMaker))
    {
        return;
    }
    if (LoudnessHere(Location, Range, NoiseMaker) > 0.12f && (Mood == EAHLeftoverMood::Crawling || (Mood == EAHLeftoverMood::Still && !bPlayDead)))
    {
        Goal = Location;
        LostFor = 0.f;
        if (Mood == EAHLeftoverMood::Still) SetMood(EAHLeftoverMood::Waking);
    }
}

void AAHLeftover::Tap(float Loud)
{
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Teke_Tap"), 8), Contact, Loud, FMath::FRandRange(1.35f, 1.75f), FMath::Lerp(500.f, 1500.f, Loud));
}

void AAHLeftover::Think(float DeltaTime)
{
    AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn);
    const float T = MoodTime(), Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const FVector Me = GetActorLocation();
    UCharacterMovementComponent* Move = GetCharacterMovement();
    auto Brake = [&]() { MoveTowards(Me, DeltaTime, 1.e6f, 0.f); };
    const float Far = You ? static_cast<float>(FVector::Dist2D(Me, You->GetActorLocation())) : 1.e6f;

    switch (Mood)
    {
    case EAHLeftoverMood::Still:
    {
        Brake();
        const float Felt = Feels();
        if (!You || Felt <= 0.f)
        {
            break;
        }
        const FVector ToMe = (Me - You->GetPawnViewLocation()).GetSafeNormal();
        const bool bWatched = FVector::DotProduct(You->GetEyeRotation().Vector(), ToMe) > 0.72 && HasLineOfSightToPlayer();
        bSeen |= bWatched && Far < 450.f;
        // you've looked at it, you've decided it's an arm, and you've turned round
        if (!bPlayDead || (bSeen && !bWatched && Far < 420.f) || (Far < 62.f && T > 1.f))
        {
            SetMood(EAHLeftoverMood::Waking);
            if (bPlayDead) MoodFor = 0.8f;
        }
        break;
    }

    case EAHLeftoverMood::Waking:
        Brake();
        if (T > MoodFor)
        {
            Goal = You ? You->GetActorLocation() : Me;
            SetMood(EAHLeftoverMood::Crawling);
        }
        break;

    case EAHLeftoverMood::Crawling:
    {
        const bool bThere = Feels() > 0.f;
        LostFor = bThere ? 0.f : LostFor + DeltaTime;
        if (bThere) Goal = You->GetActorLocation();
        if (LostFor > 9.f)
        {
            bPlayDead = true;
            bSeen = false;
            SetMood(EAHLeftoverMood::Still);        // and there it lies
            break;
        }
        const bool bRun = LostFor < 1.6f;
        MoveSpeed = bRun ? RunSpeed : HaulSpeed;
        // a little to one side of each other, not all in a row
        const float Side = FMath::Sin(GetUniqueID() * 1.7f) * FMath::Clamp((Far - 150.f) * 0.4f, 0.f, 130.f);
        const FVector Way = (Goal - Me).GetSafeNormal2D();
        MoveTowards(Goal + FVector::CrossProduct(FVector::UpVector, Way) * Side, DeltaTime, -600.f, 1.f);
        if (!bThere && FVector::Dist2D(Goal, Me) < 60. && FMath::FRand() < DeltaTime * 0.7f)
        {
            Goal = RandomReachablePoint(Me, 260.f);         // it was here a moment ago
        }
        if (!You || !bThere || Now < NextLeap || !HasLineOfSightToPlayer())
        {
            break;
        }
        bool bTaken = false;
        int32 Near = 0;
        for (TActorIterator<AAHLeftover> It(GetWorld()); It; ++It)
        {
            bTaken |= *It != this && (It->Mood == EAHLeftoverMood::OnThroat || It->Mood == EAHLeftoverMood::Climbing || It->Mood == EAHLeftoverMood::Held || It->Mood == EAHLeftoverMood::Coiled || It->Mood == EAHLeftoverMood::Leaping);        // one at a time
            Near += It->Mood == EAHLeftoverMood::Crawling && FVector::Dist(It->GetActorLocation(), Me) < 340. ? 1 : 0;
        }
        // three of them, and you're not in reach yet: they'd rather come together
        if (Near >= 3 && Far > 300.f && Now > NextKnot)
        {
            Leader = this;
            Tied.Reset();
            for (TActorIterator<AAHLeftover> It(GetWorld()); It && Tied.Num() < 6; ++It)
            {
                if (It->Mood == EAHLeftoverMood::Crawling && FVector::Dist(It->GetActorLocation(), Me) < 340.)
                {
                    It->Leader = this;
                    It->Slot = Tied.Add(*It);
                    It->Rise = 0.f;
                    It->SetMood(EAHLeftoverMood::Knot);
                }
            }
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Flesh_Squeeze"), 3), Me, 1.f, 0.7f, 2200.f);
            break;
        }
        if (Far < 62.f && (bTaken || !bWantsThroat))
        {
            Latch(false);
        }
        else if (Far < LeapRange && Far > 70.f && !bTaken && bWantsThroat)
        {
            SetMood(EAHLeftoverMood::Coiled);
        }
        break;
    }

    case EAHLeftoverMood::Coiled:
        Brake();
        if (You)
        {
            SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), FRotator(0.f, (You->GetActorLocation() - Me).Rotation().Yaw, 0.f), DeltaTime, 500.f));
        }
        if (T > MoodFor && You)
        {
            // where your throat is, not where it's going to be: step aside and it goes past
            const FVector To = You->GetPawnViewLocation() - FVector(0.f, 0.f, 14.f) - Me;
            const float Flat = FMath::Clamp(static_cast<float>(To.Size2D()), 60.f, LeapRange + 40.f), Air = FMath::Lerp(0.36f, 0.50f, Flat / (LeapRange + 40.f));
            SetMood(EAHLeftoverMood::Leaping);
            LaunchCharacter(To.GetSafeNormal2D() * (Flat / Air) + FVector(0.f, 0.f, FMath::Clamp(static_cast<float>(To.Z), -40.f, 170.f) / Air + 490.f * Air), true, true);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Melee_Whoosh"), 2), Me, 0.7f, 1.4f, 1200.f);
        }
        break;

    case EAHLeftoverMood::Leaping:
    case EAHLeftoverMood::Dropping:
        if (You && !You->IsDead())
        {
            const FVector Eye = You->GetPawnViewLocation();
            const FVector On = FMath::ClosestPointOnSegment(Me, Eye - FVector(0.f, 0.f, 75.f), Eye);
            if (FVector::Dist(On, Me) < (Mood == EAHLeftoverMood::Dropping ? 46. : 40.))
            {
                bool bRoom = true;
                for (TActorIterator<AAHLeftover> It(GetWorld()); It; ++It) bRoom &= *It == this || (It->Mood != EAHLeftoverMood::OnThroat && It->Mood != EAHLeftoverMood::Climbing);
                if (bRoom) Latch(true);
                else Loose(false);
                break;
            }
        }
        if (T > 0.12f && Move && !Move->IsFalling())
        {
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Me, 0.6f, 1600.f);
            NextLeap = Now + FMath::FRandRange(1.3f, 2.4f);
            PutDown(0.7f, FVector::ZeroVector);
        }
        break;

    case EAHLeftoverMood::OnThroat:
    case EAHLeftoverMood::OnAnkle:
    case EAHLeftoverMood::Climbing:
    {
        if (!You || You->IsDead() || You->IsInScene())
        {
            Loose(false);
            break;
        }
        const FVector At = Mood == EAHLeftoverMood::OnThroat ? You->GetPawnViewLocation() : You->GetFeetLocation() + FVector(0.f, 0.f, 20.f);
        SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
        if (Mood == EAHLeftoverMood::OnThroat)
        {
            NextChoke -= DeltaTime;
            if (NextChoke < 0.f)
            {
                NextChoke = 0.55f;
                UGameplayStatics::ApplyDamage(You, ChokeDamage * 0.55f, GetController(), this, UDamageType::StaticClass());
                You->AddViewKick(0.9f + FMath::Min(T * 0.12f, 1.2f));
                You->SpendStamina(4.f);
                AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Flesh_Squeeze"), 3), At, 0.55f, FMath::FRandRange(1.1f, 1.3f), 700.f);
            }
        }
        else if (Mood == EAHLeftoverMood::OnAnkle)
        {
            You->Hobble(0.42f);
            if (!bTripped && T > 0.75f)
            {
                // it pulls, and there goes your foot
                bTripped = true;
                You->AddBodyPush(-You->GetPlanarVelocity() * 0.9f - Facing * 120.f);
                You->AddBodyDip(-170.f);
                You->Stoop(58.f, 0.95f);
                You->AddViewKick(7.f);
                UGameplayStatics::ApplyDamage(You, AttackDamage, GetController(), this, UDamageType::StaticClass());
                AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, At, 1.f, 1400.f);
                AEnemy::ReportNoise(this, At, 700.f, You);
            }
            if (T > 2.6f)
            {
                bool bFree = true;
                for (TActorIterator<AAHLeftover> It(GetWorld()); It; ++It) bFree &= *It == this || (It->Mood != EAHLeftoverMood::OnThroat && It->Mood != EAHLeftoverMood::Climbing);
                if (bFree) SetMood(EAHLeftoverMood::Climbing);
            }
        }
        else if (T > 0.95f)
        {
            SetMood(EAHLeftoverMood::OnThroat);
        }
        break;
    }

    case EAHLeftoverMood::Overhead:
    {
        NextDrip -= DeltaTime;
        if (NextDrip < 0.f)
        {
            // the only warning you get
            NextDrip = FMath::FRandRange(1.6f, 4.2f);
            if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(End - FVector(0.f, 0.f, 3.f), FVector::ZeroVector, 1, 0.1f);
        }
        if (!You || You->IsDead()) break;
        // by the time it's down there you'll have got this far
        const float Fall = FMath::Sqrt(2.f * FMath::Max(1.f, static_cast<float>(CeilingZ - You->GetPawnViewLocation().Z)) / 980.f);
        const FVector Then = You->GetActorLocation() + You->GetPlanarVelocity() * Fall;
        if (FVector::Dist2D(Then, Me) < 34. && Feels() >= 0.f && HasLineOfSightToPlayer())
        {
            SetMood(EAHLeftoverMood::Dropping);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Flesh_Tear"), 4), Wrist, 0.35f, 1.5f, 900.f);
        }
        break;
    }

    case EAHLeftoverMood::Knot:
        ThinkKnot(DeltaTime);
        break;

    case EAHLeftoverMood::Stunned:
        Brake();
        if (T > MoodFor)
        {
            CurrentHealth = MaxHealth;
            Goal = You ? You->GetActorLocation() : Me;
            SetMood(MoodFor > 2.f ? EAHLeftoverMood::Waking : EAHLeftoverMood::Crawling);
        }
        break;

    case EAHLeftoverMood::Held:
    case EAHLeftoverMood::Crushed:
        break;
    }
}

void AAHLeftover::ThinkKnot(float DeltaTime)
{
    AAHLeftover* Head = Leader.Get();
    AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn);
    const float T = MoodTime();
    if (!Head || Head->IsDead() || Head->Mood != EAHLeftoverMood::Knot || !Head->Tied.IsValidIndex(Slot) || Head->Tied[Slot].Get() != this)
    {
        NextKnot = static_cast<float>(GetWorld()->GetTimeSeconds()) + 9.f;
        SetMood(EAHLeftoverMood::Crawling);
        return;
    }
    const FVector Middle = Head->GetActorLocation();
    if (Head != this)
    {
        // over there first, then up together
        const FVector Me = GetActorLocation(), To = Middle - Me;
        const float Step = 240.f * DeltaTime;
        SetActorLocation(To.Size() < Step + 2.f ? Middle : Me + To.GetSafeNormal() * Step, false, nullptr, ETeleportType::TeleportPhysics);
        Rise = To.Size() < 30.f ? FMath::Min(1.f, Rise + DeltaTime * 1.1f) : 0.f;
        return;
    }
    int32 Up2 = 0;
    for (const TWeakObjectPtr<AAHLeftover>& One : Tied) Up2 += One.IsValid() && One->Mood == EAHLeftoverMood::Knot && One->Rise > 0.8f ? 1 : 0;
    Rise = FMath::Min(1.f, Rise + DeltaTime * 1.1f);
    LostFor = Feels() > 0.f ? 0.f : LostFor + DeltaTime;
    if (Tied.Num() < 3 || LostFor > 6.f || !You)
    {
        Scatter(Middle, 0.f);
        return;
    }
    if (LostFor <= 0.f) Goal = You->GetActorLocation();
    const float Far = static_cast<float>(FVector::Dist2D(Middle, You->GetActorLocation()));
    MoveSpeed = KnotSpeed * (Up2 >= 2 ? 1.f : 0.f);
    if (Up2 >= 2) MoveTowards(Goal, DeltaTime, -600.f, 1.f);
    else MoveTowards(Middle, DeltaTime, 1.e6f, 0.f);
    if (Up2 >= 2 && Far < 95.f && T > 1.2f && HasLineOfSightToPlayer())
    {
        // it runs you down, and then it's all over you
        const FVector Push = (You->GetActorLocation() - Middle).GetSafeNormal2D();
        UGameplayStatics::ApplyDamage(You, 11.f, GetController(), this, UDamageType::StaticClass());
        You->AddBodyPush(Push * 420.f);
        You->AddBodyDip(-190.f);
        You->Stoop(45.f, 0.8f);
        You->AddViewKick(8.f);
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Middle, 1.f, 2600.f);
        const TArray<TWeakObjectPtr<AAHLeftover>> All = Tied;
        Scatter(You->GetActorLocation(), 0.35f);
        int32 On = 0;
        for (const TWeakObjectPtr<AAHLeftover>& One : All)
        {
            if (One.IsValid() && !One->IsDead() && On < 2) One->Latch(On++ == 0);
        }
    }
}

void AAHLeftover::Scatter(const FVector& From, float Hard)
{
    AAHLeftover* Head = Leader.Get();
    if (!Head)
    {
        return;
    }
    const TArray<TWeakObjectPtr<AAHLeftover>> All = Head->Tied;
    Head->Tied.Reset();
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    for (const TWeakObjectPtr<AAHLeftover>& Ref : All)
    {
        AAHLeftover* One = Ref.Get();
        if (!One || One->Mood != EAHLeftoverMood::Knot) continue;
        One->Leader.Reset();
        One->NextKnot = Now + FMath::FRandRange(11.f, 17.f);
        const FVector Out = (FVector(FMath::Cos(One->Slot * 2.1f), FMath::Sin(One->Slot * 2.1f), 0.f) + (One->GetActorLocation() - From).GetSafeNormal2D()).GetSafeNormal();
        if (Hard > 0.f) One->PutDown(FMath::Lerp(1.2f, 3.5f, Hard) * FMath::FRandRange(0.8f, 1.3f), Out * (260.f + 260.f * Hard) + FVector(0.f, 0.f, 230.f));
        else One->SetMood(EAHLeftoverMood::Crawling);
    }
}

void AAHLeftover::Latch(bool bThroat)
{
    AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn);
    if (!You)
    {
        return;
    }
    SetMood(bThroat ? EAHLeftoverMood::OnThroat : EAHLeftoverMood::OnAnkle);
    const FVector At = bThroat ? You->GetPawnViewLocation() : You->GetFeetLocation();
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, At, 1.f, 1200.f);
    You->AddViewKick(bThroat ? 5.f : 2.f);
    if (bThroat) You->AddBodyPush(GetVelocity().GetSafeNormal2D() * 90.f);
}

void AAHLeftover::Loose(bool bSolid)
{
    // off you, and on the floor by your feet
    const AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn);
    const FVector Fwd = You ? You->GetActorForwardVector().GetSafeNormal2D() : Facing;
    SetActorLocation((You ? You->GetPawnViewLocation() - FVector(0.f, 0.f, 35.f) : GetActorLocation()) + Fwd * 45.f, false, nullptr, ETeleportType::TeleportPhysics);
    NextLeap = static_cast<float>(GetWorld()->GetTimeSeconds()) + 2.f;
    PutDown(bSolid ? 1.6f : 0.6f, Fwd * 170.f + FVector(0.f, 0.f, 60.f));
}

void AAHLeftover::PutDown(float Seconds, const FVector& Shove)
{
    SetMood(EAHLeftoverMood::Stunned);
    MoodFor = Seconds;
    if (!Shove.IsNearlyZero())
    {
        LaunchCharacter(Shove, true, true);
        EndVel += Shove * 0.6f + FMath::VRand() * 90.f;
    }
}

// ------------------------------------------------------------------ in your hand

FVector AAHLeftover::GetGripPoint() const
{
    return FMath::Lerp(Wrist, bHasElbow ? Elbow : End, 0.42);
}

FVector AAHLeftover::GetAxis() const
{
    return ((bHasElbow ? Elbow : End) - Wrist).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
}

FVector AAHLeftover::ClosestPoint(const FVector& To) const
{
    const FVector Tip = Wrist + HandTurn.RotateVector(RestFingers) * 12.f;
    FVector Best = FMath::ClosestPointOnSegment(To, Tip, Wrist);
    for (const FVector& P : { FMath::ClosestPointOnSegment(To, Wrist, bHasElbow ? Elbow : End), FMath::ClosestPointOnSegment(To, Elbow, End) })
    {
        if (FVector::DistSquared(P, To) < FVector::DistSquared(Best, To)) Best = P;
    }
    return Best;
}

void AAHLeftover::TakeInHand()
{
    if (Mood == EAHLeftoverMood::Knot)
    {
        Scatter(GetActorLocation(), 0.2f);
    }
    GripAt = GetGripPoint();
    SetMood(EAHLeftoverMood::Held);
}

void AAHLeftover::HoldAt(const FVector& Grip, const FVector& View, float Squeeze)
{
    GripAt = Grip;
    GripView = View;
    SqueezeNow = Squeeze;
    SetActorLocation(Grip, false, nullptr, ETeleportType::TeleportPhysics);
}

void AAHLeftover::LetFly(const FVector& Velocity)
{
    if (Mood != EAHLeftoverMood::Held)
    {
        return;
    }
    SqueezeNow = 0.f;
    NextLeap = static_cast<float>(GetWorld()->GetTimeSeconds()) + 1.5f;
    PutDown(Velocity.Size() > 400. ? 1.7f : 0.7f, Velocity);
}

void AAHLeftover::Struggle(float Amount)
{
    StruggleLeft -= Amount;
    EndVel += FMath::VRand() * 160.f;
    if (StruggleLeft <= 0.f && IsOnYou())
    {
        Loose(true);
    }
}

// ------------------------------------------------------------------ being hurt

float AAHLeftover::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    FVector Dir = Facing, Point = GetActorLocation();
    if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
    {
        const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(DamageEvent);
        Dir = FVector(P.ShotDirection);
        Point = P.HitInfo.ImpactPoint;
    }
    else if (DamageCauser)
    {
        Dir = (GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal();
    }
    if (IsDead())
    {
        return 0.f;
    }
    const AMeleeWeapon* Weapon = Cast<AMeleeWeapon>(DamageCauser);
    const bool bBlunt = Weapon && !Weapon->IsUnarmed() && Weapon->GetSever() <= 0.f;
    // half a ton of door; something heavy, or something sharp with your whole weight behind it
    if (DamageAmount >= 90.f || (bBlunt && DamageAmount > 9.f) || (Weapon && !Weapon->IsUnarmed() && Weapon->IsHeavyBlow() && DamageAmount > 14.f))
    {
        Crush(Point, Dir, DamageCauser);
        return DamageAmount;
    }
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(Point, -Dir * 90.f + FVector(0.f, 0.f, 60.f), FMath::Clamp(FMath::RoundToInt(DamageAmount * 0.4f), 3, 14), 0.5f);
    }
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Point, 0.7f, 1800.f);
    EndVel += Dir * DamageAmount * 14.f;
    CurrentHealth -= DamageAmount;
    const FVector Shove = Dir.GetSafeNormal2D() * FMath::Clamp(DamageAmount * 14.f, 90.f, 420.f) + FVector(0.f, 0.f, FMath::Clamp(DamageAmount * 8.f, 50.f, 210.f));
    if (Mood == EAHLeftoverMood::Knot)
    {
        if (AAHLeftover* Head = Leader.Get())
        {
            Head->Rise = FMath::Max(0.f, Head->Rise - DamageAmount * 0.035f);
            if (Head->Rise < 0.35f || DamageAmount > 20.f) Scatter(Point - Dir * 30.f, FMath::Clamp(DamageAmount / 40.f, 0.2f, 1.f));
        }
        CurrentHealth = FMath::Max(CurrentHealth, 1.f);
        return DamageAmount;
    }
    if (CurrentHealth <= 0.f)
    {
        CurrentHealth = 1.f;
        PutDown(FMath::FRandRange(static_cast<float>(StunSeconds.X), static_cast<float>(StunSeconds.Y)), Shove);
    }
    else if (Mood != EAHLeftoverMood::Held && Mood != EAHLeftoverMood::Stunned)
    {
        PutDown(FMath::Clamp(DamageAmount * 0.06f, 0.3f, 1.3f), Shove);
    }
    return DamageAmount;
}

void AAHLeftover::Crush(const FVector& Where, const FVector& Dir, AActor* By)
{
    if (IsDead())
    {
        return;
    }
    if (Mood == EAHLeftoverMood::Knot)
    {
        Scatter(Where, 0.7f);
    }
    const bool bInHand = Mood == EAHLeftoverMood::Held;
    CurrentHealth = 0.f;
    SetMood(EAHLeftoverMood::Crushed);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, Where, 1.f, 3000.f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Where, 0.9f, 2400.f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Flesh_Splat"), 3), Where, 1.f, 0.9f, 2400.f);
    AEnemy::ReportNoise(this, Where, 900.f, By);
    Broken = 0.f;
    BreakTurn = FMath::FRandRange(22.f, 38.f) * (FMath::RandBool() ? 1.f : -1.f);
    Burst(Where, Dir);
    if (bInHand)
    {
        EndVel = FVector(0.f, 0.f, -60.f);
    }
    OnDeath();
    SetLifeSpan(150.f);
    HitFore->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HitUpper->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

/** It splits where the bones came through. */
void AAHLeftover::Burst(const FVector& Where, const FVector& Dir)
{
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        const FVector Side = GetAxis();
        for (const float S : { -1.f, 1.f })
        {
            Fx->Blood(Where, FVector::CrossProduct(FVector::UpVector, Side).GetSafeNormal() * (S * 190.f) + FVector(0.f, 0.f, 95.f), 13, 0.55f);
        }
        Fx->Blood(Where, Side * 150.f + FVector(0.f, 0.f, 70.f), 8, 0.5f);
        Fx->Feed(Where + FVector(0.f, 0.f, 12.f), 1100.f);
    }
    const FAHFlesh* Flesh = FAHFlesh::Get();
    if (!Flesh || Rest.Num() == 0 || !AHCut::CanCut(Body))
    {
        return;
    }
    const EAHRegion Region = bLeftArm ? EAHRegion::ArmL : EAHRegion::ArmR;
    const FVector Bone = (Rest[BoneB] - Rest[BoneC]).GetSafeNormal();
    for (int32 i = 0; i < 3; ++i)
    {
        const float Along = i == 0 ? 0.38f : i == 1 ? 0.62f : 0.5f;
        const FVector Mid = FMath::Lerp(Rest[BoneC], bHasElbow ? Rest[BoneB] : CutMiddle, static_cast<double>(Along));
        const FVector From = FVector::VectorPlaneProject(FVector::RightVector, Bone).GetSafeNormal().RotateAngleAxis(i == 0 ? 20.f : i == 1 ? 150.f : 265.f, Bone);
        FAHFlesh::FSpot Spot;
        if (!Flesh->Ray(Mid + From * 14., -From, 20.f, Region, Spot))
        {
            continue;
        }
        FAHGash G;
        G.P = Spot.P;
        G.Region = Region;
        G.Bone = Spot.Bone;
        // along the bone: it bursts lengthways
        G.B = FVector::CrossProduct(Bone, From).GetSafeNormal();
        G.B = G.B.RotateAngleAxis(FMath::FRandRange(-16.f, 16.f), From);
        G.In = FVector::VectorPlaneProject(-From, G.B).GetSafeNormal();
        G.Along = FVector::CrossProduct(G.B, G.In);
        G.Half = i == 2 ? 3.4f : FMath::FRandRange(4.6f, 6.4f);
        G.Gape = i == 2 ? 0.8f : FMath::FRandRange(1.15f, 1.5f);
        G.Depth = i == 2 ? 1.5f : 2.7f;
        if (UAHFleshPiece* Piece = UAHFleshPiece::Open(Body, G, FMath::Rand() % 1000))
        {
            Splits.Add(Piece);
            AHCut::SetGash(Body, i, &G);
        }
        if (i < 2)
        {
            // and out of it comes what was inside: the end nearer the elbow points at the hand, the other one back at it
            const double Skin = FVector::Dist(Mid, Spot.P);
            Splinter(Twist[i], Mid - From * 0.4, (From + Bone * (i == 0 ? -0.72 : 0.62)).GetSafeNormal(), static_cast<float>(Skin) * 1.24f + (i == 0 ? 2.4f : 1.5f), i == 0 ? 0.74f : 0.62f);
        }
    }
}

/** A long bone doesn't break square: a tube, and the wall of it runs up to a point on one side. */
void AAHLeftover::Splinter(int32 Bone, const FVector& From, const FVector& Way, float Long, float Radius)
{
    if (Bone == INDEX_NONE || !Opening)
    {
        return;
    }
    UProceduralMeshComponent* Shard = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
    Shard->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Shard->SetCanEverAffectNavigation(false);
    Shard->SetupAttachment(Body, Body->GetBoneName(Bone));
    Shard->SetRelativeTransform(FTransform(RestTurn[Bone], Rest[Bone]).Inverse());         // made where it was modelled
    Shard->RegisterComponent();
    constexpr int32 Sides = 18, Rings = 7;
    const FVector X = FVector::CrossProduct(Way, FMath::Abs(Way.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal(), Y = FVector::CrossProduct(Way, X);
    const float Turn = FMath::FRandRange(0.f, 2.f * UE_PI), Odd = FMath::FRandRange(0.f, 9.f);
    TArray<FVector> V, N;
    TArray<int32> I;
    TArray<FVector2D> UV0, UV1, UV2;
    TArray<FLinearColor> C;
    auto Add = [&](const FVector& Q, const FVector& Out, float Blood, float IsBone)
    {
        const FVector L = Q - From;
        V.Add(Q);
        N.Add(Out);
        UV0.Add(FVector2D(FVector::DotProduct(L, X), FVector::DotProduct(L, Y)));
        UV1.Add(FVector2D(FVector::DotProduct(L, Way), 0.));
        UV2.Add(FVector2D(FMath::FloorToFloat(Odd * 10.f), 0.));
        C.Add(FLinearColor(Blood, IsBone, 0.5f, 1.f));
    };
    auto Top = [&](float A)
    {
        // one long point, and the steps the grain leaves on the way down from it
        const float Lean = 0.5f + 0.5f * FMath::Cos(A - Turn);
        const float Step = FMath::PerlinNoise1D(A * 3.1f + Odd) * 0.13f + FMath::PerlinNoise1D(A * 7.7f + Odd * 2.f) * 0.07f;
        return Long * FMath::Clamp(0.52f + 0.48f * Lean * Lean * Lean + Step * (1.f - 0.7f * Lean), 0.3f, 1.f);
    };
    for (int32 r = 0; r < Rings; ++r)
    {
        for (int32 s = 0; s <= Sides; ++s)
        {
            const float A = 2.f * UE_PI * (s % Sides) / Sides, T = r < 5 ? r / 4.f : 1.f;
            const FVector D = X * FMath::Cos(A) + Y * FMath::Sin(A);
            // up the outside, over the edge of the wall, and down the inside to the marrow
            const float R = Radius * (r < 5 ? 1.f + 0.05f * FMath::PerlinNoise1D(A * 2.f + T * 3.f + Odd) - 0.10f * T : r == 5 ? 0.60f : 0.50f);
            const float H = r < 5 ? Top(A) * T : r == 5 ? Top(A) - 0.16f : FMath::Min(Top(A) - 0.5f, Long * 0.42f);
            Add(From + D * R + Way * H, r < 5 ? D : r == 5 ? (Way + D * 0.3f).GetSafeNormal() : (Way * 0.4f - D).GetSafeNormal(), FMath::Lerp(0.85f, 0.22f, T) + (r > 5 ? 0.35f : 0.f), r < 6 ? 1.f : 0.5f);
        }
    }
    const int32 Mid = V.Num();
    Add(From + Way * (Long * 0.40f), Way, 0.7f, 0.5f);
    auto Tri = [&](int32 a, int32 b, int32 c)
    {
        // the engine draws the side they go round clockwise on
        const FVector Face = FVector::CrossProduct(V[c] - V[a], V[b] - V[a]);
        if (FVector::DotProduct(Face, N[a] + N[b] + N[c]) >= 0.) I.Append({ a, b, c });
        else I.Append({ a, c, b });
    };
    for (int32 s = 0; s < Sides; ++s)
    {
        for (int32 r = 0; r + 1 < Rings; ++r)
        {
            const int32 a = r * (Sides + 1) + s, b = a + Sides + 1;
            Tri(a, a + 1, b + 1);
            Tri(a, b + 1, b);
        }
        Tri((Rings - 1) * (Sides + 1) + s, (Rings - 1) * (Sides + 1) + s + 1, Mid);
    }
    Shard->CreateMeshSection_LinearColor(0, V, I, N, UV0, UV1, UV2, TArray<FVector2D>(), C, TArray<FProcMeshTangent>(), false, false);
    Shard->SetMaterial(0, Opening->GetMaterial(0));
    Shards.Add(Shard);
}

// ------------------------------------------------------------------ body

float AAHLeftover::FloorAt(const FVector& P) const
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(LeftoverFloor), false, this);
    const FVector From(P.X, P.Y, P.Z + 30.f);
    return GetWorld()->LineTraceSingleByObjectType(Hit, From, From - FVector(0.f, 0.f, 420.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params) ? static_cast<float>(Hit.ImpactPoint.Z) : static_cast<float>(P.Z) - LeftoverHalf;
}

void AAHLeftover::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (Rest.Num() > 0 && DeltaTime > 0.f)
    {
        Animate(FMath::Min(DeltaTime, 0.05f));
    }
}

void AAHLeftover::Animate(float Dt)
{
    Clock += Dt;
    const float T = MoodTime();
    const FVector Me = GetActorLocation(), Foot = Me - FVector(0.f, 0.f, LeftoverHalf), Vel = GetVelocity();
    const float V = static_cast<float>(Vel.Size2D());
    const AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn);
    const UCameraComponent* Cam = You ? You->FindComponentByClass<UCameraComponent>() : nullptr;
    const FTransform View = Cam ? Cam->GetComponentTransform() : FTransform::Identity;
    const UCharacterMovementComponent* Move = GetCharacterMovement();
    const bool bAir = Mood == EAHLeftoverMood::Leaping || Mood == EAHLeftoverMood::Dropping || (Mood == EAHLeftoverMood::Stunned && Move && Move->IsFalling());
    FloorZ = Mood == EAHLeftoverMood::Overhead ? -1.e6f : FMath::FInterpTo(FloorZ, FloorAt(IsOnYou() || Mood == EAHLeftoverMood::Held ? Wrist : Me), Dt, 25.f);

    const FVector Ahead = GetActorForwardVector().GetSafeNormal2D();
    Facing = FMath::VInterpNormalRotationTo(Facing, Ahead, Dt, 480.f).GetSafeNormal2D();
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Facing);
    const float Out = bLeftArm ? -1.f : 1.f;

    // ---- what the hand wants
    FVector WristTo = Wrist, FingersTo = Facing, PalmTo = -FVector::UpVector, PoleTo = FVector::UpVector + Side * Out * 0.35f, EndTo = End;
    float EndPull = 0.f, WristRate = 18.f, TurnRate = 12.f, Keen = 0.f;
    float CurlTo[5] = { 0.35f, 0.35f, 0.42f, 0.5f, 0.55f };
    float CurlRate = 10.f;
    const float Whole = LengthFore + LengthUpper;
    const FVector Interest = You ? You->GetPawnViewLocation() : Me + Facing * 100.f;
    bool bFree = false;         // it falls where it falls

    auto Level = [&](float Tilt, const FVector& Reach)
    {
        const float C = FMath::Cos(FMath::DegreesToRadians(Tilt)), S = FMath::Sin(FMath::DegreesToRadians(Tilt));
        FingersTo = Reach * C - FVector::UpVector * S;
        PalmTo = -FVector::UpVector * C - Reach * S;
    };
    // on its fingertips: Contact is where they touch
    auto Stand = [&](const FVector& At, float Tilt)
    {
        Contact = At;
        Level(Tilt, Facing);
        WristTo = At - FingersTo * 14.5f + FVector(0.f, 0.f, 1.5f);
    };
    auto RunFingers = [&](float Speed, float Amount)
    {
        Gait += Dt * Speed;
        for (int32 f = 0; f < 5; ++f)
        {
            const float Ph = Gait * 2.f * UE_PI - f * 1.25f;
            CurlTo[f] = 0.08f + 0.03f * f + Amount * (0.5f + 0.5f * FMath::Sin(Ph));
        }
        CurlRate = 40.f;
        NextTap -= Dt * Speed;
        if (NextTap < 0.f)
        {
            NextTap = 0.27f;
            Tap(FMath::Clamp(0.10f + V / 900.f, 0.1f, 0.42f));
        }
    };

    if (!bPlaced)
    {
        bPlaced = true;
        Wrist = Foot + Facing * 4.f + FVector(0.f, 0.f, 4.f);
        End = Wrist - Facing.RotateAngleAxis(FMath::FRandRange(-35.f, 35.f), FVector::UpVector) * Whole * 0.86f;
        End.Z = Foot.Z + 5.f;
        if (Mood == EAHLeftoverMood::Overhead) End = Wrist - FVector(0.f, 0.f, Whole * 0.9f);
        Pole = (Side * Out + FVector::UpVector * 0.2f).GetSafeNormal();
        const float Over = FMath::FRand();
        PalmTo = Over < 0.5f ? FVector::UpVector : -FVector::UpVector;          // on its back, half of them
        HandTurn = LeftTurn(RestFingers, RestPalm, Facing, PalmTo);
        Contact = StepTo = Wrist + Facing * 12.f;
    }

    switch (Mood)
    {
    case EAHLeftoverMood::Still:
    {
        // it's an arm. It's lying there. (Was that a finger?)
        WristTo = Wrist;
        WristTo.Z = FloorZ + 3.6f;
        FingersTo = HandTurn.RotateVector(RestFingers);
        PalmTo = HandTurn.RotateVector(RestPalm);
        PoleTo = Pole;
        bFree = true;
        NextTwitch -= Dt;
        if (NextTwitch < 0.f)
        {
            NextTwitch = FMath::FRandRange(4.f, 13.f);
            Curl[FMath::RandRange(1, 4)] += FMath::FRandRange(0.12f, 0.3f);
        }
        CurlRate = 3.f;
        break;
    }
    case EAHLeftoverMood::Waking:
    {
        // the fingers first: they drum. Then the hand turns over and the elbow comes up
        const float K = LeftEase(0.25f, 0.9f, T / FMath::Max(MoodFor, 0.1f));
        Stand(FVector(Contact.X, Contact.Y, FloorZ), FMath::Lerp(8.f, 32.f, K));
        if (K <= 0.f)
        {
            FingersTo = HandTurn.RotateVector(RestFingers);
            PalmTo = HandTurn.RotateVector(RestPalm);
            WristTo = Wrist;
            Contact = Wrist + FVector(FingersTo.X, FingersTo.Y, 0.f).GetSafeNormal() * 12.f;
            StepTo = Contact;
        }
        TurnRate = 6.f;
        WristRate = 6.f;
        RunFingers(2.2f, 0.45f);
        PoleTo = FMath::Lerp(Pole, FVector::UpVector, 0.3);
        EndTo = WristTo - Facing * Whole * FMath::Lerp(0.85f, 0.62f, K) + FVector(0.f, 0.f, 0.f);
        EndTo.Z = FloorZ + 5.f;
        EndPull = 30.f * K;
        Keen = K * 0.8f;
        break;
    }
    case EAHLeftoverMood::Crawling:
    {
        const float Run = LeftEase(90.f, 200.f, V);
        if (Run > 0.4f)
        {
            // on its fingers, the elbow up behind like the hump of something that shouldn't have one
            FVector At = Foot + Facing * 14.f + Side * (1.6f * FMath::Sin(Gait * UE_PI));
            At.Z = FloorZ + 0.8f * FMath::Abs(FMath::Sin(Gait * 2.f * UE_PI));
            Stand(At, 38.f + 5.f * FMath::Sin(Gait * 2.f * UE_PI));
            RunFingers(V / 62.f, 0.7f);
            WristRate = 45.f;
            EndTo = WristTo - Facing * Whole * 0.60f + Side * (5.f * FMath::Sin(Gait * UE_PI));
            EndTo.Z = FloorZ + 7.f + 4.f * FMath::Abs(FMath::Sin(Gait * UE_PI));
            EndPull = 90.f;
            StepTo = StepFrom = Contact;
            StepPhase = 1.f;
        }
        else
        {
            // reach, dig in, pull
            const FVector Home = Foot + Facing * 16.f;
            if (StepPhase >= 1.f && FVector::DotProduct(Home - StepTo, Facing) > 13.)
            {
                StepFrom = StepTo;
                StepTo = Home + Facing * 15.f + Side * FMath::FRandRange(-4.f, 4.f);
                StepPhase = 0.f;
                StepSeconds = FMath::Clamp(18.f / FMath::Max(V, 20.f), 0.22f, 0.6f);
            }
            if (StepPhase < 1.f)
            {
                StepPhase = FMath::Min(1.f, StepPhase + Dt / StepSeconds);
                if (StepPhase >= 1.f) Tap(0.22f);
            }
            const float S = StepPhase * StepPhase * (3.f - 2.f * StepPhase), Lift = FMath::Sin(UE_PI * StepPhase);
            FVector At = FMath::Lerp(StepFrom, StepTo, static_cast<double>(S));
            At.Z = FloorZ + 7.f * Lift;
            Stand(At, FMath::Lerp(20.f, 46.f, StepPhase < 1.f ? 1.f - Lift : 0.7f));
            for (int32 f = 0; f < 5; ++f) CurlTo[f] = StepPhase < 1.f ? 0.12f + 0.05f * f : 0.62f + 0.06f * f;
            WristRate = 26.f;
            EndTo = WristTo - Facing * Whole * 0.74f;
            EndTo.Z = FloorZ + 4.5f;
            EndPull = 26.f;
        }
        Keen = 0.85f;
        NextDrip -= Dt * (0.3f + V / 200.f);
        if (NextDrip < 0.f)
        {
            NextDrip = FMath::FRandRange(0.5f, 1.2f);
            if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(End, FVector(0.f, 0.f, -20.f), 1, 0.3f);
        }
        break;
    }
    case EAHLeftoverMood::Coiled:
        Stand(FVector(Contact.X, Contact.Y, FloorZ), 16.f);
        for (int32 f = 0; f < 5; ++f) CurlTo[f] = 0.6f;
        EndTo = WristTo - Facing * Whole * 0.5f;
        EndTo.Z = FloorZ + 6.f;
        EndPull = 160.f;
        Keen = 1.f;
        break;

    case EAHLeftoverMood::Leaping:
    case EAHLeftoverMood::Dropping:
    {
        // hand first, wide open
        const FVector Way = (You ? Interest - FVector(0.f, 0.f, 14.f) - Me : Vel).GetSafeNormal(UE_SMALL_NUMBER, Facing);
        WristTo = Me + Way * 8.f;
        FingersTo = (Way + FVector::UpVector * 0.55f).GetSafeNormal();
        PalmTo = FVector::VectorPlaneProject(Way, FingersTo).GetSafeNormal(UE_SMALL_NUMBER, Way);
        for (int32 f = 0; f < 5; ++f) CurlTo[f] = f == 0 ? -0.2f : 0.06f;
        EndTo = Me - Vel.GetSafeNormal(UE_SMALL_NUMBER, Way) * Whole * 0.9f;
        EndPull = 40.f;
        WristRate = 40.f;
        TurnRate = 22.f;
        Keen = 1.f;
        break;
    }
    case EAHLeftoverMood::OnThroat:
    {
        // from where you are: an arm coming up out of your own collar
        const float Grip = 0.5f + 0.5f * FMath::Sin(Clock * 6.5f);
        WristTo = View.TransformPosition(FVector(19.f, 2.f * Out, -11.5f + 0.6f * Grip));
        FingersTo = View.TransformVectorNoScale(FVector(-0.72f, -0.5f * Out, 0.12f)).GetSafeNormal();
        PalmTo = View.TransformVectorNoScale(FVector(-0.55f, 0.6f * Out, -0.55f)).GetSafeNormal();
        PoleTo = View.TransformVectorNoScale(FVector(0.45f, 0.75f * Out, 0.12f + 0.2f * FMath::Sin(Clock * 2.9f)));
        for (int32 f = 0; f < 5; ++f) CurlTo[f] = 0.72f + 0.22f * Grip;
        EndTo = View.TransformPosition(FVector(46.f, (1.f + 8.f * FMath::Sin(Clock * 3.7f)) * Out, -27.f + 6.f * FMath::Sin(Clock * 5.1f)));
        EndPull = 85.f;
        WristRate = 60.f;
        TurnRate = 25.f;
        Keen = 1.f;
        break;
    }
    case EAHLeftoverMood::OnAnkle:
    {
        const FVector Leg = You ? You->GetFeetLocation() + You->GetActorForwardVector().GetSafeNormal2D() * 16.f + You->GetActorRightVector() * (9.f * Out) : Foot;
        const FVector From = (Leg - End).GetSafeNormal2D();
        WristTo = Leg - From * 7.f + FVector(0.f, 0.f, 9.f);
        FingersTo = (From * 0.6f + FVector::CrossProduct(FVector::UpVector, From) * (0.75f * Out)).GetSafeNormal();
        PalmTo = From;
        for (int32 f = 0; f < 5; ++f) CurlTo[f] = 1.05f;
        const float Yank = bTripped ? 1.f : 0.6f;
        EndTo = Leg - From * Whole * (0.8f + 0.06f * FMath::Sin(Clock * 11.f) * Yank);
        EndTo.Z = FloorZ + 6.f;
        EndPull = 70.f;
        WristRate = 40.f;
        Keen = 0.5f;
        break;
    }
    case EAHLeftoverMood::Climbing:
    {
        // up your front, a handful at a time
        const float K = FMath::Clamp(T / 0.95f, 0.f, 1.f), Hop = FMath::Floor(K * 3.f) / 3.f + LeftEase(0.35f, 1.f, FMath::Frac(K * 3.f)) / 3.f;
        const FVector Low = You ? You->GetFeetLocation() + You->GetActorForwardVector().GetSafeNormal2D() * 21.f + FVector(0.f, 0.f, 20.f) : Foot;
        WristTo = FMath::Lerp(Low, View.TransformPosition(FVector(13.f, 3.f * Out, -17.f)), static_cast<double>(Hop));
        FingersTo = FVector::UpVector;
        PalmTo = You ? -You->GetActorForwardVector() : -Facing;
        for (int32 f = 0; f < 5; ++f) CurlTo[f] = FMath::Frac(K * 3.f) > 0.4f ? 0.1f : 0.85f;
        EndTo = WristTo - FVector(0.f, 0.f, Whole * 0.7f) + (You ? You->GetActorForwardVector() * 12.f : FVector::ZeroVector);
        EndPull = 60.f;
        WristRate = 30.f;
        Keen = 1.f;
        break;
    }
    case EAHLeftoverMood::Overhead:
        WristTo = FVector(Me.X, Me.Y, CeilingZ - 3.5f);
        FingersTo = Facing;
        PalmTo = FVector::UpVector;
        PoleTo = Side * Out;
        for (int32 f = 0; f < 5; ++f) CurlTo[f] = 0.55f;
        EndTo = WristTo - FVector(0.f, 0.f, Whole * 0.97f) + Facing * (4.f * FMath::Sin(Clock * 0.7f));
        EndPull = 8.f;
        WristRate = 60.f;
        Keen = You ? FMath::Clamp(1.f - static_cast<float>(FVector::Dist2D(You->GetActorLocation(), Me)) / 420.f, 0.f, 1.f) : 0.f;
        SetActorLocation(FVector(Me.X, Me.Y, CeilingZ - LeftoverHalf - 2.f), false, nullptr, ETeleportType::TeleportPhysics);
        break;

    case EAHLeftoverMood::Held:
    {
        // you have it by the forearm, and it's reaching for your face
        const FVector Writhe(FMath::PerlinNoise1D(Clock * 2.7f), FMath::PerlinNoise1D(Clock * 3.1f + 40.f), FMath::PerlinNoise1D(Clock * 2.3f + 80.f));
        const FVector ToHead = ((View.GetLocation() - GripAt).GetSafeNormal() * 0.55f + FVector::UpVector * 0.8f + Writhe * 0.55f * (1.f - SqueezeNow)).GetSafeNormal();
        WristTo = GripAt + ToHead * (LengthFore * 0.42f);
        FingersTo = (ToHead + (View.GetLocation() - GripAt).GetSafeNormal() * 0.5f + Writhe * 0.5f).GetSafeNormal();
        PalmTo = FVector::VectorPlaneProject((View.GetLocation() - GripAt).GetSafeNormal(), FingersTo).GetSafeNormal(UE_SMALL_NUMBER, -GripView);
        const FVector ElbowAt = GripAt - ToHead * (LengthFore * 0.58f);
        EndTo = ElbowAt + (-FVector::UpVector + GripView * 0.45f + Writhe * 1.3f).GetSafeNormal() * FMath::Max(LengthUpper, 1.f);
        EndPull = 45.f;
        for (int32 f = 0; f < 5; ++f)
        {
            const float Claw = 0.45f + 0.45f * FMath::Sin(Clock * 8.f + f * 1.1f);
            CurlTo[f] = FMath::Lerp(Claw, f % 2 ? 1.2f : -0.25f, LeftEase(0.55f, 1.f, SqueezeNow));       // the last of it: every finger straight or shut
        }
        WristRate = 50.f;
        TurnRate = 18.f;
        CurlRate = 22.f;
        Keen = 1.f;
        break;
    }
    case EAHLeftoverMood::Knot:
    {
        const AAHLeftover* Head = Leader.Get();
        const FVector Middle = Head ? Head->GetActorLocation() : Me;
        const FVector HeadVel = Head ? Head->GetVelocity() : FVector::ZeroVector;
        const int32 Num = Head ? FMath::Max(Head->Tied.Num(), 3) : 3;
        const FVector Fwd = Head ? Head->Facing : Facing;
        const FVector Arm = Fwd.RotateAngleAxis(360.f * Slot / Num + 180.f / Num, FVector::UpVector);
        const float High = LeftEase(0.f, 1.f, Rise) * FMath::Min(34.f, Whole * 0.62f);
        const float Speed = static_cast<float>(HeadVel.Size2D());
        const FVector Home = FVector(Middle.X, Middle.Y, FloorZ) + Arm * (Whole * 0.66f) + HeadVel * 0.02f;
        // walks like a spider: every other one at a time
        const float Stride = FMath::Clamp(Speed * 0.075f, 6.f, 26.f);
        const float Beat = FMath::Frac((Head ? Head->Clock : Clock) * FMath::Clamp(Speed / 95.f, 0.f, 3.6f) + (Slot & 1 ? 0.5f : 0.f));
        if (StepPhase >= 1.f && ((Beat < 0.5f && FVector::Dist2D(Contact, Home) > Stride) || FVector::Dist2D(Contact, Home) > Stride + 24.f))
        {
            StepFrom = Contact;
            StepTo = Home + HeadVel.GetSafeNormal2D() * Stride * 0.9f + HeadVel * 0.13f;
            StepPhase = 0.f;
            StepSeconds = 0.14f;
        }
        if (StepPhase < 1.f)
        {
            StepPhase = FMath::Min(1.f, StepPhase + Dt / StepSeconds);
            if (StepPhase >= 1.f) Tap(0.5f);
        }
        const float S = StepPhase * StepPhase * (3.f - 2.f * StepPhase);
        FVector At = StepPhase < 1.f ? FMath::Lerp(StepFrom, StepTo, static_cast<double>(S)) : Contact;
        At.Z = FloorZ + 11.f * FMath::Sin(UE_PI * StepPhase) * (StepPhase < 1.f ? 1.f : 0.f);
        Contact = At;
        FingersTo = (Arm * 0.8f - FVector::UpVector * 0.6f).GetSafeNormal();
        PalmTo = (-FVector::UpVector * 0.8f - Arm * 0.6f).GetSafeNormal();
        WristTo = At - FingersTo * 14.5f + FVector(0.f, 0.f, 1.5f);
        for (int32 f = 0; f < 5; ++f) CurlTo[f] = StepPhase < 1.f ? 0.15f : 0.4f;
        PoleTo = FVector::UpVector + Arm * 0.5f;
        EndTo = Middle + Arm * 4.f;
        EndTo.Z = FloorZ + 6.f + High + 1.6f * FMath::Sin(Clock * 9.f + Slot);
        EndPull = 260.f;
        WristRate = 60.f;
        TurnRate = 22.f;
        Keen = 0.9f;
        break;
    }
    case EAHLeftoverMood::Stunned:
    {
        bFree = true;
        WristTo = bAir ? Me : FVector(Wrist.X, Wrist.Y, FloorZ + 3.6f);
        if (!bAir && FVector::Dist2D(Wrist, Me) > 26.) WristTo = Me + (Wrist - Me).GetSafeNormal2D() * 20.f;
        WristTo.Z = bAir ? Me.Z : FloorZ + 3.6f;
        FingersTo = bAir ? HandTurn.RotateVector(RestFingers) + FMath::VRand() * 0.2f : FVector::VectorPlaneProject(HandTurn.RotateVector(RestFingers), FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, Facing);
        PalmTo = HandTurn.RotateVector(RestPalm);
        PoleTo = Pole;
        // it isn't dead
        NextTwitch -= Dt;
        if (NextTwitch < 0.f)
        {
            NextTwitch = FMath::FRandRange(0.15f, 0.9f);
            Curl[FMath::RandRange(0, 4)] += FMath::FRandRange(-0.3f, 0.5f);
            if (!bAir) EndVel += FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), 30.f);
        }
        Contact = StepTo = Wrist + Facing * 12.f;
        break;
    }
    case EAHLeftoverMood::Crushed:
    {
        Broken = FMath::Min(1.f, Broken + Dt * 14.f);
        bFree = true;
        WristTo = Wrist;
        WristTo.Z = FMath::Max(Wrist.Z - (90.f + 900.f * T) * Dt * (Wrist.Z > FloorZ + 3.f ? 1.f : 0.f), FloorZ + 2.8f);
        WristRate = 200.f;
        FingersTo = HandTurn.RotateVector(RestFingers);
        if (T > 0.25f) FingersTo = FVector::VectorPlaneProject(FingersTo, FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, Facing);
        PalmTo = HandTurn.RotateVector(RestPalm);
        PoleTo = Pole;
        // every finger somewhere else, and one last shake
        const float Shake = FMath::Max(0.f, 1.f - T * 0.7f);
        for (int32 f = 0; f < 5; ++f) CurlTo[f] = (f % 2 ? 0.85f : -0.12f) + 0.35f * FMath::Sin(Clock * 47.f + f * 2.f) * Shake;
        CurlRate = 30.f;
        break;
    }
    }

    // ---- the hand gets there
    const float WK = 1.f - FMath::Exp(-WristRate * Dt);
    const FVector WristWas = Wrist;
    Wrist = FMath::Lerp(Wrist, WristTo, static_cast<double>(WK));
    if (!IsOnYou() && Mood != EAHLeftoverMood::Held && Wrist.Z < FloorZ + 2.8f) Wrist.Z = FloorZ + 2.8f;
    if (!FingersTo.IsNearlyZero())
    {
        const FQuat To = LeftTurn(RestFingers, RestPalm, FingersTo.GetSafeNormal(), FVector::VectorPlaneProject(PalmTo, FingersTo.GetSafeNormal()).GetSafeNormal(UE_SMALL_NUMBER, FVector::CrossProduct(FingersTo, Side).GetSafeNormal()));
        HandTurn = FQuat::Slerp(HandTurn, To, 1.f - FMath::Exp(-TurnRate * Dt)).GetNormalized();
    }
    for (int32 f = 0; f < 5; ++f) Curl[f] = FMath::FInterpTo(Curl[f], CurlTo[f], Dt, CurlRate);

    // ---- the end of it: it weighs something, and it's on a string
    {
        const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / 0.011f), 1, 5);
        const float H = Dt / Steps;
        const float Shortest = bHasElbow ? FMath::Max(FMath::Abs(LengthFore - LengthUpper) + 4.f, Whole * 0.46f) : LengthFore, Longest = bHasElbow ? Whole * 0.985f : LengthFore;
        End += (Wrist - WristWas) * (Mood == EAHLeftoverMood::Knot || IsOnYou() ? 0.85 : 0.35);
        for (int32 i = 0; i < Steps; ++i)
        {
            const float K = EndPull * 6.f;
            EndVel += ((EndTo - End) * K - EndVel * (2.f * 0.55f * FMath::Sqrt(FMath::Max(K, 0.f)))) * H;
            if (EndPull < 60.f || bFree) EndVel.Z -= 980.f * H * (bFree ? 1.f : 0.6f);
            EndVel *= FMath::Exp(-1.2f * H);
            End += EndVel.GetClampedToMaxSize(1400.) * H;
            const FVector D = End - Wrist;
            const double Far = FMath::Max(D.Size(), 0.1);
            const double Keep = FMath::Clamp(Far, static_cast<double>(Shortest), static_cast<double>(Longest));
            if (Far != Keep)
            {
                const FVector N = D / Far;
                End = Wrist + N * Keep;
                EndVel -= N * FVector::DotProduct(EndVel, N);
            }
            const float Low = FloorZ + 4.6f;
            if (End.Z < Low)
            {
                End.Z = Low;
                EndVel.Z = FMath::Max(0., -EndVel.Z * 0.18);
                const float Rub = FMath::Exp(-7.f * H);
                EndVel.X *= Rub;
                EndVel.Y *= Rub;
            }
        }
    }

    // ---- the elbow, from the two of them
    const FVector Line = End - Wrist;
    const float D = FMath::Clamp(static_cast<float>(Line.Size()), 1.f, LengthFore + FMath::Max(LengthUpper, 0.01f));
    const FVector Along = Line.GetSafeNormal(UE_SMALL_NUMBER, -Facing);
    if (bFree && !bAir)
    {
        PoleTo = FVector::VectorPlaneProject(Pole, FVector::UpVector).GetSafeNormal(0.02, Side * Out) + FVector::UpVector * 0.06f;        // it falls over to one side
    }
    Pole = FMath::VInterpTo(Pole, PoleTo.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector), Dt, bFree ? 5.f : 14.f);
    const FVector Bend = FVector::VectorPlaneProject(Pole, Along).GetSafeNormal(UE_SMALL_NUMBER, FVector::VectorPlaneProject(FVector::UpVector, Along).GetSafeNormal(UE_SMALL_NUMBER, Side));
    if (bHasElbow)
    {
        const float Cos = FMath::Clamp((LengthFore * LengthFore + D * D - LengthUpper * LengthUpper) / (2.f * LengthFore * D), -1.f, 1.f);
        Elbow = Wrist + Along * (LengthFore * Cos) + Bend * (LengthFore * FMath::Sqrt(1.f - Cos * Cos));
        if (Elbow.Z < FloorZ + 4.2f) Elbow.Z = FloorZ + 4.2f;
    }
    else
    {
        Elbow = Wrist + Along * FVector::Dist(Rest[BoneB], Rest[BoneC]);
    }

    // ---- bones
    const int32 Num = Rest.Num();
    TArray<FQuat> Q;
    TArray<FVector> P;
    TArray<bool> Done;
    Q.Init(FQuat::Identity, Num);
    P.Init(FVector::ZeroVector, Num);
    Done.Init(false, Num);
    auto Put = [&](int32 i, const FQuat& Rot, const FVector& At) { Q[i] = Rot; P[i] = At; Done[i] = true; };
    // the elbow bends one way: the front of the arm is the inside of it. (Modelled facing +Y, so that's the front.)
    const FVector UpDir = (Elbow - End).GetSafeNormal(UE_SMALL_NUMBER, -Bend), ForeDir = (Wrist - Elbow).GetSafeNormal(UE_SMALL_NUMBER, -Along);
    const FVector RestUp = (Rest[BoneB] - Rest[BoneA]).GetSafeNormal(), RestFore = (Rest[BoneC] - Rest[BoneB]).GetSafeNormal();
    const FQuat QA = LeftTurn(RestUp, -FVector::RightVector, UpDir, Bend);
    const FQuat Straight = LeftTurn(RestFore, -FVector::RightVector, ForeDir, Bend);
    // the forearm twists half of the way with the hand
    const FQuat Off = HandTurn * Straight.Inverse();
    FQuat Swing, Roll;
    Off.ToSwingTwist(ForeDir, Swing, Roll);
    const FQuat QB = FQuat::Slerp(FQuat::Identity, Roll, 0.42f) * Straight;
    Put(BoneB, QB, Elbow);
    Put(BoneA, QA, Elbow - UpDir * FVector::Dist(Rest[BoneA], Rest[BoneB]));
    Put(BoneC, HandTurn, Wrist);
    for (int32 k = 0; k < 2; ++k)
    {
        if (Twist[k] == INDEX_NONE) continue;
        FQuat QT = FQuat::Slerp(FQuat::Identity, Roll, k == 0 ? 0.85f : 0.62f) * Straight;
        FVector At = Elbow + QB.RotateVector(Rest[Twist[k]] - Rest[BoneB]);
        if (Broken > 0.f)
        {
            // both bones gone in the middle: it bends where nothing bends
            QT = FQuat(Bend, FMath::DegreesToRadians(BreakTurn * Broken * (k == 0 ? 1.f : -0.7f))) * QT;
            At -= FVector(0.f, 0.f, 1.3f * Broken);
        }
        else if (Mood == EAHLeftoverMood::Held)
        {
            QT = FQuat(Bend, FMath::DegreesToRadians(12.f * LeftEase(0.4f, 1.f, SqueezeNow) * (k == 0 ? 1.f : -1.f))) * QT;
        }
        Put(Twist[k], QT, At);
    }
    for (int32 f = 0; f < 5; ++f)
    {
        FQuat Sum = FQuat::Identity;
        FVector At = Wrist + HandTurn.RotateVector(Rest[Finger[f][0]] - Rest[BoneC]);
        for (int32 j = 0; j < 3; ++j)
        {
            const FVector Dir = (j < 2 ? Rest[Finger[f][j + 1]] - Rest[Finger[f][j]] : Rest[Finger[f][2]] - Rest[Finger[f][1]]).GetSafeNormal();
            FVector In = RestPalm;
            if (f == 0) In = (RestPalm * 0.6 + (Rest[Finger[1][0]] - Rest[Finger[0][0]]).GetSafeNormal() * 0.8).GetSafeNormal();
            const FVector Axis = FVector::CrossProduct(Dir, In).GetSafeNormal();
            const float Bent = Curl[f] * (f == 0 ? 0.5f : 1.f) * (j == 0 ? 0.85f : j == 1 ? 1.15f : 0.75f);
            Sum = Sum * FQuat(Axis, FMath::Clamp(Bent, -0.45f, 1.55f));
            const FQuat QF = HandTurn * Sum;
            Put(Finger[f][j], QF, At);
            if (j < 2) At += QF.RotateVector(Rest[Finger[f][j + 1]] - Rest[Finger[f][j]]);
        }
    }

    Body->SetWorldLocationAndRotation(FVector(Wrist.X, Wrist.Y, Wrist.Z), FQuat::Identity);
    const FVector Origin = Body->GetComponentLocation();
    if (Body->BoneSpaceTransforms.Num() != Num)
    {
        return;
    }
    TArray<FTransform> Is;
    Is.SetNum(Num);
    // (whatever is above the arm just stays where the arm has it: nothing of that is drawn)
    // with nothing left in it to keep it round, it's as flat as what came down on it
    auto Squash = [&](int32 i, float By)
    {
        auto Along2 = [&](const FVector& Axis) { return FMath::Abs(static_cast<float>(FVector::DotProduct(Is[i].TransformVectorNoScale(Axis), FVector::UpVector))); };
        auto Side2 = [&](const FVector& Axis) { return FMath::Abs(static_cast<float>(FVector::DotProduct(Is[i].TransformVectorNoScale(Axis), ForeDir))); };
        FVector S;
        for (int32 k = 0; k < 3; ++k)
        {
            const FVector Axis(k == 0, k == 1, k == 2);
            S[k] = FMath::Lerp(FMath::Lerp(1.f + 0.30f * By, 1.f - 0.48f * By, FMath::Square(Along2(Axis))), 1.f, FMath::Square(Side2(Axis)));
        }
        Is[i].SetScale3D(S);
    };
    const FQuat Above = QA;
    const FVector AboveAt = P[BoneA];
    for (int32 i = 0; i < Num; ++i)
    {
        const int32 Parent = Up[i];
        if (!Done[i])
        {
            if (Parent != INDEX_NONE && (Done[Parent] || Parent == BoneA))
            {
                Q[i] = Q[Parent];
                P[i] = P[Parent] + Q[Parent].RotateVector(Rest[i] - Rest[Parent]);
                Done[i] = true;
            }
            else
            {
                Q[i] = Above;
                P[i] = AboveAt + Above.RotateVector(Rest[i] - Rest[BoneA]);
            }
        }
        Is[i] = FTransform(Q[i] * RestTurn[i], P[i] - Origin);
        if (Broken > 0.f)
        {
            for (int32 k = i, n = 0; k != INDEX_NONE && n < 4; k = Up[k], ++n)
            {
                if (k == BoneC || k == BoneA) break;
                if (k == Twist[0] || k == Twist[1] || (k == BoneB && i != BoneB)) { Squash(i, Broken * (k == Twist[0] ? 1.f : k == Twist[1] ? 0.85f : 0.4f)); break; }
            }
        }
        Body->BoneSpaceTransforms[i] = Parent == INDEX_NONE ? Is[i] : Is[i].GetRelativeTransform(Is[Parent]);
    }
    Body->MarkRefreshTransformDirty();
    Body->RefreshBoneTransforms();

    auto Fit = [](UCapsuleComponent* C, const FVector& A, const FVector& B)
    {
        C->SetCapsuleHalfHeight(FMath::Max(static_cast<float>(FVector::Dist(A, B)) * 0.5f + C->GetUnscaledCapsuleRadius() * 0.6f, C->GetUnscaledCapsuleRadius()), false);
        C->SetWorldLocationAndRotation((A + B) * 0.5, FRotationMatrix::MakeFromZ((B - A).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)).ToQuat());
    };
    if (Mood != EAHLeftoverMood::Crushed)
    {
        Fit(HitFore, Wrist + HandTurn.RotateVector(RestFingers) * 6.f, bHasElbow ? Elbow : End);
        if (bHasElbow) Fit(HitUpper, Elbow, End);
    }
    if (Feelers && (WasRecentlyRendered(0.3f) || Feelers->WasRecentlyRendered(0.3f) || T < 0.2f))
    {
        const FVector EndOut = Opening ? Opening->GetOut() : -UpDir;
        Feelers->Move(Dt, (Opening ? Opening->GetMiddle() : End) - EndOut * 0.8f, EndOut, 2.7f, Interest, Mood == EAHLeftoverMood::Crushed || Mood == EAHLeftoverMood::Still ? 0.f : Keen, FloorZ);
    }
}
