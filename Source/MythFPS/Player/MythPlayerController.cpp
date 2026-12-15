#include "Player/MythPlayerController.h"
#include "Player/MythCharacter.h"
#include "Player/MythInputConfig.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Core/MythSettingsSubsystem.h"
#include "Combat/MythHealthComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "AI/MythBestiary.h"
#include "AI/MythEnemy.h"
#include "AIController.h"
#include "Core/MythAudio.h"

#define LOCTEXT_NAMESPACE "MythPlayerController"

AMythPlayerController::AMythPlayerController()
{
	bShowMouseCursor = false;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void AMythPlayerController::BeginPlay()
{
	Super::BeginPlay();
	SetInputMode(FInputModeGameOnly());

	if (!IsLocalController())
	{
		return;
	}
	if (UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(this))
	{
		Settings->ApplyToWorld(GetWorld());
	}
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		if (Progression->GetData().LocationName.IsEmpty())
		{
			Progression->SetLocationName(LOCTEXT("DefaultLocation", "Святилище на скале"));
		}
		if (Progression->IsMainMenuPending())
		{
			OpenMenu(EMythMenuScreen::Main);
		}
	}
}

void AMythPlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsLocalController())
	{
		return;
	}
	if (!GetWorld()->IsPaused() && !IsMenuOpen())
	{
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			Progression->AddPlayTime(DeltaSeconds);
		}
	}
	PollMenuInput();
}

// ---------------------------------------------------------------------------
// Input polling
// ---------------------------------------------------------------------------

bool AMythPlayerController::AnyJustPressed(std::initializer_list<FKey> Keys) const
{
	for (const FKey& Key : Keys)
	{
		if (WasInputKeyJustPressed(Key))
		{
			return true;
		}
	}
	return false;
}

void AMythPlayerController::PollMenuInput()
{
	MenuInput = FMythMenuInput();
	if (!PlayerInput)
	{
		return;
	}

	if (IsRebinding())
	{
		PollRebindKey();
		return;
	}

	const bool bPausePressed = AnyJustPressed({ EKeys::Escape, EKeys::P, EKeys::Gamepad_Special_Right });
	const bool bProgressionPressed = AnyJustPressed({ EKeys::Tab, EKeys::Gamepad_Special_Left });

	if (bConfirmOpen)
	{
		if (bPausePressed || AnyJustPressed({ EKeys::BackSpace, EKeys::Gamepad_FaceButton_Right }))
		{
			ResolveConfirm(false);
			return;
		}
	}
	else if (bPausePressed)
	{
		TogglePauseMenu();
		return;
	}
	else if (bProgressionPressed)
	{
		ToggleProgressionMenu();
		return;
	}
	else if (IsMenuOpen() && AnyJustPressed({ EKeys::BackSpace, EKeys::Gamepad_FaceButton_Right }))
	{
		GoBack();
		return;
	}

	if (!IsMenuOpen())
	{
		return;
	}

	float MouseX = 0.f, MouseY = 0.f;
	if (GetMousePosition(MouseX, MouseY))
	{
		MenuInput.Mouse = FVector2D(MouseX, MouseY);
		MenuInput.bMouseMoved = FVector2D::DistSquared(MenuInput.Mouse, LastMousePosition) > 1.f;
		LastMousePosition = MenuInput.Mouse;
	}
	MenuInput.bClick = WasInputKeyJustPressed(EKeys::LeftMouseButton);
	MenuInput.bConfirm = AnyJustPressed({ EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom });

	if (AnyJustPressed({ EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up })) { MenuInput.Nav.Y = -1; }
	else if (AnyJustPressed({ EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down })) { MenuInput.Nav.Y = 1; }
	if (AnyJustPressed({ EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left })) { MenuInput.Nav.X = -1; }
	else if (AnyJustPressed({ EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right })) { MenuInput.Nav.X = 1; }

	if (!bConfirmOpen)
	{
		if (AnyJustPressed({ EKeys::Q, EKeys::Gamepad_LeftShoulder })) { MenuInput.TabDelta = -1; }
		else if (AnyJustPressed({ EKeys::E, EKeys::Gamepad_RightShoulder })) { MenuInput.TabDelta = 1; }
	}
	if (WasInputKeyJustPressed(EKeys::MouseScrollUp)) { MenuInput.Scroll = -1; }
	else if (WasInputKeyJustPressed(EKeys::MouseScrollDown)) { MenuInput.Scroll = 1; }
}

