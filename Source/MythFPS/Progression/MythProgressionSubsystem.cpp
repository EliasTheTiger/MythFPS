#include "Progression/MythProgressionSubsystem.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#define LOCTEXT_NAMESPACE "MythProgression"

const FString UMythProgressionSubsystem::LegacySlotName = TEXT("MythProgress");

namespace
{
	const FLinearColor ProgressionDenied(1.f, 0.4f, 0.3f);
	const FLinearColor ProgressionRelic(0.85f, 0.6f, 1.f);
}

UMythProgressionSubsystem* UMythProgressionSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UMythProgressionSubsystem>() : nullptr;
}

void UMythProgressionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Automation and quick tests can skip the title screen: -NoMythMenu
	bMainMenuPending = !FParse::Param(FCommandLine::Get(), TEXT("NoMythMenu"));
	LoadFromDisk();
}

FString UMythProgressionSubsystem::GetSlotName(int32 Slot)
{
	return FString::Printf(TEXT("MythSlot%d"), FMath::Clamp(Slot, 1, NumSlots));
}

void UMythProgressionSubsystem::NormalizeData()
{
	Data.UpgradeLevels.SetNumZeroed(static_cast<int32>(EMythUpgrade::Count));
	Data.Level = FMath::Max(1, Data.Level);
	Data.Divinity = FMath::Clamp(Data.Divinity, 0.f, 100.f);

	// Drop ids that no longer exist in the catalog (renamed or cut content).
	for (auto It = Data.SkillRanks.CreateIterator(); It; ++It)
	{
		const FMythSkillNode* Node = MythCatalog::FindSkill(It->Key);
		if (!Node || It->Value <= 0)
		{
			It.RemoveCurrent();
		}
		else
		{
			It->Value = FMath::Min(It->Value, Node->MaxRank);
		}
	}
	Data.OwnedWeaponMods.RemoveAll([](FName Id) { return MythCatalog::FindWeaponMod(Id) == nullptr; });
	Data.FittedWeaponMods.RemoveAll([this](FName Id) { return !Data.OwnedWeaponMods.Contains(Id); });
	Data.OwnedRelics.RemoveAll([](FName Id) { return MythCatalog::FindRelic(Id) == nullptr; });
	Data.EquippedRelics.RemoveAll([this](FName Id) { return !Data.OwnedRelics.Contains(Id); });
	RecalculateStats();
	TrimEquippedRelics();
}

void UMythProgressionSubsystem::RecalculateStats()
{
	FMythStatBlock Stats;
	for (const TPair<FName, int32>& Pair : Data.SkillRanks)
	{
		if (const FMythSkillNode* Node = MythCatalog::FindSkill(Pair.Key))
		{
			Stats.Accumulate(Node->PerRank, Pair.Value);
		}
	}
	for (const FName& RelicId : Data.EquippedRelics)
	{
		if (const FMythRelic* Relic = MythCatalog::FindRelic(RelicId))
		{
			Stats.Accumulate(Relic->Bonus);
		}
	}
	CachedStats = Stats;
}

FMythStatBlock UMythProgressionSubsystem::GetWeaponStats(EMythWeaponKind Weapon) const
{
	FMythStatBlock Stats = CachedStats;
	for (const FName& ModId : Data.FittedWeaponMods)
	{
		const FMythWeaponMod* Mod = MythCatalog::FindWeaponMod(ModId);
		if (Mod && Mod->Weapon == Weapon)
		{
			Stats.Accumulate(Mod->Bonus);
		}
	}
	return Stats;
}

// ---------------------------------------------------------------------------
// Save slots
// ---------------------------------------------------------------------------

