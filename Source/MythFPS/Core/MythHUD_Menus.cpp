// Full-screen menus of AMythHUD: title screen, pause, save/load, settings and the progression
// screen (Spark skill tree, forge, relics, codex, chronicle). Immediate-mode UI on Canvas:
// every frame each screen draws its widgets and asks MenuInteract whether they were activated.
// Mouse, keyboard and gamepad all work; focus moves spatially with the arrows / d-pad.
// Layout uses a virtual 1920x1080 canvas (MX / MY / MS), letterboxed to any resolution.

#include "Core/MythHUD.h"
#include "Core/MythGameMode.h"
#include "Core/MythSettingsSubsystem.h"
#include "Core/MythVisuals.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythSparkPowerComponent.h"
#include "Combat/MythWeapon.h"
#include "Combat/MythWeapon_Gastraphetes.h"
#include "Combat/MythWeapon_Sling.h"
#include "Player/MythCharacter.h"
#include "Player/MythInputConfig.h"
#include "Player/MythPlayerController.h"
#include "Progression/MythProgressionCatalog.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Core/MythAudio.h"

#define LOCTEXT_NAMESPACE "MythMenus"

namespace MythMenuColors
{
	const FLinearColor Text(0.95f, 0.92f, 0.85f);
	const FLinearColor Dim(0.62f, 0.59f, 0.53f);
	const FLinearColor Faint(1.f, 1.f, 1.f, 0.12f);
	const FLinearColor Panel(0.07f, 0.055f, 0.04f, 0.93f);
	const FLinearColor PanelLight(0.13f, 0.1f, 0.07f, 0.95f);
	const FLinearColor Focus(1.f, 0.78f, 0.3f, 1.f);
	const FLinearColor Denied(1.f, 0.42f, 0.32f);
	const FLinearColor Good(0.55f, 0.9f, 0.55f);
	const FLinearColor Relic(0.85f, 0.6f, 1.f);
}

namespace
{
	FString MenuPlayTime(float Seconds)
	{
		const int32 Minutes = FMath::FloorToInt(Seconds / 60.f);
		const int32 Hours = Minutes / 60;
		return Hours > 0
			? FText::Format(LOCTEXT("PlayTimeH", "{0} ч {1} мин"), Hours, Minutes % 60).ToString()
			: FText::Format(LOCTEXT("PlayTimeM", "{0} мин"), Minutes).ToString();
	}

	FString MenuQualityName(int32 Level)
	{
		switch (Level)
		{
		case 0: return LOCTEXT("QLow", "Низкое").ToString();
		case 1: return LOCTEXT("QMedium", "Среднее").ToString();
		case 2: return LOCTEXT("QHigh", "Высокое").ToString();
		case 3: return LOCTEXT("QEpic", "Эпическое").ToString();
		case 4: return LOCTEXT("QCinematic", "Кинематографическое").ToString();
		default: return LOCTEXT("QCustom", "Своё").ToString();
		}
	}

	FString MenuOnOff(bool bOn)
	{
		return bOn ? LOCTEXT("On", "Вкл.").ToString() : LOCTEXT("Off", "Выкл.").ToString();
	}

	FString MenuPercent(float Value)
	{
		return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Value * 100.f));
	}

	FText MenuDivinityTitle(float Divinity)
	{
		if (Divinity >= 100.f) { return LOCTEXT("Div4", "Божество: человечность утрачена"); }
		if (Divinity >= 75.f) { return LOCTEXT("Div3", "На грани божественности"); }
		if (Divinity >= 50.f) { return LOCTEXT("Div2", "Полубогиня"); }
		if (Divinity >= 25.f) { return LOCTEXT("Div1", "Отмеченная Искрой"); }
		return LOCTEXT("Div0", "Человек");
	}

	const AMythWeapon* MenuFindWeapon(const AMythCharacter* Hero, EMythWeaponKind Kind)
	{
		if (!Hero)
		{
			return nullptr;
		}
		for (const TObjectPtr<AMythWeapon>& Weapon : Hero->GetWeapons())
		{
			if ((Kind == EMythWeaponKind::Sling && Cast<AMythWeapon_Sling>(Weapon)) || (Kind == EMythWeaponKind::Gastraphetes && Cast<AMythWeapon_Gastraphetes>(Weapon)))
			{
				return Weapon;
			}
		}
		return nullptr;
	}
}

// ---------------------------------------------------------------------------
// Immediate-mode widgets
// ---------------------------------------------------------------------------

bool AMythHUD::MenuInteract(const FBox2D& Rect, bool bHorizontal, bool& bOutFocused, int32& OutHorizontal, bool bAllowMouse)
{
	bOutFocused = false;
	OutHorizontal = 0;
	AMythPlayerController* PC = MenuPC.Get();
	if (!PC || bMenuPassive)
	{
		return false;
	}
	const int32 Index = MenuItems.Num();
	MenuItems.Add(Rect);
	MenuItemHorizontal.Add(bHorizontal);

	const FMythMenuInput& In = PC->GetMenuInput();
	const bool bHover = bAllowMouse && Rect.IsInside(In.Mouse);
	if (!bMenuInputUsed && In.bMouseMoved && bHover)
	{
		PC->SetMenuFocus(Index);
	}
	bOutFocused = PC->GetMenuFocus() == Index;
	if (bOutFocused)
	{
		FocusedItemRect = Rect;
		bFocusedItemHorizontal = bHorizontal;
		bFocusedItemFound = true;
	}
	if (bMenuInputUsed || PC->IsRebinding())
	{
		return false;
	}

	bool bActivated = false;
	if (In.bClick && bHover)
	{
		bActivated = true;
		PC->SetMenuFocus(Index);
		bOutFocused = true;
	}
	else if (bOutFocused && In.bConfirm)
	{
		bActivated = true;
	}
	else if (bOutFocused && bHorizontal && In.Nav.X != 0)
	{
		OutHorizontal = In.Nav.X;
	}
	if (bActivated || OutHorizontal != 0)
	{
		bMenuInputUsed = true;
		UMythAudioSubsystem::Play2D(this, TEXT("UIClick"), OutHorizontal != 0 ? 0.6f : 1.f, OutHorizontal != 0 ? 1.15f : 1.f);
	}
	return bActivated;
}

bool AMythHUD::MenuButton(float X, float Y, float W, float H, const FString& Label, bool bEnabled, EMythMenuStyle Style, const FString& SubLabel, bool bSelected)
{
	const FBox2D Rect(FVector2D(MX(X), MY(Y)), FVector2D(MX(X + W), MY(Y + H)));
	bool bFocused = false;
	int32 Horizontal = 0;
	const bool bActivated = MenuInteract(Rect, false, bFocused, Horizontal);

	FLinearColor Back = MythMenuColors::PanelLight;
	FLinearColor Accent = MythPalette::Bronze;
	if (Style == EMythMenuStyle::Danger) { Accent = MythMenuColors::Denied; }
	if (Style == EMythMenuStyle::Tab) { Back = FLinearColor(0.f, 0.f, 0.f, 0.35f); }
	if (bSelected) { Back = FLinearColor(0.22f, 0.15f, 0.07f, 0.95f); Accent = MythPalette::DivineGold; }
	if (bFocused) { Back = FLinearColor(0.28f, 0.2f, 0.09f, 0.97f); Accent = MythMenuColors::Focus; }

	DrawRect(Back, MX(X), MY(Y), MS(W), MS(H));
	if (Style == EMythMenuStyle::Tab)
	{
		DrawRect(Accent, MX(X), MY(Y + H) - MS(3.f), MS(W), MS(3.f));
	}
	else
	{
		DrawRect(Accent, MX(X), MY(Y), MS(4.f), MS(H));
	}

	const FLinearColor TextColor = bEnabled ? (bFocused ? FLinearColor::White : MythMenuColors::Text) : MythMenuColors::Dim;
	if (Style == EMythMenuStyle::Tab)
	{
		DrawMenuText(Label, X + W * 0.5f, Y + H * 0.5f - 11.f, TextColor, 1.15f, false, true);
	}
	else if (SubLabel.IsEmpty())
	{
		DrawMenuText(Label, X + 24.f, Y + H * 0.5f - 12.f, TextColor, 1.25f);
	}
	else
	{
		DrawMenuText(Label, X + 24.f, Y + 10.f, TextColor, 1.25f);
		DrawMenuText(SubLabel, X + 24.f, Y + 38.f, MythMenuColors::Dim, 0.95f);
	}
	return bActivated && bEnabled;
}

int32 AMythHUD::MenuOption(float X, float Y, float W, float H, const FString& Label, const FString& Value, bool bEnabled)
{
	const FBox2D Rect(FVector2D(MX(X), MY(Y)), FVector2D(MX(X + W), MY(Y + H)));
	bool bFocused = false;
	int32 Horizontal = 0;
	const bool bActivated = MenuInteract(Rect, true, bFocused, Horizontal);

	DrawRect(bFocused ? FLinearColor(0.25f, 0.18f, 0.08f, 0.95f) : FLinearColor(0.f, 0.f, 0.f, 0.3f), MX(X), MY(Y), MS(W), MS(H));
	if (bFocused)
	{
		DrawRect(MythMenuColors::Focus, MX(X), MY(Y), MS(4.f), MS(H));
	}
	const FLinearColor TextColor = bEnabled ? MythMenuColors::Text : MythMenuColors::Dim;
	DrawMenuText(Label, X + 20.f, Y + H * 0.5f - 11.f, TextColor, 1.1f);

	// Value with arrows on the right half.
	const float ValueCenter = X + W * 0.78f;
	DrawMenuText(Value, ValueCenter, Y + H * 0.5f - 11.f, bFocused ? FLinearColor::White : MythPalette::DivineGold, 1.1f, false, true);
	if (bEnabled)
	{
		const FLinearColor Arrow = bFocused ? MythMenuColors::Focus : MythMenuColors::Dim;
		DrawMenuText(TEXT("<"), X + W * 0.56f, Y + H * 0.5f - 11.f, Arrow, 1.1f, false, true);
		DrawMenuText(TEXT(">"), X + W - 24.f, Y + H * 0.5f - 11.f, Arrow, 1.1f, false, true);
	}
	if (!bEnabled)
	{
		return 0;
	}
	if (bActivated)
	{
		const AMythPlayerController* PC = MenuPC.Get();
		const bool bClicked = PC && PC->GetMenuInput().bClick;
		if (bClicked)
		{
			return PC->GetMenuInput().Mouse.X < MX(ValueCenter) ? -1 : 1;
		}
		return 1;
	}
	return Horizontal;
}

int32 AMythHUD::MenuTabs(float X, float Y, float TabW, float H, const TArray<FText>& Labels, int32 Current)
{
	int32 Result = FMath::Clamp(Current, 0, FMath::Max(0, Labels.Num() - 1));
	for (int32 Index = 0; Index < Labels.Num(); ++Index)
	{
		if (MenuButton(X + Index * (TabW + 8.f), Y, TabW, H, Labels[Index].ToString(), true, EMythMenuStyle::Tab, FString(), Index == Current))
		{
			Result = Index;
		}
	}
	const AMythPlayerController* PC = MenuPC.Get();
	if (PC && !bMenuPassive && !bMenuInputUsed && PC->GetMenuInput().TabDelta != 0 && Labels.Num() > 0)
	{
		Result = (Current + PC->GetMenuInput().TabDelta + Labels.Num()) % Labels.Num();
		bMenuInputUsed = true;
	}
	DrawMenuText(TEXT("Q"), X - 34.f, Y + H * 0.5f - 11.f, MythMenuColors::Dim, 1.f);
	DrawMenuText(TEXT("E"), X + Labels.Num() * (TabW + 8.f) + 8.f, Y + H * 0.5f - 11.f, MythMenuColors::Dim, 1.f);
	return Result;
}

