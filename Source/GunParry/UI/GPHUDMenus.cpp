// Copyright 2026-2027 Cinqic. All rights reserved.

// The menus, results, content note and opening (section 16). Everything sits on a panel of ink with a
// torn edge down the left of the picture, over the Undercroft (AGPStage) or the frozen game.

#include "UI/GPHUD.h"

#include "Audio/GPAudio.h"
#include "Combat/GPHealthComponent.h"
#include "Director/GPDirectorSubsystem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Player/GPCharacter.h"
#include "Player/GPPlayerController.h"
#include "Run/GPRunSubsystem.h"
#include "Save/GPProfile.h"
#include "UI/GPHUDStyle.h"

using GPHud::EBrush;
using GPHud::EFace;

namespace
{
	// The Outline's story, exactly, split across the opening's six shots (section 3).
	const TCHAR* const HudOpening[] = {
		TEXT("A faceless man once stood upon the edge of a rooftop, a lone cigarette held between his lips."),
		TEXT("With his gaze fixed upon the heavens, he drew one final breath of smoke before lowering his head."),
		TEXT("He cast aside his cigarette, closed his eyes, and surrendered himself to gravity."),
		TEXT("Yet death was not his end."),
		TEXT("When he awoke, he was but a Shadow, surrounded by others of his kind. Bereft of speech and ignorant of the purpose behind his existence, he found within himself a single, inexplicable desire."),
		TEXT("To fight."),
	};

	constexpr float MenuEdge = 210.f; // how far the torn edge reaches past the panel, at 1080p
}

void AGPHUD::Panel(float X)
{
	const float Edge = MenuEdge * Canvas->ClipY / 1080.f;
	DrawRect(FLinearColor(GPHud::Ink), 0.f, 0.f, X + 1.f, Canvas->ClipY);
	Paint(EBrush::Edge, X, 0.f, Edge, Canvas->ClipY, GPHud::Ink);
}

FBox2D AGPHUD::Entry(const FString& Label, float X, float Y, float Pixels, bool bChosen, float Grow, float PanelX)
{
	const float H = Pixels * 1.36f;
	if (bChosen)
	{
		// The brush goes down behind the chosen entry, left to right, and the word turns to ink.
		// The stroke's last fifth runs dry, so a long word needs a longer one to stay on wet ink.
		const float Word = TypeWidth(Label, Pixels, EFace::Display, 30.f);
		const float W = FMath::Max(Word + Pixels * 2.4f, (Word + Pixels * 1.1f) / 0.78f) * (0.35f + 0.65f * Grow);
		Paint(EBrush::Stroke, X - Pixels * 0.75f, Y - Pixels * 0.04f, W, H + Pixels * 0.10f, GPHud::Azure);
	}
	Type(Label, X + (bChosen ? 6.f * Grow * Pixels / 40.f : 0.f), Y, Pixels, bChosen ? GPHud::Ink : GPHud::Chalk, EFace::Display, 0.f, 30.f);
	return FBox2D(FVector2D(0.0, Y - Pixels * 0.08f), FVector2D(PanelX, Y + H));
}

void AGPHUD::KeyHints(float X, float Y, float S, bool bAdjust, bool bBack)
{
	const AGPPlayerController* Controller = Cast<AGPPlayerController>(GetOwningPlayerController());
	const bool bPad = Controller && Controller->IsUsingPad();
	TArray<TPair<FString, FString>> Hints;
	Hints.Add({bPad ? Controller->KeyLabel(TEXT("Gamepad_FaceButton_Bottom")) : FString(TEXT("ENTER")), TEXT("CHOOSE")});
	if (bAdjust)
	{
		Hints.Add({TEXT("LEFT / RIGHT"), TEXT("CHANGE")});
	}
	if (bBack)
	{
		Hints.Add({bPad ? Controller->KeyLabel(TEXT("Gamepad_FaceButton_Right")) : FString(TEXT("ESC")), TEXT("BACK")});
	}
	const float P = 15.f * S;
	for (const TPair<FString, FString>& Hint : Hints)
	{
		Type(Hint.Key, X, Y, P, GPHud::Pale, EFace::Sans, 0.f, 80.f);
		X += TypeWidth(Hint.Key, P, EFace::Sans, 80.f) + 9.f * S;
		Type(Hint.Value, X, Y, P, GPHud::Grey, EFace::Sans, 0.f, 80.f);
		X += TypeWidth(Hint.Value, P, EFace::Sans, 80.f) + 34.f * S;
	}
}

