#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythEnvironmentDirector.generated.h"

class ADirectionalLight;
class ASkyLight;
class AExponentialHeightFog;
class AVolumetricCloud;

UENUM(BlueprintType)
enum class EMythWeather : uint8
{
	Clear,
	Overcast,
	AshStorm
};

/**
 * Living environment: a full day/night cycle (sun and moon on one light),
 * volumetric clouds, weather fronts (clear, overcast, ash storm with lightning),
 * gusting wind shared with foliage materials and the fire simulation.
 */
UCLASS()
class MYTHFPS_API AMythEnvironmentDirector : public AActor
{
	GENERATED_BODY()

public:
	AMythEnvironmentDirector();

	virtual void Tick(float DeltaSeconds) override;

	void Initialize(ADirectionalLight* InSun, ASkyLight* InSky, AExponentialHeightFog* InFog);

	/** Hours, 0..24. The slice starts in the golden hour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Time") float TimeOfDay = 17.2f;
	/** Real minutes for a full 24 h cycle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Time") float DayLengthMinutes = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather") float WeatherChangeIntervalSeconds = 150.f;

	EMythWeather GetWeather() const { return TargetWeather; }
	FVector2D GetWind() const { return Wind; }
	/** 0 clear .. 1 full ash storm (smoothed): drives the storm sound bed. */
	float GetStorminess() const { return Storminess; }

protected:
	virtual void BeginPlay() override;

	void UpdateSun();
	void UpdateWeather(float DeltaSeconds);
	void PickNextWeather();
	void Lightning();

	TWeakObjectPtr<ADirectionalLight> Sun;
	TWeakObjectPtr<ASkyLight> Sky;
	TWeakObjectPtr<AExponentialHeightFog> Fog;
	TWeakObjectPtr<AVolumetricCloud> Clouds;

private:
	EMythWeather TargetWeather = EMythWeather::Clear;
	float Storminess = 0.f;      // 0 clear .. 1 ash storm (smoothed)
	float Overcast = 0.f;        // 0..1 (smoothed)
	float WeatherTimer = 0.f;
	float SkyRecaptureTimer = 0.f;
	float NextLightningTime = 0.f;
	float LightningFlash = 0.f;
	float GustPhase = 0.f;
	float Elapsed = 0.f;
	FVector2D Wind = FVector2D(0.3f, 0.1f);
	float WindAngle = 20.f;
};