void AMythHUD::EndMenuFrame()
{
	AMythPlayerController* PC = MenuPC.Get();
	if (!PC || bMenuPassive)
	{
		return;
	}
	const int32 Count = MenuItems.Num();
	if (Count == 0)
	{
		return;
	}
	if (!bFocusedItemFound)
	{
		// Focus fell off the list (screen changed or a list shrank): take the nearest valid item.
		const int32 Clamped = FMath::Clamp(PC->GetMenuFocus(), 0, Count - 1);
		PC->SetMenuFocus(Clamped);
		FocusedItemRect = MenuItems[Clamped];
		bFocusedItemHorizontal = MenuItemHorizontal[Clamped];
	}
	if (bMenuInputUsed)
	{
		return;
	}

	const FMythMenuInput& In = PC->GetMenuInput();
	FIntPoint Nav = In.Nav;
	if (bFocusedItemHorizontal)
	{
		Nav.X = 0;  // left / right change the option's value
	}
	if (Nav == FIntPoint::ZeroValue)
	{
		return;
	}

	// Spatial navigation: the closest item in the pressed direction, favouring items in line.
	const FVector2D From = FocusedItemRect.GetCenter();
	const FVector2D Dir(static_cast<float>(Nav.X), static_cast<float>(Nav.Y));
	int32 Best = INDEX_NONE;
	double BestScore = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector2D Delta = MenuItems[Index].GetCenter() - From;
		const double Along = FVector2D::DotProduct(Delta, Dir);
		if (Along <= 2.f)
		{
			continue;
		}
		const double Across = FMath::Abs(FVector2D::CrossProduct(Delta, Dir));
		const double Score = Along + Across * 2.5;
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Index;
		}
	}
	if (Best == INDEX_NONE && Nav.Y != 0)
	{
		// Wrap vertically: jump to the item furthest the other way in the same column.
		double BestWrap = TNumericLimits<double>::Lowest();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector2D Delta = MenuItems[Index].GetCenter() - From;
			const double Away = -FVector2D::DotProduct(Delta, Dir) - FMath::Abs(FVector2D::CrossProduct(Delta, Dir)) * 2.5;
			if (Away > BestWrap)
			{
				BestWrap = Away;
				Best = Index;
			}
		}
	}
	if (Best != INDEX_NONE)
	{
		PC->SetMenuFocus(Best);
	}
}

// ---------------------------------------------------------------------------
// Drawing helpers
// ---------------------------------------------------------------------------

void AMythHUD::DrawMenuText(const FString& Text, float X, float Y, const FLinearColor& Color, float Scale, bool bLarge, bool bCentered)
{
	UFont* Font = bLarge ? GEngine->GetLargeFont() : GEngine->GetSmallFont();
	const float Saved = UIScale;
	UIScale = MenuScale;
	DrawLabel(Text, MX(X), MY(Y), Color, Font, Scale, bCentered, true);
	UIScale = Saved;
}

void AMythHUD::DrawMenuTextRight(const FString& Text, float RightX, float Y, const FLinearColor& Color, float Scale, bool bLarge)
{
	UFont* Font = bLarge ? GEngine->GetLargeFont() : GEngine->GetSmallFont();
	float W = 0.f, H = 0.f;
	GetTextSize(Text, W, H, Font, Scale * MenuScale);
	const float Saved = UIScale;
	UIScale = MenuScale;
	DrawLabel(Text, MX(RightX) - W, MY(Y), Color, Font, Scale, false, true);
	UIScale = Saved;
}

float AMythHUD::DrawMenuParagraph(const FString& Text, float X, float Y, float W, const FLinearColor& Color, float Scale)
{
	UFont* Font = GEngine->GetSmallFont();
	const float Saved = UIScale;
	UIScale = MenuScale;
	const TArray<FString> Lines = WrapText(Text, Font, Scale, MS(W));
	float LineY = Y;
	for (const FString& Line : Lines)
	{
		DrawLabel(Line, MX(X), MY(LineY), Color, Font, Scale, false, true);
		LineY += 24.f * Scale;
	}
	UIScale = Saved;
	return LineY;
}

void AMythHUD::DrawMenuBackdrop(float Alpha, bool bVignetteLeft)
{
	DrawRect(FLinearColor(0.02f, 0.015f, 0.01f, Alpha), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	if (bVignetteLeft)
	{
		// Darker band behind the left column, fading smoothly to the right.
		// One-pixel-aligned columns so neighbouring steps neither overlap nor leave gaps (no visible stripes).
		const float BandWidth = MX(900.f);
		const int32 Steps = FMath::Clamp(FMath::RoundToInt(BandWidth / 4.f), 16, 256);
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			const float T = (Step + 0.5f) / Steps;
			const float Left = FMath::RoundToFloat(BandWidth * Step / Steps);
			const float Right = FMath::RoundToFloat(BandWidth * (Step + 1) / Steps);
			const float Fade = 1.f - FMath::SmoothStep(0.f, 1.f, T);
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f * Fade), Left, 0.f, Right - Left, Canvas->ClipY);
		}
	}
}

void AMythHUD::DrawMenuPanel(float X, float Y, float W, float H, const FLinearColor& Accent)
{
	DrawRect(MythMenuColors::Panel, MX(X), MY(Y), MS(W), MS(H));
	DrawRect(Accent, MX(X), MY(Y), MS(W), MS(3.f));
}

void AMythHUD::DrawMenuHints(const FString& Text)
{
	DrawMenuText(Text, 960.f, 1036.f, MythMenuColors::Dim, 0.95f, false, true);
}

void AMythHUD::DrawMenuBar(float X, float Y, float W, float H, float Fraction, const FLinearColor& Fill)
{
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), MX(X), MY(Y), MS(W), MS(H));
	DrawRect(Fill, MX(X), MY(Y), MS(W) * FMath::Clamp(Fraction, 0.f, 1.f), MS(H));
}

