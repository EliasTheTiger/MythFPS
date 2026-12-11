#include "World/MythMeltableSeal.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "MythSeal"

AMythMeltableSeal::AMythMeltableSeal()
{
	Plate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plate"));
	Plate->SetCollisionProfileName(TEXT("BlockAll"));
	RootComponent = Plate;

	Health = CreateDefaultSubobject<UMythHealthComponent>(TEXT("Health"));
	Health->MaxHealth = 60.f;
	Health->RequiredDamageType = UMythDamageType_Fire::StaticClass();
}

void AMythMeltableSeal::BeginPlay()
{
	Plate->SetStaticMesh(MythVisuals::Cube());
	Plate->SetWorldScale3D(SealSize / 100.f);
	PlateMaterial = MythVisuals::Tint(Plate, MythPalette::Bronze);
	Super::BeginPlay();
	Health->OnHealthChanged.AddDynamic(this, &AMythMeltableSeal::HandleHealthChanged);
	Health->OnDeath.AddDynamic(this, &AMythMeltableSeal::HandleMelted);
}

FText AMythMeltableSeal::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	return LOCTEXT("Prompt", "Бронзовая печать. Металл можно расплавить огнём Искры [Q]");
}

void AMythMeltableSeal::HandleHealthChanged(UMythHealthComponent* HealthComponent, float NewHealth, float Delta, AActor* DamageCauser)
{
	// Glow from bronze to white-hot as it melts.
	if (PlateMaterial)
	{
		const float Heat = 1.f - HealthComponent->GetHealthFraction();
		PlateMaterial->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(MythPalette::Bronze, MythPalette::Ember * 4.f, Heat));
	}
}

void AMythMeltableSeal::HandleMelted(UMythHealthComponent* HealthComponent, AController* Killer)
{
	AMythBurst::Spawn(GetWorld(), GetActorLocation(), MythPalette::Ember, 260.f, 0.7f, 60000.f);
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->Toast(LOCTEXT("Melted", "Бронзовая печать расплавлена. Путь открыт"), MythPalette::Ember);
	}
	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);
	SetLifeSpan(1.f);
}

#undef LOCTEXT_NAMESPACE
