// Copyright 2026-2027 Cinqic. All rights reserved.

#include "UI/GPHUD.h"

#include "Combat/GPDefendComponent.h"
#include "Combat/GPHealthComponent.h"
#include "Combat/GPProjectileSubsystem.h"
#include "Combat/GPWeaponComponent.h"
#include "Director/GPDirectorSubsystem.h"
#include "DynamicRHI.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Audio/GPAudio.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Engine/Texture2D.h"
#include "UObject/StrongObjectPtr.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GPCore/GPPalette.h"
#include "GPCore/GPVersion.h"
#include "HAL/IConsoleManager.h"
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

	FColor Hud(const GP::FColor8& C) { return FColor(C.R, C.G, C.B, 255); }
	const FColor HudInk = Hud(GP::Palette::Ink);
	const FColor HudChalk = Hud(GP::Palette::Chalk);
	const FColor HudCrimson = Hud(GP::Palette::Crimson);
	const FColor HudAzure = Hud(GP::Palette::Azure);
	const FColor HudEmerald = Hud(GP::Palette::Emerald);
	const FColor HudGrey(0x6E, 0x6D, 0x6B, 255); // a grey on the ink-chalk line

	FString HudTime(double Seconds)
	{
		return Seconds < 0.0 ? FString(TEXT("-")) : FString::Printf(TEXT("%.3f s"), Seconds);
	}

	FString HudNumber(int64 Value)
	{
		FString Digits = FString::Printf(TEXT("%lld"), Value);
		for (int32 Index = Digits.Len() - 3; Index > 0; Index -= 3)
		{
			Digits.InsertAt(Index, TEXT(","));
		}
		return Digits;
	}

	// The Outline's story, exactly, split across the opening's six shots (section 3).
	const TCHAR* const HudOpening[] = {
		TEXT("A faceless man once stood upon the edge of a rooftop, a lone cigarette held between his lips."),
		TEXT("With his gaze fixed upon the heavens, he drew one final breath of smoke before lowering his head."),
		TEXT("He cast aside his cigarette, closed his eyes, and surrendered himself to gravity."),
		TEXT("Yet death was not his end."),
		TEXT("When he awoke, he was but a Shadow, surrounded by others of his kind. Bereft of speech and ignorant of the purpose behind his existence, he found within himself a single, inexplicable desire."),
		TEXT("To fight."),
	};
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
	// Section 16's fonts, both SIL OFL 1.1 (SourceArt/Fonts): Noto Serif Display Bold for titles and
	// large numbers, Noto Sans Bold for everything small. Built at runtime from the imported faces
	// (Tools/editor/import_fonts.py); the engine's font stands in if a face is missing.
	TStrongObjectPtr<UFont> GHudFonts[2];

	UFont* HudFont(bool bDisplay)
	{
		TStrongObjectPtr<UFont>& Slot = GHudFonts[bDisplay ? 1 : 0];
		if (!Slot)
		{
			const TCHAR* const Path = bDisplay ? TEXT("/Game/GunParry/UI/NotoSerifDisplay-Bold.NotoSerifDisplay-Bold") : TEXT("/Game/GunParry/UI/NotoSans-Bold.NotoSans-Bold");
			UFontFace* Face = LoadObject<UFontFace>(nullptr, Path, nullptr, LOAD_NoWarn);
			if (!Face)
			{
				return GEngine ? GEngine->GetLargeFont() : nullptr;
			}
			UFont* Font = NewObject<UFont>(GetTransientPackage());
			Font->FontCacheType = EFontCacheType::Runtime;
			FTypefaceEntry& Entry = Font->GetMutableInternalCompositeFont().DefaultTypeface.Fonts.AddDefaulted_GetRef();
			Entry.Name = TEXT("Regular");
			Entry.Font = FFontData(Face);
			Font->LegacyFontSize = bDisplay ? 22 : 18;
			Slot.Reset(Font);
		}
		return Slot.Get();
	}
}

namespace
{
	// Markus's drawn art, when it exists (Tools/editor/import_art.py brings it in from SourceArt/):
	// the six opening stills (section 3) and the hand-lettered title logo. Until a file is there, the
	// HUD draws its placeholder. Loaded once; a missing texture is looked for only once.
	TStrongObjectPtr<UTexture2D> GHudArt[7];
	bool GHudArtTried[7] = {};

	/** Index 0-5: opening still 1-6; index 6: the logo. Null when that art has not been made. */
	UTexture2D* HudArt(int32 Index)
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
}

