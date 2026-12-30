// AHOwnAttacks.cpp
// What each of them does that nobody else does (Docs/ATTACKS.md). The blows themselves are in AHMoves.cpp and AEnemyBlows.cpp; the ones with
// bones of their own (the Teke, the Choir, Zero, the Announcer...) do theirs in their own files.

#include "AHFarmers.h"
#include "AHFxComponent.h"
#include "AHKept.h"
#include "AHLast.h"
#include "AHLimbs.h"
#include "AHMetaHumanBodyComponent.h"
#include "AHMoves.h"
#include "AHTenants.h"
#include "AHWounds.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"

namespace AHOwnLocal
{
    void OwnPlay(const AActor* From, const TCHAR* Sound, int32 Count, float Volume = 1.f, float Pitch = 1.f, float Range = 2600.f, float Up = 60.f)
    {
        AHRealism::PlayAt(From, AHRealism::RandomVariant(Sound, Count), From->GetActorLocation() + FVector(0.f, 0.f, Up), Volume, Pitch * FMath::FRandRange(0.95f, 1.05f), Range);
    }
    bool OwnIs(const FAHSwing& Swing, const TCHAR* Name) { return Swing.Name && FCString::Strcmp(Swing.Name, Name) == 0; }
}
using namespace AHOwnLocal;

// ------------------------------------------------------------------ the Starved: down on its hands, a sniff or two, and then all of it at once

void AAHStarved::OnTell(const FAHSwing& Swing)
{
    if (!OwnIs(Swing, TEXT("Leap")))
    {
        Super::OnTell(Swing);
        return;
    }
    OwnPlay(this, TEXT("SW_F_Sniff"), 2, 1.f, 1.15f, 3000.f, 30.f);
    OwnPlay(this, TEXT("SW_L_HandStep"), 3, 0.8f, 1.2f, 1800.f, -70.f);
}

void AAHStarved::OnStrike(const FAHSwing& Swing)
{
    Super::OnStrike(Swing);
    if (OwnIs(Swing, TEXT("Leap"))) AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Gaunt_Screech"), 1), GetActorLocation() + FVector(0.f, 0.f, 40.f), 1.f, FMath::FRandRange(1.2f, 1.35f), 4000.f);
}

void AAHStarved::OnHold(AMyFPSPawn* Player, float DeltaTime)
{
    // it's your arm it's got, and it isn't letting go for as long as there's something on it
    Bitten -= DeltaTime;
    if (Bitten > 0.f) return;
    Bitten = FMath::FRandRange(0.28f, 0.4f);
    UGameplayStatics::ApplyDamage(Player, 4.5f + 1.2f * Meals, GetController(), this, UDamageType::StaticClass());
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Player->GetPawnViewLocation() - FVector(0.f, 0.f, 45.f), 0.8f, 2000.f);
    Player->AddViewKick(3.f);
    Player->AddArmKick(FVector(20.f, -45.f, -60.f), FVector(30.f, 0.f, -50.f));
    CurrentHealth = FMath::Min(MaxHealth, CurrentHealth + 3.f);
    Bleeding = 1.f;
}

void AAHStarved::OnMiss(const FAHSwing& Swing)
{
    if (!OwnIs(Swing, TEXT("Leap"))) return;
    // nothing there. Flat on its face
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, GetActorLocation() - FVector(0.f, 0.f, 60.f), 0.9f, 2200.f);
    KnockDown(1.5f, GetActorForwardVector() * 190.f);
}

// ------------------------------------------------------------------ the Redcap: your legs first, and then it can reach

const FAHSwing* AAHRedcap::PickSwing(float Dist)
{
    const AMyFPSPawn* Prey = Cast<AMyFPSPawn>(PlayerPawn);
    const bool bDown = Prey && (Prey->IsTripped() || Prey->IsCrouched());
    if (bDown) RestUntil = FMath::Min(RestUntil, Clock() + 0.1f);
    const FAHSwing* Want = AHMoves::Swing(bDown || FMath::FRand() < 0.2f ? TEXT("Cleaver") : TEXT("Boots"));
    return Want ? Want : Super::PickSwing(Dist);
}

void AAHRedcap::OnTell(const FAHSwing& Swing)
{
    Super::OnTell(Swing);
    // iron, on concrete
    OwnPlay(this, TEXT("SW_L_Clang"), 3, 0.7f, OwnIs(Swing, TEXT("Boots")) ? 1.5f : 1.9f, 2200.f, -50.f);
}

