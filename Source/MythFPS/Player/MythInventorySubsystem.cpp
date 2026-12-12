#include "Player/MythInventorySubsystem.h"
#include "Player/MythCharacter.h"
#include "Combat/MythHealthComponent.h"
#include "Core/MythVisuals.h"
#include "Core/MythFx.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "MythInventory"

UMythInventorySubsystem* UMythInventorySubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UMythInventorySubsystem>() : nullptr;
}

bool UMythInventorySubsystem::AddFlask(int32 Count)
{
	if (Flasks >= MaxFlasks)
	{
		return false;
	}
	Flasks = FMath::Min(MaxFlasks, Flasks + FMath::Max(1, Count));
	return true;
}

bool UMythInventorySubsystem::UseFlask(AMythCharacter* Hero)
{
	if (!Hero || Hero->IsDead())
	{
		return false;
	}
	UMythHealthComponent* Health = Hero->GetHealth();
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(Hero);
	if (Flasks <= 0)
	{
		if (Progression)
		{
			Progression->Toast(LOCTEXT("NoFlask", "Фляг с нектаром нет. Ищите их в сундуках и тайниках"), FLinearColor(0.8f, 0.4f, 0.3f));
		}
		return false;
	}
	if (!Health || Health->GetHealthFraction() >= 0.999f)
	{
		if (Progression)
		{
			Progression->Toast(LOCTEXT("FullHealth", "Здоровье и так полное"), FLinearColor(0.7f, 0.7f, 0.7f));
		}
		return false;
	}
	--Flasks;
	LastFlaskTime = Hero->GetWorld()->GetTimeSeconds();
	Health->Heal(Health->MaxHealth * FlaskHealFraction);
	AMythBurst::Spawn(Hero->GetWorld(), Hero->GetActorLocation(), MythPalette::DivineGold, 70.f, 0.35f, 6000.f);
	if (Progression)
	{
		Progression->Toast(FText::Format(LOCTEXT("Drank", "Нектар восстановил силы. Осталось фляг: {0}"), Flasks), MythPalette::DivineGold);
	}
	return true;
}

void UMythInventorySubsystem::AddKey(FName KeyId, const FText& KeyName)
{
	if (KeyId.IsNone())
	{
		return;
	}
	Keys.AddUnique(KeyId);
	KeyNames.Add(KeyId, KeyName);
}

bool UMythInventorySubsystem::ConsumeKey(FName KeyId)
{
	return Keys.Remove(KeyId) > 0;
}

FText UMythInventorySubsystem::GetKeyName(FName KeyId) const
{
	if (const FText* Name = KeyNames.Find(KeyId))
	{
		return *Name;
	}
	return LOCTEXT("SomeKey", "ключ");
}

#undef LOCTEXT_NAMESPACE