void AGPHUD::Text(const FString& Value, float X, float Y, const FColor& Color, float Size, float AlignX)
{
	UFont* Font = HudFont(Size >= 1.4f);
	if (!Font)
	{
		return;
	}
	const float Scale = Size * UiScale();
	float W = 0.f, H = 0.f;
	Canvas->TextSize(Font, Value, W, H, Scale, Scale);
	// An ink outline, so chalk text reads on chalk walls as well as on the black void.
	if (Color != HudInk)
	{
		const float O = FMath::Max(1.f, 2.f * UiScale());
		Canvas->SetDrawColor(HudInk);
		for (const FVector2D& D : {FVector2D(-O, 0), FVector2D(O, 0), FVector2D(0, -O), FVector2D(0, O), FVector2D(-O, -O), FVector2D(O, O), FVector2D(-O, O), FVector2D(O, -O)})
		{
			Canvas->DrawText(Font, Value, X - W * AlignX + D.X, Y + D.Y, Scale, Scale);
		}
	}
	Canvas->SetDrawColor(Color);
	Canvas->DrawText(Font, Value, X - W * AlignX, Y, Scale, Scale);
}

void AGPHUD::Bar(float X, float Y, float W, float H, float Fill, const FColor& Back, const FColor& Front)
{
	// An ink rim, so a chalk bar reads on a chalk floor (it used to vanish there, leaving only the
	// part that was missing), and a grey line inside it, so an empty bar reads on the black void.
	const float Rim = FMath::Max(2.f, 3.f * UiScale());
	const float Line = FMath::Max(1.f, 1.5f * UiScale());
	DrawRect(FLinearColor(HudInk), X - Rim - Line, Y - Rim - Line, W + 2.f * (Rim + Line), H + 2.f * (Rim + Line));
	DrawRect(FLinearColor(HudGrey), X - Line, Y - Line, W + 2.f * Line, H + 2.f * Line);
	DrawRect(FLinearColor(Back), X, Y, W, H);
	DrawRect(FLinearColor(Front), X, Y, W * FMath::Clamp(Fill, 0.f, 1.f), H);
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
	if (!GOverlaySuppressed)
	{
		const AGPPlayerController* Controller = Cast<AGPPlayerController>(GetOwningPlayerController());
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
			DrawMenu();
			break;
		case EGPScreen::Playing:
			DrawGameHud();
			DrawResults();
			break;
		case EGPScreen::Paused:
		case EGPScreen::Settings:
		case EGPScreen::Controls:
		case EGPScreen::Display:
			DrawGameHud();
			DrawMenu();
			break;
		}
	}
	const AGPPlayerController* OverlayController = Cast<AGPPlayerController>(GetOwningPlayerController());
	if (IsOverlayEnabled() && (!OverlayController || OverlayController->GetScreen() == EGPScreen::Playing))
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
	if (!Player || !Run || Run->GetPhase() == EGPRunPhase::Idle)
	{
		return;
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
		// A crimson edge for a moment when hit (skipped with reduced flashes).
		if (!bReducedFlashes && RealNow - Player->GetLastHurtRealTime() < 0.15)
		{
			const float E = 10.f * S;
			DrawRect(FLinearColor(HudCrimson), 0, 0, Canvas->ClipX, E);
			DrawRect(FLinearColor(HudCrimson), 0, Canvas->ClipY - E, Canvas->ClipX, E);
			DrawRect(FLinearColor(HudCrimson), 0, 0, E, Canvas->ClipY);
			DrawRect(FLinearColor(HudCrimson), Canvas->ClipX - E, 0, E, Canvas->ClipY);
		}
		// Crosshair: azure dot and ring; white for 0.1 s after a parry; grey when the shot would hit cover.
		const bool bFlash = RealNow - Player->GetLastParryRealTime() < 0.1;
		const FLinearColor Color(bFlash ? HudChalk : Player->IsShotBlockedByCover() ? HudGrey : HudAzure);
		const bool bHighContrast = Profile && Profile->Settings.bHighContrastCrosshair;
		const float Dot = (bHighContrast ? 6.f : 4.f) * S;
		if (bHighContrast)
		{
			// An ink backing behind the dot and ring, so it reads on chalk and on ink alike.
			const float Back = Dot + 4.f * S;
			DrawRect(FLinearColor(HudInk), Cx - Back * 0.5f, Cy - Back * 0.5f, Back, Back);
			for (int32 Index = 0; Index < 24; ++Index)
			{
				const float A0 = 2.f * PI * Index / 24.f, A1 = 2.f * PI * (Index + 1) / 24.f;
				const float R = 16.f * S;
				DrawLine(Cx + R * FMath::Cos(A0), Cy + R * FMath::Sin(A0), Cx + R * FMath::Cos(A1), Cy + R * FMath::Sin(A1), FLinearColor(HudInk), 6.f * S);
			}
		}
		DrawRect(bHighContrast && !bFlash ? FLinearColor(HudChalk) : Color, Cx - Dot * 0.5f, Cy - Dot * 0.5f, Dot, Dot);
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
			const FLinearColor Tick(bKill ? HudCrimson : HudChalk);
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				const float Ax = (Corner & 1) ? 1.f : -1.f;
				const float Ay = (Corner & 2) ? 1.f : -1.f;
				const float X0 = Cx + Ax * Inner * 0.7071f, Y0 = Cy + Ay * Inner * 0.7071f;
				const float X1 = X0 + Ax * Length * 0.7071f, Y1 = Y0 + Ay * Length * 0.7071f;
				DrawLine(X0, Y0, X1, Y1, FLinearColor(HudInk), Width + 3.f * S);
				DrawLine(X0, Y0, X1, Y1, Tick, Width);
			}
		}
		DrawThreats();
		if (Profile && Profile->Settings.bCaptions)
		{
			DrawCaptions();
		}
	}

	// Health, bottom left: a chalk bar and a number.
	const UGPHealthComponent* Health = Player->GetHealth();
	const float BarY = Canvas->ClipY - M - 14.f * S;
	Bar(Safe.Min.X + M, BarY, 300.f * S, 14.f * S, Health->GetMax() > 0 ? static_cast<float>(Health->GetCurrent()) / Health->GetMax() : 0.f, HudInk, HudChalk);
	Text(FString::Printf(TEXT("%d"), Health->GetCurrent()), Safe.Min.X + M, BarY - 58.f * S, HudChalk, 1.4f);

	// Ammo, bottom right.
	const UGPWeaponComponent* Weapon = Player->GetWeapon();
	const FString Ammo = Weapon->IsRage() ? FString(TEXT("HAND CANNONS")) : Weapon->IsReloading() ? FString(TEXT("RELOADING"))
		: FString::Printf(TEXT("%d / %d"), Weapon->GetMagazine(), Weapon->GetReserve());
	Text(Ammo, Safe.Max.X - M, Canvas->ClipY - M - 36.f * S, Weapon->GetMagazine() == 0 && !Weapon->IsRage() ? HudCrimson : HudChalk, 1.4f, 1.f);

	// Rage, bottom centre: fills azure; says when it is ready; the multiplier large during Rage.
	const GP::Score::FState& Score = Run->GetScore();
	const float RageW = 360.f * S;
	if (Score.IsRage())
	{
		const double Left = Score.GetRageEnd() - World->GetTimeSeconds();
		Bar(Cx - RageW * 0.5f, BarY, RageW, 14.f * S, static_cast<float>(Left / Score.GetParams().RageMaxDuration), HudInk, HudAzure);
		Text(FString::Printf(TEXT("RAGE  x%.0f"), Score.RageMultiplier()), Cx, BarY - 84.f * S, HudAzure, 2.2f, 0.5f);
	}
	else
	{
		Bar(Cx - RageW * 0.5f, BarY, RageW, 14.f * S, static_cast<float>(Score.GetMeterFraction()), HudInk, HudAzure);
		if (Score.GetMeterFraction() >= 1.0)
		{
			const bool bPulse = FMath::Frac(RealNow * 1.5) < 0.6;
			const AGPPlayerController* PromptController = Cast<AGPPlayerController>(GetOwningPlayerController());
			const FString RageKey = PromptController ? PromptController->PromptKey(GP::Bindings::EAction::Rage) : FString(TEXT("Q"));
			Text(FString::Printf(TEXT("RAGE READY  (%s)"), *RageKey), Cx, BarY - 40.f * S, bPulse ? HudAzure : HudChalk, 1.1f, 0.5f);
		}
	}

	// Score (top right, counting up) and combo (green, with its draining bar).
	ShownScore = FMath::Min(static_cast<double>(Score.GetScore()), ShownScore + FMath::Max(1.0, (Score.GetScore() - ShownScore) * 0.2));
	if (Score.GetScore() < ShownScore)
	{
		ShownScore = Score.GetScore();
	}
	Text(HudNumber(static_cast<int64>(ShownScore)), Safe.Max.X - M, M, HudChalk, 1.8f, 1.f);
	if (Score.GetSteps() > 0)
	{
		Text(FString::Printf(TEXT("x%.1f"), Score.ComboMultiplier()), Safe.Max.X - M, M + 72.f * S, HudEmerald, 1.3f, 1.f);
		const double Left = Score.GetComboExpire() - World->GetTimeSeconds();
		Bar(Safe.Max.X - M - 160.f * S, M + 124.f * S, 160.f * S, 6.f * S, static_cast<float>(Left / Score.GetParams().ComboTimer), HudInk, HudEmerald);
	}
	if (Run->GetPhase() == EGPRunPhase::Playing && Director && Director->GetCurrentWave() > 0)
	{
		Text(FString::Printf(TEXT("WAVE %d"), Director->GetCurrentWave()), Safe.Min.X + M, M, HudChalk, 1.5f);
	}

	// An achievement just unlocked: one line under the wave number for 3 s (section 11).
	const double SinceAchievement = FPlatformTime::Seconds() - Run->GetLastAchievementRealTime();
	if (Run->GetLastAchievementRealTime() > 0.0 && SinceAchievement < 3.0)
	{
		Text(TEXT("ACHIEVEMENT  ") + Run->GetLastAchievement(), Safe.Min.X + M, M + 64.f * S, HudEmerald, 1.0f);
	}

	// Boss health, top centre, only while a Boss is alive.
	if (const AGPShadow* Boss = Director ? Director->GetLivingBoss() : nullptr)
	{
		const UGPHealthComponent* BossHealth = Boss->GetHealth();
		const float W = 600.f * S;
		Text(TEXT("BOSS"), Cx, M - 6.f * S, HudChalk, 1.f, 0.5f);
		Bar(Cx - W * 0.5f, M + 26.f * S, W, 12.f * S, BossHealth->GetMax() > 0 ? static_cast<float>(BossHealth->GetCurrent()) / BossHealth->GetMax() : 0.f,
			HudInk, Boss->GetState() == EGPShadowState::Transition ? HudChalk : HudCrimson);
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
				Text(Lines[Index], Cx, Canvas->ClipY * 0.66f + Index * 40.f * S, Index == 0 ? HudChalk : HudGrey, Index == 0 ? 1.4f : 1.0f, 0.5f);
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
			DrawLine(A.X, A.Y, B.X, B.Y, FLinearColor(HudCrimson), 2.f * S);
			DrawLine(B.X, B.Y, Cc.X, Cc.Y, FLinearColor(HudCrimson), 2.f * S);
			DrawLine(Cc.X, Cc.Y, D.X, D.Y, FLinearColor(HudCrimson), 2.f * S);
			DrawLine(D.X, D.Y, A.X, A.Y, FLinearColor(HudCrimson), 2.f * S);
		}
		else
		{
			const FVector2D Tip = P + Dir * L * 1.4f;
			DrawLine(P.X + Side.X * L * 0.5f, P.Y + Side.Y * L * 0.5f, Tip.X, Tip.Y, FLinearColor(HudCrimson), 3.f * S);
			DrawLine(P.X - Side.X * L * 0.5f, P.Y - Side.Y * L * 0.5f, Tip.X, Tip.Y, FLinearColor(HudCrimson), 3.f * S);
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

void AGPHUD::DrawResults()
{
	const UGPRunSubsystem* Run = GetWorld() ? GetWorld()->GetSubsystem<UGPRunSubsystem>() : nullptr;
	if (!Run || Run->GetPhase() != EGPRunPhase::Results)
	{
		return;
	}
	const FGPResults& R = Run->GetResults();
	const float S = UiScale();
	const float Cx = Canvas->ClipX * 0.5f;
	const float Top = Canvas->ClipY * 0.2f;
	DrawRect(FLinearColor(HudInk), 0, 0, Canvas->ClipX, Canvas->ClipY);
	const double Since = FPlatformTime::Seconds() - Run->GetResultsRealTime();
	const double Shown = R.Score * FMath::Clamp(Since / 0.8, 0.0, 1.0); // the score counts up
	Text(HudNumber(static_cast<int64>(Shown)), Cx, Top, HudChalk, 3.5f, 0.5f);
	Text(R.bNewBest ? FString(TEXT("NEW BEST")) : FString::Printf(TEXT("BEST  %s"), *HudNumber(R.Best)), Cx, Top + 110.f * S, R.bNewBest ? HudEmerald : HudGrey, 1.3f, 0.5f);
	const TArray<FString> Lines = {
		FString::Printf(TEXT("WAVE  %d"), R.Wave),
		FString::Printf(TEXT("KILLS  %d"), R.Kills),
		FString::Printf(TEXT("PARRIES  %d"), R.Parries),
		FString::Printf(TEXT("PEAK COMBO  x%.1f"), R.PeakCombo),
		FString::Printf(TEXT("PEAK RAGE  x%.0f"), R.PeakRage),
	};
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		Text(Lines[Index], Cx, Top + (190.f + Index * 42.f) * S, HudChalk, 1.1f, 0.5f);
	}
	if (R.bAssisted)
	{
		Text(TEXT("ASSISTS ON: KEPT AS A SEPARATE BEST"), Cx, Top + 410.f * S, HudGrey, 0.9f, 0.5f);
	}
	if (Since > 0.6)
	{
		const bool bPulse = FMath::Frac(FPlatformTime::Seconds()) < 0.7;
		const AGPPlayerController* Controller = Cast<AGPPlayerController>(GetOwningPlayerController());
		const bool bPad = Controller && Controller->IsUsingPad();
		const FString Fire = Controller ? Controller->PromptKey(GP::Bindings::EAction::Fire) : FString(TEXT("FIRE"));
		Text(FString::Printf(TEXT("%s  -  GO AGAIN"), *Fire), Cx, Canvas->ClipY * 0.8f, bPulse ? HudAzure : HudChalk, 1.6f, 0.5f);
		const FString Back = bPad && Controller ? Controller->KeyLabel(TEXT("Gamepad_Special_Right")) : FString(TEXT("ESC"));
		Text(FString::Printf(TEXT("%s  -  TITLE"), *Back), Cx, Canvas->ClipY * 0.8f + 50.f * S, HudGrey, 0.9f, 0.5f);
	}
}