void AGPHUD::DrawTitleLogo(float X, float Y, float S)
{
	// Markus's hand-lettered logo when it exists; until then the name in chalk with a crimson ampersand.
	if (UTexture2D* Logo = GPHud::Art(6))
	{
		const float W = 520.f * S;
		const float H = W * Logo->GetSizeY() / FMath::Max(1, Logo->GetSizeX());
		DrawTexture(Logo, X, Y, W, H, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Translucent);
		return;
	}
	const float P = 132.f * S;
	Type(TEXT("GUN"), X - 6.f * S, Y, P, GPHud::Chalk, EFace::Display, 0.f, 10.f);
	Type(TEXT("&"), X + TypeWidth(TEXT("GUN"), P, EFace::Display, 10.f) + 22.f * S, Y, P, GPHud::Crimson, EFace::Display);
	Type(TEXT("PARRY"), X - 6.f * S, Y + P * 0.96f, P, GPHud::Chalk, EFace::Display, 0.f, 10.f);
}

void AGPHUD::DrawMenu()
{
	AGPPlayerController* Controller = Cast<AGPPlayerController>(GetOwningPlayerController());
	if (!Controller)
	{
		return;
	}
	const EGPScreen Screen = Controller->GetScreen();
	const bool bList = Screen == EGPScreen::Settings || Screen == EGPScreen::Controls || Screen == EGPScreen::Display;
	const bool bPage = AGPPlayerController::IsPage(Screen);
	const float H = Canvas->ClipY;
	const float Base = H / 1080.f;
	// Menus follow the HUD scale only as far as they still fit.
	const float S = Base * (bList || bPage ? 1.f : FMath::Clamp(UiScale() / FMath::Max(0.01f, Base), 0.85f, 1.15f));
	const FBox2D Safe = SafeArea();
	const float SafeW = static_cast<float>(Safe.GetSize().X);
	const double RealNow = FPlatformTime::Seconds();
	const float In = GPHud::Ease(Controller->GetScreenRealTime(), 0.22, RealNow);
	const float Grow = GPHud::Ease(Controller->GetSelectionRealTime(), 0.14, RealNow);
	const float PanelX = static_cast<float>(Safe.Min.X) + SafeW * (bList ? 0.545f : bPage ? 0.56f : 0.335f);
	const float X = static_cast<float>(Safe.Min.X) + 96.f * Base - 46.f * Base * (1.f - In); // the words slide in with the panel

	if (Controller->InPauseMenus())
	{
		// The fight stands still behind a layer of hatching.
		Hatch(0.f, 0.f, Canvas->ClipX, H, GPHud::Ink);
	}
	Panel(PanelX);

	const TArray<FGPMenuItem> Items = Controller->GetMenuItems();
	const int32 Selection = Controller->GetSelection();
	TArray<FBox2D> Rows, Sliders;
	Rows.SetNum(Items.Num());
	Sliders.SetNum(Items.Num());
	const float Foot = H - 70.f * S;
	FString Note = Items.IsValidIndex(Selection) ? Items[Selection].Help : FString();
	FColor NoteColor = GPHud::Pale;

	// The heading, and what is particular to each screen.
	float Y = 0.f;
	if (Screen == EGPScreen::Title)
	{
		DrawTitleLogo(X, H * 0.095f, S);
		const UGPProfile* Profile = GetGameInstance()->GetSubsystem<UGPProfile>();
		if (Profile && Profile->Records.Best > 0)
		{
			Type(TEXT("BEST"), X, H * 0.095f + 292.f * S, 17.f * S, GPHud::Grey, EFace::Sans, 0.f, 160.f);
			Type(GPHud::Number(Profile->Records.Best), X + 74.f * S, H * 0.095f + 282.f * S, 27.f * S, GPHud::Chalk, EFace::Display, 0.f, 40.f);
		}
		Type(TEXT("\u00A9 2026\u20132027 Cinqic. All rights reserved."), X, H - 27.f * S, 13.f * S, GPHud::Grey, EFace::Sans, 0.f, 20.f);
		Y = H * 0.47f;
	}
	else
	{
		Type(Controller->GetMenuTitle(), X - 3.f * S, bList ? 34.f * S : H * 0.105f, (bList ? 58.f : 82.f) * S, GPHud::Chalk, EFace::Display, 0.f, 20.f);
		Y = H * 0.32f;
	}

	if (bPage)
	{
		float LineY = H * 0.225f;
		Y = H - 168.f * S;
		// The credits close up when there are many, so they always end above BACK.
		int32 Names = 0;
		float Rest = 0.f;
		for (const FGPPageLine& Line : Controller->GetPageLines())
		{
			Names += Line.Right.IsEmpty() ? 0 : 1;
			Rest += Line.Right.IsEmpty() ? (Line.bDim ? 23.f : 54.f) * S : 0.f;
		}
		const float NameStep = FMath::Min(59.f * S, (Y - 24.f * S - LineY - Rest) / FMath::Max(1, Names));
		for (const FGPPageLine& Line : Controller->GetPageLines())
		{
			if (Screen == EGPScreen::Lore)
			{
				Type(Line.Left, X, LineY, 22.f * S, GPHud::Chalk, EFace::Sans, 0.f, 10.f);
				LineY += (Line.Left.IsEmpty() ? 24.f : 39.f) * S;
			}
			else if (Line.Right.IsEmpty())
			{
				LineY += Line.bDim ? 0.f : 16.f * S;
				Type(Line.Left, X, LineY, (Line.bDim ? 14.f : 19.f) * S, Line.bDim ? GPHud::Grey : GPHud::Pale, EFace::Sans, 0.f, Line.bDim ? 20.f : 120.f);
				LineY += (Line.bDim ? 23.f : 38.f) * S;
			}
			else if (Screen == EGPScreen::Credits)
			{
				// Who, under what: some of these names are long.
				Type(Line.Left, X, LineY, 14.f * S, GPHud::Grey, EFace::Sans, 0.f, 90.f);
				Type(Line.Right, X, LineY + 19.f * S, 20.f * S, GPHud::Chalk, EFace::Sans);
				LineY += NameStep;
			}
			else
			{
				const bool bLarge = Screen == EGPScreen::Leaderboard && !Line.bDim;
				Type(Line.Left, X, LineY + (bLarge ? 14.f * S : 0.f), 20.f * S, Line.bDim ? GPHud::Grey : GPHud::Chalk, EFace::Sans, 0.f, 20.f);
				Type(Line.Right, X + 330.f * S, LineY, (bLarge ? 40.f : 20.f) * S, Line.bDim ? GPHud::Grey : bLarge ? GPHud::Chalk : GPHud::Emerald, bLarge ? EFace::Display : EFace::Sans);
				LineY += (bLarge ? 62.f : 38.f) * S;
			}
		}
	}

	if (bList)
	{
		// Settings: a label, then a slider, a choice, or a key for each device. The rows close up if
		// there are many, so the whole list is always on screen.
		float Units = 0.f;
		for (int32 Index = 0; Index < Items.Num(); ++Index)
		{
			Units += 1.f + (Items[Index].Group.IsEmpty() ? 0.f : 1.05f);
		}
		const float Top = 122.f * S;
		const float Step = FMath::Min(43.f * S, (Foot - 62.f * S - Top) / FMath::Max(1.f, Units));
		const float P = FMath::Min(22.f * S, Step * 0.62f);
		const float ValueX = X + 372.f * S, PadX = X + 640.f * S;
		Y = Top;
		for (int32 Index = 0; Index < Items.Num(); ++Index)
		{
			const FGPMenuItem& Item = Items[Index];
			const bool bChosen = Index == Selection;
			if (!Item.Group.IsEmpty())
			{
				Y += Step * 0.36f;
				Type(Item.Group, X, Y, P * 0.72f, GPHud::Grey, EFace::Sans, 0.f, 200.f);
				if (!Item.Value2.IsEmpty())
				{
					Type(TEXT("KEYBOARD & MOUSE"), ValueX, Y, P * 0.72f, GPHud::Grey, EFace::Sans, 0.f, 120.f);
					Type(TEXT("CONTROLLER"), PadX, Y, P * 0.72f, GPHud::Grey, EFace::Sans, 0.f, 120.f);
				}
				Y += Step * 0.69f;
			}
			const float TextY = Y + (Step - P * 1.36f) * 0.5f;
			if (bChosen)
			{
				const float W = (TypeWidth(Item.Label, P, EFace::Sans, 20.f) + 74.f * S) * (0.35f + 0.65f * Grow);
				Paint(EBrush::Stroke, X - 20.f * S, Y + 1.f * S, W, Step - 1.f * S, GPHud::Azure);
			}
			Type(Item.Label, X, TextY, P, bChosen ? GPHud::Ink : GPHud::Chalk, EFace::Sans, 0.f, 20.f);
			const FColor ValueColor = bChosen ? GPHud::Azure : Item.bOff ? GPHud::Grey : GPHud::Chalk;
			if (Item.Slider >= 0.f)
			{
				const float TrackW = 230.f * S, TrackH = FMath::Max(2.f, 4.f * S), Mid = Y + Step * 0.5f;
				const float At = ValueX + TrackW * FMath::Clamp(Item.Slider, 0.f, 1.f);
				DrawRect(FLinearColor(GPHud::Grey), ValueX, Mid - TrackH * 0.5f, TrackW, TrackH);
				DrawRect(FLinearColor(ValueColor), ValueX, Mid - TrackH, At - ValueX, TrackH * 2.f);
				DrawRect(FLinearColor(ValueColor), At - 4.f * S, Mid - 10.f * S, 8.f * S, 20.f * S);
				Type(Item.Value, ValueX + TrackW + 24.f * S, TextY, P, ValueColor, EFace::Sans);
				Sliders[Index] = FBox2D(FVector2D(ValueX, Y), FVector2D(ValueX + TrackW, Y + Step));
			}
			else if (!Item.Value.IsEmpty())
			{
				if (!Item.Value2.IsEmpty())
				{
					Type(Item.Value, ValueX, TextY, P, ValueColor, EFace::Sans);
					Type(Item.Value2, PadX, TextY, P, ValueColor, EFace::Sans);
				}
				else
				{
					Type(Item.Value, ValueX, TextY, P, ValueColor, EFace::Sans);
					if (bChosen)
					{
						const float Beat = 3.f * S * FMath::Sin(static_cast<float>(FMath::Fmod(RealNow, 100.0)) * 6.f);
						Type(TEXT("<"), ValueX - 26.f * S - Beat, TextY, P, GPHud::Azure, EFace::Sans);
						Type(TEXT(">"), ValueX + TypeWidth(Item.Value, P, EFace::Sans) + 12.f * S + Beat, TextY, P, GPHud::Azure, EFace::Sans);
					}
				}
			}
			Rows[Index] = FBox2D(FVector2D(0.0, Y), FVector2D(PanelX, Y + Step));
			Y += Step;
		}
		if (Screen == EGPScreen::Controls && !Controller->GetControlsNote().IsEmpty())
		{
			// Waiting for a key, or the last change (a swap is the conflict warning, in crimson).
			Note = Controller->GetControlsNote();
			const bool bWarn = Note.Contains(TEXT(" WAS ON ")) || Note.Contains(TEXT("CAN'T")) || Note.Contains(TEXT("ALWAYS"));
			NoteColor = Controller->IsCapturing() ? GPHud::Azure : bWarn ? GPHud::Crimson : GPHud::Pale;
		}
		else if (Screen == EGPScreen::Display && !Controller->GetDisplayNote().IsEmpty())
		{
			Note = Controller->GetDisplayNote();
			NoteColor = Controller->IsDisplayPending() ? GPHud::Azure : GPHud::Pale;
		}
		DrawRect(FLinearColor(GPHud::Grey), X, Foot - 50.f * S, 60.f * S, FMath::Max(1.f, 2.f * S));
		Type(Note, X, Foot - 38.f * S, 17.f * S, NoteColor, EFace::Sans, 0.f, 20.f);
	}
	else
	{
		const float P = 40.f * S, Step = 66.f * S;
		for (int32 Index = 0; Index < Items.Num(); ++Index)
		{
			// Each entry arrives a moment after the one above it.
			const float Late = GPHud::Ease(Controller->GetScreenRealTime() + 0.035 * Index, 0.24, RealNow);
			Rows[Index] = Entry(Items[Index].Label, X - 40.f * S * (1.f - Late), Y, P, Index == Selection, Grow, PanelX);
			Y += Step;
		}
		if (Screen == EGPScreen::Paused)
		{
			// The run so far.
			const UGPRunSubsystem* Run = GetWorld()->GetSubsystem<UGPRunSubsystem>();
			const UGPDirectorSubsystem* Director = GetWorld()->GetSubsystem<UGPDirectorSubsystem>();
			if (Run && Director && Run->GetPhase() == EGPRunPhase::Playing)
			{
				const TPair<FString, FString> Facts[] = {
					{TEXT("WAVE"), FString::FromInt(Director->GetCurrentWave())}, {TEXT("SCORE"), GPHud::Number(Run->GetScore().GetScore())},
					{TEXT("KILLS"), FString::FromInt(Run->Stats.Kills)}, {TEXT("PARRIES"), FString::FromInt(Run->Stats.Parries)}};
				float FactX = X;
				const float FactY = H * 0.70f;
				DrawRect(FLinearColor(GPHud::Grey), X, FactY - 18.f * S, 60.f * S, FMath::Max(1.f, 2.f * S));
				for (const TPair<FString, FString>& Fact : Facts)
				{
					const float W = FMath::Max(TypeWidth(Fact.Value, 32.f * S, EFace::Display), TypeWidth(Fact.Key, 14.f * S, EFace::Sans, 120.f));
					Type(Fact.Key, FactX, FactY, 14.f * S, GPHud::Grey, EFace::Sans, 0.f, 120.f);
					Type(Fact.Value, FactX, FactY + 20.f * S, 32.f * S, GPHud::Chalk, EFace::Display);
					FactX += W + 36.f * S;
				}
			}
		}
		if (!Note.IsEmpty())
		{
			// One or two lines: the panel is narrow here.
			TArray<FString> Words, Lines;
			Note.ParseIntoArray(Words, TEXT(" "));
			FString Line;
			for (const FString& Word : Words)
			{
				const FString Longer = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
				if (!Line.IsEmpty() && TypeWidth(Longer, 17.f * S, EFace::Sans, 20.f) > PanelX - X)
				{
					Lines.Add(Line);
					Line = Word;
				}
				else
				{
					Line = Longer;
				}
			}
			Lines.Add(Line);
			for (int32 Index = 0; Index < Lines.Num(); ++Index)
			{
				Type(Lines[Index], X, Foot - (24.f * (Lines.Num() - Index) + 14.f) * S, 17.f * S, NoteColor, EFace::Sans, 0.f, 20.f);
			}
		}
	}
	KeyHints(X, Foot + 8.f * S, S, bList, Screen != EGPScreen::Title);
	Controller->SetMenuBoxes(Rows, Sliders);
}

