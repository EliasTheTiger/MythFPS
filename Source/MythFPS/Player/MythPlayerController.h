#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "MythPlayerController.generated.h"

UCLASS()
class MYTHFPS_API AMythPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AMythPlayerController();

	/** Console: wipe the saved progression. */
	UFUNCTION(Exec)
	void MythResetProgress();

	/** Console: grant ichor for testing the forge. */
	UFUNCTION(Exec)
	void MythGiveIchor(int32 Amount);

	/** Console: grant Spark Points for testing the power tree. */
	UFUNCTION(Exec)
	void MythGiveSpark(int32 Amount);

	/** Console: toggle god mode for level walkthroughs. */
	UFUNCTION(Exec)
	void MythGod();

protected:
	virtual void BeginPlay() override;
};
