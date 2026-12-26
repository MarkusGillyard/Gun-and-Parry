// Copyright 2026-2027 Cinqic. All rights reserved.

#include "UI/GPHUD.h"

#include "UI/GPHUDStyle.h"

#include "Combat/GPDefendComponent.h"
#include "Combat/GPHealthComponent.h"
#include "Combat/GPProjectileSubsystem.h"
#include "Combat/GPWeaponComponent.h"
#include "Director/GPDirectorSubsystem.h"
#include "DynamicRHI.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Audio/GPAudio.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Engine/Texture2D.h"
#include "UObject/StrongObjectPtr.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GPCore/GPFeel.h"
#include "GPCore/GPPalette.h"
#include "GPCore/GPVersion.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Rendering/SlateRenderer.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Player/GPCharacter.h"
#include "Player/GPPlayerController.h"
#include "Run/GPRunSubsystem.h"
#include "Save/GPProfile.h"
#include "Shadows/GPShadow.h"

namespace
{
	TAutoConsoleVariable<int32> CVarDebugOverlay(
		TEXT("gp.DebugOverlay"), -1,
		TEXT("Gun & Parry debug overlay: -1 default (on outside Shipping), 0 off, 1 on."));

	bool GOverlaySuppressed = false;

	FString HudTime(double Seconds)
	{
		return Seconds < 0.0 ? FString(TEXT("-")) : FString::Printf(TEXT("%.3f s"), Seconds);
	}
}

bool AGPHUD::IsOverlayEnabled()
{
	if (GOverlaySuppressed)
	{
		return false;
	}
	static const bool bForceOn = FParse::Param(FCommandLine::Get(), TEXT("GPDebugOverlay"));
	static const bool bForceOff = FParse::Param(FCommandLine::Get(), TEXT("GPNoDebugOverlay"));
	const int32 Setting = CVarDebugOverlay.GetValueOnGameThread();
	if (Setting >= 0)
	{
		return Setting > 0;
	}
	if (bForceOn || bForceOff)
	{
		return bForceOn;
	}
	return !UE_BUILD_SHIPPING;
}

void AGPHUD::SetOverlaySuppressed(bool bSuppressed) { GOverlaySuppressed = bSuppressed; }

float AGPHUD::UiScale() const
{
	const UGPProfile* Profile = GetGameInstance() ? GetGameInstance()->GetSubsystem<UGPProfile>() : nullptr;
	const float Scale = Profile ? Profile->Settings.HudScale : 1.f;
	return Canvas ? FMath::Max(0.75f, Canvas->ClipY / 1080.f) * Scale : Scale;
}

FBox2D AGPHUD::SafeArea() const
{
	// 16:9 inside wider screens (Markus plays at 3440 x 1440).
	const float W = FMath::Min(Canvas->ClipX, Canvas->ClipY * 16.f / 9.f);
	const float X0 = (Canvas->ClipX - W) * 0.5f;
	return FBox2D(FVector2D(X0, 0), FVector2D(X0 + W, Canvas->ClipY));
}

namespace
{
	// Section 16's fonts, both SIL OFL 1.1 (SourceArt/Fonts), built at runtime from the imported faces
	// (Tools/editor/import_fonts.py); the engine's font stands in if a face is missing.
	TStrongObjectPtr<UFont> GHudFonts[2];
	TStrongObjectPtr<UTexture2D> GHudBrushes[static_cast<int32>(GPHud::EBrush::Count)];
	// Markus's drawn art, when it exists (Tools/editor/import_art.py brings it in from SourceArt/).
	// Until a file is there, the HUD draws its placeholder. A missing texture is looked for only once.
	TStrongObjectPtr<UTexture2D> GHudArt[7];
	bool GHudArtTried[7] = {};
}

UFont* GPHud::Font(EFace Face)
{
	const bool bDisplay = Face == EFace::Display;
	TStrongObjectPtr<UFont>& Slot = GHudFonts[bDisplay ? 1 : 0];
	if (!Slot)
	{
		const TCHAR* const Path = bDisplay ? TEXT("/Game/GunParry/UI/NotoSerifDisplay-Bold.NotoSerifDisplay-Bold") : TEXT("/Game/GunParry/UI/NotoSans-Bold.NotoSans-Bold");
		UFontFace* File = LoadObject<UFontFace>(nullptr, Path, nullptr, LOAD_NoWarn);
		if (!File)
		{
			return GEngine ? GEngine->GetLargeFont() : nullptr;
		}
		UFont* Made = NewObject<UFont>(GetTransientPackage());
		Made->FontCacheType = EFontCacheType::Runtime;
		FTypefaceEntry& Entry = Made->GetMutableInternalCompositeFont().DefaultTypeface.Fonts.AddDefaulted_GetRef();
		Entry.Name = TEXT("Regular");
		Entry.Font = FFontData(File);
		Made->LegacyFontSize = bDisplay ? 22 : 18;
		Slot.Reset(Made);
	}
	return Slot.Get();
}

