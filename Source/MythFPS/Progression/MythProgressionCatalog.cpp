#include "Progression/MythProgressionCatalog.h"

#define LOCTEXT_NAMESPACE "MythCatalog"

// ---------------------------------------------------------------------------
// Stat block
// ---------------------------------------------------------------------------

void FMythStatBlock::Accumulate(const FMythStatBlock& Other, int32 Scale)
{
#define MYTH_ACCUMULATE_STAT(Type, Name) Name += static_cast<Type>(Other.Name * Scale);
	MYTH_STAT_FIELDS(MYTH_ACCUMULATE_STAT)
#undef MYTH_ACCUMULATE_STAT
}

bool FMythStatBlock::IsEmpty() const
{
	bool bEmpty = true;
#define MYTH_CHECK_STAT(Type, Name) if (Name != 0) { bEmpty = false; }
	MYTH_STAT_FIELDS(MYTH_CHECK_STAT)
#undef MYTH_CHECK_STAT
	return bEmpty;
}

namespace
{
	FText CatalogPercentText(float Value, const FText& What)
	{
		const int32 Rounded = FMath::RoundToInt(Value * 100.f);
		return FText::Format(LOCTEXT("PercentFmt", "{0}{1}% {2}"), FText::FromString(Rounded > 0 ? TEXT("+") : TEXT("")), FText::AsNumber(Rounded), What);
	}

	FText CatalogFlatText(float Value, const FText& What)
	{
		const int32 Rounded = FMath::RoundToInt(Value);
		return FText::Format(LOCTEXT("FlatFmt", "{0}{1} {2}"), FText::FromString(Rounded > 0 ? TEXT("+") : TEXT("")), FText::AsNumber(Rounded), What);
	}

	FText CatalogMultiplierText(float Value, const FText& What)
	{
		FNumberFormattingOptions Options;
		Options.MinimumFractionalDigits = 2;
		Options.MaximumFractionalDigits = 2;
		return FText::Format(LOCTEXT("MultFmt", "{0}{1} {2}"), FText::FromString(Value > 0.f ? TEXT("+") : TEXT("")), FText::AsNumber(Value, &Options), What);
	}
}