void AMythPlayerController::BeginRebind(FName ActionId)
{
	RebindAction = ActionId;
	FlushPressedKeys();
}

void AMythPlayerController::PollRebindKey()
{
	if (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::Gamepad_Special_Right))
	{
		RebindAction = NAME_None;
		return;
	}

	static TArray<FKey> Candidates;
	if (Candidates.Num() == 0)
	{
		TArray<FKey> AllKeys;
		EKeys::GetAllKeys(AllKeys);
		for (const FKey& Key : AllKeys)
		{
			if (Key.IsDigital() && !Key.IsGamepadKey() && !Key.IsTouch() && Key != EKeys::MouseScrollUp && Key != EKeys::MouseScrollDown
				&& Key != EKeys::AnyKey && Key != EKeys::Invalid)
			{
				Candidates.Add(Key);
			}
		}
	}

	for (const FKey& Key : Candidates)
	{
		if (!WasInputKeyJustPressed(Key))
		{
			continue;
		}
		if (UMythInputConfig::IsReservedKey(Key))
		{
			if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
			{
				Progression->Toast(LOCTEXT("ReservedKey", "Эта клавиша занята меню"), FLinearColor(1.f, 0.4f, 0.3f));
			}
			return;
		}
		if (UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(this))
		{
			Settings->RebindKey(RebindAction, Key);
		}
		RebindAction = NAME_None;
		FlushPressedKeys();
		return;
	}
}

// ---------------------------------------------------------------------------
// Menu flow
// ---------------------------------------------------------------------------

void AMythPlayerController::UpdateInputMode()
{
	if (IsMenuOpen())
	{
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
		SetShowMouseCursor(true);
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
		SetShowMouseCursor(false);
	}
}

void AMythPlayerController::SetMenuTab(int32 NewTab)
{
	if (NewTab != MenuTab)
	{
		MenuTab = NewTab;
		MenuFocus = 0;
		MenuScroll = 0;
	}
}

void AMythPlayerController::OpenMenu(EMythMenuScreen Screen)
{
	if (Screen == EMythMenuScreen::None)
	{
		return;
	}
	const bool bWasOpen = IsMenuOpen();
	if (bWasOpen)
	{
		SavedMenuState.Add(FIntVector(MenuFocus, MenuTab, MenuScroll));
	}
	MenuStack.Add(Screen);
	MenuFocus = 0;
	MenuTab = 0;
	MenuScroll = 0;

	if (Screen == EMythMenuScreen::Settings)
	{
		if (UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(this))
		{
			Settings->BeginGraphicsEdit();
		}
	}
	if (!bWasOpen)
	{
		if (AMythCharacter* Hero = Cast<AMythCharacter>(GetPawn()))
		{
			Hero->CancelHeldInputs();
		}
		SetPause(true);
		FlushPressedKeys();
		UpdateInputMode();
	}
}

void AMythPlayerController::OpenSaveLoad(EMythSaveLoadMode Mode)
{
	SaveLoadMode = Mode;
	OpenMenu(EMythMenuScreen::SaveLoad);
}

void AMythPlayerController::GoBack()
{
	if (bConfirmOpen)
	{
		ResolveConfirm(false);
		return;
	}
	if (!IsMenuOpen() || GetTopMenu() == EMythMenuScreen::Main)
	{
		return;
	}
	UMythAudioSubsystem::Play2D(this, TEXT("UIBack"));
	MenuStack.Pop();
	if (!IsMenuOpen())
	{
		CloseAllMenus();
		return;
	}
	if (SavedMenuState.Num() > 0)
	{
		const FIntVector State = SavedMenuState.Pop();
		MenuFocus = State.X;
		MenuTab = State.Y;
		MenuScroll = State.Z;
	}
}

void AMythPlayerController::CloseAllMenus()
{
	MenuStack.Reset();
	SavedMenuState.Reset();
	bConfirmOpen = false;
	ConfirmAction = nullptr;
	RebindAction = NAME_None;
	MenuFocus = 0;
	MenuTab = 0;
	MenuScroll = 0;
	SetPause(false);
	FlushPressedKeys();
	if (AMythCharacter* Hero = Cast<AMythCharacter>(GetPawn()))
	{
		Hero->CancelHeldInputs();
	}
	UpdateInputMode();
}