UTexture2D* GPHud::Brush(EBrush Shape)
{
	const int32 Index = static_cast<int32>(Shape);
	static const TCHAR* const Names[] = {TEXT("Edge"), TEXT("Stroke"), TEXT("Hatch")};
	if (!GHudBrushes[Index])
	{
		GHudBrushes[Index].Reset(LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/GunParry/UI/T_UI_%s.T_UI_%s"), Names[Index], Names[Index]), nullptr, LOAD_NoWarn));
	}
	return GHudBrushes[Index].Get();
}

UTexture2D* GPHud::Art(int32 Index)
{
	if (Index < 0 || Index >= 7)
	{
		return nullptr;
	}
	if (!GHudArtTried[Index])
	{
		GHudArtTried[Index] = true;
		const FString Path = Index < 6 ? FString::Printf(TEXT("/Game/GunParry/Opening/T_Opening_%d.T_Opening_%d"), Index + 1, Index + 1)
			: FString(TEXT("/Game/GunParry/UI/T_Logo.T_Logo"));
		if (UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			GHudArt[Index].Reset(Texture);
		}
	}
	return GHudArt[Index].Get();
}

FString GPHud::Number(int64 Value)
{
	FString Digits = FString::Printf(TEXT("%lld"), Value);
	for (int32 Index = Digits.Len() - 3; Index > 0; Index -= 3)
	{
		Digits.InsertAt(Index, TEXT(","));
	}
	return Digits;
}

float GPHud::Ease(double Start, double Seconds, double Now)
{
	const float T = FMath::Clamp(static_cast<float>((Now - Start) / FMath::Max(1e-3, Seconds)), 0.f, 1.f);
	return 1.f - FMath::Cube(1.f - T);
}

// ---- Drawing ----

namespace
{
	FSlateFontInfo HudType(GPHud::EFace Face, float Pixels, float Tracking)
	{
		// The glyphs are made at the size they are shown, so type is sharp at any resolution. Slate
		// counts in points at 96 dpi; Tracking is in thousandths of an em.
		FSlateFontInfo Info(GPHud::Font(Face), FMath::Max(6.f, FMath::RoundToFloat(Pixels)) * 72.f / 96.f);
		Info.LetterSpacing = FMath::RoundToInt(Tracking);
		return Info;
	}
}

float AGPHUD::TypeWidth(const FString& Value, float Pixels, GPHud::EFace Face, float Tracking) const
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return 0.f;
	}
	return static_cast<float>(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Value, HudType(Face, Pixels, Tracking)).X);
}

void AGPHUD::Type(const FString& Value, float X, float Y, float Pixels, const FColor& Color, GPHud::EFace Face, float AlignX, float Tracking, bool bOutline)
{
	if (Value.IsEmpty() || !GPHud::Font(Face))
	{
		return;
	}
	const FSlateFontInfo Info = HudType(Face, Pixels, Tracking);
	const FVector2D At(FMath::RoundToFloat(X - (AlignX != 0.f ? TypeWidth(Value, Pixels, Face, Tracking) * AlignX : 0.f)), FMath::RoundToFloat(Y));
	const FText Words = FText::FromString(Value);
	if (bOutline)
	{
		// An ink outline, so chalk text reads on chalk walls as well as on the black void.
		const float O = FMath::Max(1.f, FMath::RoundToFloat(2.f * UiScale()));
		for (const FVector2D& D : {FVector2D(-O, 0), FVector2D(O, 0), FVector2D(0, -O), FVector2D(0, O), FVector2D(-O, -O), FVector2D(O, O), FVector2D(-O, O), FVector2D(O, -O)})
		{
			FCanvasTextItem Under(At + D, Words, Info, FLinearColor(GPHud::Ink));
			Canvas->DrawItem(Under);
		}
	}
	FCanvasTextItem Item(At, Words, Info, FLinearColor(Color));
	Canvas->DrawItem(Item);
}

void AGPHUD::Text(const FString& Value, float X, float Y, const FColor& Color, float Size, float AlignX)
{
	// The play HUD's sizes: 1 is a 24-pixel line at 1080p; from 1.4 up it is the display face.
	const bool bDisplay = Size >= 1.4f;
	Type(Value, X, Y, Size * UiScale() * (bDisplay ? 29.33f : 24.f), Color, bDisplay ? GPHud::EFace::Display : GPHud::EFace::Sans, AlignX, 0.f, Color != GPHud::Ink);
}

void AGPHUD::Paint(GPHud::EBrush Shape, float X, float Y, float W, float H, const FColor& Color, bool bFlip, float U0, float U1)
{
	UTexture2D* Texture = GPHud::Brush(Shape);
	if (!Texture)
	{
		DrawRect(FLinearColor(Color), X, Y, W, H);
		return;
	}
	DrawTexture(Texture, X, Y, W, H, bFlip ? U1 : U0, 0.f, bFlip ? U0 - U1 : U1 - U0, 1.f, FLinearColor(Color), BLEND_Translucent);
}

void AGPHUD::Plate(const FString& Value, float Cx, float Y, float Pixels, const FColor& Color, GPHud::EFace Face)
{
	// Words that must be read at once, over any stone: chalk on a stroke of ink.
	const float W = TypeWidth(Value, Pixels, Face, 20.f);
	Paint(GPHud::EBrush::Stroke, Cx - W * 0.5f - Pixels * 0.9f, Y - Pixels * 0.12f, W + Pixels * 2.7f, Pixels * 1.62f, GPHud::Ink);
	Type(Value, Cx - W * 0.5f, Y, Pixels, Color, Face, 0.f, 20.f);
}

void AGPHUD::Hatch(float X, float Y, float W, float H, const FColor& Color)
{
	if (UTexture2D* Texture = GPHud::Brush(GPHud::EBrush::Hatch))
	{
		const float Tile = FMath::Max(48.f, FMath::RoundToFloat(64.f * Canvas->ClipY / 1080.f));
		DrawTexture(Texture, X, Y, W, H, 0.f, 0.f, W / Tile, H / Tile, FLinearColor(Color), BLEND_Translucent);
	}
}