void AMythHUD::DrawStatLines(const TArray<FText>& Lines, float X, float Y, float W, const FLinearColor& Color, float LineHeight)
{
	float LineY = Y;
	for (const FText& Line : Lines)
	{
		LineY = DrawMenuParagraph(Line.ToString(), X, LineY, W, Color, 1.f) + (LineHeight - 24.f);
	}
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

void AMythHUD::DrawMenus(AMythPlayerController* PC)
{
	MenuPC = PC;
	MenuScale = FMath::Min(Canvas->ClipX / 1920.f, Canvas->ClipY / 1080.f);
	MenuOffset = FVector2D((Canvas->ClipX - 1920.f * MenuScale) * 0.5f, (Canvas->ClipY - 1080.f * MenuScale) * 0.5f);

	auto DrawScreen = [this](EMythMenuScreen Screen)
	{
		switch (Screen)
		{
		case EMythMenuScreen::Main: DrawMainMenu(); break;
		case EMythMenuScreen::Pause: DrawPauseMenu(); break;
		case EMythMenuScreen::Progression: DrawProgressionMenu(); break;
		case EMythMenuScreen::Settings: DrawSettingsMenu(); break;
		case EMythMenuScreen::SaveLoad: DrawSaveLoadMenu(); break;
		default: break;
		}
	};

	MenuItems.Reset();
	MenuItemHorizontal.Reset();
	bFocusedItemFound = false;
	bMenuInputUsed = false;

	if (PC->IsConfirmOpen())
	{
		bMenuPassive = true;
		DrawScreen(PC->GetTopMenu());
		bMenuPassive = false;
		DrawConfirmDialog();
	}
	else
	{
		bMenuPassive = false;
		DrawScreen(PC->GetTopMenu());
	}
	EndMenuFrame();

	// A soft tick when the focus moves to another item (not when a new screen opens).
	const int32 Focus = PC->GetMenuFocus();
	if (static_cast<uint8>(PC->GetTopMenu()) == LastSoundScreen && Focus != LastSoundFocus && LastSoundFocus != INDEX_NONE)
	{
		UMythAudioSubsystem::Play2D(this, TEXT("UIHover"));
	}
	LastSoundFocus = Focus;
	LastSoundScreen = static_cast<uint8>(PC->GetTopMenu());
}

// ---------------------------------------------------------------------------
// Title screen
// ---------------------------------------------------------------------------

void AMythHUD::DrawMainMenu()
{
	AMythPlayerController* PC = MenuPC.Get();
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	if (!PC || !Progression)
	{
		return;
	}
	DrawMenuBackdrop(0.35f, true);

	DrawMenuText(LOCTEXT("GameTitle", "СПЛЕТЁННЫЕ ЗЕМЛИ").ToString(), 120.f, 220.f, MythPalette::DivineGold, 2.4f, true);
	DrawMenuText(LOCTEXT("GameSubtitle", "Искра Ксанты  ·  мифологический шутер").ToString(), 124.f, 300.f, MythMenuColors::Text, 1.3f);
	DrawRect(MythPalette::Bronze, MX(124.f), MY(338.f), MS(420.f), MS(2.f));

	const float X = 120.f, W = 480.f;
	float Y = 400.f;
	const bool bHasSave = Progression->HasAnySave() || Progression->GetLevel() > 1;
	if (bHasSave)
	{
		const FMythSlotSummary Active = Progression->GetSlotSummary(Progression->GetActiveSlot());
		const FString Sub = FText::Format(LOCTEXT("ContinueSub", "Ячейка {0}  ·  уровень {1}  ·  {2}"), Progression->GetActiveSlot(), Active.Level, Active.LocationName).ToString();
		if (MenuButton(X, Y, W, 72.f, LOCTEXT("Continue", "Продолжить").ToString(), true, EMythMenuStyle::Primary, Sub))
		{
			PC->ContinueFromMainMenu();
			return;
		}
		Y += 84.f;
	}
	if (MenuButton(X, Y, W, 60.f, LOCTEXT("NewGame", "Новая игра").ToString()))
	{
		if (bHasSave)
		{
			PC->OpenSaveLoad(EMythSaveLoadMode::NewGame);
		}
		else
		{
			// First launch: straight into the game in slot 1.
			Progression->StartNewGame(1);
			PC->ContinueFromMainMenu();
		}
		return;
	}
	Y += 72.f;
	if (MenuButton(X, Y, W, 60.f, LOCTEXT("LoadGame", "Загрузить").ToString(), bHasSave))
	{
		PC->OpenSaveLoad(EMythSaveLoadMode::Load);
		return;
	}
	Y += 72.f;
	if (MenuButton(X, Y, W, 60.f, LOCTEXT("Settings", "Настройки").ToString()))
	{
		PC->OpenMenu(EMythMenuScreen::Settings);
		return;
	}
	Y += 72.f;
	if (MenuButton(X, Y, W, 60.f, LOCTEXT("Quit", "Выйти из игры").ToString(), true, EMythMenuStyle::Danger))
	{
		PC->RequestConfirm(LOCTEXT("QuitConfirm", "Выйти из игры? Прогресс сохраняется автоматически."), [PC]() { PC->QuitToDesktop(); });
		return;
	}

	DrawMenuText(LOCTEXT("MainHint", "ЛКМ / Enter — выбрать   ·   стрелки / крестовина — навигация").ToString(), 120.f, 1020.f, MythMenuColors::Dim, 0.95f);
	DrawMenuTextRight(LOCTEXT("BuildTag", "Вертикальный срез  ·  Unreal Engine 5.9").ToString(), 1880.f, 1020.f, MythMenuColors::Dim, 0.95f);
}

// ---------------------------------------------------------------------------
// Pause
// ---------------------------------------------------------------------------

void AMythHUD::DrawPauseMenu()
{
	AMythPlayerController* PC = MenuPC.Get();
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	if (!PC || !Progression)
	{
		return;
	}
	DrawMenuBackdrop(0.5f, true);
	DrawMenuText(LOCTEXT("PauseTitle", "ПАУЗА").ToString(), 120.f, 120.f, MythPalette::DivineGold, 2.f, true);
	if (const AMythGameMode* GameMode = GetWorld()->GetAuthGameMode<AMythGameMode>())
	{
		DrawMenuParagraph(GameMode->GetObjectiveText().ToString(), 124.f, 196.f, 620.f, MythMenuColors::Text, 1.05f);
	}

	const float X = 120.f, W = 460.f, H = 56.f, Step = 66.f;
	float Y = 290.f;
	if (MenuButton(X, Y, W, H, LOCTEXT("Resume", "Продолжить").ToString()))
	{
		PC->CloseAllMenus();
		return;
	}
	Y += Step;
	const bool bHasPoints = Progression->GetSparkPoints() > 0;
	if (MenuButton(X, Y, W, H, bHasPoints ? FText::Format(LOCTEXT("ProgressionPts", "Прокачка  ·  Очков Искры: {0}"), Progression->GetSparkPoints()).ToString() : LOCTEXT("Progression", "Прокачка").ToString()))
	{
		PC->OpenMenu(EMythMenuScreen::Progression);
		return;
	}
	Y += Step;
	if (MenuButton(X, Y, W, H, LOCTEXT("SaveGame", "Сохранить игру").ToString()))
	{
		PC->OpenSaveLoad(EMythSaveLoadMode::Save);
		return;
	}
	Y += Step;
	if (MenuButton(X, Y, W, H, LOCTEXT("LoadGamePause", "Загрузить игру").ToString()))
	{
		PC->OpenSaveLoad(EMythSaveLoadMode::Load);
		return;
	}
	Y += Step;
	if (MenuButton(X, Y, W, H, LOCTEXT("SettingsPause", "Настройки").ToString()))
	{
		PC->OpenMenu(EMythMenuScreen::Settings);
		return;
	}
	Y += Step;
	if (MenuButton(X, Y, W, H, LOCTEXT("RestartArea", "Начать локацию заново").ToString()))
	{
		PC->RequestConfirm(LOCTEXT("RestartConfirm", "Начать локацию заново? Опыт, навыки и находки сохранятся."), [PC]() { PC->ReloadLevel(false); });
		return;
	}
	Y += Step;
	if (MenuButton(X, Y, W, H, LOCTEXT("ToTitle", "Выйти в главное меню").ToString()))
	{
		PC->RequestConfirm(LOCTEXT("TitleConfirm", "Выйти в главное меню? Прогресс сохраняется автоматически."), [PC]() { PC->ReloadLevel(true); });
		return;
	}
	Y += Step;
	if (MenuButton(X, Y, W, H, LOCTEXT("QuitPause", "Выйти из игры").ToString(), true, EMythMenuStyle::Danger))
	{
		PC->RequestConfirm(LOCTEXT("QuitConfirm2", "Выйти из игры? Прогресс сохраняется автоматически."), [PC]() { PC->QuitToDesktop(); });
		return;
	}

	// Chronicle card on the right.
	const FMythProgressionData& Data = Progression->GetData();
	const float CX = 1240.f, CY = 200.f, CW = 560.f;
	DrawMenuPanel(CX, CY, CW, 560.f, MythPalette::DivineGold);
	DrawMenuText(LOCTEXT("Chronicle", "ЛЕТОПИСЬ").ToString(), CX + 30.f, CY + 24.f, MythPalette::DivineGold, 1.2f);
	DrawMenuText(FText::Format(LOCTEXT("PLevel", "Уровень {0}"), Data.Level).ToString(), CX + 30.f, CY + 70.f, MythMenuColors::Text, 1.5f);
	DrawMenuBar(CX + 30.f, CY + 110.f, CW - 60.f, 6.f, static_cast<float>(Data.Experience) / FMath::Max(1, Progression->GetExperienceToNextLevel()), FLinearColor(0.9f, 0.85f, 0.7f));
	DrawMenuText(FText::Format(LOCTEXT("PXp", "Опыт: {0} / {1}"), Data.Experience, Progression->GetExperienceToNextLevel()).ToString(), CX + 30.f, CY + 124.f, MythMenuColors::Dim, 0.95f);

	const TArray<FString> Rows = {
		FText::Format(LOCTEXT("PCurrencies", "Ихор: {0}   ·   Очки Искры: {1}   ·   Бронза: {2}"), Data.Ichor, Data.SparkPoints, Data.Bronze).ToString(),
		FText::Format(LOCTEXT("PDivinity", "Божественность: {0}%  —  {1}"), FMath::RoundToInt(Data.Divinity), MenuDivinityTitle(Data.Divinity)).ToString(),
		FText::Format(LOCTEXT("PSkills", "Навыков изучено: {0}   ·   Реликвий: {1}"), Data.SkillRanks.Num(), Data.OwnedRelics.Num()).ToString(),
		FText::Format(LOCTEXT("PKills", "Побеждено врагов: {0}   ·   Падений: {1}"), Data.TotalKills, Data.Deaths).ToString(),
		FText::Format(LOCTEXT("PTime", "Время в пути: {0}"), FText::FromString(MenuPlayTime(Data.PlayTimeSeconds))).ToString(),
		FText::Format(LOCTEXT("PSlot", "Ячейка сохранения: {0}   ·   автосохранение включено"), Progression->GetActiveSlot()).ToString(),
	};
	float RowY = CY + 170.f;
	for (const FString& Row : Rows)
	{
		RowY = DrawMenuParagraph(Row, CX + 30.f, RowY, CW - 60.f, MythMenuColors::Text, 1.05f) + 14.f;
	}
	if (const UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(this))
	{
		DrawMenuText(FText::Format(LOCTEXT("PDifficulty", "Сложность: {0}"), UMythSettingsSubsystem::GetDifficultyName(Settings->GetSettings().Difficulty)).ToString(), CX + 30.f, CY + 510.f, MythMenuColors::Dim, 1.f);
	}

	DrawMenuHints(LOCTEXT("PauseHints", "Esc / P / Menu — вернуться в игру   ·   Tab — прокачка").ToString());
}

// ---------------------------------------------------------------------------
// Save / load / new game
// ---------------------------------------------------------------------------

void AMythHUD::DrawSaveLoadMenu()
{
	AMythPlayerController* PC = MenuPC.Get();
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	if (!PC || !Progression)
	{
		return;
	}
	const EMythSaveLoadMode Mode = PC->GetSaveLoadMode();
	const bool bFromTitle = PC->IsMenuInStack(EMythMenuScreen::Main);
	DrawMenuBackdrop(0.7f, false);

	FText Title;
	FText Subtitle;
	switch (Mode)
	{
	case EMythSaveLoadMode::Save:
		Title = LOCTEXT("SaveTitle", "СОХРАНИТЬ ИГРУ");
		Subtitle = LOCTEXT("SaveSub", "Летопись пишется в выбранную ячейку, и дальше автосохранение идёт туда же.");
		break;
	case EMythSaveLoadMode::Load:
		Title = LOCTEXT("LoadTitle", "ЗАГРУЗИТЬ ИГРУ");
		Subtitle = LOCTEXT("LoadSub", "Локация начнётся заново с прогрессом выбранной ячейки.");
		break;
	default:
		Title = LOCTEXT("NewTitle", "НОВАЯ ИГРА");
		Subtitle = LOCTEXT("NewSub", "Выберите ячейку для новой летописи.");
		break;
	}
	DrawMenuText(Title.ToString(), 960.f, 130.f, MythPalette::DivineGold, 1.6f, true, true);
	DrawMenuText(Subtitle.ToString(), 960.f, 200.f, MythMenuColors::Text, 1.1f, false, true);

	const float CardW = 480.f, CardH = 400.f, Gap = 60.f;
	const float StartX = 960.f - (CardW * 3.f + Gap * 2.f) * 0.5f;
	const float CardY = 280.f;
	for (int32 Slot = 1; Slot <= UMythProgressionSubsystem::NumSlots; ++Slot)
	{
		const float X = StartX + (Slot - 1) * (CardW + Gap);
		const FMythSlotSummary Summary = Progression->GetSlotSummary(Slot);
		const bool bUsable = Mode != EMythSaveLoadMode::Load || Summary.bExists;

		if (MenuButton(X, CardY, CardW, CardH, FString(), bUsable, EMythMenuStyle::Card, FString(), Summary.bActive))
		{
			if (Mode == EMythSaveLoadMode::Save)
			{
				if (Summary.bExists && !Summary.bActive)
				{
					PC->RequestConfirm(FText::Format(LOCTEXT("OverwriteConfirm", "Перезаписать ячейку {0}?"), Slot), [PC, Progression, Slot]() { Progression->SaveToSlot(Slot); PC->GoBack(); });
				}
				else
				{
					Progression->SaveToSlot(Slot);
					PC->GoBack();
				}
			}
			else if (Mode == EMythSaveLoadMode::Load)
			{
				auto DoLoad = [PC, Progression, Slot]()
				{
					if (Progression->LoadSlot(Slot))
					{
						PC->ReloadLevel(false);
					}
				};
				if (bFromTitle)
				{
					DoLoad();
				}
				else
				{
					PC->RequestConfirm(FText::Format(LOCTEXT("LoadConfirm", "Загрузить ячейку {0}? Локация начнётся заново."), Slot), DoLoad);
				}
			}
			else
			{
				auto DoNew = [PC, Progression, Slot]() { Progression->StartNewGame(Slot); PC->ReloadLevel(false); };
				if (Summary.bExists)
				{
					PC->RequestConfirm(FText::Format(LOCTEXT("NewConfirm", "Начать новую игру в ячейке {0}? Прежняя летопись будет стёрта."), Slot), DoNew);
				}
				else
				{
					DoNew();
				}
			}
			return;
		}

		// Card contents.
		DrawMenuText(FText::Format(LOCTEXT("SlotN", "ЯЧЕЙКА {0}"), Slot).ToString(), X + 30.f, CardY + 24.f, MythPalette::DivineGold, 1.25f);
		if (Summary.bActive)
		{
			DrawMenuTextRight(LOCTEXT("SlotActive", "текущая").ToString(), X + CardW - 24.f, CardY + 28.f, MythPalette::Ichor, 1.f);
		}
		if (!Summary.bExists)
		{
			DrawMenuText(LOCTEXT("SlotEmpty", "Пусто").ToString(), X + CardW * 0.5f, CardY + CardH * 0.5f - 16.f, MythMenuColors::Dim, 1.4f, false, true);
			continue;
		}
		float Y = CardY + 74.f;
		DrawMenuText(Summary.LocationName.IsEmpty() ? LOCTEXT("SlotNoPlace", "Сплетённые земли").ToString() : Summary.LocationName.ToString(), X + 30.f, Y, MythMenuColors::Text, 1.2f);
		Y += 44.f;
		DrawMenuText(FText::Format(LOCTEXT("SlotLevel", "Уровень {0}"), Summary.Level).ToString(), X + 30.f, Y, MythMenuColors::Text, 1.6f);
		Y += 50.f;
		DrawMenuText(FText::Format(LOCTEXT("SlotDiv", "Божественность {0}%"), FMath::RoundToInt(Summary.Divinity)).ToString(), X + 30.f, Y, MythPalette::DivineGold, 1.05f);
		DrawMenuBar(X + 30.f, Y + 28.f, CardW - 60.f, 5.f, Summary.Divinity / 100.f, MythPalette::DivineGold);
		Y += 52.f;
		DrawMenuText(FText::Format(LOCTEXT("SlotSkills", "Навыков: {0}   ·   реликвий: {1}"), Summary.SkillsLearned, Summary.RelicsFound).ToString(), X + 30.f, Y, MythMenuColors::Text, 1.f);
		Y += 34.f;
		DrawMenuText(FText::Format(LOCTEXT("SlotTime", "В пути: {0}"), FText::FromString(MenuPlayTime(Summary.PlayTimeSeconds))).ToString(), X + 30.f, Y, MythMenuColors::Dim, 1.f);
		Y += 34.f;
		DrawMenuText(Summary.SavedAt.ToString(TEXT("%d.%m.%Y  %H:%M")), X + 30.f, Y, MythMenuColors::Dim, 1.f);

		// Delete (not the slot in use).
		if (!Summary.bActive)
		{
			if (MenuButton(X + CardW - 170.f, CardY + CardH + 14.f, 170.f, 44.f, LOCTEXT("SlotDelete", "Удалить").ToString(), true, EMythMenuStyle::Danger))
			{
				PC->RequestConfirm(FText::Format(LOCTEXT("DeleteConfirm", "Удалить ячейку {0}? Это нельзя отменить."), Slot), [Progression, Slot]() { Progression->DeleteSlot(Slot); });
				return;
			}
		}
	}

	if (MenuButton(860.f, 800.f, 200.f, 54.f, LOCTEXT("Back", "Назад").ToString()))
	{
		PC->GoBack();
		return;
	}
	DrawMenuHints(LOCTEXT("SaveHints", "Enter / ЛКМ — выбрать ячейку   ·   Esc / Backspace — назад").ToString());
}

// ---------------------------------------------------------------------------
// Confirmation dialog
// ---------------------------------------------------------------------------

void AMythHUD::DrawConfirmDialog()
{
	AMythPlayerController* PC = MenuPC.Get();
	if (!PC)
	{
		return;
	}
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	const float W = 780.f, H = 280.f, X = 960.f - W * 0.5f, Y = 400.f;
	DrawMenuPanel(X, Y, W, H, MythPalette::DivineGold);
	DrawMenuParagraph(PC->GetConfirmText().ToString(), X + 50.f, Y + 50.f, W - 100.f, MythMenuColors::Text, 1.25f);
	if (MenuButton(X + 120.f, Y + H - 90.f, 240.f, 56.f, LOCTEXT("Yes", "Да").ToString()))
	{
		PC->ResolveConfirm(true);
		return;
	}
	if (MenuButton(X + W - 360.f, Y + H - 90.f, 240.f, 56.f, LOCTEXT("No", "Нет").ToString()))
	{
		PC->ResolveConfirm(false);
		return;
	}
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

void AMythHUD::DrawSettingsMenu()
{
	AMythPlayerController* PC = MenuPC.Get();
	UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(this);
	if (!PC || !Settings)
	{
		return;
	}
	DrawMenuBackdrop(0.75f, false);
	DrawMenuText(LOCTEXT("SettingsTitle", "НАСТРОЙКИ").ToString(), 960.f, 50.f, MythPalette::DivineGold, 1.5f, true, true);

	const float X = 360.f, W = 1200.f;
	float Y = 200.f;
	switch (PC->GetMenuTab())
	{
	case 1: DrawSettingsGraphics(X, Y, W); break;
	case 2: DrawSettingsAudio(X, Y, W); break;
	case 3: DrawSettingsControls(X, Y, W); break;
	default: DrawSettingsGame(X, Y, W); break;
	}
	if (PC->GetTopMenu() != EMythMenuScreen::Settings)
	{
		return;
	}

	// Bottom row.
	const float BY = 950.f;
	if (PC->GetMenuTab() == 1)
	{
		const bool bPending = Settings->HasPendingGraphicsChanges();
		if (MenuButton(X, BY, 280.f, 52.f, LOCTEXT("Apply", "Применить").ToString(), bPending, EMythMenuStyle::Primary, FString(), bPending))
		{
			Settings->ApplyPendingGraphics();
		}
		if (MenuButton(X + 300.f, BY, 280.f, 52.f, LOCTEXT("AutoDetect", "Автонастройка").ToString()))
		{
			Settings->AutoDetectGraphics();
		}
	}
	else if (PC->GetMenuTab() == 3)
	{
		if (MenuButton(X, BY, 340.f, 52.f, LOCTEXT("ResetKeys", "Сбросить привязки клавиш").ToString()))
		{
			Settings->ResetKeyBindings();
		}
	}
	else
	{
		if (MenuButton(X, BY, 340.f, 52.f, LOCTEXT("ResetSettings", "Сбросить по умолчанию").ToString()))
		{
			PC->RequestConfirm(LOCTEXT("ResetSettingsConfirm", "Вернуть настройки игры, звука и управления по умолчанию?"), [Settings]() { Settings->ResetToDefaults(); });
		}
	}
	if (MenuButton(X + W - 220.f, BY, 220.f, 52.f, LOCTEXT("SettingsBack", "Назад").ToString()))
	{
		if (Settings->HasPendingGraphicsChanges())
		{
			Settings->BeginGraphicsEdit();  // unapplied graphics changes are dropped
		}
		PC->GoBack();
		return;
	}

	const TArray<FText> Tabs = { LOCTEXT("TabGame", "Игра"), LOCTEXT("TabGraphics", "Графика"), LOCTEXT("TabAudio", "Звук"), LOCTEXT("TabControls", "Управление") };
	const int32 NewTab = MenuTabs(X + 60.f, 120.f, 255.f, 48.f, Tabs, PC->GetMenuTab());
	if (NewTab != PC->GetMenuTab())
	{
		PC->SetMenuTab(NewTab);
	}
	DrawMenuHints(LOCTEXT("SettingsHints", "Стрелки / крестовина — выбор и изменение   ·   Q / E — вкладки   ·   Esc — назад").ToString());
}

void AMythHUD::DrawSettingsGame(float X, float& Y, float W)
{
	UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(this);
	FMythUserSettings& S = Settings->EditSettings();
	const float H = 46.f, Step = 54.f;
	bool bChanged = false;

	if (const int32 Dir = MenuOption(X, Y, W, H, LOCTEXT("OptDifficulty", "Сложность").ToString(), UMythSettingsSubsystem::GetDifficultyName(S.Difficulty).ToString()))
	{
		S.Difficulty = static_cast<EMythDifficulty>((static_cast<int32>(S.Difficulty) + Dir + 3) % 3);
		bChanged = true;
	}
	Y += Step;
	DrawMenuText(LOCTEXT("DifficultyNote", "Сказание: героиня получает почти вдвое меньше урона. Испытание богов: на 40% больше.").ToString(), X + 20.f, Y - 6.f, MythMenuColors::Dim, 0.9f);
	Y += 30.f;
	if (const int32 Dir = MenuOption(X, Y, W, H, LOCTEXT("OptFov", "Поле зрения").ToString(), FString::Printf(TEXT("%d°"), FMath::RoundToInt(S.FieldOfView))))
	{
		S.FieldOfView = FMath::Clamp(S.FieldOfView + Dir * 5.f, 70.f, 120.f);
		bChanged = true;
	}
	Y += Step;
	if (const int32 Dir = MenuOption(X, Y, W, H, LOCTEXT("OptBob", "Покачивание камеры").ToString(), MenuOnOff(S.bCameraBob)))
	{
		S.bCameraBob = !S.bCameraBob;
		bChanged = true;
		(void)Dir;
	}
	Y += Step;
	if (const int32 Dir = MenuOption(X, Y, W, H, LOCTEXT("OptHudScale", "Масштаб интерфейса").ToString(), MenuPercent(S.HudScale)))
	{
		S.HudScale = FMath::Clamp(S.HudScale + Dir * 0.05f, 0.7f, 1.3f);
		bChanged = true;
	}
	Y += Step;
	if (MenuOption(X, Y, W, H, LOCTEXT("OptEnemyBars", "Полоски здоровья врагов").ToString(), MenuOnOff(S.bShowEnemyHealthBars)) != 0)
	{
		S.bShowEnemyHealthBars = !S.bShowEnemyHealthBars;
		bChanged = true;
	}
	Y += Step;
	if (MenuOption(X, Y, W, H, LOCTEXT("OptSubtitles", "Субтитры").ToString(), MenuOnOff(S.bSubtitles)) != 0)
	{
		S.bSubtitles = !S.bSubtitles;
		bChanged = true;
	}
	Y += Step;
	if (MenuOption(X, Y, W, H, LOCTEXT("OptFps", "Счётчик кадров").ToString(), MenuOnOff(S.bShowFps)) != 0)
	{
		S.bShowFps = !S.bShowFps;
		bChanged = true;
	}
	Y += Step;
	if (bChanged)
	{
		Settings->Commit();
	}
}

void AMythHUD::DrawSettingsGraphics(float X, float& Y, float W)
{
	UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(this);
	FMythGraphicsSettings& G = Settings->GetPendingGraphics();
	FMythUserSettings& S = Settings->EditSettings();
	const float H = 36.f, Step = 40.f;

	auto WindowModeName = [](EWindowMode::Type Mode)
	{
		switch (Mode)
		{
		case EWindowMode::Fullscreen: return LOCTEXT("WinFull", "Полный экран").ToString();
		case EWindowMode::WindowedFullscreen: return LOCTEXT("WinBorderless", "Окно без рамки").ToString();
		default: return LOCTEXT("WinWindowed", "Окно").ToString();
		}
	};
	if (const int32 Dir = MenuOption(X, Y, W, H, LOCTEXT("OptWindow", "Режим экрана").ToString(), WindowModeName(G.WindowMode)))
	{
		G.WindowMode = static_cast<EWindowMode::Type>((static_cast<int32>(G.WindowMode) + Dir + 3) % 3);
	}
	Y += Step;

	const TArray<FIntPoint> Resolutions = Settings->GetSupportedResolutions();
	if (const int32 Dir = MenuOption(X, Y, W, H, LOCTEXT("OptResolution", "Разрешение").ToString(), FString::Printf(TEXT("%d × %d"), G.Resolution.X, G.Resolution.Y)))
	{
		const int32 Current = FMath::Max(0, Resolutions.IndexOfByKey(G.Resolution));
		G.Resolution = Resolutions[(Current + Dir + Resolutions.Num()) % Resolutions.Num()];
	}
	Y += Step;

	if (const int32 Dir = MenuOption(X, Y, W, H, LOCTEXT("OptOverall", "Общее качество").ToString(), MenuQualityName(G.Overall)))
	{
		G.Overall = FMath::Clamp(G.Overall < 0 ? 2 : G.Overall + Dir, 0, 4);
		G.Shadows = G.GlobalIllumination = G.Reflections = G.PostProcess = G.Textures = G.Effects = G.ViewDistance = G.Foliage = G.AntiAliasing = G.Overall;
	}
	Y += Step;

	struct FQualityRow
	{
		FText Label;
		int32* Value;
	};
	const FQualityRow Rows[] = {
		{ LOCTEXT("OptShadows", "Тени"), &G.Shadows },
		{ LOCTEXT("OptGI", "Глобальное освещение"), &G.GlobalIllumination },
		{ LOCTEXT("OptReflections", "Отражения"), &G.Reflections },
		{ LOCTEXT("OptPost", "Постобработка"), &G.PostProcess },
		{ LOCTEXT("OptTextures", "Текстуры"), &G.Textures },
		{ LOCTEXT("OptEffects", "Эффекты"), &G.Effects },
		{ LOCTEXT("OptView", "Дальность прорисовки"), &G.ViewDistance },
		{ LOCTEXT("OptFoliage", "Растительность"), &G.Foliage },
		{ LOCTEXT("OptAA", "Сглаживание"), &G.AntiAliasing },
	};
	for (const FQualityRow& Row : Rows)
	{
		if (const int32 Dir = MenuOption(X + 40.f, Y, W - 40.f, H, Row.Label.ToString(), MenuQualityName(*Row.Value)))
		{
			*Row.Value = FMath::Clamp(*Row.Value + Dir, 0, 4);
			const int32 First = G.Shadows;
			const bool bUniform = G.GlobalIllumination == First && G.Reflections == First && G.PostProcess == First && G.Textures == First
				&& G.Effects == First && G.ViewDistance == First && G.Foliage == First && G.AntiAliasing == First;
			G.Overall = bUniform ? First : -1;
		}
		Y += Step;
	}

	if (const int32 Dir = MenuOption(X, Y, W, H, LOCTEXT("OptScale", "Чёткость рендеринга").ToString(), MenuPercent(G.ResolutionScale)))
	{
		G.ResolutionScale = FMath::Clamp(G.ResolutionScale + Dir * 0.05f, 0.5f, 1.f);
	}
	Y += Step;
	if (MenuOption(X, Y, W, H, LOCTEXT("OptVSync", "Вертикальная синхронизация").ToString(), MenuOnOff(G.bVSync)) != 0)
	{
		G.bVSync = !G.bVSync;
	}
	Y += Step;
	{
		static const float Limits[] = { 30.f, 60.f, 90.f, 120.f, 144.f, 165.f, 240.f, 0.f };
		const int32 NumLimits = UE_ARRAY_COUNT(Limits);
		int32 Current = NumLimits - 1;
		for (int32 Index = 0; Index < NumLimits; ++Index)
		{
			if (FMath::IsNearlyEqual(Limits[Index], G.FrameRateLimit, 0.5f))
			{
				Current = Index;
			}
		}
		const FString Value = G.FrameRateLimit <= 0.f ? LOCTEXT("NoLimit", "Без ограничения").ToString() : FString::Printf(TEXT("%d"), FMath::RoundToInt(G.FrameRateLimit));
		if (const int32 Dir = MenuOption(X, Y, W, H, LOCTEXT("OptFrameLimit", "Ограничение кадров").ToString(), Value))
		{
			G.FrameRateLimit = Limits[(Current + Dir + NumLimits) % NumLimits];
		}
		Y += Step;
	}

	// Applied immediately (not engine scalability).
	if (const int32 Dir = MenuOption(X, Y, W, H, LOCTEXT("OptBrightness", "Яркость").ToString(), MenuPercent(S.Brightness)))
	{
		S.Brightness = FMath::Clamp(S.Brightness + Dir * 0.05f, 0.5f, 1.5f);
		Settings->Commit();
	}
	Y += Step;
	if (MenuOption(X, Y, W, H, LOCTEXT("OptMotionBlur", "Размытие в движении").ToString(), MenuOnOff(S.bMotionBlur)) != 0)
	{
		S.bMotionBlur = !S.bMotionBlur;
		Settings->Commit();
	}
	Y += Step;
}

void AMythHUD::DrawSettingsAudio(float X, float& Y, float W)
{
	UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(this);
	FMythUserSettings& S = Settings->EditSettings();
	const float H = 46.f, Step = 56.f;
	struct FVolumeRow
	{
		FText Label;
		float* Value;
	};
	const FVolumeRow Rows[] = {
		{ LOCTEXT("VolMaster", "Общая громкость"), &S.MasterVolume },
		{ LOCTEXT("VolMusic", "Музыка"), &S.MusicVolume },
		{ LOCTEXT("VolEffects", "Эффекты"), &S.EffectsVolume },
		{ LOCTEXT("VolVoice", "Голоса"), &S.VoiceVolume },
		{ LOCTEXT("VolAmbience", "Окружение"), &S.AmbienceVolume },
	};
	for (const FVolumeRow& Row : Rows)
	{
		if (const int32 Dir = MenuOption(X, Y, W, H, Row.Label.ToString(), MenuPercent(*Row.Value)))
		{
			*Row.Value = FMath::Clamp(*Row.Value + Dir * 0.05f, 0.f, 1.f);
			Settings->Commit();
		}
		Y += Step;
	}
	DrawMenuParagraph(LOCTEXT("AudioNote", "Общая громкость действует на весь звук; музыка, эффекты, голоса и звуки окружения регулируются отдельно.").ToString(), X + 20.f, Y + 10.f, W - 40.f, MythMenuColors::Dim, 0.95f);
}

void AMythHUD::DrawSettingsControls(float X, float& Y, float W)
{
	AMythPlayerController* PC = MenuPC.Get();
	UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(this);
	FMythUserSettings& S = Settings->EditSettings();
	const float H = 36.f, Step = 40.f;

	if (const int32 Dir = MenuOption(X, Y, W, H, LOCTEXT("OptMouse", "Чувствительность мыши").ToString(), FString::Printf(TEXT("%.2f"), S.MouseSensitivity)))
	{
		S.MouseSensitivity = FMath::Clamp(S.MouseSensitivity + Dir * 0.05f, 0.1f, 4.f);
		Settings->Commit();
	}
	Y += Step;
	if (const int32 Dir = MenuOption(X, Y, W, H, LOCTEXT("OptPad", "Чувствительность геймпада").ToString(), FString::Printf(TEXT("%.2f"), S.GamepadSensitivity)))
	{
		S.GamepadSensitivity = FMath::Clamp(S.GamepadSensitivity + Dir * 0.05f, 0.1f, 4.f);
		Settings->Commit();
	}
	Y += Step;
	if (MenuOption(X, Y, W, H, LOCTEXT("OptInvert", "Инверсия по вертикали").ToString(), MenuOnOff(S.bInvertY)) != 0)
	{
		S.bInvertY = !S.bInvertY;
		Settings->Commit();
	}
	Y += Step + 10.f;

	DrawMenuText(LOCTEXT("BindingsHeader", "КЛАВИАТУРА И МЫШЬ  ·  выберите действие и нажмите новую клавишу").ToString(), X + 20.f, Y, MythPalette::DivineGold, 0.95f);
	Y += 32.f;
	for (const FMythBindableAction& Action : UMythInputConfig::GetBindableActions())
	{
		const bool bWaiting = PC && PC->GetRebindAction() == Action.Id;
		const FString Value = bWaiting ? LOCTEXT("PressKey", "Нажмите клавишу…  (Esc — отмена)").ToString() : Settings->GetBoundKey(Action.Id).GetDisplayName().ToString();
		if (MenuButton(X, Y, W, H, Action.Label.ToString()) && PC)
		{
			PC->BeginRebind(Action.Id);
		}
		DrawMenuTextRight(Value, X + W - 24.f, Y + H * 0.5f - 11.f, bWaiting ? MythMenuColors::Focus : MythPalette::DivineGold, 1.1f);
		Y += Step;
	}
	DrawMenuText(LOCTEXT("PadNote", "Геймпад: раскладка фиксирована (см. README). Esc, Tab и P заняты меню.").ToString(), X + 20.f, Y + 4.f, MythMenuColors::Dim, 0.9f);
}

// ---------------------------------------------------------------------------
// Progression
// ---------------------------------------------------------------------------

void AMythHUD::DrawProgressionMenu()
{
	AMythPlayerController* PC = MenuPC.Get();
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	if (!PC || !Progression)
	{
		return;
	}
	DrawMenuBackdrop(0.82f, false);
	DrawMenuText(LOCTEXT("ProgTitle", "ПРОКАЧКА").ToString(), 40.f, 28.f, MythPalette::DivineGold, 1.4f, true);

	// Currencies and Divinity, top right.
	DrawMenuTextRight(FText::Format(LOCTEXT("ProgCurrencies", "Ихор  {0}      Очки Искры  {1}      Небесная бронза  {2}"), Progression->GetIchor(), Progression->GetSparkPoints(), Progression->GetBronze()).ToString(), 1880.f, 30.f, MythPalette::Ichor, 1.15f);
	DrawMenuTextRight(FText::Format(LOCTEXT("ProgDivinity", "Божественность {0}%  —  {1}"), FMath::RoundToInt(Progression->GetDivinity()), MenuDivinityTitle(Progression->GetDivinity())).ToString(), 1880.f, 62.f, MythPalette::DivineGold, 1.f);
	DrawMenuBar(1380.f, 92.f, 500.f, 6.f, Progression->GetDivinity() / 100.f, MythPalette::DivineGold);

	switch (PC->GetMenuTab())
	{
	case 1: DrawForgeTab(); break;
	case 2: DrawRelicsTab(); break;
	case 3: DrawCodexTab(); break;
	case 4: DrawChronicleTab(); break;
	default: DrawSkillsTab(); break;
	}
	if (PC->GetTopMenu() != EMythMenuScreen::Progression)
	{
		return;
	}

	const TArray<FText> Tabs = { LOCTEXT("PTabSkills", "Ветви Искры"), LOCTEXT("PTabForge", "Кузня"), LOCTEXT("PTabRelics", "Реликвии"), LOCTEXT("PTabCodex", "Кодекс"), LOCTEXT("PTabChronicle", "Летопись") };
	const int32 NewTab = MenuTabs(80.f, 118.f, 230.f, 46.f, Tabs, PC->GetMenuTab());
	if (NewTab != PC->GetMenuTab())
	{
		PC->SetMenuTab(NewTab);
	}
	DrawMenuHints(LOCTEXT("ProgHints", "Enter / ЛКМ — изучить, купить, надеть   ·   Q / E — вкладки   ·   Tab / Esc — назад").ToString());
}

void AMythHUD::DrawSkillsTab()
{
	AMythPlayerController* PC = MenuPC.Get();
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);

	// Core Spark upgrades (from the vertical slice) as the trunk above the branches.
	const EMythUpgrade CoreUpgrades[] = { EMythUpgrade::ForgeHeat, EMythUpgrade::Vitality };
	float CoreX = 40.f;
	for (const EMythUpgrade Upgrade : CoreUpgrades)
	{
		const FMythUpgradeInfo Info = UMythProgressionSubsystem::GetUpgradeInfo(Upgrade);
		const int32 Level = Progression->GetUpgradeLevel(Upgrade);
		const bool bMaxed = Level >= Info.MaxLevel;
		const FString Sub = FString::Printf(TEXT("%s   ·   %s"), *Info.Description.ToString(),
			bMaxed ? *LOCTEXT("CoreMax", "макс.").ToString() : *FText::Format(LOCTEXT("CoreCost", "{0} Очк. Искры"), Progression->GetUpgradeCost(Upgrade)).ToString());
		if (MenuButton(CoreX, 190.f, 740.f, 70.f, FString::Printf(TEXT("%s   %d/%d"), *Info.Name.ToString(), Level, Info.MaxLevel), Progression->CanPurchase(Upgrade), EMythMenuStyle::Primary, Sub))
		{
			Progression->TryPurchase(Upgrade);
		}
		CoreX += 760.f;
	}

	// Five branches.
	const float ColumnW = 290.f, ColumnStep = 300.f, NodeH = 104.f, TierStep = 124.f, HeaderY = 284.f, NodesY = 344.f;
	const FMythSkillNode* FocusedNode = nullptr;
	for (int32 PantheonIndex = 0; PantheonIndex < static_cast<int32>(EMythPantheon::Count); ++PantheonIndex)
	{
		const EMythPantheon Pantheon = static_cast<EMythPantheon>(PantheonIndex);
		const FMythPantheonInfo& Info = MythCatalog::GetPantheon(Pantheon);
		const float X = 40.f + PantheonIndex * ColumnStep;
		DrawMenuText(Info.Name.ToString(), X + 4.f, HeaderY, Info.Color, 1.2f);
		DrawMenuText(FText::Format(LOCTEXT("BranchPts", "{0}  ·  {1} очк."), Info.Pantheon, Progression->GetBranchPoints(Pantheon)).ToString(), X + 4.f, HeaderY + 28.f, MythMenuColors::Dim, 0.9f);

		for (const FMythSkillNode& Node : MythCatalog::GetSkillNodes())
		{
			if (Node.Pantheon != Pantheon)
			{
				continue;
			}
			const float Y = NodesY + Node.Tier * TierStep;
			const int32 Rank = Progression->GetSkillRank(Node.Id);
			const bool bCanBuy = Progression->CanBuySkill(Node.Id);
			const bool bLearned = Rank > 0;

			// Connector to the previous tier.
			if (Node.Tier > 0)
			{
				const bool bParentLearned = !Node.Requires.IsNone() && Progression->GetSkillRank(Node.Requires) > 0;
				const FLinearColor LineColor = bParentLearned ? Info.Color : MythMenuColors::Faint;
				DrawRect(LineColor, MX(X + ColumnW * 0.5f) - MS(1.5f), MY(Y - (TierStep - NodeH)), MS(3.f), MS(TierStep - NodeH));
			}

			const FBox2D Rect(FVector2D(MX(X), MY(Y)), FVector2D(MX(X + ColumnW), MY(Y + NodeH)));
			bool bFocused = false;
			int32 Horizontal = 0;
			if (MenuInteract(Rect, false, bFocused, Horizontal))
			{
				Progression->TryBuySkill(Node.Id);
			}
			if (bFocused)
			{
				FocusedNode = &Node;
			}

			FLinearColor Back = FLinearColor(0.f, 0.f, 0.f, 0.45f);
			if (bLearned) { Back = FLinearColor(Info.Color.R * 0.25f, Info.Color.G * 0.25f, Info.Color.B * 0.25f, 0.9f); }
			if (bFocused) { Back = FLinearColor(0.3f, 0.22f, 0.1f, 0.97f); }
			DrawRect(Back, Rect.Min.X, Rect.Min.Y, MS(ColumnW), MS(NodeH));
			const FLinearColor Border = bFocused ? MythMenuColors::Focus : (bCanBuy ? Info.Color : (bLearned ? Info.Color * 0.7f : MythMenuColors::Faint));
			const float Thick = MS(bCanBuy || bFocused ? 3.f : 1.5f);
			DrawRect(Border, Rect.Min.X, Rect.Min.Y, MS(ColumnW), Thick);
			DrawRect(Border, Rect.Min.X, Rect.Max.Y - Thick, MS(ColumnW), Thick);
			DrawRect(Border, Rect.Min.X, Rect.Min.Y, Thick, MS(NodeH));
			DrawRect(Border, Rect.Max.X - Thick, Rect.Min.Y, Thick, MS(NodeH));

			const FLinearColor NameColor = bLearned || bCanBuy ? MythMenuColors::Text : MythMenuColors::Dim;
			DrawMenuText(Node.Name.ToString(), X + 14.f, Y + 12.f, NameColor, 1.1f);
			if (Node.bKeystone)
			{
				DrawMenuText(LOCTEXT("Keystone", "КЛЮЧЕВОЙ").ToString(), X + 14.f, Y + 42.f, Info.Color, 0.85f);
			}
			// Rank pips.
			for (int32 Pip = 0; Pip < Node.MaxRank; ++Pip)
			{
				DrawRect(Pip < Rank ? Info.Color : MythMenuColors::Faint, MX(X + 14.f + Pip * 22.f), MY(Y + NodeH - 26.f), MS(16.f), MS(12.f));
			}
			const FString Cost = Rank >= Node.MaxRank ? LOCTEXT("NodeMax", "изучено").ToString() : FText::Format(LOCTEXT("NodeCost", "{0} ОИ"), Node.CostPerRank).ToString();
			DrawMenuTextRight(Cost, X + ColumnW - 12.f, Y + NodeH - 32.f, bCanBuy ? MythPalette::Ichor : MythMenuColors::Dim, 0.95f);
		}
	}

	// Detail panel for the focused node.
	const float PX = 1545.f, PY = 284.f, PW = 345.f, PH = 690.f;
	DrawMenuPanel(PX, PY, PW, PH, FocusedNode ? MythCatalog::GetPantheon(FocusedNode->Pantheon).Color : MythPalette::Bronze);
	float Y = PY + 22.f;
	if (FocusedNode)
	{
		const FMythPantheonInfo& Info = MythCatalog::GetPantheon(FocusedNode->Pantheon);
		const int32 Rank = Progression->GetSkillRank(FocusedNode->Id);
		Y = DrawMenuParagraph(FocusedNode->Name.ToString(), PX + 22.f, Y, PW - 44.f, MythMenuColors::Text, 1.3f) + 4.f;
		DrawMenuText(Info.Pantheon.ToString(), PX + 22.f, Y, Info.Color, 0.95f);
		Y += 34.f;
		Y = DrawMenuParagraph(FocusedNode->Description.ToString(), PX + 22.f, Y, PW - 44.f, MythMenuColors::Dim, 1.f) + 14.f;
		DrawMenuText(FText::Format(LOCTEXT("DetailRank", "Ранг {0} / {1}  ·  за ранг:"), Rank, FocusedNode->MaxRank).ToString(), PX + 22.f, Y, MythMenuColors::Text, 1.f);
		Y += 30.f;
		for (const FText& Line : FocusedNode->PerRank.Describe())
		{
			Y = DrawMenuParagraph(Line.ToString(), PX + 30.f, Y, PW - 52.f, MythPalette::Ichor, 1.f) + 4.f;
		}
		Y += 10.f;
		const float DivinityDelta = Info.DivinityPerPoint * FocusedNode->CostPerRank + (Rank == 0 ? FocusedNode->DivinityOnPurchase : 0.f);
		if (!FMath::IsNearlyZero(DivinityDelta))
		{
			const FString DivText = FText::Format(DivinityDelta > 0.f ? LOCTEXT("DetailDivUp", "Божественность +{0}%") : LOCTEXT("DetailDivDown", "Человечность +{0}%"), FMath::RoundToInt(FMath::Abs(DivinityDelta))).ToString();
			DrawMenuText(DivText, PX + 22.f, Y, DivinityDelta > 0.f ? MythPalette::DivineGold : MythMenuColors::Good, 1.f);
			Y += 30.f;
		}
		FText Reason;
		if (Progression->CanBuySkill(FocusedNode->Id, &Reason))
		{
			DrawMenuText(FText::Format(LOCTEXT("DetailBuy", "Изучить: {0} Очк. Искры"), FocusedNode->CostPerRank).ToString(), PX + 22.f, Y, MythMenuColors::Good, 1.05f);
		}
		else
		{
			Y = DrawMenuParagraph(Reason.ToString(), PX + 22.f, Y, PW - 44.f, Rank >= FocusedNode->MaxRank ? MythMenuColors::Good : MythMenuColors::Denied, 1.05f);
		}
	}
	else
	{
		DrawMenuParagraph(LOCTEXT("SkillsIntro", "Пять ветвей Искры: по одной от каждого пантеона Сплетённых земель. Огонь, скорость и ярость приближают Ксанту к богам; ветвь Родовой памяти хранит её человечность. Ключевые навыки открываются в глубине ветви и зависят от Божественности.").ToString(), PX + 22.f, Y, PW - 44.f, MythMenuColors::Dim, 1.f);
	}

	// Respec.
	const int32 RespecCost = Progression->GetRespecCost();
	if (MenuButton(PX + 16.f, PY + PH - 72.f, PW - 32.f, 56.f, LOCTEXT("Respec", "Перековать Искру").ToString(), Progression->CanRespec(), EMythMenuStyle::Danger, FText::Format(LOCTEXT("RespecSub", "{0} ихора, Божественность не вернуть"), RespecCost).ToString()))
	{
		PC->RequestConfirm(FText::Format(LOCTEXT("RespecConfirm", "Перековать Искру за {0} ихора? Все Очки Искры из ветвей вернутся, Божественность останется прежней."), RespecCost), [Progression]() { Progression->TryRespec(); });
	}
}

void AMythHUD::DrawForgeTab()
{
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	const AMythCharacter* Hero = Cast<AMythCharacter>(GetOwningPawn());

	const FMythWeaponMod* FocusedMod = nullptr;
	EMythWeaponKind FocusedWeapon = EMythWeaponKind::Sling;
	bool bFocusedForge = false;

	for (int32 WeaponIndex = 0; WeaponIndex < static_cast<int32>(EMythWeaponKind::Count); ++WeaponIndex)
	{
		const EMythWeaponKind Weapon = static_cast<EMythWeaponKind>(WeaponIndex);
		const float X = 40.f + WeaponIndex * 750.f, W = 730.f;
		DrawMenuText(MythCatalog::GetWeaponName(Weapon).ToString(), X + 4.f, 196.f, MythPalette::DivineGold, 1.35f);

		// Forge level (the slice's ichor upgrade).
		const EMythUpgrade Upgrade = Weapon == EMythWeaponKind::Sling ? EMythUpgrade::SlingForge : EMythUpgrade::CrossbowForge;
		const FMythUpgradeInfo Info = UMythProgressionSubsystem::GetUpgradeInfo(Upgrade);
		const int32 Level = Progression->GetUpgradeLevel(Upgrade);
		const FString ForgeSub = Level >= Info.MaxLevel ? LOCTEXT("ForgeMax", "Кузня на пределе").ToString()
			: FText::Format(LOCTEXT("ForgeNext", "{0}   ·   {1} ихора"), Info.Description, Progression->GetUpgradeCost(Upgrade)).ToString();
		{
			const bool bWasFocused = MenuPC.IsValid() && MenuPC->GetMenuFocus() == MenuItems.Num();
			if (MenuButton(X, 240.f, W, 70.f, FText::Format(LOCTEXT("ForgeLevel", "Уровень кузни  {0} / {1}"), Level, Info.MaxLevel).ToString(), Progression->CanPurchase(Upgrade), EMythMenuStyle::Primary, ForgeSub))
			{
				Progression->TryPurchase(Upgrade);
			}
			if (bWasFocused && !bMenuPassive)
			{
				bFocusedForge = true;
				FocusedWeapon = Weapon;
			}
		}

		float Y = 330.f;
		for (const FMythWeaponMod& Mod : MythCatalog::GetWeaponMods())
		{
			if (Mod.Weapon != Weapon)
			{
				continue;
			}
			const bool bOwned = Progression->IsWeaponModOwned(Mod.Id);
			const bool bFitted = Progression->IsWeaponModFitted(Mod.Id);
			FText Reason;
			const bool bCan = Progression->CanBuyWeaponMod(Mod.Id, &Reason);
			FString Status;
			if (bFitted) { Status = LOCTEXT("ModStatusFitted", "установлено").ToString(); }
			else if (bOwned) { Status = LOCTEXT("ModStatusOwned", "выковано: нажмите, чтобы установить").ToString(); }
			else if (Mod.BronzeCost > 0) { Status = FText::Format(LOCTEXT("ModCostBronze", "{0} ихора  ·  {1} бронзы"), Mod.IchorCost, Mod.BronzeCost).ToString(); }
			else { Status = FText::Format(LOCTEXT("ModCost", "{0} ихора"), Mod.IchorCost).ToString(); }
			if (!bOwned && Mod.RequiredForgeLevel > Level)
			{
				Status += FText::Format(LOCTEXT("ModForgeReq", "  ·  кузня {0}"), Mod.RequiredForgeLevel).ToString();
			}

			const bool bWasFocused = MenuPC.IsValid() && MenuPC->GetMenuFocus() == MenuItems.Num();
			if (MenuButton(X, Y, W, 66.f, Mod.Name.ToString(), bCan || bFitted, EMythMenuStyle::Primary, Status, bFitted))
			{
				Progression->TryBuyOrFitWeaponMod(Mod.Id);
			}
			if (bWasFocused && !bMenuPassive)
			{
				FocusedMod = &Mod;
			}
			Y += 74.f;
		}
	}

	// Detail panel: focused mod and the weapon's live stats.
	const float PX = 1540.f, PY = 196.f, PW = 350.f, PH = 780.f;
	DrawMenuPanel(PX, PY, PW, PH, MythPalette::Ichor);
	float Y = PY + 22.f;
	if (FocusedMod)
	{
		FocusedWeapon = FocusedMod->Weapon;
		Y = DrawMenuParagraph(FocusedMod->Name.ToString(), PX + 22.f, Y, PW - 44.f, MythMenuColors::Text, 1.25f) + 6.f;
		Y = DrawMenuParagraph(FocusedMod->Description.ToString(), PX + 22.f, Y, PW - 44.f, MythMenuColors::Dim, 1.f) + 12.f;
		for (const FText& Line : FocusedMod->Bonus.Describe())
		{
			Y = DrawMenuParagraph(Line.ToString(), PX + 30.f, Y, PW - 52.f, MythPalette::Ichor, 1.f) + 4.f;
		}
		if (!FocusedMod->ExclusiveGroup.IsNone())
		{
			Y = DrawMenuParagraph(LOCTEXT("ModExclusive", "Альтернатива: одновременно стоит только один вариант, переключение бесплатно.").ToString(), PX + 22.f, Y + 8.f, PW - 44.f, MythPalette::DivineGold, 0.95f);
		}
		FText Reason;
		if (!Progression->CanBuyWeaponMod(FocusedMod->Id, &Reason) && !Progression->IsWeaponModFitted(FocusedMod->Id))
		{
			Y = DrawMenuParagraph(Reason.ToString(), PX + 22.f, Y + 8.f, PW - 44.f, MythMenuColors::Denied, 1.f);
		}
		Y += 16.f;
	}
	else if (bFocusedForge)
	{
		Y = DrawMenuParagraph(LOCTEXT("ForgeHelp", "Уровень кузни усиливает оружие целиком и открывает доступ к сложным модификациям. Ихор добывается с врагов и в сокровищницах, небесная бронза — с уровнями и редкими находками.").ToString(), PX + 22.f, Y, PW - 44.f, MythMenuColors::Dim, 1.f) + 16.f;
	}
	else
	{
		Y = DrawMenuParagraph(LOCTEXT("ForgeIntro", "Кузня: уровни оружия и модификации. Модификации из одной группы взаимоисключающие.").ToString(), PX + 22.f, Y, PW - 44.f, MythMenuColors::Dim, 1.f) + 16.f;
	}

	if (const AMythWeapon* Weapon = MenuFindWeapon(Hero, FocusedWeapon))
	{
		const FMythWeaponStats Stats = Weapon->GetStats();
		DrawMenuText(FText::Format(LOCTEXT("LiveStats", "{0}: сейчас"), MythCatalog::GetWeaponName(FocusedWeapon)).ToString(), PX + 22.f, Y, MythPalette::DivineGold, 1.f);
		Y += 32.f;
		FNumberFormattingOptions OneDecimal;
		OneDecimal.MaximumFractionalDigits = 1;
		OneDecimal.MinimumFractionalDigits = 1;
		const TArray<FText> Lines = {
			FText::Format(LOCTEXT("StatDamage", "Урон: {0}"), FText::AsNumber(Stats.Damage, &OneDecimal)),
			FText::Format(LOCTEXT("StatRate", "Выстрелов в секунду: {0}"), FText::AsNumber(Stats.ShotsPerSecond, &OneDecimal)),
			FText::Format(LOCTEXT("StatMag", "Обойма: {0}  ·  запас: {1}"), Stats.MagazineSize, Stats.MaxReserve),
			FText::Format(LOCTEXT("StatReload", "Перезарядка: {0} с"), FText::AsNumber(Stats.ReloadTime, &OneDecimal)),
			FText::Format(LOCTEXT("StatWeak", "Множитель по слабым местам: ×{0}"), FText::AsNumber(Stats.WeakPointMultiplier, &OneDecimal)),
			FText::Format(LOCTEXT("StatAlt", "{0}: перезарядка {1} с"), Weapon->GetAltFireName(), FText::AsNumber(Weapon->GetAltFireCooldown(), &OneDecimal)),
		};
		DrawStatLines(Lines, PX + 30.f, Y, PW - 52.f, MythMenuColors::Text, 30.f);
	}
}

void AMythHUD::DrawRelicsTab()
{
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	const FMythRelic* FocusedRelic = nullptr;
	const FMythProgressionData& Data = Progression->GetData();
	const int32 Slots = Progression->GetRelicSlots();

	// Worn relics.
	DrawMenuText(FText::Format(LOCTEXT("RelicSlotsTitle", "Надето: {0} / {1}"), Data.EquippedRelics.Num(), Slots).ToString(), 44.f, 196.f, MythPalette::DivineGold, 1.2f);
	for (int32 Slot = 0; Slot < MythCatalog::MaxRelicSlots; ++Slot)
	{
		const float X = 40.f + Slot * 300.f, Y = 236.f, W = 290.f, H = 96.f;
		if (Slot >= Slots)
		{
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), MX(X), MY(Y), MS(W), MS(H));
			const FString Lock = Slot == 2 ? LOCTEXT("SlotLock5", "Откроется на уровне 5").ToString()
				: Slot == 3 ? LOCTEXT("SlotLock10", "Откроется на уровне 10").ToString()
				: LOCTEXT("SlotLockKey", "Ключевой навык «Скрижаль судеб»").ToString();
			DrawMenuText(Lock, X + W * 0.5f, Y + H * 0.5f - 11.f, MythMenuColors::Dim, 0.9f, false, true);
			continue;
		}
		if (Data.EquippedRelics.IsValidIndex(Slot))
		{
			const FMythRelic* Relic = MythCatalog::FindRelic(Data.EquippedRelics[Slot]);
			const bool bWasFocused = MenuPC.IsValid() && MenuPC->GetMenuFocus() == MenuItems.Num();
			if (Relic && MenuButton(X, Y, W, H, Relic->Name.ToString(), true, EMythMenuStyle::Card, LOCTEXT("RelicTakeOff", "нажмите, чтобы снять").ToString(), true))
			{
				Progression->TryToggleRelic(Relic->Id);
				return;
			}
			if (bWasFocused && !bMenuPassive)
			{
				FocusedRelic = Relic;
			}
		}
		else
		{
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.5f), MX(X), MY(Y), MS(W), MS(H));
			DrawRect(MythMenuColors::Faint, MX(X), MY(Y + H) - MS(2.f), MS(W), MS(2.f));
			DrawMenuText(LOCTEXT("RelicEmptySlot", "Свободная ячейка").ToString(), X + W * 0.5f, Y + H * 0.5f - 11.f, MythMenuColors::Dim, 1.f, false, true);
		}
	}

	// Collection.
	DrawMenuText(FText::Format(LOCTEXT("RelicCollection", "Собрано: {0} / {1}"), Data.OwnedRelics.Num(), MythCatalog::GetRelics().Num()).ToString(), 44.f, 356.f, MythPalette::DivineGold, 1.2f);
	const TArray<FMythRelic>& Relics = MythCatalog::GetRelics();
	for (int32 Index = 0; Index < Relics.Num(); ++Index)
	{
		const FMythRelic& Relic = Relics[Index];
		const float X = 40.f + (Index % 5) * 300.f, Y = 396.f + (Index / 5) * 128.f, W = 290.f, H = 116.f;
		const bool bOwned = Progression->IsRelicOwned(Relic.Id);
		const bool bEquipped = Progression->IsRelicEquipped(Relic.Id);
		const FMythPantheonInfo& Pantheon = MythCatalog::GetPantheon(Relic.Pantheon);

		const FBox2D Rect(FVector2D(MX(X), MY(Y)), FVector2D(MX(X + W), MY(Y + H)));
		bool bFocused = false;
		int32 Horizontal = 0;
		if (MenuInteract(Rect, false, bFocused, Horizontal) && bOwned)
		{
			Progression->TryToggleRelic(Relic.Id);
		}
		if (bFocused)
		{
			FocusedRelic = &Relic;
		}
		FLinearColor Back = bOwned ? FLinearColor(0.12f, 0.09f, 0.06f, 0.92f) : FLinearColor(0.f, 0.f, 0.f, 0.45f);
		if (bFocused) { Back = FLinearColor(0.3f, 0.22f, 0.1f, 0.97f); }
		DrawRect(Back, Rect.Min.X, Rect.Min.Y, MS(W), MS(H));
		DrawRect(bEquipped ? MythMenuColors::Relic : (bFocused ? MythMenuColors::Focus : (bOwned ? Pantheon.Color * 0.8f : MythMenuColors::Faint)), Rect.Min.X, Rect.Min.Y, MS(4.f), MS(H));
		if (bOwned)
		{
			DrawMenuParagraph(Relic.Name.ToString(), X + 18.f, Y + 12.f, W - 30.f, MythMenuColors::Text, 1.05f);
			DrawMenuText(Pantheon.Pantheon.ToString(), X + 18.f, Y + H - 56.f, Pantheon.Color, 0.85f);
			FString TagLine;
			if (bEquipped) { TagLine = LOCTEXT("TagWorn", "надета").ToString(); }
			if (Relic.bCursed) { TagLine += (TagLine.IsEmpty() ? TEXT("") : TEXT("  ·  ")) + LOCTEXT("TagCursed", "с изъяном").ToString(); }
			DrawMenuText(TagLine, X + 18.f, Y + H - 30.f, bEquipped ? MythMenuColors::Relic : MythMenuColors::Denied, 0.85f);
		}
		else
		{
			DrawMenuText(TEXT("? ? ?"), X + W * 0.5f, Y + 30.f, MythMenuColors::Dim, 1.3f, false, true);
			DrawMenuText(Pantheon.Pantheon.ToString(), X + W * 0.5f, Y + H - 36.f, MythMenuColors::Dim, 0.85f, false, true);
		}
	}

	// Detail panel.
	const float PX = 1545.f, PY = 196.f, PW = 345.f, PH = 780.f;
	DrawMenuPanel(PX, PY, PW, PH, MythMenuColors::Relic);
	float Y = PY + 22.f;
	if (FocusedRelic && Progression->IsRelicOwned(FocusedRelic->Id))
	{
		Y = DrawMenuParagraph(FocusedRelic->Name.ToString(), PX + 22.f, Y, PW - 44.f, MythMenuColors::Text, 1.3f) + 4.f;
		DrawMenuText(MythCatalog::GetPantheon(FocusedRelic->Pantheon).Pantheon.ToString(), PX + 22.f, Y, MythCatalog::GetPantheon(FocusedRelic->Pantheon).Color, 0.95f);
		Y += 34.f;
		Y = DrawMenuParagraph(FocusedRelic->Lore.ToString(), PX + 22.f, Y, PW - 44.f, MythMenuColors::Dim, 1.f) + 14.f;
		TArray<bool> Penalties;
		const TArray<FText> Lines = FocusedRelic->Bonus.Describe(&Penalties);
		for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
		{
			const bool bPenalty = Penalties.IsValidIndex(LineIndex) && Penalties[LineIndex];
			Y = DrawMenuParagraph(Lines[LineIndex].ToString(), PX + 30.f, Y, PW - 52.f, bPenalty ? MythMenuColors::Denied : MythPalette::Ichor, 1.f) + 4.f;
		}
		Y += 12.f;
		DrawMenuParagraph(Progression->IsRelicEquipped(FocusedRelic->Id) ? LOCTEXT("RelicHintOff", "Enter / ЛКМ — снять").ToString() : LOCTEXT("RelicHintOn", "Enter / ЛКМ — надеть").ToString(), PX + 22.f, Y, PW - 44.f, MythPalette::DivineGold, 1.f);
	}
	else if (FocusedRelic)
	{
		DrawMenuParagraph(LOCTEXT("RelicUnknown", "Реликвия ещё не найдена. Их приносят новые уровни (каждый третий начиная со второго), редкие трофеи с врагов и тайники.").ToString(), PX + 22.f, Y, PW - 44.f, MythMenuColors::Dim, 1.f);
	}
	else
	{
		DrawMenuParagraph(LOCTEXT("RelicIntro", "Реликвии павших богов дают постоянные бонусы, пока надеты. Ячеек мало: выбирайте под свой стиль. Реликвии с изъяном сильнее, но чего-то стоят.").ToString(), PX + 22.f, Y, PW - 44.f, MythMenuColors::Dim, 1.f);
	}
}

