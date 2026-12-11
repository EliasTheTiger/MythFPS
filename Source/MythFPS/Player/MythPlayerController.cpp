#include "Player/MythPlayerController.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Combat/MythHealthComponent.h"
#include "GameFramework/Pawn.h"

#define LOCTEXT_NAMESPACE "MythPlayerController"

AMythPlayerController::AMythPlayerController()
{
	bShowMouseCursor = false;
}

void AMythPlayerController::BeginPlay()
{
	Super::BeginPlay();
	SetInputMode(FInputModeGameOnly());
}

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

#undef LOCTEXT_NAMESPACE
