#include "Progression/MythProgressionSubsystem.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "MythProgression"

const FString UMythProgressionSubsystem::SlotName = TEXT("MythProgress");

UMythProgressionSubsystem* UMythProgressionSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UMythProgressionSubsystem>() : nullptr;
}

void UMythProgressionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadFromDisk();
}

void UMythProgressionSubsystem::NormalizeData()
{
	Data.UpgradeLevels.SetNumZeroed(static_cast<int32>(EMythUpgrade::Count));
	Data.Level = FMath::Max(1, Data.Level);
	Data.Divinity = FMath::Clamp(Data.Divinity, 0.f, 100.f);
}

void UMythProgressionSubsystem::LoadFromDisk()
{
	if (UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		if (const UMythSaveGame* Save = Cast<UMythSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, 0)))
		{
			Data = Save->Data;
			UE_LOG(LogMyth, Log, TEXT("Progression loaded: level %d, ichor %d, spark %d"), Data.Level, Data.Ichor, Data.SparkPoints);
		}
	}
	NormalizeData();
}

void UMythProgressionSubsystem::SaveToDisk()
{
	UMythSaveGame* Save = Cast<UMythSaveGame>(UGameplayStatics::CreateSaveGameObject(UMythSaveGame::StaticClass()));
	if (Save)
	{
		Save->Data = Data;
		UGameplayStatics::AsyncSaveGameToSlot(Save, SlotName, 0);
	}
}

void UMythProgressionSubsystem::ResetProgress()
{
	Data = FMythProgressionData();
	NormalizeData();
	NotifyChanged(true);
	Toast(LOCTEXT("Reset", "Прогресс сброшен"), FLinearColor::Gray);
}

void UMythProgressionSubsystem::NotifyChanged(bool bSave)
{
	OnProgressionChanged.Broadcast();
	if (bSave)
	{
		SaveToDisk();
	}
}

void UMythProgressionSubsystem::Toast(const FText& Message, const FLinearColor& Color)
{
	OnToast.Broadcast(Message, Color);
}

int32 UMythProgressionSubsystem::GetExperienceToNextLevel() const
{
	return 100 + 60 * (Data.Level - 1);
}

void UMythProgressionSubsystem::AddExperience(int32 Amount)
{
	if (Amount <= 0)
	{
		return;
	}
	Data.Experience += Amount;
	bool bLeveledUp = false;
	while (Data.Experience >= GetExperienceToNextLevel())
	{
		Data.Experience -= GetExperienceToNextLevel();
		Data.Level++;
		Data.SparkPoints++;
		bLeveledUp = true;
		Toast(FText::Format(LOCTEXT("LevelUp", "Уровень {0}! +1 Очко Искры (Tab — прокачка)"), Data.Level), MythPalette::DivineGold);
	}
	NotifyChanged(bLeveledUp);
}

void UMythProgressionSubsystem::AddIchor(int32 Amount)
{
	Data.Ichor = FMath::Max(0, Data.Ichor + Amount);
	NotifyChanged(false);
}

void UMythProgressionSubsystem::AddSparkPoints(int32 Amount)
{
	Data.SparkPoints = FMath::Max(0, Data.SparkPoints + Amount);
	NotifyChanged(true);
}

void UMythProgressionSubsystem::AddDivinity(float Amount)
{
	const float Old = Data.Divinity;
	Data.Divinity = FMath::Clamp(Data.Divinity + Amount, 0.f, 100.f);
	// Warn at thresholds: the Spark is burning away her humanity.
	const int32 OldBand = FMath::FloorToInt(Old / 25.f);
	const int32 NewBand = FMath::FloorToInt(Data.Divinity / 25.f);
	if (NewBand > OldBand && NewBand < 4)
	{
		Toast(LOCTEXT("DivinityRises", "Искра разгорается: Божественность растёт, человечность угасает"), MythPalette::DivineGold);
	}
	NotifyChanged(false);
}

int32 UMythProgressionSubsystem::GetUpgradeLevel(EMythUpgrade Upgrade) const
{
	const int32 Index = static_cast<int32>(Upgrade);
	return Data.UpgradeLevels.IsValidIndex(Index) ? Data.UpgradeLevels[Index] : 0;
}