void UMythProgressionSubsystem::LoadFromDisk()
{
	// Continue from the most recently written slot.
	int32 BestSlot = INDEX_NONE;
	FDateTime BestTime = FDateTime::MinValue();
	UMythSaveGame* BestSave = nullptr;
	for (int32 Slot = 1; Slot <= NumSlots; ++Slot)
	{
		if (!UGameplayStatics::DoesSaveGameExist(GetSlotName(Slot), 0))
		{
			continue;
		}
		UMythSaveGame* Save = Cast<UMythSaveGame>(UGameplayStatics::LoadGameFromSlot(GetSlotName(Slot), 0));
		if (Save && (BestSlot == INDEX_NONE || Save->SavedAt > BestTime))
		{
			BestSlot = Slot;
			BestTime = Save->SavedAt;
			BestSave = Save;
		}
	}

	if (BestSave)
	{
		ActiveSlot = BestSlot;
		Data = BestSave->Data;
		bActiveSlotOnDisk = true;
		ActiveSavedAt = BestSave->SavedAt;
		UE_LOG(LogMyth, Log, TEXT("Progression loaded from slot %d: level %d, ichor %d, spark %d"), ActiveSlot, Data.Level, Data.Ichor, Data.SparkPoints);
	}
	else if (UGameplayStatics::DoesSaveGameExist(LegacySlotName, 0))
	{
		// Vertical slice saves (version 1) move into slot 1.
		if (const UMythSaveGame* Legacy = Cast<UMythSaveGame>(UGameplayStatics::LoadGameFromSlot(LegacySlotName, 0)))
		{
			ActiveSlot = 1;
			Data = Legacy->Data;
			NormalizeData();
			SaveToDisk();
			UE_LOG(LogMyth, Log, TEXT("Progression migrated from the slice save into slot 1."));
		}
	}
	NormalizeData();
}

void UMythProgressionSubsystem::SaveToDisk()
{
	UMythSaveGame* Save = Cast<UMythSaveGame>(UGameplayStatics::CreateSaveGameObject(UMythSaveGame::StaticClass()));
	if (Save)
	{
		Save->SavedAt = FDateTime::Now();
		Save->Data = Data;
		UGameplayStatics::AsyncSaveGameToSlot(Save, GetSlotName(ActiveSlot), 0);
		bActiveSlotOnDisk = true;
		ActiveSavedAt = Save->SavedAt;
		SlotSummaryCache.Remove(ActiveSlot);
	}
}

FMythSlotSummary UMythProgressionSubsystem::GetSlotSummary(int32 Slot) const
{
	auto Describe = [](FMythSlotSummary& Summary, const FMythProgressionData& Source)
	{
		Summary.Level = Source.Level;
		Summary.Divinity = Source.Divinity;
		Summary.PlayTimeSeconds = Source.PlayTimeSeconds;
		Summary.SkillsLearned = Source.SkillRanks.Num();
		Summary.RelicsFound = Source.OwnedRelics.Num();
		Summary.LocationName = Source.LocationName;
	};

	if (Slot == ActiveSlot)
	{
		// May have an autosave in flight: describe what is in memory.
		FMythSlotSummary Summary;
		Summary.bActive = true;
		Summary.bExists = bActiveSlotOnDisk || Data.Level > 1 || Data.Experience > 0 || Data.Codex.Num() > 0;
		Summary.SavedAt = bActiveSlotOnDisk ? ActiveSavedAt : FDateTime::Now();
		Describe(Summary, Data);
		return Summary;
	}

	if (const FMythSlotSummary* Cached = SlotSummaryCache.Find(Slot))
	{
		return *Cached;
	}
	FMythSlotSummary Summary;
	if (UGameplayStatics::DoesSaveGameExist(GetSlotName(Slot), 0))
	{
		if (const UMythSaveGame* Save = Cast<UMythSaveGame>(UGameplayStatics::LoadGameFromSlot(GetSlotName(Slot), 0)))
		{
			Summary.bExists = true;
			Summary.SavedAt = Save->SavedAt;
			Describe(Summary, Save->Data);
		}
	}
	SlotSummaryCache.Add(Slot, Summary);
	return Summary;
}

bool UMythProgressionSubsystem::HasAnySave() const
{
	for (int32 Slot = 1; Slot <= NumSlots; ++Slot)
	{
		if (GetSlotSummary(Slot).bExists)
		{
			return true;
		}
	}
	return false;
}

void UMythProgressionSubsystem::SaveToSlot(int32 Slot)
{
	ActiveSlot = FMath::Clamp(Slot, 1, NumSlots);
	SlotSummaryCache.Reset();
	SaveToDisk();
	Toast(FText::Format(LOCTEXT("Saved", "Летопись записана в ячейку {0}"), ActiveSlot), MythPalette::DivineGold);
}

