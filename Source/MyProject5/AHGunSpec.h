// AHGunSpec.h
// One gun, written down. Everything that makes a gun that gun is in here; AGun does the rest (AGun::Become).
//
// The kick isn't a number somebody liked: it's worked out from what leaves the barrel and what's holding it back.
//   Momentum   bullet (or shot) mass x speed, plus the gas that follows it out (N s)
//   MassKg     loaded
//   BoreAbove  how far the barrel's line is above whatever it turns about: the wrists, or the shoulder if there's a stock (m)
//   Inertia    how hard it is to turn about that (kg m2)
// AGun::KickBack turns those into a push and a turn, in the order they happen: the bullet going, the slide hitting the back
// of its travel, the slide coming home (which pulls the nose down). A pump or a revolver has only the first: all of it at once.

#pragma once

#include "CoreMinimal.h"

enum class EAHGun : uint8 { Pistol, Revolver, Pump, SMG, Sawn, Carbine, Count };
enum class EAHAction : uint8
{
    Slide,      // it reloads itself: slide or bolt
    Pump,       // you do it
    Cylinder,   // six holes going round
    Break,      // two barrels on a hinge
};

struct FAHGunKick
{
    float Momentum = 4.3f;
    float MassKg = 1.0f;
    float BoreAbove = 0.085f;
    float Inertia = 0.030f;
    /** 0 = held out in the hands, 1 = a stock in the shoulder. */
    float Shoulder = 0.f;
    /** One cycle of the slide or bolt (s). 0 = nothing goes back and forward. */
    float Cycle = 0.062f;
    /** How much of the turn is left when a man's got hold of it. */
    float Held = 0.475f;
    /** How the hands catch it (Hz, damping). */
    float Hz = 4.2f, Damping = 0.45f;
    /** The view goes up this much a shot (deg), and how much of that he brings back by himself. */
    float Climb = 1.15f, Recover = 0.55f;
    /** It wanders sideways this much (deg, either way), and this much always to the right. */
    float Side = 0.45f, Right = 0.15f;
};

struct FAHGunSpec
{
    const TCHAR* Name = TEXT("");
    EAHAction Action = EAHAction::Slide;
    FAHGunKick Kick;
};

namespace AHGuns
{
    MYPROJECT5_API const FAHGunSpec& Get(EAHGun Which);
}
