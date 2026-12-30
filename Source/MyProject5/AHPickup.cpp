// AHPickup.cpp

#include "AHPickup.h"
#include "AGun.h"
#include "AHGunSpec.h"
#include "AEnemy.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "AHMemory.h"
#include "MeleeWeaponTypes.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    struct FAHTool { const TCHAR* Mesh; const TCHAR* Take; const TCHAR* Again; };
    const FAHTool HandTools[] = {
        { TEXT("/Game/AnomalyHunter/Weapons/Melee/SM_AH_Pipe"), TEXT("Take the pipe"), TEXT("A length of pipe (you've got one)") },
        { TEXT("/Game/AnomalyHunter/Weapons/Melee/SM_AH_Crowbar"), TEXT("Take the crowbar"), TEXT("A crowbar (you've got one)") },
        { TEXT("/Game/AnomalyHunter/Weapons/Melee/SM_AH_Machete"), TEXT("Take the machete"), TEXT("A machete (you've got one)") },
        { TEXT("/Game/AnomalyHunter/Weapons/Melee/SM_AH_FireAxe"), TEXT("Take the axe"), TEXT("A fire axe (you've got one)") },
        { TEXT("/Game/AnomalyHunter/Weapons/Glock21/SM_AH_G21_Frame"), TEXT("Take the gun"), TEXT("Another one. Mag pouch full") } };

    const FAHTool& ToolOf(EAHPickupType Type) { return HandTools[FMath::Clamp(static_cast<int32>(Type) - static_cast<int32>(EAHPickupType::Pipe), 0, 4)]; }

    TSubclassOf<AMeleeWeapon> KindOf(EAHPickupType Type)
    {
        switch (Type)
        {
        case EAHPickupType::Pipe:    return AMeleePipe::StaticClass();
        case EAHPickupType::Crowbar: return AMeleeCrowbar::StaticClass();
        case EAHPickupType::Machete: return AMeleeMachete::StaticClass();
        case EAHPickupType::FireAxe: return AMeleeFireAxe::StaticClass();
        default:                     return nullptr;
        }
    }

    UStaticMesh* PickupMesh(const FString& Package)
    {
        return FPackageName::DoesPackageExist(Package) ? LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + FPackageName::GetShortName(Package))) : nullptr;
    }
}

AAHPickup::AAHPickup()
{
    PrimaryActorTick.bCanEverTick = false;

    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    CubeMesh = CubeFinder.Succeeded() ? CubeFinder.Object : nullptr;
    CylinderMesh = CylinderFinder.Succeeded() ? CylinderFinder.Object : nullptr;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    SphereMesh = SphereFinder.Succeeded() ? SphereFinder.Object : nullptr;

    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = Root;
    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
    Body->SetupAttachment(Root);
    Detail = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Detail"));
    Detail->SetupAttachment(Root);
    Third = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Third"));
    Third->SetupAttachment(Root);

    for (UStaticMeshComponent* Part : { Body, Detail, Third })
    {
        // Doesn't get in your way, but the interaction trace (Visibility) finds it
        Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Part->SetCollisionResponseToAllChannels(ECR_Ignore);
        Part->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        Part->SetCanEverAffectNavigation(false);
        Part->SetGenerateOverlapEvents(false);
    }

    Beam = CreateDefaultSubobject<USpotLightComponent>(TEXT("Beam"));
    Beam->SetupAttachment(Root);
    Beam->SetRelativeLocation(FVector(9.f, 0.f, 2.f));
    Beam->SetIntensityUnits(ELightUnits::Lumens);
    Beam->SetIntensity(70.f);           // the battery is going
    Beam->SetUseTemperature(true);
    Beam->SetTemperature(3900.f);
    Beam->SetInnerConeAngle(7.f);
    Beam->SetOuterConeAngle(24.f);
    Beam->SetAttenuationRadius(1100.f);
    Beam->SetSourceRadius(1.5f);
    Beam->SetVisibility(false);

    InteractRange = 190.f;
}

AAHPickup* AAHPickup::Drop(UWorld* World, EAHPickupType What, const FVector& Where)
{
    const FTransform At(FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), Where);
    AAHPickup* One = World ? World->SpawnActorDeferred<AAHPickup>(StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn) : nullptr;
    if (One)
    {
        One->Type = What;
        UGameplayStatics::FinishSpawningActor(One, At);
    }
    return One;
}

void AAHPickup::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    BuildLook();
}