// ---- Menus, content note, opening ----

void AGPHUD::DrawTitleLogo(float CenterY)
{
	// Markus's hand-lettered logo when it exists; until then the name in chalk with a crimson ampersand.
	const float S = UiScale();
	const float Cx = Canvas->ClipX * 0.5f;
	if (UTexture2D* Logo = HudArt(6))
	{
		const float H = 190.f * S;
		const float W = H * Logo->GetSizeX() / FMath::Max(1, Logo->GetSizeY());
		DrawTexture(Logo, Cx - W * 0.5f, CenterY - H * 0.35f, W, H, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Translucent);
		return;
	}
	// Centred as a whole: the two words are different widths, so centring the ampersand is not enough.
	UFont* Font = HudFont(true);
	if (!Font)
	{
		return;
	}
	const TCHAR* const Words[3] = {TEXT("GUN"), TEXT("&"), TEXT("PARRY")};
	const float Gap = 26.f * S;
	float Widths[3], Total = 2.f * Gap, H = 0.f;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Canvas->TextSize(Font, Words[Index], Widths[Index], H, 3.f * S, 3.f * S);
		Total += Widths[Index];
	}
	float X = Cx - Total * 0.5f;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Text(Words[Index], X, CenterY, Index == 1 ? HudCrimson : HudChalk, 3.f, 0.f);
		X += Widths[Index] + Gap;
	}
}