void AMythHUD::DrawCodexTab()
{
	AMythPlayerController* PC = MenuPC.Get();
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	const TArray<FMythCodexEntry>& Codex = Progression->GetCodex();
	if (Codex.Num() == 0)
	{
		DrawMenuText(LOCTEXT("CodexEmpty", "Записей пока нет: читайте таблички, фрески и алтари павших богов.").ToString(), 960.f, 500.f, MythMenuColors::Dim, 1.2f, false, true);
		return;
	}

	const int32 Visible = 15;
	const float ListX = 40.f, ListY = 200.f, RowH = 48.f, ListW = 640.f;
	// Keep the focused entry in view; the wheel scrolls.
	int32 Scroll = PC->GetMenuScroll();
	if (!bMenuPassive && PC->GetMenuInput().Scroll != 0)
	{
		Scroll += PC->GetMenuInput().Scroll;
	}
	const int32 Focus = FMath::Clamp(PC->GetMenuFocus(), 0, Codex.Num() - 1);
	if (Focus < Scroll) { Scroll = Focus; }
	if (Focus >= Scroll + Visible) { Scroll = Focus - Visible + 1; }
	Scroll = FMath::Clamp(Scroll, 0, FMath::Max(0, Codex.Num() - Visible));
	if (!bMenuPassive)
	{
		PC->SetMenuScroll(Scroll);
	}

	const FMythCodexEntry* Selected = &Codex[Focus];
	for (int32 Index = 0; Index < Codex.Num(); ++Index)
	{
		const float Y = ListY + (Index - Scroll) * RowH;
		const bool bVisible = Index >= Scroll && Index < Scroll + Visible;
		const FBox2D Rect(FVector2D(MX(ListX), MY(Y)), FVector2D(MX(ListX + ListW), MY(Y + RowH - 6.f)));
		bool bFocused = false;
		int32 Horizontal = 0;
		MenuInteract(Rect, false, bFocused, Horizontal, bVisible);
		if (bFocused)
		{
			Selected = &Codex[Index];
		}
		if (!bVisible)
		{
			continue;
		}
		DrawRect(bFocused ? FLinearColor(0.3f, 0.22f, 0.1f, 0.97f) : FLinearColor(0.f, 0.f, 0.f, 0.4f), Rect.Min.X, Rect.Min.Y, MS(ListW), MS(RowH - 6.f));
		if (bFocused)
		{
			DrawRect(MythPalette::Ichor, Rect.Min.X, Rect.Min.Y, MS(4.f), MS(RowH - 6.f));
		}
		DrawMenuText(Codex[Index].Title.ToString(), ListX + 20.f, Y + 9.f, bFocused ? FLinearColor::White : MythMenuColors::Text, 1.05f);
	}
	if (Codex.Num() > Visible)
	{
		DrawMenuText(FText::Format(LOCTEXT("CodexScroll", "{0}–{1} из {2}  ·  колесо мыши — прокрутка"), Scroll + 1, FMath::Min(Codex.Num(), Scroll + Visible), Codex.Num()).ToString(), ListX + 4.f, ListY + Visible * RowH + 6.f, MythMenuColors::Dim, 0.9f);
	}

	const float PX = 720.f, PY = 200.f, PW = 1160.f, PH = 760.f;
	DrawMenuPanel(PX, PY, PW, PH, MythPalette::Ichor);
	if (Selected)
	{
		DrawMenuText(Selected->Title.ToString(), PX + 40.f, PY + 30.f, FLinearColor(1.f, 0.9f, 0.7f), 1.5f);
		DrawMenuParagraph(Selected->Body.ToString(), PX + 40.f, PY + 90.f, PW - 80.f, MythMenuColors::Text, 1.15f);
	}
}