namespace
{
    const TCHAR* const GunNames[] = { TEXT("Pistol"), TEXT("Revolver"), TEXT("Pump"), TEXT("SMG"), TEXT("Sawn"), TEXT("Carbine") };
    const TCHAR* const GunSaid[] = { TEXT("pistol"), TEXT("revolver"), TEXT("shotgun"), TEXT("submachine gun"), TEXT("sawn-off"), TEXT("carbine") };
    const TCHAR* const AmmoSaid[] = { TEXT("9mm magazine"), TEXT("revolver rounds"), TEXT("shells"), TEXT("submachine gun magazine"), TEXT("shells"), TEXT("carbine magazine") };
}

void AAHPickup::BeginPlay()
{
    Super::BeginPlay();
    if (Type == EAHPickupType::Gun && GunKind > 0) LayDownGun();        // (the bits are only hung on it once the game's running)
}

void AAHPickup::LayDownGun()
{
    // On its side, its middle where this is; and everything that isn't the body hung off the body where it goes on the gun
    const int32 K = FMath::Clamp(GunKind, 1, 5);
    UStaticMesh* Whole = PickupMesh(FString::Printf(TEXT("/Game/AnomalyHunter/Weapons/Guns/SM_AH_%s_Body"), GunNames[K]));
    Detail->SetStaticMesh(nullptr);
    Third->SetStaticMesh(nullptr);
    if (!Whole)
    {
        Body->SetStaticMesh(CylinderMesh);
        Body->SetRelativeTransform(FTransform(FRotator(90.f, 0.f, 0.f), FVector(0.f, 0.f, 2.f), FVector(0.04f, 0.04f, K == 1 ? 0.28f : 0.8f)));
        return;
    }
    FTransform Way(FRotator(0.f, 0.f, 90.f));
    const FBox All = Whole->GetBoundingBox().TransformBy(Way);
    Way.SetTranslation(-FVector(All.GetCenter().X, All.GetCenter().Y, All.Min.Z));
    Body->SetStaticMesh(Whole);
    Body->EmptyOverrideMaterials();
    Body->SetRelativeTransform(Way);
    if (!GetWorld() || !GetWorld()->IsGameWorld() || bHung) return;
    bHung = true;
    for (const TCHAR* Name : { TEXT("Pump"), TEXT("Bolt"), TEXT("Saddle"), TEXT("Rear"), TEXT("Cylinder"), TEXT("Crane"), TEXT("Hammer"), TEXT("HammerL"), TEXT("HammerR"), TEXT("Barrels"), TEXT("Charge"), TEXT("Mag"), TEXT("Trigger") })
    {
        UStaticMesh* Bit = PickupMesh(FString::Printf(TEXT("/Game/AnomalyHunter/Weapons/Guns/SM_AH_%s_%s"), GunNames[K], Name));
        if (!Bit) continue;
        FVector At = FVector::ZeroVector;
        AHGuns::Pivot(static_cast<EAHGun>(K), Name, At);
        UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
        C->SetStaticMesh(Bit);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetupAttachment(Body);
        C->SetRelativeLocation(At);
        C->RegisterComponent();
    }
    UStaticMesh* Side = static_cast<EAHGun>(K) == EAHGun::Pump ? PickupMesh(TEXT("/Game/AnomalyHunter/Weapons/Guns/SM_AH_Shell_Shell")) : nullptr;
    for (int32 i = 0; Side && i < AHGuns::SideShells; ++i)
    {
        UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
        C->SetStaticMesh(Side);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetupAttachment(Body);
        C->SetRelativeTransform(AHGuns::SideShell(i));
        C->RegisterComponent();
    }
}

void AAHPickup::LayDown()
{
    if (Type == EAHPickupType::Gun && GunKind > 0)
    {
        LayDownGun();
        return;
    }
    // They're modelled the way they're held: the grip at the origin, along +X, the edge upwards. Down here it's on its side, with its middle where this is
    UStaticMesh* Parts[3] = { PickupMesh(ToolOf(Type).Mesh), nullptr, nullptr };
    if (Type == EAHPickupType::Gun)
    {
        Parts[1] = PickupMesh(TEXT("/Game/AnomalyHunter/Weapons/Glock21/SM_AH_G21_Slide"));
        Parts[2] = PickupMesh(TEXT("/Game/AnomalyHunter/Weapons/Glock21/SM_AH_G21_Mag"));
    }
    FTransform Way(FRotator(0.f, 0.f, 90.f));
    FBox All(ForceInit);
    for (UStaticMesh* Mesh : Parts) if (Mesh) All += Mesh->GetBoundingBox().TransformBy(Way);
    if (!All.IsValid)
    {
        // no models: a bar
        Body->SetStaticMesh(CylinderMesh);
        Body->SetRelativeTransform(FTransform(FRotator(90.f, 0.f, 0.f), FVector(0.f, 0.f, 1.8f), FVector(0.034f, 0.034f, Type == EAHPickupType::Gun ? 0.19f : 0.72f)));
        Detail->SetStaticMesh(nullptr);
        Third->SetStaticMesh(nullptr);
        return;
    }
    Way.SetTranslation(-FVector(All.GetCenter().X, All.GetCenter().Y, All.Min.Z));
    UStaticMeshComponent* const Where[3] = { Body, Detail, Third };
    for (int32 i = 0; i < 3; ++i)
    {
        Where[i]->SetStaticMesh(Parts[i]);
        Where[i]->EmptyOverrideMaterials();
        Where[i]->SetRelativeTransform(Way);
    }
}

