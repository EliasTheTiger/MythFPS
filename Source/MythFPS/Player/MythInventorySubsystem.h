#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MythInventorySubsystem.generated.h"

class AMythCharacter;

/**
 * The heroine's satchel: nectar flasks (consumable heals) and keys.
 * Lives on the game instance, so it survives the level restart after a death.
 */
UCLASS()
class MYTHFPS_API UMythInventorySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UMythInventorySubsystem* Get(const UObject* WorldContextObject);

	int32 GetFlasks() const { return Flasks; }
	int32 GetMaxFlasks() const { return MaxFlasks; }
	bool CanAddFlask() const { return Flasks < MaxFlasks; }
	bool AddFlask(int32 Count = 1);

	/** Drinks a flask: heals a large part of the health bar. Returns false if none or already full. */
	bool UseFlask(AMythCharacter* Hero);
	float GetLastFlaskTime() const { return LastFlaskTime; }

	bool HasKey(FName KeyId) const { return !KeyId.IsNone() && Keys.Contains(KeyId); }
	void AddKey(FName KeyId, const FText& KeyName);
	bool ConsumeKey(FName KeyId);
	FText GetKeyName(FName KeyId) const;
	int32 GetKeyCount() const { return Keys.Num(); }

	/** Fraction of max health restored by one flask. */
	static constexpr float FlaskHealFraction = 0.6f;

private:
	int32 Flasks = 1;
	int32 MaxFlasks = 3;
	float LastFlaskTime = -1000.f;
	TArray<FName> Keys;
	TMap<FName, FText> KeyNames;
};
