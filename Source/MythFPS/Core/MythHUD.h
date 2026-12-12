#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Core/MythTypes.h"
#include "MythHUD.generated.h"

class AMythCharacter;
class AMythPlayerController;
class UFont;

/** Look of a menu button. */
enum class EMythMenuStyle : uint8
{
	Primary,
	Tab,
	Card,
	Danger
};

/**
 * Canvas HUD for the slice (no widget assets needed): crosshair with hit markers,
 * health / Spark energy, ammo, progression, objective, damage direction,
 * enemy health bars, interaction prompt, toasts, Codex popup, death screen, and the
 * full-screen menus (title, pause, progression, settings, save/load; see MythHUD_Menus.cpp).
 * The design calls for a diegetic HUD on the heroine's bracers; this is the
 * functional stand-in until UMG art exists.
 */
UCLASS()
class MYTHFPS_API AMythHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleToast(const FText& Message, FLinearColor Color);

	UFUNCTION()
	void HandleCodexEntry(const FMythCodexEntry& Entry);

private:
	struct FToast
	{
		FString Text;
		FLinearColor Color;
		float TimeLeft;
	};

	void DrawCrosshair(const AMythCharacter* Hero);
	void DrawVitals(const AMythCharacter* Hero);
	void DrawWeaponInfo(const AMythCharacter* Hero);
	void DrawProgression();
	void DrawObjective();
	void DrawInteractionPrompt(const AMythCharacter* Hero);
	void DrawDamageFeedback(const AMythCharacter* Hero);
	void DrawEnemyBars();
	void DrawBossBar();
	void DrawToasts(float DeltaSeconds);
	void DrawCodexPopup(float DeltaSeconds);
	void DrawDeathScreen();
	void DrawFps(float DeltaSeconds);

	// --- Combat feedback (MythHUD_Combat.cpp) ---
	/** Hurt / low-health vignette, perfect-dodge flash, slow-motion tint. */
	void DrawScreenEffects(const AMythCharacter* Hero);
	void DrawDamageNumbers(const AMythCharacter* Hero);
	void DrawStyleFeed(const AMythCharacter* Hero);
	void DrawFinisherPrompt(const AMythCharacter* Hero);
	void DrawStunMarkers();
	/** Edge glow: bands of colour fading toward the centre. */
	void DrawEdgeGlow(const FLinearColor& Color, float Alpha, float Thickness);

	void DrawBar(float X, float Y, float W, float H, float Fraction, const FLinearColor& Fill, const FLinearColor& Back = FLinearColor(0.f, 0.f, 0.f, 0.55f));
	void DrawLabel(const FString& Text, float X, float Y, const FLinearColor& Color, UFont* Font, float TextScale = 1.f, bool bCentered = false, bool bShadow = true);
	TArray<FString> WrapText(const FString& Text, UFont* Font, float TextScale, float MaxWidth);

	// --- Full-screen menus (MythHUD_Menus.cpp) ---
	void DrawMenus(AMythPlayerController* PC);
	void DrawMainMenu();
	void DrawPauseMenu();
	void DrawSaveLoadMenu();
	void DrawConfirmDialog();
	void DrawSettingsMenu();
	void DrawSettingsGame(float X, float& Y, float W);
	void DrawSettingsGraphics(float X, float& Y, float W);
	void DrawSettingsAudio(float X, float& Y, float W);
	void DrawSettingsControls(float X, float& Y, float W);
	void DrawProgressionMenu();
	void DrawSkillsTab();
	void DrawForgeTab();
	void DrawRelicsTab();
	void DrawCodexTab();
	void DrawChronicleTab();

	/** Registers an interactive element; returns true when it is activated (click / confirm). */
	bool MenuInteract(const FBox2D& Rect, bool bHorizontal, bool& bOutFocused, int32& OutHorizontal, bool bAllowMouse = true);
	bool MenuButton(float X, float Y, float W, float H, const FString& Label, bool bEnabled = true, EMythMenuStyle Style = EMythMenuStyle::Primary, const FString& SubLabel = FString(), bool bSelected = false);
	/** Option row: returns -1 / +1 when the value should change. */
	int32 MenuOption(float X, float Y, float W, float H, const FString& Label, const FString& Value, bool bEnabled = true);
	/** Tab strip; returns the tab to switch to (or the current one). Handles Q/E. */
	int32 MenuTabs(float X, float Y, float TabW, float H, const TArray<FText>& Labels, int32 Current);
	void EndMenuFrame();

	void DrawMenuBackdrop(float Alpha, bool bVignetteLeft);
	void DrawMenuPanel(float X, float Y, float W, float H, const FLinearColor& Accent);
	void DrawMenuText(const FString& Text, float X, float Y, const FLinearColor& Color, float Scale = 1.f, bool bLarge = false, bool bCentered = false);
	void DrawMenuTextRight(const FString& Text, float RightX, float Y, const FLinearColor& Color, float Scale = 1.f, bool bLarge = false);
	/** Wrapped paragraph in virtual coordinates; returns the Y after the last line. */
	float DrawMenuParagraph(const FString& Text, float X, float Y, float W, const FLinearColor& Color, float Scale = 1.f);
	void DrawMenuHints(const FString& Text);
	void DrawMenuBar(float X, float Y, float W, float H, float Fraction, const FLinearColor& Fill);
	void DrawStatLines(const TArray<FText>& Lines, float X, float Y, float W, const FLinearColor& Color, float LineHeight = 30.f);

	/** Virtual 1920x1080 layout -> screen pixels. */
	float MX(float X) const { return MenuOffset.X + X * MenuScale; }
	float MY(float Y) const { return MenuOffset.Y + Y * MenuScale; }
	float MS(float V) const { return V * MenuScale; }

	TWeakObjectPtr<AMythPlayerController> MenuPC;
	TArray<FBox2D> MenuItems;
	TArray<bool> MenuItemHorizontal;
	FBox2D FocusedItemRect = FBox2D(ForceInit);
	bool bFocusedItemHorizontal = false;
	bool bFocusedItemFound = false;
	bool bMenuInputUsed = false;
	/** Focus the last hover tick was played for. */
	int32 LastSoundFocus = INDEX_NONE;
	uint8 LastSoundScreen = 0;
	/** Draw without interaction (the screen under a confirmation dialog). */
	bool bMenuPassive = false;
	float MenuScale = 1.f;
	FVector2D MenuOffset = FVector2D::ZeroVector;
	float SmoothedFps = 60.f;

	float UIScale = 1.f;
	float LastDrawTime = 0.f;
	TArray<FToast> Toasts;
	FMythCodexEntry CodexPopup;
	float CodexPopupTimeLeft = 0.f;
};