bool UMythProgressionSubsystem::LoadSlot(int32 Slot)
{
	const FString SlotName = GetSlotName(Slot);
	if (!UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		return false;
	}
	const UMythSaveGame* Save = Cast<UMythSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, 0));
	if (!Save)
	{
		return false;
	}
	ActiveSlot = FMath::Clamp(Slot, 1, NumSlots);
	Data = Save->Data;
	bActiveSlotOnDisk = true;
	ActiveSavedAt = Save->SavedAt;
	SlotSummaryCache.Reset();
	NormalizeData();
	NotifyChanged(false);
	return true;
}

void UMythProgressionSubsystem::StartNewGame(int32 Slot)
{
	ActiveSlot = FMath::Clamp(Slot, 1, NumSlots);
	SlotSummaryCache.Reset();
	Data = FMythProgressionData();
	NormalizeData();
	NotifyChanged(true);
}

bool UMythProgressionSubsystem::DeleteSlot(int32 Slot)
{
	if (Slot == ActiveSlot)
	{
		return false;
	}
	SlotSummaryCache.Remove(Slot);
	return UGameplayStatics::DeleteGameInSlot(GetSlotName(Slot), 0);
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
	RecalculateStats();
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

// ---------------------------------------------------------------------------
// Experience, currencies, Divinity
// ---------------------------------------------------------------------------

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
	Data.Experience += FMath::RoundToInt(Amount * FMath::Max(0.f, 1.f + CachedStats.ExperienceGainMultiplier));
	bool bLeveledUp = false;
	while (Data.Experience >= GetExperienceToNextLevel())
	{
		Data.Experience -= GetExperienceToNextLevel();
		Data.Level++;
		Data.SparkPoints++;
		Data.Bronze++;
		bLeveledUp = true;
		Toast(FText::Format(LOCTEXT("LevelUp", "Уровень {0}! +1 Очко Искры, +1 небесная бронза (Tab — прокачка)"), Data.Level), MythPalette::DivineGold);
		OnLevelReached(Data.Level);
	}
	NotifyChanged(bLeveledUp);
}

void UMythProgressionSubsystem::OnLevelReached(int32 NewLevel)
{
	if (NewLevel == 5 || NewLevel == 10)
	{
		Toast(LOCTEXT("RelicSlot", "Открыта новая ячейка реликвий"), ProgressionRelic);
	}
	// A relic every third level, starting at level 2.
	if (NewLevel >= 2 && (NewLevel - 2) % 3 == 0)
	{
		GrantRandomRelic();
	}
}

void UMythProgressionSubsystem::AddIchor(int32 Amount)
{
	if (Amount > 0)
	{
		Amount = FMath::RoundToInt(Amount * FMath::Max(0.f, 1.f + CachedStats.IchorGainMultiplier));
	}
	Data.Ichor = FMath::Max(0, Data.Ichor + Amount);
	NotifyChanged(false);
}

void UMythProgressionSubsystem::AddSparkPoints(int32 Amount)
{
	Data.SparkPoints = FMath::Max(0, Data.SparkPoints + Amount);
	NotifyChanged(true);
}

void UMythProgressionSubsystem::AddBronze(int32 Amount)
{
	Data.Bronze = FMath::Max(0, Data.Bronze + Amount);
	NotifyChanged(true);
}

void UMythProgressionSubsystem::ApplyDivinityDelta(float Amount)
{
	if (Amount > 0.f)
	{
		Amount *= FMath::Max(0.1f, 1.f + CachedStats.DivinityGainMultiplier);
	}
	const float Old = Data.Divinity;
	Data.Divinity = FMath::Clamp(Data.Divinity + Amount, 0.f, 100.f);
	// Warn at thresholds: the Spark is burning away her humanity.
	const int32 OldBand = FMath::FloorToInt(Old / 25.f);
	const int32 NewBand = FMath::FloorToInt(Data.Divinity / 25.f);
	if (NewBand > OldBand && NewBand < 4)
	{
		Toast(LOCTEXT("DivinityRises", "Искра разгорается: Божественность растёт, человечность угасает"), MythPalette::DivineGold);
	}
	else if (NewBand < OldBand)
	{
		Toast(LOCTEXT("HumanityReturns", "Человечность возвращается: Искра стихает"), FLinearColor(0.6f, 0.9f, 0.6f));
	}
}

void UMythProgressionSubsystem::AddDivinity(float Amount)
{
	ApplyDivinityDelta(Amount);
	NotifyChanged(false);
}

