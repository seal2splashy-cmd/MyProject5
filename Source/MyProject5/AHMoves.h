#pragma once

#include "CoreMinimal.h"

/**
 * Who moves how, and who hits how. All the numbers are in AHMoves.cpp, one line each.
 *
 * A blow is four things (Docs/ATTACKS.md): a warning, long enough to do something about; the hit, which only counts if the part that's
 * coming touches you; and afterwards a moment when it's off balance and it's your turn.
 */

/** What it hits you with. */
namespace EAHPart
{
    enum : uint8 { HandL = 1, HandR = 2, Hands = 3, Head = 4, FootL = 8, FootR = 16 };
}

/** What being hit by it does, besides hurt. */
enum class EAHDoes : uint8
{
    Hit,
    Wind,       // in the gut: there goes your breath
    Trip,       // your legs go
    Hold,       // it's got you: Grip seconds, and somebody else can have a go
    Bite,       // it hangs on
    Hook,       // it brings you with it
};

struct FAHSwing
{
    const TCHAR* Name = nullptr;
    /** What it plays: a move (Content/Moves) or, with a * in front, one of the old zombie clips. */
    const TCHAR* Move = nullptr;
    /** Seconds of that: where to come in, when it lets go, when it gets there, when it's got its balance back. */
    float From = 0.f, Go = 0.5f, There = 0.7f, Done = 1.4f;
    /** Real seconds each of those takes. */
    float Tell = 0.6f, Fast = 0.17f, Open = 0.8f;
    uint8 With = EAHPart::Hands;
    /** From how far away (cm, middle to middle), how far in front of itself that reaches, and how far it'll throw itself to get there. */
    float Near = 0.f, Far = 220.f, Reach = 76.f, Lunge = 80.f;
    /** Against AttackDamage; the shove (cm/s); how thick the part is; how much further than the wrist it goes. */
    float Hurts = 1.f, Push = 260.f, Size = 11.f, Longer = 0.f;
    /** Where it's going: 0 your head, 1 your chest, 2 your gut, 3 your knees. */
    int32 Aims = 1;
    EAHDoes Does = EAHDoes::Hit;
    float Grip = 0.f;
    /** It leaves the ground (cm/s, up). */
    float Leaps = 0.f;
    /** A guard's no good against it. */
    bool bThrough = false;
    /** Always the other way round: that arm's the one. */
    bool bOther = false;
};

struct FAHManners
{
    const TCHAR* Who = nullptr;
    /** Nothing's happening: standing, and getting about, slow to fast. A = in front: hold still in the first of it. */
    const TCHAR* Idle = nullptr;
    const TCHAR* Gaits[3] = { nullptr, nullptr, nullptr };
    /** It knows about you. */
    const TCHAR* Ready = nullptr;
    const TCHAR* Hunts[3] = { nullptr, nullptr, nullptr };
    const TCHAR* Swings[5] = { nullptr, nullptr, nullptr, nullptr, nullptr };
    /** How much its head follows you, and how hard it breathes (degrees). */
    float Watch = 0.85f, Breath = 1.6f;
    /** Some of them go the other way round (limp on the other leg). */
    bool bEitherWay = true;
};

namespace AHMoves
{
    /** By name. "Husk" is one of several, by Seed. Null: never heard of it. */
    const FAHManners* Manners(FName Who, int32 Seed);
    const FAHSwing* Swing(FName Name);
}