void AAHRedcap::GiveCleaver()
{
    if (!HumanBody || !HumanBody->IsApplied()) return;
    static const TCHAR* const Path = TEXT("/Game/AnomalyHunter/Farm/Meshes/SM_AH_F_Cleaver");
    UStaticMesh* Blade = FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, *(FString(Path) + TEXT(".SM_AH_F_Cleaver"))) : nullptr;
    // as the Warden's baton: where his fist is, standing the way he was made
    static const FTransform InFist(FRotationMatrix::MakeFromXZ(FVector(-0.8951, 0.4421, -0.0575), FVector(0.3332, 0.8769, 0.3463)).ToQuat(), FVector(-41.51, 10.94, 71.1));
    if (Blade) Cleaver = HumanBody->PutInHand(Blade, false, 24.f, &InFist);
    if (Cleaver) AsHeld = Cleaver->GetRelativeRotation().Quaternion();
}

void AAHRedcap::LeadEdge(float Dt)
{
    if (!Cleaver || Dt < UE_KINDA_SMALL_NUMBER) return;
    const FTransform Now = Cleaver->GetComponentTransform();
    const FVector Tip = Now.TransformPosition(FVector(17.f, 0.f, 0.f)), Handle = Now.GetUnitAxis(EAxis::X), Edge = -Now.GetUnitAxis(EAxis::Y);
    const FVector Going = FVector::VectorPlaneProject((Tip - WasTip) / Dt - GetVelocity(), Handle);
    WasTip = Tip;
    // winding up, it's going the wrong way: the edge is for coming back down with. Afterwards it stays as it landed until he's got himself together
    const EAHBlow Stage = GetBlow();
    float Want = Stage == EAHBlow::None ? 0.f : Rolled;
    if ((Stage == EAHBlow::Tell || Stage == EAHBlow::Strike) && Going.SizeSquared() > FMath::Square(160.))
    {
        const FVector Lead = Stage == EAHBlow::Tell ? -Going : Going;
        Want = FMath::Clamp(Rolled + static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(FVector::CrossProduct(Edge, Lead) | Handle, Edge | Lead))), -150.f, 150.f);
    }
    Rolled = FMath::FInterpTo(Rolled, Want, Dt, Stage == EAHBlow::Strike ? 30.f : Stage == EAHBlow::Tell ? 9.f : 3.f);
    Cleaver->SetRelativeRotation(AsHeld * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Rolled)));
}

// ------------------------------------------------------------------ Rawhead: the hook goes round, and so does whatever's on it. Or he does

void AAHRawhead::OnTell(const FAHSwing& Swing)
{
    if (OwnIs(Swing, TEXT("Hook")))
    {
        OwnPlay(this, TEXT("SW_Amb_Chain"), 0, 0.9f, 1.1f, 3000.f, 90.f);
        OwnPlay(this, TEXT("SW_A_Rawhead"), 3, 1.f, 0.8f, 3400.f);
        return;
    }
    Super::OnTell(Swing);
}

void AAHRawhead::OnLand(const FAHSwing& Swing, AMyFPSPawn* Player, const FVector& At)
{
    Super::OnLand(Swing, Player, At);
    if (!OwnIs(Swing, TEXT("Hook"))) return;
    // in you come, and there's something waiting when you get there
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, At, 1.f, 2600.f);
    Player->Trip(0.45f);
    Hitting.Open = 0.5f;
    bReeled = true;
}

void AAHRawhead::OnMiss(const FAHSwing& Swing)
{
    if (!OwnIs(Swing, TEXT("Hook"))) return;
    Spinning = Hitting.bMirror ? 185.f : -185.f;
    Hitting.Open = FMath::Max(Hitting.Open, 1.5f);
    if (AMyFPSPawn* Player = You(); Player && !bToldBack)
    {
        bToldBack = true;
        Player->Suggest(TEXT("It takes him with it. Go for his back"), 4.f);
    }
}

void AAHRawhead::OnOpen(float DeltaTime)
{
    if (FMath::Abs(Spinning) < 1.f) return;
    const float Step = FMath::Clamp(Spinning * 6.f, -430.f, 430.f) * DeltaTime;
    Spinning -= Step;
    AddActorWorldRotation(FRotator(0.f, Step, 0.f));
}

const FAHSwing* AAHRawhead::PickSwing(float Dist)
{
    if (bReeled && Dist >= 0.f)
    {
        bReeled = false;
        RestUntil = FMath::Min(RestUntil, Clock() + 0.05f);
        if (const FAHSwing* Next = AHMoves::Swing(TEXT("Overhead"))) return Next;
    }
    return Super::PickSwing(Dist);
}