void AGPHUD::DrawMenu()
{
	const AGPPlayerController* Controller = Cast<AGPPlayerController>(GetOwningPlayerController());
	if (!Controller)
	{
		return;
	}
	const float S = UiScale();
	const float Cx = Canvas->ClipX * 0.5f;
	const EGPScreen Screen = Controller->GetScreen();
	const bool bSettings = Screen == EGPScreen::Settings || Screen == EGPScreen::Controls || Screen == EGPScreen::Display;
	if (Screen == EGPScreen::Display)
	{
		// A live view of the arena on the right, so brightness, quality and render scale show as they change.
		const float L = FMath::Max(Cx + 380.f * S, Canvas->ClipX * 0.66f);
		const float R = Canvas->ClipX - 40.f * S;
		const float T = Canvas->ClipY * 0.17f;
		const float B = Canvas->ClipY * 0.80f;
		DrawRect(FLinearColor(HudInk), 0, 0, Canvas->ClipX, T);
		DrawRect(FLinearColor(HudInk), 0, B, Canvas->ClipX, Canvas->ClipY - B);
		DrawRect(FLinearColor(HudInk), 0, T, L, B - T);
		DrawRect(FLinearColor(HudInk), R, T, Canvas->ClipX - R, B - T);
		const float Edge = FMath::Max(1.f, 2.f * S);
		DrawRect(FLinearColor(HudGrey), L - Edge, T - Edge, R - L + 2.f * Edge, Edge);
		DrawRect(FLinearColor(HudGrey), L - Edge, B, R - L + 2.f * Edge, Edge);
		DrawRect(FLinearColor(HudGrey), L - Edge, T, Edge, B - T);
		DrawRect(FLinearColor(HudGrey), R, T, Edge, B - T);
		Text(TEXT("LIVE VIEW"), L, T - 26.f * S, HudGrey, 0.55f, 0.f);
	}
	else
	{
		DrawRect(FLinearColor(HudInk), 0, 0, Canvas->ClipX, Canvas->ClipY);
	}
	float Y = Canvas->ClipY * (bSettings ? 0.08f : 0.18f);
	if (Screen == EGPScreen::Title)
	{
		DrawTitleLogo(Y);
		const UGPProfile* Profile = GetGameInstance()->GetSubsystem<UGPProfile>();
		if (Profile && Profile->Records.Best > 0)
		{
			Text(FString::Printf(TEXT("BEST  %s"), *HudNumber(Profile->Records.Best)), Cx, Y + 120.f * S, HudGrey, 1.f, 0.5f);
		}
		Text(TEXT("© 2026–2027 Cinqic. All rights reserved."), Cx, Canvas->ClipY - 50.f * S, HudGrey, 0.7f, 0.5f);
	}
	else
	{
		Text(Controller->GetMenuTitle(), Cx, Y, HudChalk, 2.f, 0.5f);
	}
	const TArray<FGPMenuItem> Items = Controller->GetMenuItems();
	Y = Canvas->ClipY * (bSettings ? 0.17f : 0.45f);
	if (AGPPlayerController::IsPage(Screen))
	{
		// An information page: label on the left of the centre line, value on the right; a line
		// with no value is a centred heading or note. BACK sits below.
		const TArray<FGPPageLine> Lines = Controller->GetPageLines();
		const float LineStep = 38.f * S;
		float LineY = Canvas->ClipY * 0.3f; // below the title
		for (const FGPPageLine& Line : Lines)
		{
			if (Line.Right.IsEmpty())
			{
				LineY += Line.bDim ? 0.f : 12.f * S;
				Text(Line.Left, Cx, LineY, Line.bDim ? HudGrey : HudChalk, Line.bDim ? 0.7f : 0.95f, 0.5f);
			}
			else
			{
				Text(Line.Left, Cx - 20.f * S, LineY, Line.bDim ? HudGrey : HudChalk, 0.8f, 1.f);
				Text(Line.Right, Cx + 20.f * S, LineY, Line.bDim ? HudGrey : HudEmerald, 0.8f, 0.f);
			}
			LineY += LineStep;
		}
		Y = FMath::Max(LineY + 30.f * S, Canvas->ClipY * 0.84f);
	}
	const float Step = (bSettings ? 32.f : 56.f) * S; // settings and controls: 23 lines fit above the footnote
	// The binding rows sit a little lower, under their column headings.
	int32 FirstBinding = Items.Num();
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		FirstBinding = Items[Index].Value2.IsEmpty() ? FirstBinding : FMath::Min(FirstBinding, Index);
	}
	const float Gap = 26.f * S;
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		const bool bSelected = Index == Controller->GetSelection();
		const float RowY = Y + Index * Step + (Index >= FirstBinding ? Gap : 0.f);
		const FColor Color = bSelected ? HudAzure : HudChalk;
		const float Size = bSettings ? 1.0f : 1.4f;
		if (Items[Index].Value.IsEmpty())
		{
			Text(Items[Index].Label, Cx, RowY, Color, Size, 0.5f);
		}
		else
		{
			Text(Items[Index].Label, Cx - 20.f * S, RowY, Color, Size, 1.f);
			if (!Items[Index].Value2.IsEmpty())
			{
				// A binding row: keyboard & mouse, then the controller, in two columns.
				Text(Items[Index].Value, Cx + 20.f * S, RowY, Color, Size, 0.f);
				Text(Items[Index].Value2, Cx + 260.f * S, RowY, Color, Size, 0.f);
			}
			else
			{
				Text(bSelected ? FString::Printf(TEXT("<  %s  >"), *Items[Index].Value) : Items[Index].Value, Cx + 20.f * S, RowY, Color, Size, 0.f);
			}
		}
	}
	if (Screen == EGPScreen::Settings)
	{
		Text(TEXT("ASSISTS KEEP THEIR OWN BEST SCORE"), Cx, Canvas->ClipY - 60.f * S, HudGrey, 0.8f, 0.5f);
	}
	else if (Screen == EGPScreen::Display)
	{
		const FString Note = Controller->GetDisplayNote();
		Text(Note.IsEmpty() ? FString(TEXT("NO PRESET EVER TURNS OFF EYE GLOWS, WIND-UPS OR THE FIVE COLORS")) : Note, Cx, Canvas->ClipY - 60.f * S,
			Controller->IsDisplayPending() ? HudAzure : HudGrey, 0.8f, 0.5f);
	}
	else if (Screen == EGPScreen::Controls)
	{
		// Waiting for a key, or the last change (a swap is the conflict warning, in crimson).
		const FString Note = Controller->GetControlsNote();
		const bool bWarn = Note.Contains(TEXT(" WAS ON ")) || Note.Contains(TEXT("CAN'T")) || Note.Contains(TEXT("ALWAYS"));
		if (FirstBinding < Items.Num())
		{
			// Column headings in the gap above the first binding row.
			const float HeadY = Y + FirstBinding * Step + 6.f * S;
			Text(TEXT("KEYBOARD & MOUSE"), Cx + 20.f * S, HeadY, HudGrey, 0.55f, 0.f);
			Text(TEXT("CONTROLLER"), Cx + 260.f * S, HeadY, HudGrey, 0.55f, 0.f);
		}
		Text(Note.IsEmpty() ? FString(TEXT("CONFIRM A ROW, THEN PRESS THE NEW KEY OR BUTTON")) : Note, Cx, Canvas->ClipY - 60.f * S,
			Controller->IsCapturing() ? HudAzure : bWarn ? HudCrimson : HudGrey, 0.8f, 0.5f);
	}
}