void AGPHUD::DrawResults()
{
	const UGPRunSubsystem* Run = GetWorld() ? GetWorld()->GetSubsystem<UGPRunSubsystem>() : nullptr;
	if (!Run || Run->GetPhase() != EGPRunPhase::Results)
	{
		ResultRowsShown = 0;
		return;
	}
	const FGPResults& R = Run->GetResults();
	const float S = Canvas->ClipY / 1080.f;
	const float H = Canvas->ClipY;
	const FBox2D Safe = SafeArea();
	const double RealNow = FPlatformTime::Seconds();
	const double Start = Run->GetResultsRealTime();
	const double Since = RealNow - Start;

	// The ink runs in from the left over the room he fell in; then the account of the run, line by line.
	const float In = GPHud::Ease(Start, 0.3, RealNow);
	const float PanelX = static_cast<float>(Safe.Min.X + Safe.GetSize().X * 0.52);
	Hatch(0.f, 0.f, Canvas->ClipX, H, GPHud::Ink);
	Panel(FMath::Lerp(-MenuEdge * S, PanelX, In));
	if (In < 0.6f)
	{
		return;
	}
	const float X = static_cast<float>(Safe.Min.X) + 96.f * S;
	float Y = H * 0.12f;
	Type(TEXT("THE RUN IS OVER"), X, Y, 19.f * S, GPHud::Grey, EFace::Sans, 0.f, 200.f);
	const double Counted = R.Score * GPHud::Ease(Start + 0.1, 0.8, RealNow);
	Type(GPHud::Number(static_cast<int64>(Counted + 0.5)), X - 5.f * S, Y + 26.f * S, 150.f * S, GPHud::Chalk, EFace::Display);
	Y += 226.f * S;
	if (Since > 0.9)
	{
		if (R.bNewBest)
		{
			const float Slam = GPHud::Ease(Start + 0.9, 0.18, RealNow);
			Paint(EBrush::Stroke, X - 24.f * S, Y - 4.f * S, 330.f * S * Slam, 56.f * S, GPHud::Emerald);
			Type(TEXT("NEW BEST"), X, Y, 36.f * S, GPHud::Ink, EFace::Display, 0.f, 60.f);
		}
		else
		{
			Type(TEXT("BEST"), X, Y + 13.f * S, 19.f * S, GPHud::Grey, EFace::Sans, 0.f, 160.f);
			Type(GPHud::Number(R.Best), X + 84.f * S, Y, 34.f * S, GPHud::Pale, EFace::Display);
		}
	}
	Y += 92.f * S;
	const TPair<FString, FString> Rows[] = {
		{TEXT("WAVE"), FString::FromInt(R.Wave)},
		{TEXT("KILLS"), FString::FromInt(R.Kills)},
		{TEXT("PARRIES"), FString::FromInt(R.Parries)},
		{TEXT("PEAK COMBO"), FString::Printf(TEXT("x%.1f"), R.PeakCombo)},
		{TEXT("PEAK RAGE"), FString::Printf(TEXT("x%.0f"), R.PeakRage)},
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Rows); ++Index)
	{
		const double At = 0.35 + 0.12 * Index;
		if (Since < At)
		{
			break;
		}
		if (Index >= ResultRowsShown)
		{
			ResultRowsShown = Index + 1;
			UGPAudio::Play2D(this, EGPSound::MenuMove, 0.8f + 0.07f * Index, 2.f);
		}
		const float Slide = 40.f * S * (1.f - GPHud::Ease(Start + At, 0.2, RealNow));
		Type(Rows[Index].Key, X - Slide, Y + 13.f * S, 19.f * S, GPHud::Grey, EFace::Sans, 0.f, 140.f);
		Type(Rows[Index].Value, X + 236.f * S - Slide, Y, 36.f * S, GPHud::Chalk, EFace::Display);
		Y += 54.f * S;
	}
	// What ended the run, and what would have answered it.
	const AGPCharacter* Fallen = Cast<AGPCharacter>(GetOwningPawn());
	if (Fallen && !Fallen->GetDeathLesson().IsEmpty() && Since > 1.0)
	{
		Type(Fallen->GetDeathLesson(), X, H * 0.705f, 17.f * S, GPHud::Pale, EFace::Sans, 0.f, 20.f);
	}
	if (R.bAssisted && Since > 1.0)
	{
		Type(TEXT("ASSISTS ON: KEPT AS A SEPARATE BEST"), X, H * 0.755f, 17.f * S, GPHud::Grey, EFace::Sans, 0.f, 20.f);
	}
	if (Since > 0.6)
	{
		const AGPPlayerController* Controller = Cast<AGPPlayerController>(GetOwningPlayerController());
		const bool bPad = Controller && Controller->IsUsingPad();
		const FString Fire = Controller ? Controller->PromptKey(GP::Bindings::EAction::Fire) : FString(TEXT("FIRE"));
		const FString Back = bPad ? Controller->KeyLabel(TEXT("Gamepad_Special_Right")) : FString(TEXT("ESC"));
		const float Beat = 0.5f + 0.5f * FMath::Sin(static_cast<float>(Since) * 4.f);
		Entry(TEXT("GO AGAIN"), X, H * 0.815f, 44.f * S, true, 0.94f + 0.06f * Beat, PanelX);
		const float P = 15.f * S, HintY = Canvas->ClipY - 54.f * S;
		Type(Fire, X, HintY, P, GPHud::Pale, EFace::Sans, 0.f, 80.f);
		float HintX = X + TypeWidth(Fire, P, EFace::Sans, 80.f) + 9.f * S;
		Type(TEXT("GO AGAIN"), HintX, HintY, P, GPHud::Grey, EFace::Sans, 0.f, 80.f);
		HintX += TypeWidth(TEXT("GO AGAIN"), P, EFace::Sans, 80.f) + 34.f * S;
		Type(Back, HintX, HintY, P, GPHud::Pale, EFace::Sans, 0.f, 80.f);
		Type(TEXT("TITLE"), HintX + TypeWidth(Back, P, EFace::Sans, 80.f) + 9.f * S, HintY, P, GPHud::Grey, EFace::Sans, 0.f, 80.f);
	}
}