void AMythPlayerController::TogglePauseMenu()
{
	if (!IsMenuOpen())
	{
		OpenMenu(EMythMenuScreen::Pause);
	}
	else
	{
		GoBack();
	}
}

void AMythPlayerController::ToggleProgressionMenu()
{
	if (GetTopMenu() == EMythMenuScreen::Progression)
	{
		GoBack();
	}
	else if (!IsMenuOpen() || GetTopMenu() == EMythMenuScreen::Pause)
	{
		OpenMenu(EMythMenuScreen::Progression);
	}
}

void AMythPlayerController::ContinueFromMainMenu()
{
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->SetMainMenuPending(false);
	}
	CloseAllMenus();
}

void AMythPlayerController::ReloadLevel(bool bToMainMenu)
{
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->SetMainMenuPending(bToMainMenu);
		Progression->SaveToDisk();
	}
	MenuStack.Reset();
	SavedMenuState.Reset();
	bConfirmOpen = false;
	ConfirmAction = nullptr;
	SetPause(false);
	RestartLevel();
}

void AMythPlayerController::QuitToDesktop()
{
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->SaveToDisk();
	}
	UKismetSystemLibrary::QuitGame(GetWorld(), this, EQuitPreference::Quit, false);
}

void AMythPlayerController::RequestConfirm(const FText& Question, TFunction<void()> OnYes)
{
	bConfirmOpen = true;
	ConfirmText = Question;
	ConfirmAction = MoveTemp(OnYes);
	SavedMenuState.Add(FIntVector(MenuFocus, MenuTab, MenuScroll));
	MenuFocus = 1;  // "Нет" is focused: destructive answers need a deliberate choice
}

void AMythPlayerController::ResolveConfirm(bool bYes)
{
	if (!bConfirmOpen)
	{
		return;
	}
	bConfirmOpen = false;
	TFunction<void()> Action = MoveTemp(ConfirmAction);
	ConfirmAction = nullptr;
	if (SavedMenuState.Num() > 0)
	{
		const FIntVector State = SavedMenuState.Pop();
		MenuFocus = State.X;
		MenuTab = State.Y;
		MenuScroll = State.Z;
	}
	if (bYes && Action)
	{
		Action();
	}
}

// ---------------------------------------------------------------------------
// Cheats
// ---------------------------------------------------------------------------

void AMythPlayerController::MythResetProgress()
{
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->ResetProgress();
	}
}

void AMythPlayerController::MythGiveIchor(int32 Amount)
{
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->AddIchor(Amount);
	}
}

void AMythPlayerController::MythGiveSpark(int32 Amount)
{
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->AddSparkPoints(Amount);
	}
}

void AMythPlayerController::MythGiveBronze(int32 Amount)
{
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->AddBronze(Amount);
	}
}

void AMythPlayerController::MythGiveRelic(int32 bAll)
{
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		if (bAll != 0)
		{
			for (const FMythRelic& Relic : MythCatalog::GetRelics())
			{
				Progression->AddRelic(Relic.Id);
			}
		}
		else
		{
			Progression->GrantRandomRelic();
		}
	}
}

void AMythPlayerController::MythGiveXP(int32 Amount)
{
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->AddExperience(Amount);
	}
}

void AMythPlayerController::MythGod()
{
	if (APawn* ControlledPawn = GetPawn())
	{
		ControlledPawn->SetCanBeDamaged(!ControlledPawn->CanBeDamaged());
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			Progression->Toast(ControlledPawn->CanBeDamaged() ? LOCTEXT("GodOff", "Режим бога выключен") : LOCTEXT("GodOn", "Режим бога включён"));
		}
	}
}

void AMythPlayerController::MythPlay()
{
	ContinueFromMainMenu();
}

void AMythPlayerController::MythTeleport(float X, float Y, float Z, float Yaw)
{
	if (APawn* ControlledPawn = GetPawn())
	{
		ControlledPawn->TeleportTo(FVector(X, Y, Z), FRotator(0.f, Yaw, 0.f));
		SetControlRotation(FRotator(0.f, Yaw, 0.f));
	}
}

