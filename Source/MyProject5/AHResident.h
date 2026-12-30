// AHResident.h
// The people who live in the quarters. An ordinary AEnemy in somebody else's body: asleep on their feet while it's light (AAHRoutine does that),
// up and about when it isn't. They walk with the husks' clips, on the husks' skeleton.
//   Third Hand     a man with a spare hand growing out of his forearm. Nothing special about him, and there are more of him
//   Two Sleepers   two women who lay too close. Slow, hard to put down, and between them they hear everything
//   Crooked Arm    one arm three times as long, with an elbow too many: he hits you from where he can't
// Bodies: Tools/quarters_people/ and quarters_people_ue59.py (not in the repo; without them they're husks).

#pragma once

#include "CoreMinimal.h"
#include "AEnemy.h"
#include "AHResident.generated.h"

UENUM(BlueprintType)
enum class EAHResidentKind : uint8
{
    ThirdHand,
    TwoSleepers,
    CrookedArm
};

UCLASS()
class MYPROJECT5_API AAHResident : public AEnemy
{
    GENERATED_BODY()

public:
    AAHResident();
    virtual void PostInitializeComponents() override;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Resident")
    EAHResidentKind Who = EAHResidentKind::ThirdHand;
};