void AGPHUD::Bar(float X, float Y, float W, float H, float Fill, const FColor& Back, const FColor& Front, float Trail)
{
	// An ink rim, so a chalk bar reads on a chalk floor (it used to vanish there, leaving only the
	// part that was missing), and a grey line inside it, so an empty bar reads on the black void.
	const float Rim = FMath::Max(2.f, 3.f * UiScale());
	const float Line = FMath::Max(1.f, 1.5f * UiScale());
	Fill = FMath::Clamp(Fill, 0.f, 1.f);
	DrawRect(FLinearColor(GPHud::Ink), X - Rim - Line, Y - Rim - Line, W + 2.f * (Rim + Line), H + 2.f * (Rim + Line));
	DrawRect(FLinearColor(GPHud::Grey), X - Line, Y - Line, W + 2.f * Line, H + 2.f * Line);
	DrawRect(FLinearColor(Back), X, Y, W, H);
	if (Trail > Fill)
	{
		// What was just lost, in crimson, before it drains away.
		DrawRect(FLinearColor(GPHud::Crimson), X + W * Fill, Y, W * (FMath::Min(Trail, 1.f) - Fill), H);
	}
	DrawRect(FLinearColor(Front), X, Y, W * Fill, H);
}

void AGPHUD::DrawHUD()
{
	Super::DrawHUD();
	const double FrameMs = FApp::GetDeltaTime() * 1000.0;
	const double GpuMs = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
	const double Blend = SmoothedFrameMs <= 0.0 ? 1.0 : 0.1;
	SmoothedFrameMs += (FrameMs - SmoothedFrameMs) * Blend;
	SmoothedGpuMs += (GpuMs - SmoothedGpuMs) * Blend;
	if (!Canvas)
	{
		return;
	}
	const AGPPlayerController* Controller = Cast<AGPPlayerController>(GetOwningPlayerController());
	if (!GOverlaySuppressed)
	{
		const EGPScreen Screen = Controller ? Controller->GetScreen() : EGPScreen::Playing;
		switch (Screen)
		{
		case EGPScreen::ContentNote: DrawContentNote(); break;
		case EGPScreen::Opening: DrawOpening(); break;
		case EGPScreen::Title:
		case EGPScreen::Extras:
		case EGPScreen::Leaderboard:
		case EGPScreen::Stats:
		case EGPScreen::Credits:
		case EGPScreen::Lore:
			DrawMenu();
			break;
		case EGPScreen::Playing:
			DrawGameHud();
			DrawWaveBanner();
			DrawResults();
			break;
		case EGPScreen::Paused:
		case EGPScreen::Settings:
		case EGPScreen::Controls:
		case EGPScreen::Display:
			DrawMenu();
			break;
		}
		DrawWipe();
	}
	if (IsOverlayEnabled() && (!Controller || Controller->GetScreen() == EGPScreen::Playing))
	{
		DrawOverlay(); // over play only, never over a menu's text
	}
}

// ---- Play ----

