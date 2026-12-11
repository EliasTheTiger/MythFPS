#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MythGameMode.generated.h"

class AMythEnemy;

/**
 * Slice game mode: spawns the generated test arena when the level is empty,
 * tracks enemies and objective events and exposes the current objective.
 */
UCLASS()
class MYTHFPS_API AMythGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AMythGameMode();

	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;

	void RegisterEnemy(AMythEnemy* Enemy);
	void NotifyEnemyKilled(AMythEnemy* Enemy);

	/** Altars, secrets and encounters report story beats here. */
	UFUNCTION(BlueprintCallable, Category = "Objectives")
	void NotifyObjectiveEvent(FName EventId);

	UFUNCTION(BlueprintPure, Category = "Objectives")
	FText GetObjectiveText() const;

	UFUNCTION(BlueprintPure, Category = "Objectives")
	int32 GetAliveEnemyCount() const;

	bool HasObjectiveEvent(FName EventId) const { return ObjectiveEvents.Contains(EventId); }

	/** Build the procedural "Sanctuary on the Cliff" arena if the level has no PlayerStart. */
	UPROPERTY(EditAnywhere, Category = "Slice")
	bool bBuildTestArenaWhenLevelIsEmpty = true;

	static const FName EventAltarActivated;
	static const FName EventSecretFound;

private:
	TWeakObjectPtr<class AMythArenaBuilder> Arena;
	TArray<TWeakObjectPtr<AMythEnemy>> Enemies;
	TSet<FName> ObjectiveEvents;
	int32 EnemiesKilled = 0;
	bool bCompletionAnnounced = false;
};