void AAHPickup::BuildLook()
{
    Third->SetStaticMesh(nullptr);
    if (IsWeapon())
    {
        Beam->SetVisibility(false);
        LayDown();
        return;
    }
    // The real thing (Tools/build_pickups_blender.py), if it's been imported
    static const TCHAR* const Real[] = { TEXT("Magazine"), TEXT("Bandage"), TEXT("Battery"), TEXT("Torch"), TEXT("BloodBag"), TEXT("Tin"), TEXT("Organ"), TEXT("Fuse") };
    const FString Package = FString(TEXT("/Game/AnomalyHunter/Hospital/Meshes/SM_AH_PU_")) + Real[FMath::Clamp(static_cast<int32>(Type), 0, 7)];
    if (FPackageName::DoesPackageExist(Package))
    {
        if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + FPackageName::GetShortName(Package))))
        {
            Body->SetStaticMesh(Mesh);
            Body->EmptyOverrideMaterials();
            Body->SetRelativeTransform(FTransform::Identity);
            Detail->SetStaticMesh(nullptr);
            Beam->SetVisibility(Type == EAHPickupType::Torch);
            return;
        }
    }

    // Engine basic shapes: 100 cm cube / cylinder (cylinder axis = Z), origin at the centre.
    // The actor's origin is the bottom: place it on a floor or a table top.
    auto Shape = [](UStaticMeshComponent* Part, UStaticMesh* Mesh, const FVector& SizeCm, const FVector& Centre,
        const FRotator& Rot, const FLinearColor& Colour)
    {
        if (Mesh)
        {
            Part->SetStaticMesh(Mesh);
        }
        Part->SetRelativeScale3D(SizeCm / 100.f);
        Part->SetRelativeLocation(Centre);
        Part->SetRelativeRotation(Rot);
        if (UMaterialInstanceDynamic* MID = Part->CreateAndSetMaterialInstanceDynamic(0))
        {
            MID->SetVectorParameterValue(TEXT("Color"), Colour);   // BasicShapeMaterial's parameter
        }
    };

    Beam->SetVisibility(Type == EAHPickupType::Torch);
    switch (Type)
    {
    case EAHPickupType::Torch:
        // An old aluminium torch on its side, 17 cm, the head wider than the barrel
        Shape(Body, CylinderMesh, FVector(3.2f, 3.2f, 12.f), FVector(-2.f, 0.f, 2.2f), FRotator(90.f, 0.f, 0.f),
            FLinearColor(0.10f, 0.10f, 0.11f));
        Shape(Detail, CylinderMesh, FVector(4.6f, 4.6f, 5.f), FVector(6.f, 0.f, 2.3f), FRotator(90.f, 0.f, 0.f),
            FLinearColor(0.16f, 0.16f, 0.17f));
        break;

    case EAHPickupType::Fuse:
        // A cartridge fuse on its side: china, with brass ends
        Shape(Body, CylinderMesh, FVector(2.6f, 2.6f, 9.f), FVector(0.f, 0.f, 1.4f), FRotator(90.f, 0.f, 0.f), FLinearColor(0.6f, 0.57f, 0.48f));
        Shape(Detail, CylinderMesh, FVector(2.8f, 2.8f, 2.f), FVector(4.f, 0.f, 1.4f), FRotator(90.f, 0.f, 0.f), FLinearColor(0.7f, 0.48f, 0.18f));
        break;

    case EAHPickupType::Magazine:
        // A loaded pistol magazine lying flat (13 x 3.5 x 2.4 cm), brass of the top round showing
        Shape(Body, CubeMesh, FVector(13.f, 3.5f, 2.4f), FVector(0.f, 0.f, 1.2f), FRotator::ZeroRotator,
            FLinearColor(0.035f, 0.037f, 0.04f));
        Shape(Detail, CylinderMesh, FVector(0.9f, 0.9f, 2.6f), FVector(5.2f, 0.f, 1.2f), FRotator(90.f, 0.f, 0.f),
            FLinearColor(0.8f, 0.55f, 0.2f));
        break;

    case EAHPickupType::Bandage:
        // A rolled bandage on its side (7.5 cm across, 10 cm wide) with a red band
        Shape(Body, CylinderMesh, FVector(7.5f, 7.5f, 10.f), FVector(0.f, 0.f, 3.75f), FRotator(0.f, 0.f, 90.f),
            FLinearColor(0.85f, 0.83f, 0.78f));
        Shape(Detail, CylinderMesh, FVector(7.7f, 7.7f, 3.f), FVector(0.f, 0.f, 3.75f), FRotator(0.f, 0.f, 90.f),
            FLinearColor(0.7f, 0.1f, 0.08f));
        break;

    case EAHPickupType::Battery:
        // A boxy torch battery pack: yellow with a black end cap
        Shape(Body, CubeMesh, FVector(10.f, 5.5f, 3.2f), FVector(0.f, 0.f, 1.6f), FRotator::ZeroRotator,
            FLinearColor(0.9f, 0.65f, 0.05f));
        Shape(Detail, CubeMesh, FVector(3.f, 5.6f, 3.3f), FVector(3.6f, 0.f, 1.6f), FRotator::ZeroRotator,
            FLinearColor(0.03f, 0.03f, 0.03f));
        break;

    case EAHPickupType::BloodBag:
        // 450 ml lying on its back: it slumps, so it's thin at the edges and fat in the middle; the label's gone yellow
        Shape(Body, SphereMesh, FVector(19.f, 12.5f, 4.4f), FVector(0.f, 0.f, 1.9f), FRotator::ZeroRotator, FLinearColor(0.085f, 0.004f, 0.006f));
        Shape(Detail, CubeMesh, FVector(8.f, 7.f, 0.2f), FVector(0.5f, 0.f, 4.08f), FRotator::ZeroRotator, FLinearColor(0.55f, 0.50f, 0.36f));
        break;

    case EAHPickupType::Tin:
        // A 400 g tin, the paper half off it
        Shape(Body, CylinderMesh, FVector(7.3f, 7.3f, 10.8f), FVector(0.f, 0.f, 5.4f), FRotator::ZeroRotator, FLinearColor(0.42f, 0.41f, 0.39f));
        Shape(Detail, CylinderMesh, FVector(7.42f, 7.42f, 7.6f), FVector(0.f, 0.f, 5.2f), FRotator::ZeroRotator, FLinearColor(0.22f, 0.10f, 0.045f));
        break;

    case EAHPickupType::Organ:
        // A kidney dish, and what's meant to be in one
        Shape(Body, CylinderMesh, FVector(22.f, 12.f, 1.6f), FVector(0.f, 0.f, 0.8f), FRotator::ZeroRotator, FLinearColor(0.34f, 0.35f, 0.36f));
        Shape(Detail, SphereMesh, FVector(11.5f, 6.4f, 5.f), FVector(0.f, 0.3f, 3.6f), FRotator(0.f, 14.f, 4.f), FLinearColor(0.16f, 0.022f, 0.016f));
        if (const FString Raw(TEXT("/Game/AnomalyHunter/Characters/Materials/M_AH_RawFlesh")); FPackageName::DoesPackageExist(Raw))
        {
            Detail->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, *(Raw + TEXT(".M_AH_RawFlesh"))));
        }
        break;
    }
}

