#pragma once

#include "CoreMinimal.h"

/** What the written material looks like in the world. */
enum class EMythLoreKind : uint8
{
	Glyph,   // carved stele
	Tablet,  // clay tablet on a stand
	Scroll,  // papyrus on a lectern
	Fresco   // painted wall panel
};

/**
 * A written document the heroine studies to move on: a glyph, tablet, scroll or fresco.
 * Motif names the enemy model drawn on it (Worker, Sentinel, BlindWarden, Harpy,
 * ScarabPriest, NavkaWitch, Draugr, Ushumgal). Reading it unlocks the knowledge
 * Unlocks (doors and chests with RequiredKnowledge, objective events); Solution is
 * the motif sequence of a glyph-dial puzzle, if the document is a key to one.
 */
struct MYTHFPS_API FMythLoreDocument
{
	FName Id;
	EMythLoreKind Kind = EMythLoreKind::Tablet;
	FName Region;
	FText Title;
	FText Body;
	FName Motif;
	FText Clue;
	FName Unlocks;
	TArray<FName> Solution;
};

/** Adds documents to the table; providers run lazily on the first lookup. */
using FMythLoreProvider = void (*)(TArray<FMythLoreDocument>& Out);

/**
 * Registers a provider from any .cpp in the module:
 *   static FMythLoreProviderRegistrar GMythLoreTexts(&AddTexts);
 * A later document with the same Id replaces an earlier one, so text files
 * override the placeholder entries in MythLoreDocuments.cpp.
 */
struct MYTHFPS_API FMythLoreProviderRegistrar
{
	explicit FMythLoreProviderRegistrar(FMythLoreProvider Provider);
};

namespace MythLore
{
	MYTHFPS_API const FMythLoreDocument* Find(FName Id);
	MYTHFPS_API const TArray<FMythLoreDocument>& All();

	/** Display name of a motif in Russian ("Гарпия"). */
	MYTHFPS_API FText MotifName(FName Motif);
	/** Accent colour of a motif's glyph. */
	MYTHFPS_API FLinearColor MotifColor(FName Motif);
	/** The motifs a glyph dial cycles through, in order. */
	MYTHFPS_API const TArray<FName>& Motifs();
}
