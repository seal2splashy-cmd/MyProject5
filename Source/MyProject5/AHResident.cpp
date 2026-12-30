// AHResident.cpp

#include "AHResident.h"
#include "AHMetaHumanBodyComponent.h"

AAHResident::AAHResident()
{
    HearingScale = 1.1f;
    ScreamTime = 0.f;           // they don't want to wake anybody
}

void AAHResident::PostInitializeComponents()
{
    static const TCHAR* const Names[] = { TEXT("SKM_AH_Q_Resident_Third_Hand"), TEXT("SKM_AH_Q_Resident_Two_Sleepers"), TEXT("SKM_AH_Q_Resident_Crooked_Arm") };
    const TCHAR* Name = Names[static_cast<int32>(Who)];
    if (HumanBody)
    {
        HumanBody->OtherBody = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(FString::Printf(TEXT("/Game/AnomalyHunter/Characters/Quarters/%s.%s"), Name, Name)));
    }
    static const TCHAR* const Moves[] = { TEXT("ThirdHand"), TEXT("TwoSleepers"), TEXT("CrookedArm") };
    MovesLike = FName(Moves[static_cast<int32>(Who)]);
    switch (Who)
    {
    case EAHResidentKind::TwoSleepers:
        MaxHealth = 190.f;
        MoveSpeed = 215.f;
        HearingScale = 1.7f;
        AttackDamage *= 1.25f;
        break;
    case EAHResidentKind::CrookedArm:
        MoveSpeed = 300.f;
        AttackRange += 75.f;
        break;
    default:
        MoveSpeed = 360.f;
        break;
    }
    Super::PostInitializeComponents();
}