void AMythHUD::DrawChronicleTab()
{
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	const FMythProgressionData& Data = Progression->GetData();
	const AMythCharacter* Hero = Cast<AMythCharacter>(GetOwningPawn());

	// Left: the heroine.
	DrawMenuPanel(40.f, 196.f, 700.f, 780.f, MythPalette::DivineGold);
	float Y = 220.f;
	DrawMenuText(LOCTEXT("ChronHero", "Ксанта").ToString(), 70.f, Y, MythPalette::DivineGold, 1.5f);
	Y += 56.f;
	TArray<FText> Lines = {
		FText::Format(LOCTEXT("ChronLevel", "Уровень {0}  ·  опыт {1} / {2}"), Data.Level, Data.Experience, Progression->GetExperienceToNextLevel()),
		FText::Format(LOCTEXT("ChronDiv", "Божественность {0}%: {1}"), FMath::RoundToInt(Data.Divinity), MenuDivinityTitle(Data.Divinity)),
	};
	if (Hero)
	{
		FNumberFormattingOptions NoDecimals;
		NoDecimals.MaximumFractionalDigits = 0;
		Lines.Add(FText::Format(LOCTEXT("ChronHealth", "Здоровье: {0}  ·  сопротивление урону {1}%"), FText::AsNumber(Hero->GetHealth()->MaxHealth, &NoDecimals), FMath::RoundToInt(Hero->GetHealth()->DamageReduction * 100.f)));
		Lines.Add(FText::Format(LOCTEXT("ChronRegen", "Восстановление: {0} в сек. до {1}% здоровья"), FText::AsNumber(Hero->GetHealth()->RegenPerSecond, &NoDecimals), FMath::RoundToInt(Hero->GetHealth()->RegenCapFraction * 100.f)));
		Lines.Add(FText::Format(LOCTEXT("ChronSpark", "Энергия Искры: {0}  ·  Кузнечный жар стоит {1}"), FText::AsNumber(Hero->GetSparkPower()->GetMaxEnergy(), &NoDecimals), FText::AsNumber(Hero->GetSparkPower()->GetForgeHeatCost(), &NoDecimals)));
		Lines.Add(FText::Format(LOCTEXT("ChronDash", "Заряды рывка: {0}"), Hero->GetMaxDashCharges()));
	}
	Lines.Add(FText::Format(LOCTEXT("ChronSkills", "Очков Искры вложено в ветви: {0}"), Progression->GetSpentSkillPoints()));
	Lines.Add(FText::Format(LOCTEXT("ChronMods", "Модификаций выковано: {0} из {1}"), Data.OwnedWeaponMods.Num(), MythCatalog::GetWeaponMods().Num()));
	Lines.Add(FText::Format(LOCTEXT("ChronRelics", "Реликвий найдено: {0} из {1}"), Data.OwnedRelics.Num(), MythCatalog::GetRelics().Num()));
	Lines.Add(FText::Format(LOCTEXT("ChronCodex", "Записей Кодекса: {0}"), Data.Codex.Num()));
	Lines.Add(FText::Format(LOCTEXT("ChronKills", "Побеждено врагов: {0}  ·  падений: {1}"), Data.TotalKills, Data.Deaths));
	Lines.Add(FText::Format(LOCTEXT("ChronTime", "Время в пути: {0}"), FText::FromString(MenuPlayTime(Data.PlayTimeSeconds))));
	DrawStatLines(Lines, 70.f, Y, 640.f, MythMenuColors::Text, 40.f);

	// Right: every bonus currently active.
	DrawMenuPanel(770.f, 196.f, 1110.f, 780.f, MythPalette::Ichor);
	DrawMenuText(LOCTEXT("ChronBonuses", "Действующие бонусы (навыки и реликвии)").ToString(), 800.f, 220.f, MythPalette::Ichor, 1.2f);
	const TArray<FText> Bonuses = Progression->GetTotalStats().Describe();
	if (Bonuses.Num() == 0)
	{
		DrawMenuText(LOCTEXT("ChronNoBonuses", "Пока нет: изучайте ветви Искры и надевайте реликвии.").ToString(), 800.f, 276.f, MythMenuColors::Dim, 1.05f);
	}
	const int32 PerColumn = 18;
	for (int32 Index = 0; Index < Bonuses.Num(); ++Index)
	{
		const float CX = 800.f + (Index / PerColumn) * 540.f;
		const float CY = 276.f + (Index % PerColumn) * 36.f;
		DrawMenuText(Bonuses[Index].ToString(), CX, CY, MythMenuColors::Text, 1.f);
	}
}

#undef LOCTEXT_NAMESPACE