void AGPHUD::DrawGameHud()
{
	const AGPCharacter* Player = Cast<AGPCharacter>(GetOwningPawn());
	const UWorld* World = GetWorld();
	const UGPRunSubsystem* Run = World ? World->GetSubsystem<UGPRunSubsystem>() : nullptr;
	const UGPDirectorSubsystem* Director = World ? World->GetSubsystem<UGPDirectorSubsystem>() : nullptr;
	if (!Player || !Run || Run->GetPhase() == EGPRunPhase::Idle || Run->GetPhase() == EGPRunPhase::Results)
	{
		return; // the results page tells the run's numbers itself
	}
	const float S = UiScale();
	const FBox2D Safe = SafeArea();
	const float Cx = Canvas->ClipX * 0.5f;
	const float Cy = Canvas->ClipY * 0.5f;
	const float M = 40.f * S;
	const double RealNow = FPlatformTime::Seconds();
	const UGPProfile* Profile = GetGameInstance() ? GetGameInstance()->GetSubsystem<UGPProfile>() : nullptr;
	const bool bReducedFlashes = Profile && Profile->Settings.bReducedFlashes;

	if (Player->IsAlive())
	{
		// Crimson strokes at the sides for a moment when hit, on the side the blow came from (both, smaller,
		// from ahead or behind); skipped with reduced flashes.
		const double SinceHurt = RealNow - Player->GetLastHurtRealTime();
		if (!bReducedFlashes && SinceHurt < 0.28)
		{
			const float In = 1.f - FMath::Square(static_cast<float>(SinceHurt / 0.28));
			const double Bearing = HurtBearing(Player->GetLastHurt().From);
			const float Left = 170.f * S * In * static_cast<float>(GP::Feel::HurtSide(Bearing, false));
			const float Right = 170.f * S * In * static_cast<float>(GP::Feel::HurtSide(Bearing, true));
			// The brush stops a hair short of its texture's end, or its far edge wraps round into a thin line.
			if (Left > 6.f * S)
			{
				Paint(GPHud::EBrush::Edge, 0.f, 0.f, Left, Canvas->ClipY, GPHud::Crimson, false, 0.01f, 0.99f);
			}
			if (Right > 6.f * S)
			{
				Paint(GPHud::EBrush::Edge, Canvas->ClipX - Right, 0.f, Right, Canvas->ClipY, GPHud::Crimson, true, 0.01f, 0.99f);
			}
		}
		// Crosshair: azure dot and ring; white for 0.1 s after a parry; grey when the shot would hit cover.
		const bool bFlash = RealNow - Player->GetLastParryRealTime() < 0.1;
		const FLinearColor Color(bFlash ? GPHud::Chalk : Player->IsShotBlockedByCover() ? GPHud::Grey : GPHud::Azure);
		const bool bHighContrast = Profile && Profile->Settings.bHighContrastCrosshair;
		const float Dot = (bHighContrast ? 6.f : 4.f) * S;
		if (bHighContrast)
		{
			// An ink backing behind the dot and ring, so it reads on chalk and on ink alike.
			const float Back = Dot + 4.f * S;
			DrawRect(FLinearColor(GPHud::Ink), Cx - Back * 0.5f, Cy - Back * 0.5f, Back, Back);
			for (int32 Index = 0; Index < 24; ++Index)
			{
				const float A0 = 2.f * PI * Index / 24.f, A1 = 2.f * PI * (Index + 1) / 24.f;
				const float R = 16.f * S;
				DrawLine(Cx + R * FMath::Cos(A0), Cy + R * FMath::Sin(A0), Cx + R * FMath::Cos(A1), Cy + R * FMath::Sin(A1), FLinearColor(GPHud::Ink), 6.f * S);
			}
		}
		DrawRect(bHighContrast && !bFlash ? FLinearColor(GPHud::Chalk) : Color, Cx - Dot * 0.5f, Cy - Dot * 0.5f, Dot, Dot);
		const float Radius = (bHighContrast ? 16.f : 14.f) * S;
		for (int32 Index = 0; Index < 24; ++Index)
		{
			const float A0 = 2.f * PI * Index / 24.f, A1 = 2.f * PI * (Index + 1) / 24.f;
			DrawLine(Cx + Radius * FMath::Cos(A0), Cy + Radius * FMath::Sin(A0), Cx + Radius * FMath::Cos(A1), Cy + Radius * FMath::Sin(A1), Color, 2.f * S);
		}
		// The hit marker: four short ticks on the diagonals when a shot lands, chalk on an ink
		// outline; a kill makes them crimson, larger and longer, flying outward as they go.
		const double SinceHit = RealNow - Player->GetLastHitRealTime();
		const bool bKill = Player->WasLastHitKill();
		const double MarkerTime = bKill ? 0.24 : 0.12;
		if (SinceHit >= 0.0 && SinceHit < MarkerTime)
		{
			const float T = static_cast<float>(SinceHit / MarkerTime);
			const float Inner = (bKill ? 13.f + 10.f * T : 11.f + 3.f * T) * S;
			const float Length = (bKill ? 11.f : 7.f) * S * (1.f - 0.4f * T);
			const float Width = (Player->WasLastHitHead() || bKill ? 3.f : 2.f) * S;
			const FLinearColor Tick(bKill ? GPHud::Crimson : GPHud::Chalk);
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				const float Ax = (Corner & 1) ? 1.f : -1.f;
				const float Ay = (Corner & 2) ? 1.f : -1.f;
				const float X0 = Cx + Ax * Inner * 0.7071f, Y0 = Cy + Ay * Inner * 0.7071f;
				const float X1 = X0 + Ax * Length * 0.7071f, Y1 = Y0 + Ay * Length * 0.7071f;
				DrawLine(X0, Y0, X1, Y1, FLinearColor(GPHud::Ink), Width + 3.f * S);
				DrawLine(X0, Y0, X1, Y1, Tick, Width);
			}
		}
		DrawHurts(*Player);
		DrawThreats();
		DrawScorePops(Cx, Cy);
		// The trigger with nothing left: why it only clicked, where the eyes are.
		if (RealNow - Player->GetLastDryRealTime() < 0.7 && Player->GetWeapon()->GetMagazine() + Player->GetWeapon()->GetReserve() == 0)
		{
			Plate(TEXT("OUT OF AMMO"), Cx, Cy + 122.f * S, 26.f * S, GPHud::Chalk, GPHud::EFace::Sans);
		}
		if (Profile && Profile->Settings.bCaptions)
		{
			DrawCaptions();
		}
	}

	// Health, bottom left: a chalk bar and a number; what a hit took stays crimson a moment.
	const UGPHealthComponent* Health = Player->GetHealth();
	const float BarY = Canvas->ClipY - M - 14.f * S;
	const float HealthNow = Health->GetMax() > 0 ? static_cast<float>(Health->GetCurrent()) / Health->GetMax() : 0.f;
	if (HealthNow >= HealthTrail)
	{
		HealthTrail = HealthNow;
		HealthTrailHold = RealNow;
	}
	else if (RealNow - FMath::Max(HealthTrailHold, Player->GetLastHurtRealTime()) > 0.35)
	{
		HealthTrail = FMath::Max(HealthNow, HealthTrail - 0.9f * FApp::GetDeltaTime());
	}
	// Each corner sits on its own stroke of ink: thin numerals need it over pale stone.
	auto Under = [&](float X, float Y, float W, float H, bool bRight)
	{
		Paint(GPHud::EBrush::Stroke, bRight ? X - W + 30.f * S : X - 30.f * S, Y, W, H, GPHud::Ink, bRight);
	};
	Under(Safe.Min.X + M, BarY - 72.f * S, 452.f * S, 116.f * S, false);
	Bar(Safe.Min.X + M, BarY, 300.f * S, 14.f * S, HealthNow, GPHud::Ink, GPHud::Chalk, HealthTrail);
	Text(FString::Printf(TEXT("%d"), Health->GetCurrent()), Safe.Min.X + M, BarY - 58.f * S, HealthNow <= 0.3f ? GPHud::Crimson : GPHud::Chalk, 1.6f);

	// Ammo, bottom right: what is in the hand large, what is left small.
	const UGPWeaponComponent* Weapon = Player->GetWeapon();
	const float AmmoY = Canvas->ClipY - M;
	if (Weapon->IsRage() || Weapon->IsReloading())
	{
		Under(Safe.Max.X - M, AmmoY - 56.f * S, 520.f * S, 76.f * S, true);
		Text(Weapon->IsRage() ? TEXT("HAND CANNONS") : TEXT("RELOADING"), Safe.Max.X - M, AmmoY - 44.f * S, GPHud::Chalk, 1.5f, 1.f);
	}
	else
	{
		const FString Reserve = FString::Printf(TEXT("/ %d"), Weapon->GetReserve());
		const float ReserveW = TypeWidth(Reserve, 1.1f * 24.f * S, GPHud::EFace::Sans);
		Under(Safe.Max.X - M, AmmoY - 76.f * S, ReserveW + 190.f * S, 100.f * S, true);
		Text(Reserve, Safe.Max.X - M, AmmoY - 34.f * S, Weapon->GetReserve() == 0 ? GPHud::Crimson : GPHud::Chalk, 1.1f, 1.f);
		Text(FString::FromInt(Weapon->GetMagazine()), Safe.Max.X - M - ReserveW - 12.f * S, AmmoY - 66.f * S, Weapon->GetMagazine() == 0 ? GPHud::Crimson : GPHud::Chalk, 2.2f, 1.f);
	}

	// Rage, bottom centre: fills azure; says when it is ready; the multiplier large during Rage.
	const GP::Score::FState& Score = Run->GetScore();
	const float RageW = 360.f * S;
	if (Score.IsRage())
	{
		const double Left = Score.GetRageEnd() - World->GetTimeSeconds();
		Bar(Cx - RageW * 0.5f, BarY, RageW, 14.f * S, static_cast<float>(Left / Score.GetParams().RageMaxDuration), GPHud::Ink, GPHud::Azure);
		Plate(FString::Printf(TEXT("RAGE  x%.0f"), Score.RageMultiplier()), Cx, BarY - 92.f * S, 60.f * S, GPHud::Azure, GPHud::EFace::Display);
	}
	else
	{
		Bar(Cx - RageW * 0.5f, BarY, RageW, 14.f * S, static_cast<float>(Score.GetMeterFraction()), GPHud::Ink, GPHud::Azure);
		if (Score.GetMeterFraction() >= 1.0)
		{
			const bool bPulse = FMath::Frac(RealNow * 1.5) < 0.6;
			const AGPPlayerController* PromptController = Cast<AGPPlayerController>(GetOwningPlayerController());
			const FString RageKey = PromptController ? PromptController->PromptKey(GP::Bindings::EAction::Rage) : FString(TEXT("Q"));
			Plate(FString::Printf(TEXT("RAGE READY  (%s)"), *RageKey), Cx, BarY - 46.f * S, 25.f * S, bPulse ? GPHud::Azure : GPHud::Chalk, GPHud::EFace::Sans);
		}
	}

	// Score (top right, counting up) and combo (green, with its draining bar).
	ShownScore = FMath::Min(static_cast<double>(Score.GetScore()), ShownScore + FMath::Max(1.0, (Score.GetScore() - ShownScore) * 0.2));
	if (Score.GetScore() < ShownScore)
	{
		ShownScore = Score.GetScore();
	}
	NoteScore(Score.GetScore(), RealNow);
	const FString ScoreText = GPHud::Number(static_cast<int64>(ShownScore));
	// The stroke steps with the digits rather than jittering as they count.
	Under(Safe.Max.X - M, M - 10.f * S, (130.f + 36.f * ScoreText.Len()) * S, 84.f * S, true);
	Text(ScoreText, Safe.Max.X - M, M - 4.f * S, GPHud::Chalk, 1.8f, 1.f);
	if (Score.GetSteps() > 0)
	{
		Under(Safe.Max.X - M, M + 70.f * S, 262.f * S, 74.f * S, true);
		Text(FString::Printf(TEXT("x%.1f"), Score.ComboMultiplier()), Safe.Max.X - M, M + 74.f * S, GPHud::Emerald, 1.3f, 1.f);
		const double Left = Score.GetComboExpire() - World->GetTimeSeconds();
		Bar(Safe.Max.X - M - 160.f * S, M + 124.f * S, 160.f * S, 6.f * S, static_cast<float>(Left / Score.GetParams().ComboTimer), GPHud::Ink, GPHud::Emerald);
	}
	if (Run->GetPhase() == EGPRunPhase::Playing && Director && Director->GetCurrentWave() > 0)
	{
		Under(Safe.Min.X + M, M - 6.f * S, 300.f * S, 66.f * S, false);
		Text(FString::Printf(TEXT("WAVE %d"), Director->GetCurrentWave()), Safe.Min.X + M, M - 2.f * S, GPHud::Chalk, 1.4f);
	}

	// An achievement just unlocked: one line under the wave number for 3 s (section 11).
	const double SinceAchievement = FPlatformTime::Seconds() - Run->GetLastAchievementRealTime();
	if (Run->GetLastAchievementRealTime() > 0.0 && SinceAchievement < 3.0)
	{
		// On a green stroke, laid down as it is earned.
		const FString Earned = Run->GetLastAchievement();
		const float P = 24.f * S, Grow = GPHud::Ease(Run->GetLastAchievementRealTime(), 0.25, FPlatformTime::Seconds());
		Paint(GPHud::EBrush::Stroke, Safe.Min.X + M - 18.f * S, M + 66.f * S, (TypeWidth(Earned, P, GPHud::EFace::Sans, 40.f) + 90.f * S) * Grow, 44.f * S, GPHud::Emerald);
		Type(Earned, Safe.Min.X + M, M + 71.f * S, P, GPHud::Ink, GPHud::EFace::Sans, 0.f, 40.f);
	}

	// Boss health, top centre, only while a Boss is alive.
	if (const AGPShadow* Boss = Director ? Director->GetLivingBoss() : nullptr)
	{
		const UGPHealthComponent* BossHealth = Boss->GetHealth();
		const float W = 600.f * S;
		Paint(GPHud::EBrush::Stroke, Cx - W * 0.5f - 60.f * S, M - 22.f * S, W + 170.f * S, 86.f * S, GPHud::Ink);
		Type(TEXT("BOSS"), Cx, M - 10.f * S, 22.f * S, GPHud::Chalk, GPHud::EFace::Sans, 0.5f, 240.f);
		Bar(Cx - W * 0.5f, M + 26.f * S, W, 12.f * S, BossHealth->GetMax() > 0 ? static_cast<float>(BossHealth->GetCurrent()) / BossHealth->GetMax() : 0.f,
			GPHud::Ink, Boss->GetState() == EGPShadowState::Transition || Boss->IsGuarding() ? GPHud::Chalk : GPHud::Crimson);
	}

	// Onboarding prompts.
	if (Director)
	{
		FString Prompt = Director->GetPrompt();
		if (const AGPPlayerController* Controller = Cast<AGPPlayerController>(GetOwningPlayerController()))
		{
			// {Fire}, {Defend}, {Bounce}: the player's own key on the device used last.
			using GP::Bindings::EAction;
			Prompt.ReplaceInline(TEXT("{Fire}"), *Controller->PromptKey(EAction::Fire));
			Prompt.ReplaceInline(TEXT("{Defend}"), *Controller->PromptKey(EAction::Defend));
			Prompt.ReplaceInline(TEXT("{Bounce}"), *Controller->PromptKey(EAction::Bounce));
		}
		if (!Prompt.IsEmpty())
		{
			TArray<FString> Lines;
			Prompt.ParseIntoArray(Lines, TEXT("\n"));
			for (int32 Index = 0; Index < Lines.Num(); ++Index)
			{
				Plate(Lines[Index], Cx, Canvas->ClipY * 0.655f + (Index == 0 ? 0.f : 26.f + Index * 38.f) * S, (Index == 0 ? 40.f : 22.f) * S, Index == 0 ? GPHud::Chalk : GPHud::Pale,
					Index == 0 ? GPHud::EFace::Display : GPHud::EFace::Sans);
			}
		}
	}
}