void AGPHUD::DrawContentNote()
{
	// Appendix D's first-launch note, with two equally prominent buttons.
	AGPPlayerController* Controller = Cast<AGPPlayerController>(GetOwningPlayerController());
	const float S = Canvas->ClipY / 1080.f;
	const float H = Canvas->ClipY;
	const float X = Canvas->ClipX * 0.5f - 560.f * S;
	DrawRect(FLinearColor(GPHud::Ink), 0.f, 0.f, Canvas->ClipX, H);
	Type(TEXT("BEFORE YOU BEGIN"), X - 4.f * S, H * 0.17f, 74.f * S, GPHud::Chalk, EFace::Display, 0.f, 20.f);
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
		Type(Lines[Index], X, H * 0.325f + Index * 41.f * S, 27.f * S, GPHud::Chalk, EFace::Sans);
	}
	if (!Controller)
	{
		return;
	}
	const TArray<FGPMenuItem> Items = Controller->GetMenuItems();
	TArray<FBox2D> Rows, Sliders;
	Sliders.SetNum(Items.Num());
	const float Grow = GPHud::Ease(Controller->GetSelectionRealTime(), 0.14, FPlatformTime::Seconds());
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		const float At = X + Index * 520.f * S;
		FBox2D Box = Entry(Items[Index].Label, At, H * 0.68f, 44.f * S, Index == Controller->GetSelection(), Grow, At + 460.f * S);
		Box.Min.X = At - 30.f * S;
		Rows.Add(Box);
	}
	KeyHints(X, H * 0.68f + 104.f * S, S, false, false);
	Controller->SetMenuBoxes(Rows, Sliders);
}

