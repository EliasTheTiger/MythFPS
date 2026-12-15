#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/Actor.h"
#include "Combat/MythCombatFeedback.h"
#include "MythLifeLights.generated.h"

class AMythEnvironmentDirector;
class AMythBanner;
class UMythCombatFeedbackComponent;
class UMythFlickerLightComponent;
class UMaterialParameterCollectionInstance;
class UStaticMeshComponent;
class USphereComponent;
class UAudioComponent;

/** Something loud happened (a shot, a hit, an explosion): birds scatter, etc. Radius in cm. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FMythLifeNoiseSignature, const FVector& /*Location*/, float /*Radius*/);

/** Weather as the living-world props see it (cached by the manager at ~5 Hz). */
struct FMythLifeWeather
{
	/** XY wind, length = strength (about 0.2 calm .. 0.95 ash storm). */
	FVector2D Wind = FVector2D(0.3f, 0.1f);
	float WindStrength = 0.32f;
	/** 0..1 rain / wetness from the world parameter collection (0 when nobody writes it). */
	float Rain = 0.f;
	/** 0..1 ash storm from the environment director. */
	float Storm = 0.f;
};

/**
 * Light budget and shared state of the living world.
 *  - Registry of flickering fire lights. Every 0.2 s: the 4 nearest within 30 m cast
 *    dynamic shadows, the rest are shadowless, lights beyond 60 m are hidden and stop ticking.
 *  - Cached weather (environment director found once with TActorIterator, rain from MPC_MythWorld).
 *  - Noise relay: the heroine's combat events (shots, hits, kills) become OnNoise(Location, Radius),
 *    which flocks of birds listen to. Anyone can add noise with ReportNoise.
 */
UCLASS()
class MYTHFPS_API UMythLifeLightManager : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMythLifeLightManager* Get(const UObject* WorldContextObject);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	void RegisterLight(UMythFlickerLightComponent* Light);
	void UnregisterLight(UMythFlickerLightComponent* Light);

	void RegisterBanner(AMythBanner* Banner);
	void UnregisterBanner(AMythBanner* Banner);
	/** Banners within Radius of Location (for fire spreading from cloth to cloth). */
	void GetBannersNear(const FVector& Location, float Radius, TArray<AMythBanner*>& OutBanners) const;

	const FMythLifeWeather& GetWeather() const { return Weather; }
	/** Last known view location (updated at 5 Hz). */
	bool GetCachedViewLocation(FVector& OutLocation) const { OutLocation = ViewLocation; return bHasView; }

	void ReportNoise(const FVector& Location, float Radius);
	FMythLifeNoiseSignature OnNoise;

	/** Budget (cm). */
	int32 MaxShadowLights = 4;
	float ShadowDistance = 3000.f;
	float HideDistance = 6000.f;
	float FullRateDistance = 4000.f;

private:
	void UpdateView();
	void UpdateWeather();
	void UpdateBudget();
	void BindPlayerFeedback();
	void UnbindPlayerFeedback();
	void HandleCombatEvent(EMythCombatEvent Event, const FVector& Location, float Magnitude);

	TArray<TWeakObjectPtr<UMythFlickerLightComponent>> Lights;
	TArray<TWeakObjectPtr<AMythBanner>> Banners;

	TWeakObjectPtr<AMythEnvironmentDirector> Director;
	TWeakObjectPtr<UMythCombatFeedbackComponent> BoundFeedback;
	FDelegateHandle FeedbackHandle;

	FMythLifeWeather Weather;
	FVector ViewLocation = FVector::ZeroVector;
	bool bHasView = false;
	float Accumulator = 0.f;
	float DirectorSearchTimer = 0.f;
	float FeedbackSearchTimer = 0.f;
};

/**
 * Fire-like point light: layered Perlin flicker on intensity and colour temperature, small
 * position jitter so shadows dance (only while it casts shadows), leans and gutters with the
 * wind, dims and sputters in rain. Registered with UMythLifeLightManager for the shadow budget.
 */
UCLASS(ClassGroup = (Myth), meta = (BlueprintSpawnableComponent))
class MYTHFPS_API UMythFlickerLightComponent : public UPointLightComponent
{
	GENERATED_BODY()

public:
	UMythFlickerLightComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Intensity at full fire (unitless). */
	UPROPERTY(EditAnywhere, Category = "Flicker") float BaseIntensity = 3200.f;
	/** 0..1 depth of the flicker. */
	UPROPERTY(EditAnywhere, Category = "Flicker") float FlickerAmount = 0.22f;
	/** Position jitter radius (cm) while casting shadows. */
	UPROPERTY(EditAnywhere, Category = "Flicker") float JitterRadius = 2.5f;
	/** Kelvin. */
	UPROPERTY(EditAnywhere, Category = "Flicker") float BaseTemperature = 1900.f;
	/** 0 sheltered (inside a lantern or a tomb) .. 1 fully exposed to wind and rain. */
	UPROPERTY(EditAnywhere, Category = "Flicker") float Exposure = 1.f;
	/** May this light be picked for one of the dynamic shadow slots. */
	UPROPERTY(EditAnywhere, Category = "Flicker") bool bAllowBudgetShadows = true;