void AGPHUD::NoteScore(int64 Score, double RealNow)
{
	// Each gain is shown beside the crosshair for a moment: +120 where you are looking.
	if (Score > LastScore && LastScore >= 0)
	{
		if (ScorePops.Num() >= 4)
		{
			ScorePops.RemoveAt(0);
		}
		ScorePops.Add({Score - LastScore, RealNow});
	}
	else if (Score < LastScore)
	{
		ScorePops.Reset();
	}
	LastScore = Score;
}

void AGPHUD::DrawScorePops(float Cx, float Cy)
{
	const float S = UiScale();
	const double RealNow = FPlatformTime::Seconds();
	for (int32 Index = 0; Index < ScorePops.Num(); ++Index)
	{
		const float T = static_cast<float>((RealNow - ScorePops[Index].RealTime) / 0.85);
		if (T >= 1.f)
		{
			continue;
		}
		// It lands large, settles, then lifts away; it leaves by going, not by fading to a sixth color.
		const float Size = 1.05f + 0.5f * FMath::Square(FMath::Max(0.f, 1.f - T * 6.f));
		const float Up = (Index - ScorePops.Num() + 1) * 30.f - 34.f * FMath::Max(0.f, T - 0.65f) / 0.35f;
		Text(FString::Printf(TEXT("+%lld"), ScorePops[Index].Amount), Cx + 62.f * S, Cy - 58.f * S + Up * S, T > 0.85f ? GPHud::Grey : GPHud::Chalk, Size);
	}
}