TArray<FText> FMythStatBlock::Describe(TArray<bool>* OutPenalties) const
{
	TArray<FText> Lines;
	// bLowerIsBetter: costs, cooldowns, spread and Divinity growth are good when negative.
	auto Push = [&Lines, OutPenalties](const FText& Line, float Value, bool bLowerIsBetter)
	{
		Lines.Add(Line);
		if (OutPenalties)
		{
			OutPenalties->Add(bLowerIsBetter ? Value > 0.f : Value < 0.f);
		}
	};
	auto AddPercent = [&Push](float Value, const FText& What, bool bLowerIsBetter = false)
	{
		if (!FMath::IsNearlyZero(Value)) { Push(CatalogPercentText(Value, What), Value, bLowerIsBetter); }
	};
	auto AddFlat = [&Push](float Value, const FText& What)
	{
		if (!FMath::IsNearlyZero(Value)) { Push(CatalogFlatText(Value, What), Value, false); }
	};

	AddFlat(MaxHealthBonus, LOCTEXT("SMaxHealth", "к максимальному здоровью"));
	AddPercent(DamageReduction, LOCTEXT("SArmor", "сопротивления урону"));
	AddPercent(RegenCapBonus, LOCTEXT("SRegenCap", "к порогу восстановления здоровья"));
	AddPercent(RegenRateMultiplier, LOCTEXT("SRegenRate", "скорости восстановления здоровья"));
	AddFlat(MaxEnergyBonus, LOCTEXT("SMaxEnergy", "к запасу энергии Искры"));
	AddPercent(EnergyRegenMultiplier, LOCTEXT("SEnergyRegen", "к восполнению энергии Искры"));
	AddPercent(PowerDamageMultiplier, LOCTEXT("SPowerDmg", "урона сил Искры"));
	AddPercent(PowerCostMultiplier, LOCTEXT("SPowerCost", "к стоимости сил Искры"), true);
	AddPercent(PowerRangeMultiplier, LOCTEXT("SPowerRange", "дальности Кузнечного жара"));
	AddPercent(PowerKnockbackMultiplier, LOCTEXT("SKnockback", "к отбрасыванию"));
	AddPercent(BurnDamageMultiplier, LOCTEXT("SBurn", "урона от горения"));
	AddPercent(WeaponDamageMultiplier, LOCTEXT("SWeaponDmg", "урона оружия"));
	AddPercent(FireRateMultiplier, LOCTEXT("SFireRate", "скорострельности"));
	AddPercent(ReloadSpeedMultiplier, LOCTEXT("SReload", "скорости перезарядки"));
	AddPercent(MagazineMultiplier, LOCTEXT("SMag", "к объёму обоймы"));
	AddPercent(ReserveMultiplier, LOCTEXT("SReserve", "к запасу боеприпасов"));
	AddPercent(SpreadMultiplier, LOCTEXT("SSpread", "к разбросу"), true);
	if (!FMath::IsNearlyZero(WeakPointBonus))
	{
		Push(CatalogMultiplierText(WeakPointBonus, LOCTEXT("SWeak", "к множителю урона по слабым местам")), WeakPointBonus, false);
	}
	AddPercent(AltFireCooldownMultiplier, LOCTEXT("SAltCd", "к перезарядке альтернативного режима"), true);
	AddPercent(ExplosionDamageMultiplier, LOCTEXT("SExplosion", "урона взрывов"));
	AddPercent(MoveSpeedMultiplier, LOCTEXT("SMove", "скорости передвижения"));
	AddPercent(DashCooldownMultiplier, LOCTEXT("SDashCd", "к перезарядке рывка"), true);
	AddFlat(static_cast<float>(ExtraDashCharges), LOCTEXT("SDashCharges", "заряд рывка"));
	AddFlat(HealOnKill, LOCTEXT("SHealKill", "здоровья за убийство"));
	AddFlat(EnergyOnKill, LOCTEXT("SEnergyKill", "энергии Искры за убийство"));
	if (!FMath::IsNearlyZero(EnergyOnWeakPoint))
	{
		FNumberFormattingOptions Options;
		Options.MaximumFractionalDigits = 1;
		Push(FText::Format(LOCTEXT("SEnergyWeak", "+{0} энергии Искры за попадание в слабое место"), FText::AsNumber(EnergyOnWeakPoint, &Options)), EnergyOnWeakPoint, false);
	}
	AddPercent(IchorGainMultiplier, LOCTEXT("SIchor", "добычи ихора"));
	AddPercent(ExperienceGainMultiplier, LOCTEXT("SXp", "получаемого опыта"));
	AddPercent(DivinityGainMultiplier, LOCTEXT("SDivinity", "к росту Божественности"), true);
	AddPercent(RelicDropChance, LOCTEXT("SRelicDrop", "к шансу найти реликвию"));
	AddFlat(static_cast<float>(ExtraRelicSlots), LOCTEXT("SRelicSlots", "ячейка реликвий"));
	return Lines;
}

namespace MythCatalog
{
	// -----------------------------------------------------------------------
	// Pantheons
	// -----------------------------------------------------------------------

	const FMythPantheonInfo& GetPantheon(EMythPantheon Pantheon)
	{
		static const TArray<FMythPantheonInfo> Infos = []()
		{
			TArray<FMythPantheonInfo> Result;
			Result.SetNum(static_cast<int32>(EMythPantheon::Count));

			FMythPantheonInfo& Hellenic = Result[static_cast<int32>(EMythPantheon::Hellenic)];
			Hellenic.Name = LOCTEXT("PHellenic", "Горн Гефеста");
			Hellenic.Pantheon = LOCTEXT("PHellenicP", "Эллинский пантеон");
			Hellenic.Theme = LOCTEXT("PHellenicT", "Огонь и сила Искры");
			Hellenic.Color = FLinearColor(1.f, 0.45f, 0.12f);
			Hellenic.DivinityPerPoint = 6.f;

			FMythPantheonInfo& Meso = Result[static_cast<int32>(EMythPantheon::Mesopotamian)];
			Meso.Name = LOCTEXT("PMeso", "Таблицы судеб");
			Meso.Pantheon = LOCTEXT("PMesoP", "Месопотамский пантеон");
			Meso.Theme = LOCTEXT("PMesoT", "Точность, добыча и удача");
			Meso.Color = FLinearColor(0.35f, 0.55f, 1.f);
			Meso.DivinityPerPoint = 4.f;

			FMythPantheonInfo& Norse = Result[static_cast<int32>(EMythPantheon::Norse)];
			Norse.Name = LOCTEXT("PNorse", "Ясень и буря");
			Norse.Pantheon = LOCTEXT("PNorseP", "Скандинавский пантеон");
			Norse.Theme = LOCTEXT("PNorseT", "Скорость, рывки и ярость");
			Norse.Color = FLinearColor(0.6f, 0.85f, 1.f);
			Norse.DivinityPerPoint = 6.f;

			FMythPantheonInfo& Slavic = Result[static_cast<int32>(EMythPantheon::Slavic)];
			Slavic.Name = LOCTEXT("PSlavic", "Родовая память");
			Slavic.Pantheon = LOCTEXT("PSlavicP", "Славянский пантеон");
			Slavic.Theme = LOCTEXT("PSlavicT", "Стойкость и человечность");
			Slavic.Color = FLinearColor(0.45f, 0.85f, 0.4f);
			Slavic.DivinityPerPoint = 0.f;

			FMythPantheonInfo& Egypt = Result[static_cast<int32>(EMythPantheon::Egyptian)];
			Egypt.Name = LOCTEXT("PEgypt", "Весы Маат");
			Egypt.Pantheon = LOCTEXT("PEgyptP", "Египетский пантеон");
			Egypt.Theme = LOCTEXT("PEgyptT", "Равновесие: боезапас и меткость");
			Egypt.Color = FLinearColor(0.95f, 0.8f, 0.3f);
			Egypt.DivinityPerPoint = 4.f;
			return Result;
		}();
		const int32 Index = FMath::Clamp(static_cast<int32>(Pantheon), 0, Infos.Num() - 1);
		return Infos[Index];
	}

