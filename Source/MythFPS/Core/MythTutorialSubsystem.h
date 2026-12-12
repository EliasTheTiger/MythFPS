#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MythTutorialSubsystem.generated.h"

class AMythCharacter;
class AMythInscription;

/** One on-screen lesson. */
struct FMythTutorialHint
{
	FName Id;
	FText Title;
	FText Body;
	float TimeLeft = 0.f;
	float Duration = 0.f;
};

/**
 * Contextual lessons: when the heroine first meets a mechanic (an interactable,
 * a physics prop, grass, an ichor pool, a marble column, a seal, a trap, unspent
 * Spark Points...), a card explains the keys and the trick behind it.
 * Each lesson is shown once per save: the ids live in the progression's
 * "used objects" list, so they survive deaths and are reset by a new game.
 * Driven by the HUD every frame (no ticking while menus are open).
 */
UCLASS()
class MYTHFPS_API UMythTutorialSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMythTutorialSubsystem* Get(const UObject* WorldContextObject);

	/** Looks for situations worth a lesson and advances the visible card. */
	void Update(const AMythCharacter* Hero, float DeltaSeconds);

	/** Queues a lesson unless it was already seen. */
	void Show(FName Id, const FText& Title, const FText& Body);

	const FMythTutorialHint* GetActiveHint() const { return Active.Id.IsNone() ? nullptr : &Active; }
	/** 0..1 fade of the active card. */
	float GetActiveAlpha() const;

	// --- Studying written documents (close-up view drawn by the HUD) ---
	void BeginStudy(AMythInscription* Inscription, bool bAlreadyRead);
	void EndStudy();
	AMythInscription* GetStudy() const;
	/** 0..1: how much of the text is deciphered. */
	float GetStudyProgress() const { return StudyProgress; }

	/** Display name of the key bound to an action ("E", "Q"...). */
	static FText KeyName(const UObject* WorldContextObject, FName ActionId);

private:
	bool WasSeen(FName Id) const;
	void Evaluate(const AMythCharacter* Hero);

	FMythTutorialHint Active;
	TArray<FMythTutorialHint> Queue;
	TSet<FName> SessionShown;
	TWeakObjectPtr<AMythInscription> Study;
	float StudyProgress = 0.f;
	bool bStudyCompleted = false;
	float PlayTime = 0.f;
	float EvaluateAccumulator = 0.f;
};