FMythUpgradeInfo UMythProgressionSubsystem::GetUpgradeInfo(EMythUpgrade Upgrade)
{
	FMythUpgradeInfo Info;
	switch (Upgrade)
	{
	case EMythUpgrade::SlingForge:
		Info.Name = LOCTEXT("SlingName", "Кузня: Пращница Гильдии");
		Info.Description = LOCTEXT("SlingDesc", "+22% урона, больше обойма и запас, быстрее перезарядка");
		Info.MaxLevel = 3;
		Info.Currency = EMythCurrency::Ichor;
		Info.BaseCost = 60;
		Info.CostPerLevel = 60;
		break;
	case EMythUpgrade::CrossbowForge:
		Info.Name = LOCTEXT("CrossbowName", "Кузня: Гастрафет");
		Info.Description = LOCTEXT("CrossbowDesc", "+22% урона болтов и взрыва ихорового болта");
		Info.MaxLevel = 3;
		Info.Currency = EMythCurrency::Ichor;
		Info.BaseCost = 80;
		Info.CostPerLevel = 70;
		break;
	case EMythUpgrade::ForgeHeat:
		Info.Name = LOCTEXT("ForgeName", "Искра: Кузнечный жар");
		Info.Description = LOCTEXT("ForgeDesc", "Сильнее огонь и горение, дешевле по энергии");
		Info.MaxLevel = 5;
		Info.Currency = EMythCurrency::SparkPoints;
		Info.BaseCost = 1;
		Info.CostPerLevel = 0;
		break;
	case EMythUpgrade::Vitality:
		Info.Name = LOCTEXT("VitalityName", "Искра: Закалка плоти");
		Info.Description = LOCTEXT("VitalityDesc", "+20 к максимальному здоровью");
		Info.MaxLevel = 5;
		Info.Currency = EMythCurrency::SparkPoints;
		Info.BaseCost = 1;
		Info.CostPerLevel = 0;
		break;
	default:
		break;
	}
	return Info;
}

int32 UMythProgressionSubsystem::GetUpgradeCost(EMythUpgrade Upgrade) const
{
	const FMythUpgradeInfo Info = GetUpgradeInfo(Upgrade);
	return Info.BaseCost + Info.CostPerLevel * GetUpgradeLevel(Upgrade);
}

bool UMythProgressionSubsystem::CanPurchase(EMythUpgrade Upgrade, FText* OutReason) const
{
	const FMythUpgradeInfo Info = GetUpgradeInfo(Upgrade);
	if (GetUpgradeLevel(Upgrade) >= Info.MaxLevel)
	{
		if (OutReason) { *OutReason = LOCTEXT("Maxed", "Максимальный уровень"); }
		return false;
	}
	const int32 Cost = GetUpgradeCost(Upgrade);
	const int32 Available = Info.Currency == EMythCurrency::Ichor ? Data.Ichor : Data.SparkPoints;
	if (Available < Cost)
	{
		if (OutReason)
		{
			*OutReason = Info.Currency == EMythCurrency::Ichor ? LOCTEXT("NoIchor", "Не хватает ихора") : LOCTEXT("NoSpark", "Не хватает Очков Искры");
		}
		return false;
	}
	return true;
}

bool UMythProgressionSubsystem::TryPurchase(EMythUpgrade Upgrade)
{
	FText Reason;
	if (!CanPurchase(Upgrade, &Reason))
	{
		Toast(Reason, FLinearColor(1.f, 0.4f, 0.3f));
		return false;
	}
	const FMythUpgradeInfo Info = GetUpgradeInfo(Upgrade);
	const int32 Cost = GetUpgradeCost(Upgrade);
	if (Info.Currency == EMythCurrency::Ichor)
	{
		Data.Ichor -= Cost;
	}
	else
	{
		Data.SparkPoints -= Cost;
		// Feeding the Spark costs humanity.
		Data.Divinity = FMath::Clamp(Data.Divinity + 6.f * Cost, 0.f, 100.f);
	}
	Data.UpgradeLevels[static_cast<int32>(Upgrade)]++;
	Toast(FText::Format(LOCTEXT("Bought", "{0}: уровень {1}"), Info.Name, GetUpgradeLevel(Upgrade)), MythPalette::DivineGold);
	NotifyChanged(true);
	return true;
}

bool UMythProgressionSubsystem::AddCodexEntry(const FMythCodexEntry& Entry)
{
	if (Entry.Id.IsNone() || Data.Codex.ContainsByPredicate([&Entry](const FMythCodexEntry& Existing) { return Existing.Id == Entry.Id; }))
	{
		return false;
	}
	Data.Codex.Add(Entry);
	OnCodexEntryAdded.Broadcast(Entry);
	Toast(FText::Format(LOCTEXT("CodexNew", "Новая запись Кодекса: {0}"), Entry.Title), MythPalette::Ichor);
	NotifyChanged(true);
	return true;
}

bool UMythProgressionSubsystem::IsInteractableUsed(FName PersistentId) const
{
	return !PersistentId.IsNone() && Data.UsedInteractables.Contains(PersistentId);
}

void UMythProgressionSubsystem::MarkInteractableUsed(FName PersistentId)
{
	if (!PersistentId.IsNone())
	{
		Data.UsedInteractables.AddUnique(PersistentId);
		NotifyChanged(true);
	}
}

#undef LOCTEXT_NAMESPACE