	// -----------------------------------------------------------------------
	// Skill tree: five nodes per branch, the fifth is a keystone.
	// -----------------------------------------------------------------------

	namespace
	{
		FMythSkillNode& AddNode(TArray<FMythSkillNode>& Nodes, const TCHAR* Id, EMythPantheon Pantheon, int32 Tier, const FText& Name, const FText& Description, int32 MaxRank, FName Requires)
		{
			FMythSkillNode& Node = Nodes.AddDefaulted_GetRef();
			Node.Id = FName(Id);
			Node.Pantheon = Pantheon;
			Node.Tier = Tier;
			Node.Name = Name;
			Node.Description = Description;
			Node.MaxRank = MaxRank;
			Node.Requires = Requires;
			// Deeper nodes cost more and open up later in the run.
			static const int32 CostByTier[] = { 1, 1, 2, 2, 3 };
			static const int32 LevelByTier[] = { 1, 2, 4, 6, 8 };
			static const int32 BranchPointsByTier[] = { 0, 1, 3, 6, 10 };
			const int32 SafeTier = FMath::Clamp(Tier, 0, 4);
			Node.CostPerRank = CostByTier[SafeTier];
			Node.RequiredLevel = LevelByTier[SafeTier];
			Node.RequiredBranchPoints = BranchPointsByTier[SafeTier];
			Node.bKeystone = SafeTier == 4;
			return Node;
		}
	}