	/** Called by the manager. */
	void ApplyBudget(bool bInVisible, bool bShadows, float Distance);

	/** A hit or a gust: the flame gutters for a moment (0..1). */
	void Disturb(float Amount);

	/** 0..1 how strongly the fire burns right now (rain dims it): props scale their flames by it. */
	float GetFireLevel() const { return FireLevel; }
	bool IsBudgetVisible() const { return bBudgetVisible; }
	float GetViewDistance() const { return ViewDistance; }

	/** Re-captures the resting relative location (call after moving the light on purpose). */
	void CaptureBaseLocation() { BaseLocation = GetRelativeLocation(); bJittered = false; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TWeakObjectPtr<UMythLifeLightManager> Manager;
	FVector BaseLocation = FVector::ZeroVector;
	float Time = 0.f;
	float Seed = 0.f;
	float FireLevel = 1.f;
	float Sputter = 0.f;
	float SputterTimer = 1.f;
	/** Far until the manager measured it, so nothing near-only starts before the first budget pass. */
	float ViewDistance = 1.0e7f;
	float AppliedTickInterval = -1.f;
	bool bBudgetVisible = true;
	bool bBudgetShadows = false;
	bool bJittered = false;
};

/**
 * Wall torch: iron bracket, a pitch-soaked torch and a living flame (M_MythFire quads, or glowing
 * cones without the material) with a flickering light. Actor +X points away from the wall.
 * The crackle loop plays only when the heroine is close (shared fire-loop budget).
 */
UCLASS()
class MYTHFPS_API AMythWallTorch : public AActor
{
	GENERATED_BODY()

public:
	AMythWallTorch();

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	/** Flame size (cm), roughly the width of the fire. */
	UPROPERTY(EditAnywhere, Category = "Torch") float FlameSize = 13.f;

	UMythFlickerLightComponent* GetLight() const { return Light; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void UpdateFlame(float DeltaSeconds);
	void UpdateSound();

	UPROPERTY(VisibleAnywhere, Category = "Torch") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Torch") TObjectPtr<USceneComponent> FlameRoot;
	UPROPERTY(VisibleAnywhere, Category = "Torch") TObjectPtr<UMythFlickerLightComponent> Light;
	UPROPERTY(VisibleAnywhere, Category = "Torch") TObjectPtr<USphereComponent> HitSphere;

	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> FlameParts;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> SmokePart;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Sound;

	bool bQuadFire = false;
	float Age = 0.f;
	float Seed = 0.f;
	float AppliedScale = -1.f;
};

/**
 * Lantern on a short chain: an analytic damped pendulum (two small angles) driven by wind gusts
 * and kicked by shots and explosions. The flickering light inside swings with it, so its
 * shadows sweep the room. ArmLength > 0 adds an iron wall arm (anchor = end of the arm, wall at -X).
 */
UCLASS()
class MYTHFPS_API AMythHangingLantern : public AActor
{
	GENERATED_BODY()

public:
	AMythHangingLantern();

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	/** Horizontal velocity change (cm/s, world space) at the lantern. */
	void AddSwingImpulse(const FVector& WorldVelocityChange);

	UPROPERTY(EditAnywhere, Category = "Lantern") int32 ChainLinks = 4;
	UPROPERTY(EditAnywhere, Category = "Lantern") float LinkLength = 15.f;
	/** 0: hangs from a ceiling hook. > 0: iron arm (cm) sticking out of a wall behind the actor (-X). */
	UPROPERTY(EditAnywhere, Category = "Lantern") float ArmLength = 0.f;
	/** Swing damping (1/s). */
	UPROPERTY(EditAnywhere, Category = "Lantern") float Damping = 0.55f;
	/** How strongly the wind pushes it (0 sheltered indoors .. 1 outside). */
	UPROPERTY(EditAnywhere, Category = "Lantern") float WindExposure = 1.f;

protected:
	virtual void BeginPlay() override;

	void BuildLantern();
	void Simulate(float DeltaSeconds);

	UPROPERTY(VisibleAnywhere, Category = "Lantern") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Lantern") TObjectPtr<USceneComponent> Pivot;
	UPROPERTY(VisibleAnywhere, Category = "Lantern") TObjectPtr<UMythFlickerLightComponent> Light;
	UPROPERTY(VisibleAnywhere, Category = "Lantern") TObjectPtr<USphereComponent> HitSphere;

	/** Swing angles (radians) about the local Y axis (toward +X) and X axis (toward +Y). */
	FVector2D Angle = FVector2D::ZeroVector;
	FVector2D AngularVelocity = FVector2D::ZeroVector;
	FVector2D AppliedAngle = FVector2D(100.f, 100.f);
	float PendulumLength = 80.f;
	float Time = 0.f;
	float Seed = 0.f;
};