void AMythPlayerController::MythWeapon(int32 Slot)
{
	if (AMythCharacter* Hero = Cast<AMythCharacter>(GetPawn()))
	{
		Hero->DebugEquipWeapon(FMath::Max(0, Slot - 1));
	}
}

void AMythPlayerController::MythCapture(float Delay, int32 Width, int32 Height)
{
	const FString Command = FString::Printf(TEXT("HighResShot %dx%d"), Width > 0 ? Width : 1920, Height > 0 ? Height : 1080);
	FTimerHandle Handle;
	TWeakObjectPtr<AMythPlayerController> WeakThis(this);
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakThis, Command]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->ConsoleCommand(Command);
		}
	}), FMath::Max(0.01f, Delay), false);
}

void AMythPlayerController::MythAimAt(float X, float Y, float Z)
{
	FVector Eye;
	FRotator Unused;
	GetPlayerViewPoint(Eye, Unused);
	SetControlRotation((FVector(X, Y, Z) - Eye).Rotation());
}

void AMythPlayerController::MythFire(float Seconds)
{
	AMythCharacter* Hero = Cast<AMythCharacter>(GetPawn());
	if (!Hero)
	{
		return;
	}
	Hero->DebugFire(true);
	TWeakObjectPtr<AMythCharacter> WeakHero(Hero);
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakHero]()
	{
		if (WeakHero.IsValid())
		{
			WeakHero->DebugFire(false);
		}
	}), FMath::Max(0.05f, Seconds), false);
}

void AMythPlayerController::MythInteract()
{
	if (AMythCharacter* Hero = Cast<AMythCharacter>(GetPawn()))
	{
		Hero->DebugInteract();
	}
}

void AMythPlayerController::MythPower()
{
	if (AMythCharacter* Hero = Cast<AMythCharacter>(GetPawn()))
	{
		Hero->DebugPower();
	}
}

void AMythPlayerController::MythTab()
{
	ToggleProgressionMenu();
}

void AMythPlayerController::MythLater(float Delay, const FString& Command)
{
	TWeakObjectPtr<AMythPlayerController> WeakThis(this);
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakThis, Command]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->ConsoleCommand(Command);
		}
	}), FMath::Max(0.01f, Delay), false);
}

void AMythPlayerController::MythMelee()
{
	if (AMythCharacter* Hero = Cast<AMythCharacter>(GetPawn()))
	{
		Hero->DebugMelee();
	}
}

void AMythPlayerController::MythShowcase(int32 RoleIndex, float Distance, int32 Live)
{
	APawn* Hero = GetPawn();
	UWorld* World = GetWorld();
	if (!Hero || !World)
	{
		return;
	}
	const FRotator Facing(0.f, GetControlRotation().Yaw, 0.f);
	FVector Location = Hero->GetActorLocation() + Facing.Vector() * FMath::Max(150.f, Distance);
	FHitResult Ground;
	FCollisionQueryParams Query(NAME_None, false, Hero);
	if (World->LineTraceSingleByChannel(Ground, Location + FVector(0.f, 0.f, 400.f), Location - FVector(0.f, 0.f, 2000.f), ECC_Visibility, Query))
	{
		Location = Ground.ImpactPoint + FVector(0.f, 0.f, 120.f);
	}
	const EMythEnemyRole EnemyRole = static_cast<EMythEnemyRole>(FMath::Clamp(RoleIndex, 0, static_cast<int32>(EMythEnemyRole::Boss)));
	AMythEnemy* Enemy = MythBestiary::SpawnEnemy(World, EnemyRole, FTransform(FRotator(0.f, Facing.Yaw + 180.f, 0.f), Location), false);
	if (!Enemy || Live != 0)
	{
		return;
	}
	TWeakObjectPtr<AMythEnemy> Weak(Enemy);
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([Weak]()
	{
		if (AMythEnemy* Posed = Weak.Get())
		{
			if (AController* Brain = Posed->GetController())
			{
				Brain->UnPossess();
			}
			Posed->CustomTimeDilation = 0.02f;
		}
	}), 0.8f, false);
}

#undef LOCTEXT_NAMESPACE
