// AHGunSpec.cpp

#include "AHGunSpec.h"

namespace AHGuns
{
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
        return G;
    }

    const FAHGunSpec& Get(EAHGun Which)
    {
        static const TArray<FAHGunSpec> All = Write();
        return All[FMath::Clamp(static_cast<int32>(Which), 0, All.Num() - 1)];
    }
}