float AAHPickup::GetFood() const
{
    return FoodAmount >= 0.f ? FoodAmount : Type == EAHPickupType::BloodBag ? 26.f : Type == EAHPickupType::Tin ? 34.f : 46.f;
}

FString AAHPickup::GetPrompt(const AMyFPSPawn* User) const
{
    switch (Type)
    {
    case EAHPickupType::Magazine:
        if (GunKind > 0) return User && !User->GunOf(GunKind) ? FString::Printf(TEXT("%s (nothing to put it in)"), *FString(AmmoSaid[FMath::Clamp(GunKind, 0, 5)]).Left(1).ToUpper().Append(FString(AmmoSaid[FMath::Clamp(GunKind, 0, 5)]).Mid(1)))
            : User && !User->CanTakeAmmo(GunKind) ? FString(TEXT("Can't carry any more")) : FString::Printf(TEXT("Take the %s (%d)"), AmmoSaid[FMath::Clamp(GunKind, 0, 5)], Rounds);
        if (User && !User->CanTakeMagazine()) return TEXT("Mag pouch full");
        return FString::Printf(TEXT("Take 9mm magazine (%d)"), Rounds);
    case EAHPickupType::Bandage:
        if (User && !User->CanUseBandage()) return TEXT("Bandage (not hurt)");
        return TEXT("Use bandage");
    case EAHPickupType::Battery:
        if (User && !User->CanTakeBattery()) return TEXT("Torch battery (torch is full)");
        return TEXT("Swap torch battery");
    case EAHPickupType::Torch:
        return TEXT("Take the torch");
    case EAHPickupType::Fuse:
        return TEXT("Take the fuse");
    case EAHPickupType::BloodBag:
        return User && User->GetHunger01() > 0.97f ? TEXT("Blood (you're full)") : TEXT("Drink it");
    case EAHPickupType::Tin:
        return User && User->GetHunger01() > 0.97f ? TEXT("Tinned meat (you're full)") : TEXT("Eat");
    case EAHPickupType::Organ:
        return User && User->GetHunger01() > 0.97f ? TEXT("Somebody's kidney (you're full)") : TEXT("Eat it");
    case EAHPickupType::Gun:
        if (GunKind > 0) return User && User->HasGunOf(GunKind) ? FString(User->CanTakeAmmo(GunKind) ? TEXT("Another one. Take what's in it") : TEXT("You've got one")) : FString::Printf(TEXT("Take the %s"), GunSaid[FMath::Clamp(GunKind, 0, 5)]);
        if (User && User->HasGunOf(0)) return User->CanTakeMagazine() ? TEXT("Another one. Take the magazine") : ToolOf(Type).Again;
        return ToolOf(Type).Take;
    default:
        break;
    }
    return User && User->HasWeapon(KindOf(Type)) ? ToolOf(Type).Again : ToolOf(Type).Take;
}

