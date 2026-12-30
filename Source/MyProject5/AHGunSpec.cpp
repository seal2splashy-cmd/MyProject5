// AHGunSpec.cpp

#include "AHGunSpec.h"

namespace AHGuns
{
    FTransform SideShell(int32 i)
    {
        // thumb up, fingers forward, palm to the gun: the shell lies in the hand along X the way it does at the gate
        const FQuat Lie(FMatrix(FVector(0., 0., 1.), FVector(1., 0., 0.), FVector(0., 1., 0.), FVector::ZeroVector));
        return FTransform(Lie, FVector(-0.9 + 2.32 * i, -2.98, 0.19 + 0.22 * FMath::Sin(i * 2.4)));
    }

    const TCHAR* SideName(int32 i)
    {
        static const TCHAR* Names[SideShells] = { TEXT("Side0"), TEXT("Side1"), TEXT("Side2"), TEXT("Side3"), TEXT("Side4"), TEXT("Side5") };
        return Names[FMath::Clamp(i, 0, SideShells - 1)];
    }

    static TArray<FAHGunSpec> Write()
    {
        TArray<FAHGunSpec> G;
        G.SetNum(static_cast<int32>(EAHGun::Count));
        auto Gun = [&G](EAHGun Which) -> FAHGunSpec& { return G[static_cast<int32>(Which)]; };
        {
            // .45 ACP: 14.9 g at 255 m/s, 0.4 g of powder behind it
            FAHGunSpec& S = Gun(EAHGun::Pistol);
            S.Name = TEXT("Pistol");
        }
        {
            // .357 magnum: 10.2 g at 390 m/s, 1.0 g of powder. All of it at once, straight up over the thumb.
            FAHGunSpec& S = Gun(EAHGun::Revolver);
            S.Name = TEXT("Revolver"); S.Mesh = TEXT("Revolver"); S.Action = EAHAction::Cylinder; S.Rounds = TEXT("rounds");
            S.Kick = { 5.2f, 1.15f, 0.105f, 0.034f, 0.f, 0.f, 0.34f, 3.3f, 0.42f, 2.1f, 0.5f, 0.5f, 0.2f };
            S.Holds = 6; S.bLoose = true; S.MostSpare = 30; S.Rate = 2.6f; S.Damage = 62.f; S.Speed = 39000.f; S.Hip = 0.45f; S.Aimed = 0.12f;
            S.Reload = S.ReloadEmpty = 3.5f; S.Heard = 6000.f; S.Flash = 1.7f; S.Tires = 0.13f;
            S.Muzzle = FVector(18.6, 0., 1.95); S.SightZ = 4.10f; S.FrontX = 17.03f; S.TriggerFace = FVector(2.05, 0., -4.25);
            S.Mouth = FVector(1.9, 0., 0.87); S.Case = FVector2D(0.96, 3.2); S.Bore = 0.455f; S.HeldAt = FVector(37., 9., -13.); S.AimedAt = 34.f;
        }
        {
            // 12 bore, nine pellets of 00: 32 g at 400 m/s and the wad after them. A stock to take it, and a shoulder behind that.
            FAHGunSpec& S = Gun(EAHGun::Pump);
            S.Name = TEXT("Shotgun"); S.Mesh = TEXT("Pump"); S.Action = EAHAction::Pump; S.Rounds = TEXT("shells");
            S.Kick = { 15.5f, 3.3f, 0.055f, 0.75f, 1.f, 0.f, 0.90f, 2.4f, 0.50f, 2.6f, 0.45f, 0.5f, 0.25f };
            S.Holds = 6; S.bLoose = true; S.MostSpare = 30; S.Rate = 1.25f; S.Pellets = 9; S.Damage = 17.f; S.Speed = 40000.f; S.Hip = 0.5f; S.Aimed = 0.1f; S.Scatter = 1.5f;
            S.Reload = S.ReloadEmpty = 0.78f; S.Heard = 7000.f; S.Flash = 2.2f; S.Tires = 0.16f;
            S.Muzzle = FVector(61., 0., 1.35); S.Port = FVector(6.2, 1.9, 1.55); S.SightZ = 5.35f; S.FrontX = 58.2f;
            S.Support = FVector(28., 0., -1.65); S.SupportHalf = FVector2D(2.24, 2.16); S.Travel = 8.2f; S.Mouth = FVector(5.6, 0., -3.25);
            S.Bore = 0.925f; S.Case = FVector2D(2.04, 6.9); S.HeldAt = FVector(26., 10., -15.); S.AimedAt = 16.5f;
        }
        {
            // 9 mm, 13 a second
            FAHGunSpec& S = Gun(EAHGun::SMG);
            S.Name = TEXT("Submachine gun"); S.Mesh = TEXT("SMG");
            S.Kick = { 2.9f, 2.9f, 0.06f, 0.30f, 0.9f, 0.070f, 0.90f, 4.0f, 0.50f, 0.42f, 0.5f, 0.35f, 0.12f };
            S.Holds = 30; S.MostSpare = 5; S.Rate = 13.f; S.bAuto = true; S.Damage = 21.f; S.Speed = 37000.f; S.Hip = 0.6f; S.Aimed = 0.2f;
            S.Reload = 2.1f; S.ReloadEmpty = 2.9f; S.Heard = 4500.f; S.Flash = 0.7f; S.Tires = 0.02f;
            S.Muzzle = FVector(34., 0., 1.15); S.Port = FVector(7.7, 1.7, 1.35); S.SightZ = 5.25f; S.FrontX = 24.2f; S.Support = FVector(22.35, 0., -7.); S.SupportHalf = FVector2D(1.52, 1.72); S.bForegrip = true;
            S.Travel = 5.f; S.Mouth = FVector(10.75, 0., -8.2); S.MagAxis = FVector(0., 0., 1.); S.MagHalf = FVector2D(0.86, 1.8); S.MagLong = 12.5f; S.Handle = FVector(13.4, -2.3, 1.96);
            S.Case = FVector2D(0.98, 1.9); S.HeldAt = FVector(27., 9., -14.); S.AimedAt = 18.f;
        }
        {
            // the same shell as the pump with half the gun behind it, in two hands
            FAHGunSpec& S = Gun(EAHGun::Sawn);
            S.Name = TEXT("Sawn-off"); S.Mesh = TEXT("Sawn"); S.Action = EAHAction::Break; S.Rounds = TEXT("shells");
            S.Kick = { 15.5f, 2.1f, 0.10f, 0.10f, 0.f, 0.f, 0.30f, 2.5f, 0.48f, 4.5f, 0.35f, 0.9f, 0.4f };
            S.Holds = 2; S.bLoose = true; S.MostSpare = 30; S.Rate = 3.f; S.Pellets = 9; S.Damage = 17.f; S.Speed = 36000.f; S.Hip = 0.8f; S.Aimed = 0.4f; S.Scatter = 3.6f;
            S.Reload = S.ReloadEmpty = 2.7f; S.Heard = 7500.f; S.Flash = 3.f; S.Tires = 0.22f;
            S.Muzzle = FVector(33.5, 0., 1.3); S.Barrels = 1.21f; S.SightZ = 3.15f; S.Support = FVector(14., 0., -0.3); S.SupportHalf = FVector2D(2.42, 1.75);
            S.Mouth = FVector(0., 0., 1.3); S.Bore = 0.925f; S.Case = FVector2D(2.04, 6.9); S.HeldAt = FVector(33., 9., -14.); S.AimedAt = 30.f;
        }
        {
            // 5.56: 4 g at 900 m/s, and nearly as much again in gas
            FAHGunSpec& S = Gun(EAHGun::Carbine);
            S.Name = TEXT("Carbine"); S.Mesh = TEXT("Carbine");
            S.Kick = { 5.6f, 3.2f, 0.05f, 0.62f, 1.f, 0.075f, 0.90f, 3.8f, 0.50f, 0.62f, 0.55f, 0.3f, 0.12f };
            S.Holds = 28; S.MostSpare = 4; S.Rate = 11.5f; S.bAuto = true; S.Damage = 40.f; S.Speed = 88000.f; S.Hip = 0.5f; S.Aimed = 0.06f;
            S.Reload = 2.3f; S.ReloadEmpty = 2.9f; S.Heard = 8000.f; S.Flash = 1.4f; S.Tires = 0.03f;
            S.Muzzle = FVector(50.2, 0., 2.05); S.Port = FVector(5., 1.7, 2.05); S.SightZ = 7.05f; S.FrontX = 30.2f; S.Support = FVector(22., 0., 1.7); S.SupportHalf = FVector2D(2.16, 2.2);
            S.Travel = 6.5f; S.Mouth = FVector(7.4, 0., -9.); S.MagAxis = FVector(0.02, 0., 1.); S.MagHalf = FVector2D(0.92, 2.5); S.MagLong = 12.5f; S.Handle = FVector(2.6, -1.6, -0.6);
            S.Case = FVector2D(0.95, 4.5); S.HeldAt = FVector(26., 9.5, -16.); S.AimedAt = 21.f;
        }
        return G;
    }

    const FAHGunSpec& Get(EAHGun Which)
    {
        static const TArray<FAHGunSpec> All = Write();
        return All[FMath::Clamp(static_cast<int32>(Which), 0, All.Num() - 1)];
    }

    struct FPart { EAHGun Gun; const TCHAR* Part; FVector At; };
    static const FPart Parts[] = {
#include "AHGunParts.inl"
    };

    bool Pivot(EAHGun Which, const TCHAR* Part, FVector& Out)
    {
        for (const FPart& P : Parts)
        {
            if (P.Gun == Which && FCString::Stricmp(P.Part, Part) == 0) { Out = P.At; return true; }
        }
        return false;
    }
}
