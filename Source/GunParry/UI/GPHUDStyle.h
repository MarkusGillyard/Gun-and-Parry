// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GPCore/GPPalette.h"

class UFont;
class UTexture2D;

/** What the HUD and the menus share: the five colors, the two typefaces, the drawn art and brushes. */
namespace GPHud
{
	inline FColor Of(const GP::FColor8& C) { return FColor(C.R, C.G, C.B, 255); }
	inline const FColor Ink = Of(GP::Palette::Ink);
	inline const FColor Chalk = Of(GP::Palette::Chalk);
	inline const FColor Crimson = Of(GP::Palette::Crimson);
	inline const FColor Azure = Of(GP::Palette::Azure);
	inline const FColor Emerald = Of(GP::Palette::Emerald);
	inline const FColor Grey(0x6E, 0x6D, 0x6B, 255);  // greys on the ink-chalk line
	inline const FColor Pale(0xB4, 0xB1, 0xAD, 255);

	enum class EFace : uint8
	{
		Display, // Noto Serif Display Bold: titles, menu entries, large numbers
		Sans,    // Noto Sans Bold: everything small
	};

	enum class EBrush : uint8
	{
		Edge,   // the torn edge of an ink panel
		Stroke, // one brush stroke
		Hatch,  // tiling diagonal lines
		Count
	};

	UFont* Font(EFace Face);
	/** Tools/art/make_ui.py's shapes: white, colored as they are drawn. Null if not imported. */
	UTexture2D* Brush(EBrush Shape);
	/** Markus's drawn art: 0-5 the opening stills, 6 the logo. Null when that art has not been made. */
	UTexture2D* Art(int32 Index);
	/** 12345 -> "12,345". */
	FString Number(int64 Value);
	/** 0 to 1 over Seconds from Start, fast then settling. */
	float Ease(double Start, double Seconds, double Now);
}