	const TArray<FMythSkillNode>& GetSkillNodes()
	{
		static const TArray<FMythSkillNode> Nodes = []()
		{
			TArray<FMythSkillNode> N;

			// --- Hellenic: the forge god's fire ---
			{
				const EMythPantheon P = EMythPantheon::Hellenic;
				AddNode(N, TEXT("Hel_Bellows"), P, 0, LOCTEXT("HelBellows", "Раздутые мехи"), LOCTEXT("HelBellowsD", "Горн в груди Ксанты дышит глубже: сильнее каждая вспышка Искры."), 3, NAME_None)
					.PerRank.PowerDamageMultiplier = 0.12f;
				AddNode(N, TEXT("Hel_Slag"), P, 1, LOCTEXT("HelSlag", "Окалина"), LOCTEXT("HelSlagD", "Пламя липнет к врагам, как раскалённый шлак."), 2, TEXT("Hel_Bellows"))
					.PerRank.BurnDamageMultiplier = 0.25f;
				{
					FMythSkillNode& Node = AddNode(N, TEXT("Hel_ForgedWill"), P, 2, LOCTEXT("HelWill", "Кованая воля"), LOCTEXT("HelWillD", "Искра слушается: силы обходятся дешевле, запас энергии больше."), 3, TEXT("Hel_Slag"));
					Node.PerRank.PowerCostMultiplier = -0.08f;
					Node.PerRank.MaxEnergyBonus = 10.f;
				}
				{
					FMythSkillNode& Node = AddNode(N, TEXT("Hel_WideFlame"), P, 3, LOCTEXT("HelWide", "Широкое пламя"), LOCTEXT("HelWideD", "Кузнечный жар бьёт дальше и сбивает с ног."), 2, TEXT("Hel_ForgedWill"));
					Node.PerRank.PowerRangeMultiplier = 0.12f;
					Node.PerRank.PowerKnockbackMultiplier = 0.2f;
				}
				{
					FMythSkillNode& Node = AddNode(N, TEXT("Hel_VolcanoHeart"), P, 4, LOCTEXT("HelVolcano", "Сердце вулкана"), LOCTEXT("HelVolcanoD", "Путь бога-кузнеца. Требует Божественности 40%: огонь сильнее, каждое убийство раздувает Искру."), 1, TEXT("Hel_WideFlame"));
					Node.MinDivinity = 40.f;
					Node.DivinityOnPurchase = 10.f;
					Node.PerRank.PowerDamageMultiplier = 0.35f;
					Node.PerRank.EnergyOnKill = 15.f;
				}
			}

			// --- Mesopotamian: tablets of destiny ---
			{
				const EMythPantheon P = EMythPantheon::Mesopotamian;
				AddNode(N, TEXT("Mes_ScribeSeal"), P, 0, LOCTEXT("MesSeal", "Печать писца"), LOCTEXT("MesSealD", "Всё учтено и записано: с павших собирается больше ихора."), 3, NAME_None)
					.PerRank.IchorGainMultiplier = 0.1f;
				AddNode(N, TEXT("Mes_StargazerEye"), P, 1, LOCTEXT("MesEye", "Глаз звездочёта"), LOCTEXT("MesEyeD", "Ксанта видит узлы ихора, как звёзды на ночном небе."), 3, TEXT("Mes_ScribeSeal"))
					.PerRank.WeakPointBonus = 0.15f;
				AddNode(N, TEXT("Mes_Ledger"), P, 2, LOCTEXT("MesLedger", "Счёт долгов"), LOCTEXT("MesLedgerD", "Каждая битва — урок, записанный на глине."), 2, TEXT("Mes_StargazerEye"))
					.PerRank.ExperienceGainMultiplier = 0.1f;
				AddNode(N, TEXT("Mes_ZigguratOath"), P, 3, LOCTEXT("MesOath", "Клятва зиккурата"), LOCTEXT("MesOathD", "Меткие попадания в слабые места подпитывают Искру."), 2, TEXT("Mes_Ledger"))
					.PerRank.EnergyOnWeakPoint = 1.5f;
				{
					FMythSkillNode& Node = AddNode(N, TEXT("Mes_DestinyTablet"), P, 4, LOCTEXT("MesTablet", "Скрижаль судеб"), LOCTEXT("MesTabletD", "Судьба переписана: дополнительная ячейка реликвий, реликвии находятся чаще."), 1, TEXT("Mes_ZigguratOath"));
					Node.PerRank.ExtraRelicSlots = 1;
					Node.PerRank.RelicDropChance = 0.04f;
				}
			}

			// --- Norse: ash and storm ---
			{
				const EMythPantheon P = EMythPantheon::Norse;
				AddNode(N, TEXT("Nor_WolfStride"), P, 0, LOCTEXT("NorWolf", "Поступь волка"), LOCTEXT("NorWolfD", "Лёгкий бег по пеплу и камню."), 3, NAME_None)
					.PerRank.MoveSpeedMultiplier = 0.04f;
				AddNode(N, TEXT("Nor_StormBreath"), P, 1, LOCTEXT("NorStorm", "Дыхание бури"), LOCTEXT("NorStormD", "Рывок восстанавливается быстрее."), 2, TEXT("Nor_WolfStride"))
					.PerRank.DashCooldownMultiplier = -0.12f;
				AddNode(N, TEXT("Nor_Berserk"), P, 2, LOCTEXT("NorBerserk", "Ярость берсерка"), LOCTEXT("NorBerserkD", "Каждый выстрел бьёт сильнее."), 3, TEXT("Nor_StormBreath"))
					.PerRank.WeaponDamageMultiplier = 0.06f;
				AddNode(N, TEXT("Nor_Hoofbeat"), P, 3, LOCTEXT("NorHoof", "Стук копыт"), LOCTEXT("NorHoofD", "Руки помнят ритм: перезарядка быстрее."), 2, TEXT("Nor_Berserk"))
					.PerRank.ReloadSpeedMultiplier = 0.1f;
				{
					FMythSkillNode& Node = AddNode(N, TEXT("Nor_EightLegs"), P, 4, LOCTEXT("NorEight", "Восьминогий бег"), LOCTEXT("NorEightD", "Второй заряд рывка: два рывка подряд, как скачет восьминогий конь."), 1, TEXT("Nor_Hoofbeat"));
					Node.PerRank.ExtraDashCharges = 1;
					Node.PerRank.MoveSpeedMultiplier = 0.04f;
				}
			}

			// --- Slavic: ancestral memory (the humanity path, adds no Divinity) ---
			{
				const EMythPantheon P = EMythPantheon::Slavic;
				AddNode(N, TEXT("Sla_BreadSalt"), P, 0, LOCTEXT("SlaBread", "Хлеб и соль"), LOCTEXT("SlaBreadD", "Простая человеческая сила. Ветвь не повышает Божественность."), 3, NAME_None)
					.PerRank.MaxHealthBonus = 10.f;
				AddNode(N, TEXT("Sla_Charm"), P, 1, LOCTEXT("SlaCharm", "Оберег"), LOCTEXT("SlaCharmD", "Вышитый оберег отводит удары."), 3, TEXT("Sla_BreadSalt"))
					.PerRank.DamageReduction = 0.04f;
				{
					FMythSkillNode& Node = AddNode(N, TEXT("Sla_LivingWater"), P, 2, LOCTEXT("SlaWater", "Живая вода"), LOCTEXT("SlaWaterD", "Раны затягиваются быстрее и полнее."), 2, TEXT("Sla_Charm"));
					Node.PerRank.RegenCapBonus = 0.1f;
					Node.PerRank.RegenRateMultiplier = 0.25f;
				}
				AddNode(N, TEXT("Sla_WarmHearth"), P, 3, LOCTEXT("SlaHearth", "Тёплая печь"), LOCTEXT("SlaHearthD", "Каждая победа согревает: здоровье за убийство."), 2, TEXT("Sla_LivingWater"))
					.PerRank.HealOnKill = 6.f;
				{
					FMythSkillNode& Node = AddNode(N, TEXT("Sla_KinMemory"), P, 4, LOCTEXT("SlaKin", "Память рода"), LOCTEXT("SlaKinD", "Путь человечности. Только при Божественности не выше 50%: возвращает 10% человечности и замедляет её потерю."), 1, TEXT("Sla_WarmHearth"));
					Node.MaxDivinity = 50.f;
					Node.DivinityOnPurchase = -10.f;
					Node.PerRank.DamageReduction = 0.1f;
					Node.PerRank.MaxHealthBonus = 25.f;
					Node.PerRank.DivinityGainMultiplier = -0.3f;
				}
			}

			// --- Egyptian: the scales of Maat ---
			{
				const EMythPantheon P = EMythPantheon::Egyptian;
				AddNode(N, TEXT("Egy_Feather"), P, 0, LOCTEXT("EgyFeather", "Перо истины"), LOCTEXT("EgyFeatherD", "Рука твёрже: меньше разброс."), 3, NAME_None)
					.PerRank.SpreadMultiplier = -0.1f;
				{
					FMythSkillNode& Node = AddNode(N, TEXT("Egy_Scarab"), P, 1, LOCTEXT("EgyScarab", "Скарабей"), LOCTEXT("EgyScarabD", "Неутомимый скарабей катит запас: больше боеприпасов."), 3, TEXT("Egy_Feather"));
					Node.PerRank.ReserveMultiplier = 0.1f;
					Node.PerRank.MagazineMultiplier = 0.05f;
				}
				AddNode(N, TEXT("Egy_EyeOfHorus"), P, 2, LOCTEXT("EgyEye", "Око Хора"), LOCTEXT("EgyEyeD", "Альтернативные режимы оружия готовы быстрее."), 2, TEXT("Egy_Scarab"))
					.PerRank.AltFireCooldownMultiplier = -0.12f;
				AddNode(N, TEXT("Egy_KaBreath"), P, 3, LOCTEXT("EgyKa", "Дыхание Ка"), LOCTEXT("EgyKaD", "Энергия Искры восполняется быстрее."), 2, TEXT("Egy_EyeOfHorus"))
					.PerRank.EnergyRegenMultiplier = 0.15f;
				{
					FMythSkillNode& Node = AddNode(N, TEXT("Egy_Judgement"), P, 4, LOCTEXT("EgyJudge", "Суд Осириса"), LOCTEXT("EgyJudgeD", "Сердце взвешено и признано лёгким: урон, скорострельность и здоровье за убийство."), 1, TEXT("Egy_KaBreath"));
					Node.PerRank.WeaponDamageMultiplier = 0.12f;
					Node.PerRank.FireRateMultiplier = 0.08f;
					Node.PerRank.HealOnKill = 10.f;
				}
			}
			return N;
		}();
		return Nodes;
	}

