#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MythEnemySignificance.generated.h"

/**
 * Keeps crowds cheap. A few times a second every enemy is ranked by distance to the camera
 * and by whether it was on screen, then AMythEnemy::ApplySignificance gets its tier:
 * distant and unseen bodies stop refreshing bones and casting shadows from their armour
 * plates, and only the nearest few enemies keep a real light on their weak point.
 * It also keeps the meshes of enemies met so far loaded, so the next ambush of the same
 * creatures does not stall on a synchronous load.
 */
UCLASS()
class MYTHFPS_API UMythEnemySignificance : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Enemies with a real light on their weak point at the same time. */
	static constexpr int32 MaxGlowLights = 6;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	float SinceUpdate = 0.f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> KeepLoaded;
};