// ------------------------------------------------------------------ the Wardens: one to hold you, and one to hit you

AAHWarden* AAHWarden::Mate() const
{
    AAHWarden* Best = nullptr;
    double Near = FMath::Square(900.);
    if (!PlayerPawn) return nullptr;
    for (TActorIterator<AAHWarden> It(GetWorld()); It; ++It)
    {
        if (*It == this || It->IsDead() || !It->IsOnToYou() || It->GetBodyState() != EAHBodyState::Animated) continue;
        const double D = FVector::DistSquared(It->GetActorLocation(), PlayerPawn->GetActorLocation());
        if (D < Near)
        {
            Near = D;
            Best = *It;
        }
    }
    return Best;
}

const FAHSwing* AAHWarden::PickSwing(float Dist)
{
    const AAHWarden* Other = Mate();
    const AMyFPSPawn* Player = Cast<AMyFPSPawn>(PlayerPawn);
    if (!Other || !Player || Dist < 0.f)
    {
        // by himself he hasn't anybody to hold you for
        const FAHSwing* One = Super::PickSwing(Dist);
        for (int32 i = 0; i < 4 && One && OwnIs(*One, TEXT("Hold")); ++i) One = Super::PickSwing(Dist);
        return One;
    }
    if (Player->GetGrabber() == Other)
    {
        RestUntil = FMath::Min(RestUntil, static_cast<float>(GetWorld()->GetTimeSeconds()));
        LastAttackTime = FMath::Min(LastAttackTime, static_cast<float>(GetWorld()->GetTimeSeconds()) - AttackCooldown);
        return AHMoves::Swing(TEXT("Baton"));
    }
    const double Mine = FVector::DistSquared(GetActorLocation(), Player->GetActorLocation()), Theirs = FVector::DistSquared(Other->GetActorLocation(), Player->GetActorLocation());
    if (Mine < Theirs && !Other->IsInBlow() && FMath::FRand() < 0.6f && !Player->IsGrabbed()) return AHMoves::Swing(TEXT("Hold"));
    return Super::PickSwing(Dist);
}

bool AAHWarden::GetPlace(FVector& OutWhere) const
{
    // whoever's further off goes round the back
    const AAHWarden* Other = Mate();
    if (!Other || !PlayerPawn) return false;
    const FVector You = PlayerPawn->GetActorLocation();
    if (FVector::DistSquared(GetActorLocation(), You) < FVector::DistSquared(Other->GetActorLocation(), You)) return false;
    OutWhere = You + (You - Other->GetActorLocation()).GetSafeNormal2D() * 230.;
    return true;
}

void AAHWarden::OnTell(const FAHSwing& Swing)
{
    Super::OnTell(Swing);
    OwnPlay(this, TEXT("SW_L_WardenBreath"), 3, 1.f, 1.15f, 2400.f, 70.f);
    if (OwnIs(Swing, TEXT("Baton"))) OwnPlay(this, TEXT("SW_L_Snap"), 0, 0.8f, 1.3f, 2600.f, 60.f);
    if (OwnIs(Swing, TEXT("Hold"))) OwnPlay(this, TEXT("SW_L_Radio"), 3, 0.7f, 1.f, 2000.f, 70.f);
}

void AAHWarden::GiveBaton()
{
    if (!HumanBody || !HumanBody->IsApplied()) return;
    static const TCHAR* const Path = TEXT("/Game/AnomalyHunter/Lockdown/Meshes/SM_AH_L_Baton");
    UStaticMesh* Stick = FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, *(FString(Path) + TEXT(".SM_AH_L_Baton"))) : nullptr;
    // his right hand's shut round it in the model: this is where that is, standing the way he was made
    static const FTransform InFist(FRotationMatrix::MakeFromXZ(FVector(0.4901, 0.8697, -0.0587), FVector(0.5502, -0.2261, -0.8038)).ToQuat(), FVector(-67.86, 26.51, 111.51));
    if (Stick) Baton = HumanBody->PutInHand(Stick, false, 24.f, &InFist);
}

// ------------------------------------------------------------------ the Lookers: they never look at you. They don't need to