	const FMythSkillNode* FindSkill(FName Id)
	{
		return GetSkillNodes().FindByPredicate([Id](const FMythSkillNode& Node) { return Node.Id == Id; });
	}

	// -----------------------------------------------------------------------
	// Weapon mods
	// -----------------------------------------------------------------------

	FText GetWeaponName(EMythWeaponKind Weapon)
	{
		return Weapon == EMythWeaponKind::Sling ? LOCTEXT("WSling", "Пращница Гильдии") : LOCTEXT("WCrossbow", "Гастрафет");
	}

	namespace
	{
		FMythWeaponMod& AddMod(TArray<FMythWeaponMod>& Mods, const TCHAR* Id, EMythWeaponKind Weapon, const FText& Name, const FText& Description, int32 Ichor, int32 Bronze, int32 ForgeLevel, FName Group = NAME_None)
		{
			FMythWeaponMod& Mod = Mods.AddDefaulted_GetRef();
			Mod.Id = FName(Id);
			Mod.Weapon = Weapon;
			Mod.Name = Name;
			Mod.Description = Description;
			Mod.IchorCost = Ichor;
			Mod.BronzeCost = Bronze;
			Mod.RequiredForgeLevel = ForgeLevel;
			Mod.ExclusiveGroup = Group;
			return Mod;
		}
	}