void UMythProgressionSubsystem::RegisterKill()
{
	Data.TotalKills++;
	bool bChanged = false;
	if (FMath::FRand() < 0.03f + CachedStats.RelicDropChance)
	{
		bChanged |= GrantRandomRelic();
	}
	if (FMath::FRand() < 0.05f)
	{
		Data.Bronze++;
		Toast(LOCTEXT("BronzeDrop", "Найден осколок небесной бронзы"), MythPalette::Bronze);
		bChanged = true;
	}
	if (bChanged)
	{
		NotifyChanged(true);
	}
}

void UMythProgressionSubsystem::RegisterDeath()
{
	Data.Deaths++;
	SaveToDisk();
}

// ---------------------------------------------------------------------------
// Core upgrades (forge levels, Forge Heat, Vitality)
// ---------------------------------------------------------------------------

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
		Toast(Reason, ProgressionDenied);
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
		ApplyDivinityDelta(6.f * Cost);
	}
	Data.UpgradeLevels[static_cast<int32>(Upgrade)]++;
	Toast(FText::Format(LOCTEXT("Bought", "{0}: уровень {1}"), Info.Name, GetUpgradeLevel(Upgrade)), MythPalette::DivineGold);
	NotifyChanged(true);
	return true;
}

// ---------------------------------------------------------------------------
// Spark skill tree
// ---------------------------------------------------------------------------

int32 UMythProgressionSubsystem::GetSkillRank(FName SkillId) const
{
	const int32* Rank = Data.SkillRanks.Find(SkillId);
	return Rank ? *Rank : 0;
}

int32 UMythProgressionSubsystem::GetBranchPoints(EMythPantheon Pantheon) const
{
	int32 Points = 0;
	for (const TPair<FName, int32>& Pair : Data.SkillRanks)
	{
		const FMythSkillNode* Node = MythCatalog::FindSkill(Pair.Key);
		if (Node && Node->Pantheon == Pantheon)
		{
			Points += Pair.Value * Node->CostPerRank;
		}
	}
	return Points;
}

int32 UMythProgressionSubsystem::GetSpentSkillPoints() const
{
	int32 Points = 0;
	for (int32 Index = 0; Index < static_cast<int32>(EMythPantheon::Count); ++Index)
	{
		Points += GetBranchPoints(static_cast<EMythPantheon>(Index));
	}
	return Points;
}

bool UMythProgressionSubsystem::CanBuySkill(FName SkillId, FText* OutReason) const
{
	auto Deny = [OutReason](const FText& Reason) { if (OutReason) { *OutReason = Reason; } return false; };

	const FMythSkillNode* Node = MythCatalog::FindSkill(SkillId);
	if (!Node)
	{
		return Deny(LOCTEXT("NoSkill", "Неизвестный навык"));
	}
	const int32 Rank = GetSkillRank(SkillId);
	if (Rank >= Node->MaxRank)
	{
		return Deny(LOCTEXT("SkillMaxed", "Изучено полностью"));
	}
	if (Data.Level < Node->RequiredLevel)
	{
		return Deny(FText::Format(LOCTEXT("SkillLevel", "Нужен уровень {0}"), Node->RequiredLevel));
	}
	if (!Node->Requires.IsNone() && GetSkillRank(Node->Requires) <= 0)
	{
		const FMythSkillNode* Parent = MythCatalog::FindSkill(Node->Requires);
		return Deny(FText::Format(LOCTEXT("SkillParent", "Сначала изучите «{0}»"), Parent ? Parent->Name : FText::GetEmpty()));
	}
	const int32 BranchPoints = GetBranchPoints(Node->Pantheon);
	if (BranchPoints < Node->RequiredBranchPoints)
	{
		return Deny(FText::Format(LOCTEXT("SkillBranch", "Вложите в ветвь ещё {0} Очк. Искры"), Node->RequiredBranchPoints - BranchPoints));
	}
	if (Data.Divinity < Node->MinDivinity)
	{
		return Deny(FText::Format(LOCTEXT("SkillMinDiv", "Нужна Божественность от {0}%"), FMath::RoundToInt(Node->MinDivinity)));
	}
	if (Data.Divinity > Node->MaxDivinity)
	{
		return Deny(FText::Format(LOCTEXT("SkillMaxDiv", "Доступно при Божественности не выше {0}%"), FMath::RoundToInt(Node->MaxDivinity)));
	}
	if (Data.SparkPoints < Node->CostPerRank)
	{
		return Deny(LOCTEXT("NoSparkSkill", "Не хватает Очков Искры"));
	}
	return true;
}

