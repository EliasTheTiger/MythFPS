#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "MythPlayerController.generated.h"

/** Full-screen menus drawn by AMythHUD. */
UENUM(BlueprintType)
enum class EMythMenuScreen : uint8
{
	None,
	Main,         // title screen
	Pause,
	Progression,  // skill tree, forge, relics, codex, chronicle
	Settings,
	SaveLoad
};

/** What the save/load screen is being used for. */
enum class EMythSaveLoadMode : uint8
{
	Save,
	Load,
	NewGame
};

/** Menu input polled once per frame (works while the game is paused). */
struct FMythMenuInput
{
	FVector2D Mouse = FVector2D::ZeroVector;
	bool bMouseMoved = false;
	bool bClick = false;
	bool bConfirm = false;
	/** Arrow keys / d-pad / stick: X right, Y down. */
	FIntPoint Nav = FIntPoint::ZeroValue;
	/** Q/E or shoulder buttons: switch tabs. */
	int32 TabDelta = 0;
	/** Mouse wheel: +1 down, -1 up. */
	int32 Scroll = 0;
};

/**
 * Player controller: owns the menu flow (title screen, pause, progression, settings,
 * save/load and confirmation dialogs) and the cheat console commands.
 * Menus pause the game; their input is polled here because Enhanced Input
 * does not trigger actions while paused.
 */
UCLASS()
class MYTHFPS_API AMythPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AMythPlayerController();

	virtual void Tick(float DeltaSeconds) override;

	// --- Menu state (read by the HUD) ---
	bool IsMenuOpen() const { return MenuStack.Num() > 0; }
	EMythMenuScreen GetTopMenu() const { return MenuStack.Num() > 0 ? MenuStack.Last() : EMythMenuScreen::None; }
	bool IsMenuInStack(EMythMenuScreen Screen) const { return MenuStack.Contains(Screen); }
	const FMythMenuInput& GetMenuInput() const { return MenuInput; }

	int32 GetMenuFocus() const { return MenuFocus; }
	void SetMenuFocus(int32 NewFocus) { MenuFocus = NewFocus; }
	int32 GetMenuTab() const { return MenuTab; }
	void SetMenuTab(int32 NewTab);
	int32 GetMenuScroll() const { return MenuScroll; }
	void SetMenuScroll(int32 NewScroll) { MenuScroll = FMath::Max(0, NewScroll); }
	EMythSaveLoadMode GetSaveLoadMode() const { return SaveLoadMode; }

	// --- Menu flow ---
	void OpenMenu(EMythMenuScreen Screen);
	void OpenSaveLoad(EMythSaveLoadMode Mode);
	/** Back: closes a dialog, then the top screen. The title screen cannot be closed this way. */
	void GoBack();
	void CloseAllMenus();
	void TogglePauseMenu();
	void ToggleProgressionMenu();

	/** Leaves the title screen into the game already loaded in memory. */
	void ContinueFromMainMenu();
	/** Reloads the level, optionally landing on the title screen. */
	void ReloadLevel(bool bToMainMenu);
	void QuitToDesktop();

	// --- Confirmation dialog ---
	void RequestConfirm(const FText& Question, TFunction<void()> OnYes);
	bool IsConfirmOpen() const { return bConfirmOpen; }
	const FText& GetConfirmText() const { return ConfirmText; }
	void ResolveConfirm(bool bYes);

	// --- Key rebinding (controls screen) ---
	void BeginRebind(FName ActionId);
	bool IsRebinding() const { return !RebindAction.IsNone(); }
	FName GetRebindAction() const { return RebindAction; }

	/** Console: wipe the saved progression. */
	UFUNCTION(Exec)
	void MythResetProgress();

	/** Console: grant ichor for testing the forge. */
	UFUNCTION(Exec)
	void MythGiveIchor(int32 Amount);

	/** Console: grant Spark Points for testing the skill tree. */
	UFUNCTION(Exec)
	void MythGiveSpark(int32 Amount);

	/** Console: grant celestial bronze for testing weapon mods. */
	UFUNCTION(Exec)
	void MythGiveBronze(int32 Amount);

	/** Console: grant a random relic (or all of them with 1). */
	UFUNCTION(Exec)
	void MythGiveRelic(int32 bAll);

	/** Console: add experience (levels up as needed). */
	UFUNCTION(Exec)
	void MythGiveXP(int32 Amount);

	/** Console: toggle god mode for level walkthroughs. */
	UFUNCTION(Exec)
	void MythGod();

	/** Console: leave the title screen (automated captures, e.g. -ExecCmds="MythPlay"). */
	UFUNCTION(Exec)
	void MythPlay();

	/** Console: move the player to a world location and yaw (level walkthroughs, captures). */
	UFUNCTION(Exec)
	void MythTeleport(float X, float Y, float Z, float Yaw);

	/** Console: equip weapon slot (1 sling, 2 gastraphetes), as the number keys do. */
	UFUNCTION(Exec)
	void MythWeapon(int32 Slot);

	/** Console: take a HighResShot after Delay seconds (lets -ExecCmds captures settle first). */
	UFUNCTION(Exec)
	void MythCapture(float Delay, int32 Width, int32 Height);

	/** Console: turn the view toward a world point. */
	UFUNCTION(Exec)
	void MythAimAt(float X, float Y, float Z);

	/** Console: hold the fire button for Seconds. */
	UFUNCTION(Exec)
	void MythFire(float Seconds);

	/** Console: press interact (E). */
	UFUNCTION(Exec)
	void MythInteract();

	/** Console: use the Spark power (Q). */
	UFUNCTION(Exec)
	void MythPower();

	/** Console: toggle the progression screen (Tab). */
	UFUNCTION(Exec)
	void MythTab();

	/** Console: melee / finisher (V). */
	UFUNCTION(Exec)
	void MythMelee();

	/** Console: spawn an enemy of EMythEnemyRole index in front of the camera, facing it, and freeze it for a portrait
	 *  (Live != 0: leave it awake, to watch it move and attack). */
	UFUNCTION(Exec)
	void MythShowcase(int32 RoleIndex, float Distance, int32 Live = 0);

	/** Console: run any console command after Delay seconds, e.g. "MythLater 5 ProfileGPU". */
	UFUNCTION(Exec)
	void MythLater(float Delay, const FString& Command);

protected:
	virtual void BeginPlay() override;

private:
	void PollMenuInput();
	void PollRebindKey();
	void UpdateInputMode();
	bool AnyJustPressed(std::initializer_list<FKey> Keys) const;

	TArray<EMythMenuScreen> MenuStack;
	FMythMenuInput MenuInput;
	FVector2D LastMousePosition = FVector2D::ZeroVector;
	int32 MenuFocus = 0;
	int32 MenuTab = 0;
	int32 MenuScroll = 0;
	EMythSaveLoadMode SaveLoadMode = EMythSaveLoadMode::Load;

	bool bConfirmOpen = false;
	FText ConfirmText;
	TFunction<void()> ConfirmAction;

	FName RebindAction;

	/** Focus / tab / scroll of the screens below the top one, restored on Back. */
	TArray<FIntVector> SavedMenuState;
};