	const TArray<FMythWeaponMod>& GetWeaponMods()
	{
		static const TArray<FMythWeaponMod> Mods = []()
		{
			TArray<FMythWeaponMod> M;
			const EMythWeaponKind S = EMythWeaponKind::Sling;
			AddMod(M, TEXT("Sling_HeavyShot"), S, LOCTEXT("SlHeavy", "Утяжелённые ядра"), LOCTEXT("SlHeavyD", "Свинцовые ядра с бронзовой рубашкой."), 120, 0, 1).Bonus.WeaponDamageMultiplier = 0.15f;
			AddMod(M, TEXT("Sling_Drum"), S, LOCTEXT("SlDrum", "Большой барабан"), LOCTEXT("SlDrumD", "Барабан на полторы обоймы."), 100, 0, 0).Bonus.MagazineMultiplier = 0.4f;
			AddMod(M, TEXT("Sling_Stabilizer"), S, LOCTEXT("SlStab", "Стабилизатор"), LOCTEXT("SlStabD", "Противовес гасит дрожь механизма."), 90, 0, 0).Bonus.SpreadMultiplier = -0.3f;
			AddMod(M, TEXT("Sling_QuickLoader"), S, LOCTEXT("SlQuick", "Быстрая зарядка"), LOCTEXT("SlQuickD", "Откидной лоток для ядер."), 110, 0, 1).Bonus.ReloadSpeedMultiplier = 0.2f;
			AddMod(M, TEXT("Sling_OiledGears"), S, LOCTEXT("SlGears", "Смазанный механизм"), LOCTEXT("SlGearsD", "Шестерни на ихоровой смазке крутятся быстрее."), 150, 0, 2).Bonus.FireRateMultiplier = 0.15f;
			{
				FMythWeaponMod& Mod = AddMod(M, TEXT("Sling_IchorCore"), S, LOCTEXT("SlIchorCore", "Сердечник: ихоровый"), LOCTEXT("SlIchorCoreD", "Ядра тянутся к узлам ихора. Альтернатива рикошетному сердечнику."), 80, 2, 2, TEXT("SlingCore"));
				Mod.Bonus.WeakPointBonus = 0.5f;
			}
			{
				FMythWeaponMod& Mod = AddMod(M, TEXT("Sling_RicochetCore"), S, LOCTEXT("SlRicoCore", "Сердечник: рикошетный"), LOCTEXT("SlRicoCoreD", "Упругий сердечник: Рикошет готов почти сразу. Альтернатива ихоровому сердечнику."), 80, 2, 2, TEXT("SlingCore"));
				Mod.Bonus.AltFireCooldownMultiplier = -0.35f;
				Mod.Bonus.WeaponDamageMultiplier = 0.05f;
			}

			const EMythWeaponKind C = EMythWeaponKind::Gastraphetes;
			AddMod(M, TEXT("Cross_BronzeHeads"), C, LOCTEXT("CrHeads", "Бронзовые наконечники"), LOCTEXT("CrHeadsD", "Гранёные наконечники пробивают броню автоматонов."), 140, 0, 1).Bonus.WeaponDamageMultiplier = 0.2f;
			AddMod(M, TEXT("Cross_Ratchet"), C, LOCTEXT("CrRatchet", "Ворот с храповиком"), LOCTEXT("CrRatchetD", "Тетива взводится в два движения."), 120, 0, 0).Bonus.ReloadSpeedMultiplier = 0.25f;
			AddMod(M, TEXT("Cross_Quiver"), C, LOCTEXT("CrQuiver", "Набедренный колчан"), LOCTEXT("CrQuiverD", "Больше болтов с собой."), 90, 0, 0).Bonus.ReserveMultiplier = 0.5f;
			AddMod(M, TEXT("Cross_Stock"), C, LOCTEXT("CrStock", "Плечевой упор"), LOCTEXT("CrStockD", "Упор в плечо: выстрелы чаще."), 130, 0, 2).Bonus.FireRateMultiplier = 0.15f;
			AddMod(M, TEXT("Cross_Fletching"), C, LOCTEXT("CrFletch", "Оперение стимфалид"), LOCTEXT("CrFletchD", "Медные перья хищных птиц: болт находит слабое место."), 100, 2, 2).Bonus.WeakPointBonus = 0.6f;
			{
				FMythWeaponMod& Mod = AddMod(M, TEXT("Cross_Capsule"), C, LOCTEXT("CrCapsule", "Заряд: ихоровый капсюль"), LOCTEXT("CrCapsuleD", "Ихоровый болт готов быстрее. Альтернатива двойному заряду."), 120, 3, 3, TEXT("CrossCharge"));
				Mod.Bonus.AltFireCooldownMultiplier = -0.3f;
			}
			{
				FMythWeaponMod& Mod = AddMod(M, TEXT("Cross_DoubleCharge"), C, LOCTEXT("CrDouble", "Заряд: двойной"), LOCTEXT("CrDoubleD", "Ихоровый болт взрывается намного сильнее. Альтернатива капсюлю."), 120, 3, 3, TEXT("CrossCharge"));
				Mod.Bonus.ExplosionDamageMultiplier = 0.4f;
			}
			return M;
		}();
		return Mods;
	}