bool UMythProgressionSubsystem::TryBuySkill(FName SkillId)
{
	FText Reason;
	if (!CanBuySkill(SkillId, &Reason))
	{
		Toast(Reason, ProgressionDenied);
		return false;
	}
	const FMythSkillNode* Node = MythCatalog::FindSkill(SkillId);
	check(Node);
	Data.SparkPoints -= Node->CostPerRank;
	const int32 NewRank = GetSkillRank(SkillId) + 1;
	Data.SkillRanks.Add(SkillId, NewRank);
	RecalculateStats();

	const FMythPantheonInfo& Pantheon = MythCatalog::GetPantheon(Node->Pantheon);
	const float DivinityDelta = Pantheon.DivinityPerPoint * Node->CostPerRank + (NewRank == 1 ? Node->DivinityOnPurchase : 0.f);
	if (!FMath::IsNearlyZero(DivinityDelta))
	{
		ApplyDivinityDelta(DivinityDelta);
	}
	TrimEquippedRelics();

	if (Node->bKeystone)
	{
		Toast(FText::Format(LOCTEXT("Keystone", "Ключевой навык «{0}» пробуждён!"), Node->Name), Pantheon.Color);
	}
	else
	{
		Toast(FText::Format(LOCTEXT("SkillBought", "{0}: ранг {1}/{2}"), Node->Name, NewRank, Node->MaxRank), Pantheon.Color);
	}
	NotifyChanged(true);
	return true;
}

int32 UMythProgressionSubsystem::GetRespecCost() const
{
	return 40 + 20 * GetSpentSkillPoints();
}

bool UMythProgressionSubsystem::CanRespec(FText* OutReason) const
{
	if (GetSpentSkillPoints() <= 0)
	{
		if (OutReason) { *OutReason = LOCTEXT("NoRespec", "Ветви Искры ещё не изучены"); }
		return false;
	}
	if (Data.Ichor < GetRespecCost())
	{
		if (OutReason) { *OutReason = LOCTEXT("NoIchorRespec", "Не хватает ихора"); }
		return false;
	}
	return true;
}

bool UMythProgressionSubsystem::TryRespec()
{
	FText Reason;
	if (!CanRespec(&Reason))
	{
		Toast(Reason, ProgressionDenied);
		return false;
	}
	const int32 Refund = GetSpentSkillPoints();
	Data.Ichor -= GetRespecCost();
	Data.SparkPoints += Refund;
	Data.SkillRanks.Reset();
	RecalculateStats();
	TrimEquippedRelics();
	Toast(FText::Format(LOCTEXT("Respec", "Искра перекована: возвращено {0} Очк. Искры. Божественность осталась прежней"), Refund), MythPalette::DivineGold);
	NotifyChanged(true);
	return true;
}

// ---------------------------------------------------------------------------
// Forge mods
// ---------------------------------------------------------------------------

int32 UMythProgressionSubsystem::GetForgeLevel(EMythWeaponKind Weapon) const
{
	return GetUpgradeLevel(Weapon == EMythWeaponKind::Sling ? EMythUpgrade::SlingForge : EMythUpgrade::CrossbowForge);
}

bool UMythProgressionSubsystem::CanBuyWeaponMod(FName ModId, FText* OutReason) const
{
	auto Deny = [OutReason](const FText& Reason) { if (OutReason) { *OutReason = Reason; } return false; };

	const FMythWeaponMod* Mod = MythCatalog::FindWeaponMod(ModId);
	if (!Mod)
	{
		return Deny(LOCTEXT("NoMod", "Неизвестная модификация"));
	}
	if (IsWeaponModOwned(ModId))
	{
		return IsWeaponModFitted(ModId) ? Deny(LOCTEXT("ModFitted", "Установлено")) : true;
	}
	if (GetForgeLevel(Mod->Weapon) < Mod->RequiredForgeLevel)
	{
		return Deny(FText::Format(LOCTEXT("ModForge", "Нужен уровень кузни {0}"), Mod->RequiredForgeLevel));
	}
	if (Data.Ichor < Mod->IchorCost)
	{
		return Deny(LOCTEXT("ModIchor", "Не хватает ихора"));
	}
	if (Data.Bronze < Mod->BronzeCost)
	{
		return Deny(LOCTEXT("ModBronze", "Не хватает небесной бронзы"));
	}
	return true;
}