void AGPHUD::DrawWaveBanner()
{
	// A new wave: its number on a stroke of ink across the top, drawn in, held, and wiped away.
	const UGPRunSubsystem* Run = GetWorld() ? GetWorld()->GetSubsystem<UGPRunSubsystem>() : nullptr;
	const UGPDirectorSubsystem* Director = GetWorld() ? GetWorld()->GetSubsystem<UGPDirectorSubsystem>() : nullptr;
	const int32 Wave = Run && Director && Run->GetPhase() == EGPRunPhase::Playing ? Director->GetCurrentWave() : 0;
	const double RealNow = FPlatformTime::Seconds();
	if (Wave != BannerWave)
	{
		BannerWave = Wave;
		BannerAt = Wave > 0 ? RealNow : -1.0;
	}
	const double Since = RealNow - BannerAt;
	if (BannerAt < 0.0 || Since > 1.9)
	{
		return;
	}
	const float S = UiScale();
	const float In = GPHud::Ease(BannerAt, 0.22, RealNow);
	const float Out = GPHud::Ease(BannerAt + 1.6, 0.3, RealNow);
	const float W = 560.f * S, H = 112.f * S;
	const float X = Canvas->ClipX * 0.5f - W * 0.5f, Y = Canvas->ClipY * 0.135f;
	// The stroke grows from its left end, and leaves the same way.
	Paint(GPHud::EBrush::Stroke, X + W * Out, Y, W * (In - Out), H, GPHud::Ink);
	if (In > 0.75f && Out < 0.35f)
	{
		Type(FString::Printf(TEXT("WAVE %d"), Wave), Canvas->ClipX * 0.5f - 16.f * S, Y + 16.f * S, 58.f * S, GPHud::Chalk, GPHud::EFace::Display, 0.5f, 60.f);
	}
}