bool AAHLooker::GetGaze(FVector& OutAt) const
{
    if (IsDead()) return false;
    if (IsOnToYou())
    {
        // over your head, all of them, at the same nothing
        OutAt = GetActorLocation() + GetActorForwardVector() * 130.f + FVector(0.f, 0.f, 215.f);
        return true;
    }
    for (TActorIterator<AAHGaze> It(GetWorld()); It; ++It)
    {
        OutAt = It->Spot();
        return true;
    }
    return false;
}

void AAHLooker::OnTell(const FAHSwing& Swing)
{
    Super::OnTell(Swing);
    OwnPlay(this, TEXT("SW_L_Sigh"), 3, 1.f, Kind == 1 ? 1.35f : 1.1f, 2000.f, 70.f);
}

// ------------------------------------------------------------------ the Visitors: a hand, held out. Don't

void AAHVisitor::OnTell(const FAHSwing& Swing)
{
    Super::OnTell(Swing);
    if (!OwnIs(Swing, TEXT("Shake"))) return;
    AMyFPSPawn* Player = You();
    AHRealism::PlayAt(this, AHRealism::RandomVariant(bWoman ? TEXT("SW_L_Vis_ShakeW") : TEXT("SW_L_Vis_ShakeM"), 2), GetActorLocation() + FVector(0.f, 0.f, 66.f), 1.f, 1.f, 2200.f);
    if (Player && !bOffered)
    {
        bOffered = true;
        Player->Hear(bWoman ? TEXT("\"How do you do,\" she says") : TEXT("\"Put it there,\" he says"), 3.f);
        Player->Suggest(TEXT("Don't"), 2.5f);
    }
}

void AAHVisitor::OnHold(AMyFPSPawn* Player, float DeltaTime)
{
    // it's a very firm handshake
    Squeezed -= DeltaTime;
    if (Squeezed > 0.f) return;
    Squeezed = 0.42f;
    UGameplayStatics::ApplyDamage(Player, 5.f, GetController(), this, UDamageType::StaticClass());
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Bone_Snap"), 0), Player->GetPawnViewLocation() - FVector(0.f, 0.f, 45.f), 0.45f, FMath::FRandRange(1.25f, 1.6f), 900.f);
    Player->AddArmKick(FVector(65.f, 0.f, FMath::FRandRange(-60.f, 40.f)), FVector(FMath::FRandRange(-60.f, 60.f), 0.f, 0.f));
    Player->AddViewKick(1.8f);
}

// ------------------------------------------------------------------ the Lodger: your throat, and back to his with you

void AAHLodger::OnTell(const FAHSwing& Swing)
{
    if (!OwnIs(Swing, TEXT("Throat")))
    {
        Super::OnTell(Swing);
        return;
    }
    // he's all joints, and every one of them's a floorboard
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Amb_Creak"), 2), GetActorLocation() + FVector(0.f, 0.f, 60.f), 1.f, FMath::FRandRange(1.2f, 1.4f), 2400.f);
    OwnPlay(this, TEXT("SW_Bone_Snap"), 0, 0.5f, 1.2f, 1500.f);
}

void AAHLodger::OnHold(AMyFPSPawn* Player, float DeltaTime)
{
    Choked -= DeltaTime;
    if (const AAHWardrobe* It = Home.Get())
    {
        const FVector Way = (It->Outside() - Player->GetActorLocation()).GetSafeNormal2D();
        if (FVector::Dist2D(It->Outside(), Player->GetActorLocation()) > 60.) Player->AddActorWorldOffset(Way * 95.f * AEnemy::WorldPace * DeltaTime, true);
    }
    if (Choked > 0.f) return;
    Choked = 0.4f;
    UGameplayStatics::ApplyDamage(Player, 4.f, GetController(), this, UDamageType::StaticClass());
    Player->SpendStamina(9.f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Flesh_Squeeze"), 3), Player->GetPawnViewLocation(), 0.7f, FMath::FRandRange(1.f, 1.2f), 900.f);
}

// ------------------------------------------------------------------ the Caller breathes in through that thing on the front of it

void AAHCaller::OnTell(const FAHSwing& Swing)
{
    Super::OnTell(Swing);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_A_CallerIn"), 1), Horn(), 0.8f, FMath::FRandRange(1.35f, 1.5f), 2400.f);
}

// ------------------------------------------------------------------ the Bloom comes down like a tree would

void AAHBloom::OnTell(const FAHSwing& Swing)
{
    Super::OnTell(Swing);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_F_Rustle"), 3), GetActorLocation() + FVector(0.f, 0.f, 80.f), 1.f, 0.6f, 2600.f);
}