	const FMythWeaponMod* FindWeaponMod(FName Id)
	{
		return GetWeaponMods().FindByPredicate([Id](const FMythWeaponMod& Mod) { return Mod.Id == Id; });
	}

	// -----------------------------------------------------------------------
	// Relics
	// -----------------------------------------------------------------------

	namespace
	{
		FMythRelic& AddRelic(TArray<FMythRelic>& Relics, const TCHAR* Id, EMythPantheon Pantheon, const FText& Name, const FText& Lore, bool bCursed = false)
		{
			FMythRelic& Relic = Relics.AddDefaulted_GetRef();
			Relic.Id = FName(Id);
			Relic.Pantheon = Pantheon;
			Relic.Name = Name;
			Relic.Lore = Lore;
			Relic.bCursed = bCursed;
			return Relic;
		}
	}

	const TArray<FMythRelic>& GetRelics()
	{
		static const TArray<FMythRelic> Relics = []()
		{
			TArray<FMythRelic> R;
			AddRelic(R, TEXT("Rel_FerrymanCoin"), EMythPantheon::Hellenic, LOCTEXT("RCoin", "Обол перевозчика"), LOCTEXT("RCoinL", "Монету клали мёртвым под язык. Мёртвые больше не плывут, а монеты остались.")).Bonus.IchorGainMultiplier = 0.2f;
			{
				FMythRelic& Relic = AddRelic(R, TEXT("Rel_WolfFang"), EMythPantheon::Norse, LOCTEXT("RFang", "Клык волка-пожирателя"), LOCTEXT("RFangL", "Клык не тупится и всё ещё хочет крови. Хозяйку тоже."), true);
				Relic.Bonus.WeaponDamageMultiplier = 0.18f;
				Relic.Bonus.MaxHealthBonus = -15.f;
			}
			AddRelic(R, TEXT("Rel_MaatFeather"), EMythPantheon::Egyptian, LOCTEXT("RFeather", "Перо с весов"), LOCTEXT("RFeatherL", "Лёгкое, как истина. Удары будто взвешивают и находят недостойными.")).Bonus.DamageReduction = 0.1f;
			AddRelic(R, TEXT("Rel_WindDemonAmulet"), EMythPantheon::Mesopotamian, LOCTEXT("RAmulet", "Амулет ветряного демона"), LOCTEXT("RAmuletL", "Демона вешали над колыбелью, чтобы отпугнуть демонов похуже.")).Bonus.RegenCapBonus = 0.15f;
			AddRelic(R, TEXT("Rel_GoldenApple"), EMythPantheon::Norse, LOCTEXT("RApple", "Молодильное яблоко"), LOCTEXT("RAppleL", "Боги ели такие, чтобы не стареть. Это надкушено.")).Bonus.HealOnKill = 8.f;
			{
				FMythRelic& Relic = AddRelic(R, TEXT("Rel_ForgeCoal"), EMythPantheon::Hellenic, LOCTEXT("RCoal", "Уголь из божьего горна"), LOCTEXT("RCoalL", "Не остывает уже сотню лет."));
				Relic.Bonus.BurnDamageMultiplier = 0.4f;
				Relic.Bonus.PowerCostMultiplier = -0.1f;
			}
			AddRelic(R, TEXT("Rel_CuneiformTablet"), EMythPantheon::Mesopotamian, LOCTEXT("RTablet", "Табличка ученика"), LOCTEXT("RTabletL", "Клинописные упражнения с пометками учителя на полях.")).Bonus.ExperienceGainMultiplier = 0.15f;
			AddRelic(R, TEXT("Rel_WedjatEye"), EMythPantheon::Egyptian, LOCTEXT("REye", "Око-уаджет"), LOCTEXT("REyeL", "Исцелённый глаз видит всё, что болит у других.")).Bonus.WeakPointBonus = 0.35f;
			{
				FMythRelic& Relic = AddRelic(R, TEXT("Rel_RoadRune"), EMythPantheon::Norse, LOCTEXT("RRune", "Руна дороги"), LOCTEXT("RRuneL", "Вырезана на конской кости. Путь сам ложится под ноги."));
				Relic.Bonus.DashCooldownMultiplier = -0.2f;
				Relic.Bonus.MoveSpeedMultiplier = 0.05f;
			}
			{
				FMythRelic& Relic = AddRelic(R, TEXT("Rel_FirebirdFeather"), EMythPantheon::Slavic, LOCTEXT("RFirebird", "Перо жар-птицы"), LOCTEXT("RFirebirdL", "Светит в темноте и греет ладонь. Искра тянется к нему."));
				Relic.Bonus.EnergyRegenMultiplier = 0.25f;
				Relic.Bonus.MaxEnergyBonus = 15.f;
			}
			{
				FMythRelic& Relic = AddRelic(R, TEXT("Rel_HeartScarab"), EMythPantheon::Egyptian, LOCTEXT("RScarab", "Сердечный скарабей"), LOCTEXT("RScarabL", "Его клали на сердце, чтобы оно не свидетельствовало против хозяина."));
				Relic.Bonus.EnergyOnKill = 10.f;
				Relic.Bonus.DivinityGainMultiplier = -0.2f;
			}
			{
				FMythRelic& Relic = AddRelic(R, TEXT("Rel_HuntressQuiver"), EMythPantheon::Hellenic, LOCTEXT("RQuiver", "Колчан охотницы"), LOCTEXT("RQuiverL", "Серебряная застёжка в виде полумесяца."));
				Relic.Bonus.ReserveMultiplier = 0.3f;
				Relic.Bonus.ReloadSpeedMultiplier = 0.1f;
			}
			{
				FMythRelic& Relic = AddRelic(R, TEXT("Rel_SkaldMead"), EMythPantheon::Norse, LOCTEXT("RMead", "Мёд скальдов"), LOCTEXT("RMeadL", "Один глоток — и руки не дрожат. Только целиться сложнее."), true);
				Relic.Bonus.FireRateMultiplier = 0.12f;
				Relic.Bonus.SpreadMultiplier = 0.2f;
			}
			{
				FMythRelic& Relic = AddRelic(R, TEXT("Rel_TwilightShard"), EMythPantheon::Slavic, LOCTEXT("RShard", "Осколок Сумерек"), LOCTEXT("RShardL", "Кусочек неба, упавший в ночь, когда боги умирали. Искра в нём горит ярче и съедает больше."), true);
				Relic.Bonus.PowerDamageMultiplier = 0.3f;
				Relic.Bonus.DivinityGainMultiplier = 0.3f;
			}
			{
				FMythRelic& Relic = AddRelic(R, TEXT("Rel_BirchBark"), EMythPantheon::Slavic, LOCTEXT("RBirch", "Берестяная грамота"), LOCTEXT("RBirchL", "Кто-то просит прислать соли и поклониться матери. Простые слова держат на земле."));
				Relic.Bonus.MaxHealthBonus = 20.f;
				Relic.Bonus.RelicDropChance = 0.03f;
			}
			return R;
		}();
		return Relics;
	}

	const FMythRelic* FindRelic(FName Id)
	{
		return GetRelics().FindByPredicate([Id](const FMythRelic& Relic) { return Relic.Id == Id; });
	}

	int32 GetBaseRelicSlots(int32 Level)
	{
		return 2 + (Level >= 5 ? 1 : 0) + (Level >= 10 ? 1 : 0);
	}
}

#undef LOCTEXT_NAMESPACE