void AAHPickup::Interact(AMyFPSPawn* User)
{
    if (!User)
    {
        return;
    }

    bool bUsed = false;
    const TCHAR* Sound = TEXT("SW_Pickup_Gear");
    switch (Type)
    {
    case EAHPickupType::Magazine: bUsed = User->TakeAmmo(GunKind, Rounds); Sound = TEXT("SW_Pickup_Mag"); break;
    case EAHPickupType::Bandage:  bUsed = User->UseBandage(HealAmount); Sound = TEXT("SW_Pickup_Bandage"); break;
    case EAHPickupType::Battery:  bUsed = User->TakeBattery(BatteryAmount); break;
    case EAHPickupType::Torch:    User->GiveTorch(); bUsed = true; break;
    case EAHPickupType::Fuse:     User->TakeFuse(); bUsed = true; break;
    case EAHPickupType::Gun:      bUsed = User->TakeGun(Rounds, GunKind); Sound = TEXT("SW_Pickup_Mag"); break;
    case EAHPickupType::Pipe:
    case EAHPickupType::Crowbar:
    case EAHPickupType::Machete:
    case EAHPickupType::FireAxe:  bUsed = User->TakeWeapon(KindOf(Type)); break;
    default: bUsed = User->GetHunger01() <= 0.97f; break;
    }
    if (bUsed && IsFood())
    {
        // nobody's watching
        const FVector Mouth = User->GetPawnViewLocation() + User->GetActorForwardVector() * 14.f - FVector(0.f, 0.f, 9.f);
        User->Eat(GetFood());
        User->AddBodyDip(-26.f);
        User->AddViewKick(1.4f);
        User->AddArmKick(FVector(-20.f, 14.f, 46.f), FVector(16.f, 0.f, 0.f));
        if (Type != EAHPickupType::Tin)
        {
            if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(Mouth, FVector(0.f, 0.f, -60.f), Type == EAHPickupType::BloodBag ? 9 : 5, 0.5f);
        }
        AHRealism::PlayAt(this, AHRealism::RandomVariant(Type == EAHPickupType::Organ ? TEXT("SW_Flesh_Tear") : TEXT("SW_Flesh_Squeeze"), 3), Mouth, 0.55f, 1.3f, 700.f);
        // (a tin has to be got into)
        AEnemy::ReportNoise(this, GetActorLocation(), Type == EAHPickupType::Tin ? 420.f : 200.f, User);
        Destroy();
        return;
    }
    if (!bUsed)
    {
        return;
    }

    AHRealism::PlayAt(this, AHRealism::RandomVariant(Sound, 1), GetActorLocation(), 0.8f, FMath::FRandRange(0.95f, 1.05f), 1200.f);
    AEnemy::ReportNoise(this, GetActorLocation(), 200.f, User);   // rummaging is quiet but not silent
    if (IsWeapon() || Type == EAHPickupType::Fuse || Type == EAHPickupType::Torch) UAHMemory::Mark(User);
    Destroy();
}
