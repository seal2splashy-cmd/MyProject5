// AHType.h
// Lettering for everything on screen: Crimson Text, like the plates in an old anatomy book, drawn straight from
// Assets/Fonts (or Content/Fonts in a packaged game). Sizes are in pixels on a 1080-line screen.

#pragma once

#include "CoreMinimal.h"

class UCanvas;

namespace AHType
{
    enum class EFace : uint8 { Regular, Italic, SemiBold };
    enum class EAlign : uint8 { Left, Middle, Right };

    const FLinearColor Bone(0.76f, 0.66f, 0.50f);
    const FLinearColor Dim(0.39f, 0.31f, 0.22f);

    /** Screen pixels per 1080-line pixel. */
    MYPROJECT5_API float Scale(const UCanvas* Canvas);

    MYPROJECT5_API FVector2D Size(const UCanvas* Canvas, const FString& Text, float Px, EFace Face);

    /** X, Y in screen pixels; Y is the top of the line. Alpha comes from Colour. Returns the width drawn. */
    MYPROJECT5_API float Draw(UCanvas* Canvas, const FString& Text, float X, float Y, float Px, EFace Face = EFace::Regular,
        const FLinearColor& Colour = Bone, EAlign Align = EAlign::Left);

    /** "NEW GAME" -> "New game". */
    MYPROJECT5_API FString Sentence(const FString& Text);
}
