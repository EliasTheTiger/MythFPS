#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythEnvironmentDirector.generated.h"

class ADirectionalLight;
class ASkyLight;
class AExponentialHeightFog;
class AVolumetricCloud;
class UMaterialInstanceDynamic;

UENUM(BlueprintType)
enum class EMythWeather : uint8
{
	Clear,
	Overcast,
	AshStorm,
	// --- Weather FX (rain / thunderstorm): appended, keep the order of the values above ---
	Rain,
	Thunderstorm
};

/**
 * Living environment: a full day/night cycle (sun and moon on one light),
 * volumetric clouds, weather fronts (clear, overcast, rain, thunderstorm, ash storm with
 * lightning), surface wetness, gusting wind shared with foliage materials and the fire
 * simulation. Spawns AMythWeatherFX (rain, ash, motes, fireflies) in BeginPlay.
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
	/** 0 calm .. 1 full storm (ash storm or thunderstorm, smoothed): drives the storm wind bed. */
	float GetStorminess() const { return Storminess; }

	// --- Weather FX (rain / thunderstorm) ---
	/** Rain falling now, 0..1 (smoothed; 0.6 for rain, 1 for a thunderstorm). */
	float GetRainIntensity() const { return Rain; }
	/** Ash in the air, 0..1 (smoothed). */
	float GetAshLevel() const { return Ash; }
	/** Thunderstorm strength, 0..1 (smoothed). */
	float GetThunderLevel() const { return Thunder; }
	float GetOvercast() const { return Overcast; }
	/** Surfaces soaked by rain, 0..1: rises while it rains, dries slowly afterwards. */
	float GetWetness() const { return Wetness; }
	/** Current lightning flash, 0..~1.6. */
	float GetLightningFlash() const { return LightningFlash; }
	/** 1 in full daylight .. 0 at night. */
	float GetDaylight() const;
	/** How much of the sky the camera can see (set by AMythWeatherFX): 0 open .. 1 under a roof. */
	void SetCameraShelter(float InShelter) { CameraShelter = FMath::Clamp(InShelter, 0.f, 1.f); }
	float GetCameraShelter() const { return CameraShelter; }
	/** Switches the weather now (console: MythWeather Rain). */
	void ForceWeather(EMythWeather NewWeather);

protected:
	virtual void BeginPlay() override;

	void UpdateSun();
	void UpdateWeather(float DeltaSeconds);
	void PickNextWeather();
	void Lightning();
	// --- Weather FX (rain / thunderstorm) ---
	void AnnounceWeather(EMythWeather Next);
	void UpdateWeatherMaterials(float DeltaSeconds);
	bool HasWorldScalar(FName Name);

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

	// --- Weather FX (rain / thunderstorm) ---
	float Rain = 0.f;            // 0..1 (smoothed)
	float Ash = 0.f;             // 0..1 (smoothed)
	float Thunder = 0.f;         // 0..1 (smoothed)
	float Wetness = 0.f;         // 0..1
	float CameraShelter = 0.f;
	float LightningDecay = 4.f;
	float SecondStrokeTime = -1.f;
	float MaterialTimer = 0.f;
	/** > 0 after ForceWeather: the layers blend in seconds instead of tens of seconds. */
	float FastBlendTime = 0.f;
	TMap<FName, bool> WorldScalarCache;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudMID;
	/** Coverage parameters the cloud material has, with their default values. */
	TMap<FName, float> CloudCoverageParams;
};
