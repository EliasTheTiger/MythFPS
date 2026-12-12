#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Core/MythTypes.h"
#include "MythHUD.generated.h"

class AMythCharacter;
class UFont;

/**
 * Canvas HUD for the slice (no widget assets needed): crosshair with hit markers,
 * health / Spark energy, ammo, progression, objective, damage direction,
 * enemy health bars, interaction prompt, toasts, Codex popup, upgrade menu, death screen.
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
	void DrawUpgradeMenu();
	void DrawDeathScreen();

	void DrawBar(float X, float Y, float W, float H, float Fraction, const FLinearColor& Fill, const FLinearColor& Back = FLinearColor(0.f, 0.f, 0.f, 0.55f));
	void DrawLabel(const FString& Text, float X, float Y, const FLinearColor& Color, UFont* Font, float TextScale = 1.f, bool bCentered = false, bool bShadow = true);
	TArray<FString> WrapText(const FString& Text, UFont* Font, float TextScale, float MaxWidth);

	float UIScale = 1.f;
	float LastDrawTime = 0.f;
	TArray<FToast> Toasts;
	FMythCodexEntry CodexPopup;
	float CodexPopupTimeLeft = 0.f;
};