void AGPHUD::DrawWipe()
{
	const AGPPlayerController* Controller = Cast<AGPPlayerController>(GetOwningPlayerController());
	const float Wipe = Controller ? Controller->GetWipe() : 0.f;
	if (Wipe <= 0.f || Wipe >= 2.f)
	{
		return;
	}
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float Edge = 420.f * H / 1080.f;
	if (Wipe <= 1.f)
	{
		// The ink comes across from the left, gathering speed ...
		const float Front = FMath::Lerp(-Edge, W, FMath::Pow(Wipe, 1.6f));
		DrawRect(FLinearColor(GPHud::Ink), 0.f, 0.f, FMath::Max(0.f, Front + 1.f), H);
		Paint(EBrush::Edge, Front, 0.f, Edge, H, GPHud::Ink);
	}
	else
	{
		// ... and draws off to the right, slowing.
		const float Back = FMath::Lerp(0.f, W + Edge, 1.f - FMath::Pow(2.f - Wipe, 2.f));
		DrawRect(FLinearColor(GPHud::Ink), Back, 0.f, FMath::Max(0.f, W - Back), H);
		Paint(EBrush::Edge, Back - Edge, 0.f, Edge + 1.f, H, GPHud::Ink, true);
	}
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
	DrawRect(FLinearColor(GPHud::Ink), 0, 0, W, H);
	const float Horizon = H * 0.58f;
	if (UTexture2D* Still = GPHud::Art(Card))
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
		DrawRect(FLinearColor(GPHud::Azure), 0, 0, W, Horizon);
		DrawLine(0, Horizon, W, Horizon, FLinearColor(GPHud::Chalk), 3.f * S);
		const float Fx = W * 0.62f, FigH = 220.f * S;
		const float Lean = Card == 2 ? A * 0.25f : 0.f;
		DrawRect(FLinearColor(GPHud::Ink), Fx - 22.f * S + Lean * FigH, Horizon - FigH, 44.f * S, FigH);
		DrawRect(FLinearColor(GPHud::Ink), Fx - 18.f * S + Lean * FigH * 1.2f, Horizon - FigH - 46.f * S, 36.f * S, 46.f * S);
		// The ember: at his lips, flaring on the inhale, then falling and dying to grey.
		FVector2D Ember(Fx + 20.f * S + Lean * FigH * 1.2f, Horizon - FigH - 18.f * S);
		float Size = 6.f * S;
		FColor Color = GPHud::Crimson;
		if (Card == 1)
		{
			Size *= 1.f + 0.6f * FMath::Max(0.f, FMath::Sin(A * PI));
		}
		if (Card == 2)
		{
			Ember.Y += A * (H - Ember.Y);
			Color = A > 0.5f ? GPHud::Grey : GPHud::Crimson;
		}
		DrawRect(FLinearColor(Color), Ember.X - Size * 0.5f, Ember.Y - Size * 0.5f, Size, Size);
	}
	else if (Card == 3 || Card == 5)
	{
		// Black, and two azure eyes slash open.
		const float Open = FMath::Clamp((A - 0.25f) * 4.f, 0.f, 1.f);
		DrawRect(FLinearColor(GPHud::Azure), Cx - 90.f * S, H * 0.42f, 60.f * S * Open, 8.f * S);
		DrawRect(FLinearColor(GPHud::Azure), Cx + 30.f * S, H * 0.42f, 60.f * S * Open, 8.f * S);
	}
	else if (Card == 4)
	{
		// Stone walls in white ink; red and green eyes open in the dark; one of each under an arch.
		for (int32 Index = 0; Index < 7; ++Index)
		{
			const float X = W * (0.1f + 0.13f * Index);
			DrawLine(X, H * 0.15f, X + 30.f * S, H * 0.85f, FLinearColor(GPHud::Chalk), 2.f * S);
		}
		const int32 Pairs = static_cast<int32>(A * 10.f);
		for (int32 Index = 0; Index < Pairs; ++Index)
		{
			const float X = W * (0.12f + 0.075f * Index), Y = H * (0.3f + 0.08f * ((Index * 7) % 5));
			const FColor Eye = Index % 3 == 1 ? GPHud::Emerald : GPHud::Crimson;
			DrawRect(FLinearColor(Eye), X, Y, 16.f * S, 4.f * S);
			DrawRect(FLinearColor(Eye), X + 26.f * S, Y, 16.f * S, 4.f * S);
		}
		DrawRect(FLinearColor(GPHud::Crimson), Cx - 40.f * S, H * 0.25f, 22.f * S, 5.f * S);
		DrawRect(FLinearColor(GPHud::Emerald), Cx + 18.f * S, H * 0.25f, 22.f * S, 5.f * S);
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
			Text(Lines[Index], Cx, H * 0.78f + Index * 38.f * S, GPHud::Chalk, Card == 5 ? 2.f : 1.1f, 0.5f);
		}
	}
	const float Hold = Controller->GetSkipHold();
	const FString SkipKey = Controller->IsUsingPad() ? Controller->KeyLabel(TEXT("Gamepad_FaceButton_Bottom")) : FString(TEXT("ENTER"));
	Text(Hold > 0.f ? FString::Printf(TEXT("SKIPPING %.0f%%"), Hold * 100.f) : FString::Printf(TEXT("HOLD %s TO SKIP"), *SkipKey), W - 40.f * S, H - 50.f * S, GPHud::Grey, 0.7f, 1.f);
}