void AGPHUD::DrawContentNote()
{
	// Appendix D's first-launch note, with two equally prominent buttons.
	const float S = UiScale();
	const float Cx = Canvas->ClipX * 0.5f;
	DrawRect(FLinearColor(HudInk), 0, 0, Canvas->ClipX, Canvas->ClipY);
	Text(TEXT("BEFORE YOU BEGIN"), Cx, Canvas->ClipY * 0.2f, HudChalk, 1.8f, 0.5f);
	const TCHAR* const Lines[] = {
		TEXT("The opening of Gun & Parry implies a suicide and shows smoking."),
		TEXT("The act itself is not shown. You can skip it now, at any time while it plays,"),
		TEXT("and watch it later from Extras."),
		TEXT(""),
		TEXT("If you are struggling, you are not alone. Free, confidential support is available:"),
		TEXT("findahelpline.com lists helplines in your country."),
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Lines); ++Index)
	{
		Text(Lines[Index], Cx, Canvas->ClipY * 0.32f + Index * 34.f * S, HudChalk, 0.9f, 0.5f);
	}
	const AGPPlayerController* Controller = Cast<AGPPlayerController>(GetOwningPlayerController());
	const int32 Selected = Controller ? Controller->GetSelection() : 0;
	Text(TEXT("PLAY OPENING"), Cx - 200.f * S, Canvas->ClipY * 0.72f, Selected == 0 ? HudAzure : HudChalk, 1.4f, 0.5f);
	Text(TEXT("SKIP TO GAME"), Cx + 200.f * S, Canvas->ClipY * 0.72f, Selected == 1 ? HudAzure : HudChalk, 1.4f, 0.5f);
	Text(TEXT("UP / DOWN TO CHOOSE"), Cx, Canvas->ClipY * 0.72f + 60.f * S, HudGrey, 0.7f, 0.5f);
}