bool UMythProgressionSubsystem::TryBuyOrFitWeaponMod(FName ModId)
{
	FText Reason;
	if (!CanBuyWeaponMod(ModId, &Reason))
	{
		Toast(Reason, ProgressionDenied);
		return false;
	}
	const FMythWeaponMod* Mod = MythCatalog::FindWeaponMod(ModId);
	check(Mod);
	const bool bAlreadyOwned = IsWeaponModOwned(ModId);
	if (!bAlreadyOwned)
	{
		Data.Ichor -= Mod->IchorCost;
		Data.Bronze -= Mod->BronzeCost;
		Data.OwnedWeaponMods.AddUnique(ModId);
	}
	// Alternatives share a group: fitting one takes the other off.
	if (!Mod->ExclusiveGroup.IsNone())
	{
		Data.FittedWeaponMods.RemoveAll([Mod](FName Other)
		{
			const FMythWeaponMod* OtherMod = MythCatalog::FindWeaponMod(Other);
			return OtherMod && OtherMod->ExclusiveGroup == Mod->ExclusiveGroup;
		});
	}
	Data.FittedWeaponMods.AddUnique(ModId);
	Toast(FText::Format(bAlreadyOwned ? LOCTEXT("ModSwap", "{0}: {1} установлено") : LOCTEXT("ModBought", "{0}: выковано «{1}»"), MythCatalog::GetWeaponName(Mod->Weapon), Mod->Name), MythPalette::Ichor);
	NotifyChanged(true);
	return true;
}

// ---------------------------------------------------------------------------
// Relics
// ---------------------------------------------------------------------------

int32 UMythProgressionSubsystem::GetRelicSlots() const
{
	return FMath::Clamp(MythCatalog::GetBaseRelicSlots(Data.Level) + CachedStats.ExtraRelicSlots, 1, MythCatalog::MaxRelicSlots);
}

void UMythProgressionSubsystem::TrimEquippedRelics()
{
	// The slot count depends on skills (which may be refunded): take off what no longer fits.
	bool bTrimmed = false;
	while (Data.EquippedRelics.Num() > GetRelicSlots())
	{
		Data.EquippedRelics.Pop();
		bTrimmed = true;
		RecalculateStats();
	}
	if (bTrimmed)
	{
		RecalculateStats();
	}
}

bool UMythProgressionSubsystem::TryToggleRelic(FName RelicId)
{
	if (!IsRelicOwned(RelicId))
	{
		return false;
	}
	if (IsRelicEquipped(RelicId))
	{
		Data.EquippedRelics.Remove(RelicId);
	}
	else
	{
		if (Data.EquippedRelics.Num() >= GetRelicSlots())
		{
			Toast(LOCTEXT("RelicSlotsFull", "Все ячейки реликвий заняты: снимите одну"), ProgressionDenied);
			return false;
		}
		Data.EquippedRelics.Add(RelicId);
	}
	RecalculateStats();
	TrimEquippedRelics();
	NotifyChanged(true);
	return true;
}

bool UMythProgressionSubsystem::AddRelic(FName RelicId)
{
	const FMythRelic* Relic = MythCatalog::FindRelic(RelicId);
	if (!Relic || IsRelicOwned(RelicId))
	{
		return false;
	}
	Data.OwnedRelics.Add(RelicId);
	// Wear it right away if there is room: finding a relic should feel immediate.
	if (Data.EquippedRelics.Num() < GetRelicSlots())
	{
		Data.EquippedRelics.Add(RelicId);
	}
	Toast(FText::Format(LOCTEXT("RelicFound", "Найдена реликвия: {0}"), Relic->Name), ProgressionRelic);
	NotifyChanged(true);
	return true;
}

bool UMythProgressionSubsystem::GrantRandomRelic()
{
	TArray<FName> Candidates;
	for (const FMythRelic& Relic : MythCatalog::GetRelics())
	{
		if (!IsRelicOwned(Relic.Id))
		{
			Candidates.Add(Relic.Id);
		}
	}
	if (Candidates.Num() == 0)
	{
		return false;
	}
	return AddRelic(Candidates[FMath::RandRange(0, Candidates.Num() - 1)]);
}

// ---------------------------------------------------------------------------
// Codex and world state
// ---------------------------------------------------------------------------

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
