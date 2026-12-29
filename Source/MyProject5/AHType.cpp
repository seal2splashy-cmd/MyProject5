// AHType.cpp

#include "AHType.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "UObject/Package.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/SlateFontInfo.h"
#include "Misc/Paths.h"

namespace AHType
{
    /** The engine wants a font asset to ask whether it's drawn from a font file. This one only says yes. */
    static const UFont* StandIn()
    {
        static UFont* Yes = nullptr;
        if (!Yes)
        {
            Yes = NewObject<UFont>(GetTransientPackage());
            Yes->FontCacheType = EFontCacheType::Runtime;
            Yes->AddToRoot();
        }
        return Yes;
    }

    class FLine : public FCanvasTextItem
    {
    public:
        FLine(const FVector2D& At, const FString& Words, const FSlateFontInfo& Info, const FLinearColor& Colour)
            : FCanvasTextItem(At, FText::FromString(Words), Info, Colour)
        {
            Font = StandIn();
        }
        using FCanvasTextItem::GetTextSize;
    };

    static const FSlateFontInfo& Lettering(EFace Face, float Px)
    {
        static const TCHAR* Files[] = { TEXT("CrimsonText-Regular.ttf"), TEXT("CrimsonText-Italic.ttf"), TEXT("CrimsonText-SemiBold.ttf") };
        static TSharedPtr<const FCompositeFont> Faces[3];
        static TMap<int32, FSlateFontInfo> Sizes;       // face and size: made once, so the glyphs are cached once

        const int32 Which = static_cast<int32>(Face);
        const int32 Points = FMath::Max(FMath::RoundToInt(Px * 0.75f), 6);
        const int32 Key = Which * 4096 + Points;
        if (const FSlateFontInfo* Known = Sizes.Find(Key))
        {
            return *Known;
        }
        if (!Faces[Which])
        {
            FString Path = FPaths::ProjectContentDir() / TEXT("Fonts") / Files[Which];
            if (!FPaths::FileExists(Path))
            {
                Path = FPaths::ProjectDir() / TEXT("Assets/Fonts") / Files[Which];
            }
            if (!FPaths::FileExists(Path))
            {
                Path = FPaths::EngineContentDir() / TEXT("Slate/Fonts/Roboto-Regular.ttf");
            }
            Faces[Which] = MakeShared<FStandaloneCompositeFont>(NAME_None, Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
        }
        return Sizes.Add(Key, FSlateFontInfo(Faces[Which], static_cast<float>(Points)));
    }

    float Scale(const UCanvas* Canvas)
    {
        return Canvas ? Canvas->SizeY / 1080.f : 1.f;
    }

    FVector2D Size(const UCanvas* Canvas, const FString& Text, float Px, EFace Face)
    {
        const FLine Item(FVector2D::ZeroVector, Text, Lettering(Face, Px * Scale(Canvas)), FLinearColor::White);
        return Item.GetTextSize(1.f);
    }

    float Draw(UCanvas* Canvas, const FString& Text, float X, float Y, float Px, EFace Face, const FLinearColor& Colour, EAlign Align)
    {
        if (!Canvas || Text.IsEmpty() || Colour.A <= 0.004f)
        {
            return 0.f;
        }
        const float S = Scale(Canvas);
        FLine Item(FVector2D(X, Y), Text, Lettering(Face, Px * S), Colour);
        const float Width = static_cast<float>(Item.GetTextSize(1.f).X);
        if (Align != EAlign::Left)
        {
            Item.Position.X -= Align == EAlign::Middle ? Width * 0.5f : Width;
        }
        // a soft dark halo, so it reads over anything without a box behind it
        const FVector2D At = Item.Position;
        const float Far = FMath::Max(1.5f, Px * 0.045f * S);
        Item.SetColor(FLinearColor(0.f, 0.f, 0.f, Colour.A * 0.34f));
        const bool bInk = Colour.GetLuminance() < 0.1f;      // dark lettering's for a bright page: no halo
        for (int32 k = 0; k < 8 && !bInk; ++k)
        {
            const float Angle = k * PI / 4.f;
            Item.Position = At + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Far * (k & 1 ? 1.f : 1.7f);
            Canvas->DrawItem(Item);
        }
        Item.Position = At;
        Item.SetColor(Colour);
        Canvas->DrawItem(Item);
        return Width;
    }

    FString Sentence(const FString& Text)
    {
        FString Out = Text.ToLower();
        if (!Out.IsEmpty())
        {
            Out[0] = FChar::ToUpper(Out[0]);
        }
        Out.ReplaceInline(TEXT("mouse y"), TEXT("mouse Y"), ESearchCase::CaseSensitive);
        return Out;
    }
}