void AGPHUD::DrawOpening()
{
	// A placeholder for the six drawn stills (section 3), in the colors' first roles: a red ember,
	// a blue sky, and the green of the other Shadows' world. Text in chalk; no voice.
	const AGPPlayerController* Controller = Cast<AGPPlayerController>(GetOwningPlayerController());
	if (!Controller)
	{
		return;
	}
	const float S = UiScale();
	const float W = Canvas->ClipX, H = Canvas->ClipY, Cx = W * 0.5f;
	const int32 Card = Controller->GetOpeningCard();
	const float A = Controller->GetOpeningCardAlpha();
	DrawRect(FLinearColor(HudInk), 0, 0, W, H);
	const float Horizon = H * 0.58f;
	if (UTexture2D* Still = HudArt(Card))
	{
		// A drawn still: it fills the height (16:9 art, ink at the sides of wider screens) and drifts
		// slowly closer while its line is shown (section 3's "slow camera drift").
		const float Zoom = 1.f + 0.04f * A;
		const float SH = H * Zoom;
		const float SW = SH * Still->GetSizeX() / FMath::Max(1, Still->GetSizeY());
		DrawTexture(Still, Cx - SW * 0.5f, (H - SH) * 0.5f, SW, SH, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Opaque);
	}
	else if (Card <= 2)
	{
		// The rooftop: a flat blue sky, the roof edge in chalk, the figure's silhouette.
		DrawRect(FLinearColor(HudAzure), 0, 0, W, Horizon);
		DrawLine(0, Horizon, W, Horizon, FLinearColor(HudChalk), 3.f * S);
		const float Fx = W * 0.62f, FigH = 220.f * S;
		const float Lean = Card == 2 ? A * 0.25f : 0.f;
		DrawRect(FLinearColor(HudInk), Fx - 22.f * S + Lean * FigH, Horizon - FigH, 44.f * S, FigH);
		DrawRect(FLinearColor(HudInk), Fx - 18.f * S + Lean * FigH * 1.2f, Horizon - FigH - 46.f * S, 36.f * S, 46.f * S);
		// The ember: at his lips, flaring on the inhale, then falling and dying to grey.
		FVector2D Ember(Fx + 20.f * S + Lean * FigH * 1.2f, Horizon - FigH - 18.f * S);
		float Size = 6.f * S;
		FColor Color = HudCrimson;
		if (Card == 1)
		{
			Size *= 1.f + 0.6f * FMath::Max(0.f, FMath::Sin(A * PI));
		}
		if (Card == 2)
		{
			Ember.Y += A * (H - Ember.Y);
			Color = A > 0.5f ? HudGrey : HudCrimson;
		}
		DrawRect(FLinearColor(Color), Ember.X - Size * 0.5f, Ember.Y - Size * 0.5f, Size, Size);
	}
	else if (Card == 3 || Card == 5)
	{
		// Black, and two azure eyes slash open.
		const float Open = FMath::Clamp((A - 0.25f) * 4.f, 0.f, 1.f);
		DrawRect(FLinearColor(HudAzure), Cx - 90.f * S, H * 0.42f, 60.f * S * Open, 8.f * S);
		DrawRect(FLinearColor(HudAzure), Cx + 30.f * S, H * 0.42f, 60.f * S * Open, 8.f * S);
	}
	else if (Card == 4)
	{
		// Stone walls in white ink; red and green eyes open in the dark; one of each under an arch.
		for (int32 Index = 0; Index < 7; ++Index)
		{
			const float X = W * (0.1f + 0.13f * Index);
			DrawLine(X, H * 0.15f, X + 30.f * S, H * 0.85f, FLinearColor(HudChalk), 2.f * S);
		}
		const int32 Pairs = static_cast<int32>(A * 10.f);
		for (int32 Index = 0; Index < Pairs; ++Index)
		{
			const float X = W * (0.12f + 0.075f * Index), Y = H * (0.3f + 0.08f * ((Index * 7) % 5));
			const FColor Eye = Index % 3 == 1 ? HudEmerald : HudCrimson;
			DrawRect(FLinearColor(Eye), X, Y, 16.f * S, 4.f * S);
			DrawRect(FLinearColor(Eye), X + 26.f * S, Y, 16.f * S, 4.f * S);
		}
		DrawRect(FLinearColor(HudCrimson), Cx - 40.f * S, H * 0.25f, 22.f * S, 5.f * S);
		DrawRect(FLinearColor(HudEmerald), Cx + 18.f * S, H * 0.25f, 22.f * S, 5.f * S);
	}
	const float TextAlpha = FMath::Clamp(A * 4.f, 0.f, 1.f);
	if (TextAlpha > 0.1f)
	{
		// Wrap the line to the screen.
		TArray<FString> Words;
		FString(HudOpening[Card]).ParseIntoArray(Words, TEXT(" "));
		TArray<FString> Lines;
		FString Line;
		for (const FString& Word : Words)
		{
			if (Line.Len() + Word.Len() > 60)
			{
				Lines.Add(Line);
				Line.Reset();
			}
			Line += (Line.IsEmpty() ? TEXT("") : TEXT(" ")) + Word;
		}
		Lines.Add(Line);
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			Text(Lines[Index], Cx, H * 0.78f + Index * 38.f * S, HudChalk, Card == 5 ? 2.f : 1.1f, 0.5f);
		}
	}
	const float Hold = Controller->GetSkipHold();
	const FString SkipKey = Controller->IsUsingPad() ? Controller->KeyLabel(TEXT("Gamepad_FaceButton_Bottom")) : FString(TEXT("ENTER"));
	Text(Hold > 0.f ? FString::Printf(TEXT("SKIPPING %.0f%%"), Hold * 100.f) : FString::Printf(TEXT("HOLD %s TO SKIP"), *SkipKey), W - 40.f * S, H - 50.f * S, HudGrey, 0.7f, 1.f);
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
		float W = 0.f, H = 0.f;
		if (UFont* Font = HudFont(false))
		{
			Canvas->TextSize(Font, Line, W, H, 0.9f * S, 0.9f * S);
		}
		DrawRect(FLinearColor(HudInk), Canvas->ClipX * 0.5f - W * 0.5f - 12.f * S, Y - 2.f * S, W + 24.f * S, H + 4.f * S);
		Text(Line, Canvas->ClipX * 0.5f, Y, Caption.bThreat ? HudCrimson : HudChalk, 0.9f, 0.5f);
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
	DrawRect(FLinearColor(HudInk), X, Y, Width, LineHeight * Lines.Num() + Pad * 2.f);
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		Canvas->SetDrawColor(Index == 0 ? HudAzure : HudChalk);
		Canvas->DrawText(Font, Lines[Index], X + Pad, Y + Pad + LineHeight * Index, Scale, Scale);
	}
}