double AGPHUD::HurtBearing(const FVector& From) const
{
	const APlayerController* Controller = GetOwningPlayerController();
	const APawn* Pawn = GetOwningPawn();
	if (!Controller || !Pawn)
	{
		return 0.0;
	}
	const FVector To = From - Pawn->GetActorLocation();
	return GP::Feel::Bearing(Controller->GetControlRotation().Yaw, To.X, To.Y);
}

void AGPHUD::DrawHurts(const AGPCharacter& Player)
{
	// Who hit you: a crimson arc around the crosshair toward where each blow came from. It turns with
	// the view, so following it finds the Shadow, and closes up as it goes. Information, not a flash:
	// it shows with reduced flashes too.
	constexpr double Life = 1.0;
	constexpr int32 Pieces = 10;
	const float S = UiScale();
	const FVector2D C(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	const double RealNow = FPlatformTime::Seconds();
	for (int32 Index = 0; Index < AGPCharacter::HurtsKept; ++Index)
	{
		const AGPCharacter::FHurt& Hurt = Player.GetHurt(Index);
		const double T = (RealNow - Hurt.RealTime) / Life;
		if (T < 0.0 || T >= 1.0)
		{
			continue;
		}
		const double Middle = FMath::DegreesToRadians(HurtBearing(Hurt.From));
		// Lands wide and a little out, settles at once, holds, then closes to nothing.
		const double Land = FMath::Square(FMath::Max(0.0, 1.0 - T * 8.0));
		const double Half = FMath::DegreesToRadians(32.0) * (1.0 - GP::Feel::Ease((T - 0.6) / 0.4));
		const float Radius = (98.f + 18.f * static_cast<float>(Land)) * S;
		const auto Point = [&](int32 Piece)
		{
			const double A = Middle - Half + 2.0 * Half * Piece / Pieces;
			return C + FVector2D(FMath::Sin(A), -FMath::Cos(A)) * Radius;
		};
		for (const bool bInk : {true, false})
		{
			for (int32 Piece = 0; Piece < Pieces; ++Piece)
			{
				// A brush stroke: thick in the middle, thin at both ends.
				const float Thick = (3.f + 9.f * FMath::Sin(PI * (Piece + 0.5f) / Pieces)) * S;
				const FVector2D A = Point(Piece), B = Point(Piece + 1);
				DrawLine(A.X, A.Y, B.X, B.Y, FLinearColor(bInk ? GPHud::Ink : GPHud::Crimson), Thick + (bInk ? 4.f * S : 0.f));
			}
		}
	}
}

void AGPHUD::DrawThreats()
{
	// Off-screen threats: crimson spikes for lunges winding up, hollow diamonds for shots on the
	// way, at the edge of a circle around the crosshair, pointing where they come from (section 16).
	const APlayerController* Controller = GetOwningPlayerController();
	const APawn* Pawn = GetOwningPawn();
	const UWorld* World = GetWorld();
	if (!Controller || !Pawn || !World)
	{
		return;
	}
	const float S = UiScale();
	const FVector2D C(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	const float Radius = 130.f * S;
	const FRotator View = Controller->GetControlRotation();
	auto Marker = [&](const FVector& From, bool bDiamond)
	{
		FVector2D Screen;
		if (Controller->ProjectWorldLocationToScreen(From, Screen, false) && Screen.X > 0 && Screen.Y > 0 && Screen.X < Canvas->ClipX && Screen.Y < Canvas->ClipY)
		{
			return; // on screen: the wind-up itself is the warning
		}
		const float Yaw = FMath::DegreesToRadians((From - Pawn->GetActorLocation()).Rotation().Yaw - View.Yaw);
		const FVector2D Dir(FMath::Sin(Yaw), -FMath::Cos(Yaw));
		const FVector2D P = C + Dir * Radius;
		const FVector2D Side(-Dir.Y, Dir.X);
		const float L = 16.f * S;
		if (bDiamond)
		{
			const FVector2D A = P + Dir * L, B = P + Side * L * 0.6f, Cc = P - Dir * L * 0.4f, D = P - Side * L * 0.6f;
			DrawLine(A.X, A.Y, B.X, B.Y, FLinearColor(GPHud::Crimson), 2.f * S);
			DrawLine(B.X, B.Y, Cc.X, Cc.Y, FLinearColor(GPHud::Crimson), 2.f * S);
			DrawLine(Cc.X, Cc.Y, D.X, D.Y, FLinearColor(GPHud::Crimson), 2.f * S);
			DrawLine(D.X, D.Y, A.X, A.Y, FLinearColor(GPHud::Crimson), 2.f * S);
		}
		else
		{
			const FVector2D Tip = P + Dir * L * 1.4f;
			DrawLine(P.X + Side.X * L * 0.5f, P.Y + Side.Y * L * 0.5f, Tip.X, Tip.Y, FLinearColor(GPHud::Crimson), 3.f * S);
			DrawLine(P.X - Side.X * L * 0.5f, P.Y - Side.Y * L * 0.5f, Tip.X, Tip.Y, FLinearColor(GPHud::Crimson), 3.f * S);
		}
	};
	if (const UGPDirectorSubsystem* Director = World->GetSubsystem<UGPDirectorSubsystem>())
	{
		for (const TWeakObjectPtr<AGPShadow>& Shadow : Director->GetShadows())
		{
			if (Shadow.IsValid() && Shadow->GetState() == EGPShadowState::WindingUp)
			{
				Marker(Shadow->GetActorLocation(), Shadow->GetKind() != EGPShadowKind::RedEye);
			}
		}
	}
	if (const UGPProjectileSubsystem* Projectiles = World->GetSubsystem<UGPProjectileSubsystem>())
	{
		for (const FGPProjectile& P : Projectiles->GetProjectiles())
		{
			if (P.bActive && FVector::DotProduct(Pawn->GetActorLocation() - P.Position, P.Velocity) > 0.f)
			{
				Marker(P.Position, true);
			}
		}
	}
}

// ---- Debug overlay ----

TArray<FString> AGPHUD::BuildOverlayLines() const
{
	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("GUN & PARRY  debug  ruleset %d"), GP::RulesetVersion));
	const APawn* Pawn = GetOwningPawn();
	const UGPDefendComponent* Defend = Pawn ? Pawn->FindComponentByClass<UGPDefendComponent>() : nullptr;
	if (Defend)
	{
		const double Press = Defend->GetLastPressTime();
		const double Contact = Defend->GetLastContactTime();
		const FString Delta = (Press >= 0.0 && Contact >= 0.0) ? FString::Printf(TEXT("%+.0f ms"), (Contact - Press) * 1000.0) : FString(TEXT("-"));
		Lines.Add(FString::Printf(TEXT("Defend   %s"), UGPDefendComponent::StateName(Defend->GetState())));
		Lines.Add(FString::Printf(TEXT("Press    %s"), *HudTime(Press)));
		Lines.Add(FString::Printf(TEXT("Contact  %s   contact - press %s"), *HudTime(Contact), *Delta));
	}
	const UWorld* World = GetWorld();
	const UGPDirectorSubsystem* Director = World ? World->GetSubsystem<UGPDirectorSubsystem>() : nullptr;
	if (Director)
	{
		Lines.Add(FString::Printf(TEXT("Slots    %d / %d   wave %d   alive %d"), Director->GetAttackSlotsInUse(), Director->GetAttackSlotsTotal(), Director->GetCurrentWave(), Director->GetAliveCount()));
	}
	if (const UGPRunSubsystem* Run = World ? World->GetSubsystem<UGPRunSubsystem>() : nullptr)
	{
		Lines.Add(FString::Printf(TEXT("Run      %s"), *Run->GetSummary()));
	}
	const double Fps = SmoothedFrameMs > 0.0 ? 1000.0 / SmoothedFrameMs : 0.0;
	Lines.Add(FString::Printf(TEXT("Frame    %.2f ms  (%.0f FPS)   GPU %.2f ms"), SmoothedFrameMs, Fps, SmoothedGpuMs));
	Lines.Add(FString::Printf(TEXT("Game     %.2f s"), World ? World->GetTimeSeconds() : 0.0));
	return Lines;
}

