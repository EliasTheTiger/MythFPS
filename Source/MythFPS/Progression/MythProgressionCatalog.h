#pragma once

#include "CoreMinimal.h"

/**
 * Data tables for the expanded progression: the Spark skill tree (one branch per pantheon),
 * weapon modifications at the forge and relics. Plain C++ tables so the game still runs
 * without a single .uasset; when content exists they can move to DataTables without
 * touching the subsystem's API (everything is looked up by FName id).
 */

/**
 * Every bonus the progression can grant. All multipliers are additive deltas
 * (0.1 = +10%, -0.1 = -10%) so stacking stays predictable.
 * X-macro: one list drives the struct fields, accumulation and the stat summary.
 */
#define MYTH_STAT_FIELDS(X) \
	X(float, MaxHealthBonus)            /* flat HP */ \
	X(float, DamageReduction)           /* fraction of incoming damage ignored */ \
	X(float, RegenCapBonus)             /* added to the out-of-combat regen cap fraction */ \
	X(float, RegenRateMultiplier) \
	X(float, MaxEnergyBonus)            /* flat Spark energy */ \
	X(float, EnergyRegenMultiplier) \
	X(float, PowerDamageMultiplier) \
	X(float, PowerCostMultiplier)       /* negative = cheaper */ \
	X(float, PowerRangeMultiplier) \
	X(float, PowerKnockbackMultiplier) \
	X(float, BurnDamageMultiplier) \
	X(float, WeaponDamageMultiplier) \
	X(float, FireRateMultiplier) \
	X(float, ReloadSpeedMultiplier)     /* positive = faster reloads */ \
	X(float, MagazineMultiplier) \
	X(float, ReserveMultiplier) \
	X(float, SpreadMultiplier)          /* negative = tighter */ \
	X(float, WeakPointBonus)            /* added to the weak point damage multiplier */ \
	X(float, AltFireCooldownMultiplier) /* negative = faster */ \
	X(float, ExplosionDamageMultiplier) \
	X(float, MoveSpeedMultiplier) \
	X(float, DashCooldownMultiplier)    /* negative = faster */ \
	X(int32, ExtraDashCharges) \
	X(float, HealOnKill) \
	X(float, EnergyOnKill) \
	X(float, EnergyOnWeakPoint) \
	X(float, IchorGainMultiplier) \
	X(float, ExperienceGainMultiplier) \
	X(float, DivinityGainMultiplier) \
	X(float, RelicDropChance) \
	X(int32, ExtraRelicSlots)

struct MYTHFPS_API FMythStatBlock
{
#define MYTH_DECLARE_STAT(Type, Name) Type Name = 0;
	MYTH_STAT_FIELDS(MYTH_DECLARE_STAT)
#undef MYTH_DECLARE_STAT

	/** Adds Other * Scale to this block (Scale = rank for multi-rank skills). */
	void Accumulate(const FMythStatBlock& Other, int32 Scale = 1);

	/**
	 * Human-readable list of the non-zero bonuses, one per line ("+12% урона Искры").
	 * OutPenalties, if given, marks the lines that are drawbacks (e.g. -15 max health).
	 */
	TArray<FText> Describe(TArray<bool>* OutPenalties = nullptr) const;

	bool IsEmpty() const;
};

/** The five pantheons whose worlds grew together after the Twilight. */
enum class EMythPantheon : uint8
{
	Hellenic,
	Mesopotamian,
	Norse,
	Slavic,
	Egyptian,
	Count
};

/** The heroine's two weapons (matches the classes spawned by AMythCharacter). */
enum class EMythWeaponKind : uint8
{
	Sling,
	Gastraphetes,
	Count
};

struct FMythPantheonInfo
{
	FText Name;        // branch name, e.g. "Горн Гефеста"
	FText Pantheon;    // e.g. "Эллинский"
	FText Theme;       // one line on what the branch is about
	FLinearColor Color = FLinearColor::White;
	/** Divinity gained per Spark Point spent in this branch. */
	float DivinityPerPoint = 5.f;
};

struct FMythSkillNode
{
	FName Id;
	EMythPantheon Pantheon = EMythPantheon::Hellenic;
	/** 0 = root of the branch, 4 = keystone. */
	int32 Tier = 0;
	FText Name;
	FText Description;
	int32 MaxRank = 1;
	/** Spark Points per rank. */
	int32 CostPerRank = 1;
	int32 RequiredLevel = 1;
	/** Node that must have at least one rank first (NAME_None for roots). */
	FName Requires;
	/** Spark Points already spent in this branch. */
	int32 RequiredBranchPoints = 0;
	/** Divinity window in which the node can be bought (keystones of the god-path and of humanity). */
	float MinDivinity = 0.f;
	float MaxDivinity = 100.f;
	/** Extra Divinity change when bought, on top of the branch rate (negative restores humanity). */
	float DivinityOnPurchase = 0.f;
	bool bKeystone = false;
	FMythStatBlock PerRank;
};

struct FMythWeaponMod
{
	FName Id;
	EMythWeaponKind Weapon = EMythWeaponKind::Sling;
	FText Name;
	FText Description;
	int32 IchorCost = 0;
	/** Celestial bronze shards: the rare forge currency. */
	int32 BronzeCost = 0;
	/** Forge level of the weapon (0..3) needed to fit the mod. */
	int32 RequiredForgeLevel = 0;
	/** Mods sharing a group are alternatives: only one is fitted at a time (free to swap). */
	FName ExclusiveGroup;
	FMythStatBlock Bonus;
};

struct FMythRelic
{
	FName Id;
	EMythPantheon Pantheon = EMythPantheon::Hellenic;
	FText Name;
	FText Lore;
	FMythStatBlock Bonus;
	/** Relics with a drawback are stronger: the HUD marks them. */
	bool bCursed = false;
};

namespace MythCatalog
{
	MYTHFPS_API const FMythPantheonInfo& GetPantheon(EMythPantheon Pantheon);
	MYTHFPS_API const TArray<FMythSkillNode>& GetSkillNodes();
	MYTHFPS_API const FMythSkillNode* FindSkill(FName Id);

	MYTHFPS_API const TArray<FMythWeaponMod>& GetWeaponMods();
	MYTHFPS_API const FMythWeaponMod* FindWeaponMod(FName Id);
	MYTHFPS_API FText GetWeaponName(EMythWeaponKind Weapon);

	MYTHFPS_API const TArray<FMythRelic>& GetRelics();
	MYTHFPS_API const FMythRelic* FindRelic(FName Id);

	/** Relic slots: 2 at the start, +1 at levels 5 and 10 (skills can add more). */
	MYTHFPS_API int32 GetBaseRelicSlots(int32 Level);
	constexpr int32 MaxRelicSlots = 5;
}
