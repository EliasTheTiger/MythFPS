#include "World/MythInteractableBase.h"
#include "Core/MythGameMode.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Core/MythAudio.h"

#define LOCTEXT_NAMESPACE "MythInteractable"

AMythInteractableBase::AMythInteractableBase()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	BaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BaseMesh"));
	BaseMesh->SetupAttachment(Root);
	BaseMesh->SetCollisionProfileName(TEXT("BlockAll"));

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Root);
	Glow->SetRelativeLocation(FVector(0.f, 0.f, 120.f));
	Glow->SetAttenuationRadius(600.f);
	Glow->SetCastShadows(false);

	ActionText = LOCTEXT("Use", "Использовать");
}

void AMythInteractableBase::BeginPlay()
{
	Super::BeginPlay();
	Glow->SetLightColor(GlowColor);
	Glow->SetIntensity(GlowIntensity);

	if (bSingleUse)
	{
		if (const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			if (Progression->IsInteractableUsed(PersistentId))
			{
				bUsed = true;
				OnUsedStateChanged(true);
			}
		}
	}
}

FText AMythInteractableBase::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	if (bUsed && bSingleUse)
	{
		return FText::Format(LOCTEXT("Used", "{0} (пусто)"), ObjectName);
	}
	return FText::Format(LOCTEXT("Prompt", "[E] {0}: {1}"), ActionText, ObjectName);
}

bool AMythInteractableBase::CanInteract_Implementation(APawn* InteractingPawn) const
{
	return !(bUsed && bSingleUse);
}

void AMythInteractableBase::Interact_Implementation(APawn* InteractingPawn)
{
	if (!Execute_CanInteract(this, InteractingPawn))
	{
		return;
	}
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	OnInteract(InteractingPawn, Progression);
	if (!InteractSound.IsNone())
	{
		UMythAudioSubsystem::PlayAt(this, InteractSound, GetActorLocation() + FVector(0.f, 0.f, 80.f));
	}

	if (Progression && !CodexEntry.Id.IsNone())
	{
		Progression->AddCodexEntry(CodexEntry);
	}
	if (!ObjectiveEvent.IsNone())
	{
		if (AMythGameMode* GameMode = GetWorld()->GetAuthGameMode<AMythGameMode>())
		{
			GameMode->NotifyObjectiveEvent(ObjectiveEvent);
		}
	}
	if (bSingleUse)
	{
		bUsed = true;
		if (Progression)
		{
			Progression->MarkInteractableUsed(PersistentId);
		}
		OnUsedStateChanged(false);
	}
}

void AMythInteractableBase::OnUsedStateChanged(bool bInstant)
{
	Glow->SetIntensity(GlowIntensity * 0.08f);
}

#undef LOCTEXT_NAMESPACE