void AGPHUD::DrawCaptions()
{
	// Section 17: captions for important cues, with where a positional cue came from.
	const APlayerController* Controller = GetOwningPlayerController();
	if (!Controller || !Controller->PlayerCameraManager)
	{
		return;
	}
	const FVector View = Controller->PlayerCameraManager->GetCameraLocation();
	const FRotator Rotation = Controller->PlayerCameraManager->GetCameraRotation();
	const double RealNow = FPlatformTime::Seconds();
	const float S = UiScale();
	float Y = Canvas->ClipY * 0.72f;
	for (const FGPCaption& Caption : UGPAudio::GetCaptions())
	{
		if (RealNow - Caption.RealTime > 2.0)
		{
			continue;
		}
		FString Line = Caption.Text;
		if (Caption.bPositional)
		{
			const FVector To = (Caption.Location - View).GetSafeNormal2D();
			const float Forward = FVector::DotProduct(To, Rotation.Vector().GetSafeNormal2D());
			const float Right = FVector::DotProduct(To, FRotationMatrix(FRotator(0, Rotation.Yaw, 0)).GetUnitAxis(EAxis::Y));
			const TCHAR* Where = Forward > 0.82f ? TEXT("AHEAD") : Forward < -0.57f ? TEXT("BEHIND") : Right > 0.f ? TEXT("RIGHT") : TEXT("LEFT");
			Line += FString::Printf(TEXT(", %s"), Where);
		}
		const float W = TypeWidth(Line, 0.9f * 24.f * S, GPHud::EFace::Sans);
		const float H = 0.9f * 33.f * S;
		DrawRect(FLinearColor(GPHud::Ink), Canvas->ClipX * 0.5f - W * 0.5f - 12.f * S, Y - 2.f * S, W + 24.f * S, H + 4.f * S);
		Text(Line, Canvas->ClipX * 0.5f, Y, Caption.bThreat ? GPHud::Crimson : GPHud::Chalk, 0.9f, 0.5f);
		Y += 38.f * S;
	}
}

void AGPHUD::DrawOverlay()
{
	const TArray<FString> Lines = BuildOverlayLines();
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	if (!Font)
	{
		return;
	}
	const float Scale = FMath::Max(1.f, Canvas->ClipY / 1080.f);
	const float LineHeight = 18.f * Scale;
	const float Pad = 10.f * Scale;
	const float Width = 900.f * Scale;
	const float X = 16.f * Scale;
	const float Y = 90.f * Scale;
	DrawRect(FLinearColor(GPHud::Ink), X, Y, Width, LineHeight * Lines.Num() + Pad * 2.f);
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		Canvas->SetDrawColor(Index == 0 ? GPHud::Azure : GPHud::Chalk);
		Canvas->DrawText(Font, Lines[Index], X + Pad, Y + Pad + LineHeight * Index, Scale, Scale);
	}
}
