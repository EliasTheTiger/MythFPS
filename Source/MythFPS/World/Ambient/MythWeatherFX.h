#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythWeatherFX.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class AMythEnvironmentDirector;

/**
 * Weather particles around the camera, without Niagara and without per-frame CPU work
 * on instances: every layer is one instanced mesh whose motion lives in the material.
 *  - rain: falling 3D streaks (M_MythAmbientMote), rings of streak sheets (M_MythRain)
 *    and splash rings on the ground (M_MythSplash), faded out under roofs;
 *  - distant rain / ash curtains (M_MythRain on big quads far away);
 *  - ash flakes in ash storms, dust motes in sunlight, fireflies at night (M_MythAmbientMote).
 * Mote layers wrap around the camera in the material (world-space modulo), so the instances
 * never move: only a snapped root is shifted by whole wrap periods. The CPU cost is a few
 * parameter writes at 10 Hz, one upward trace every 0.25 s and a handful of ground traces
 * for the splash rings. Density follows the Effects quality (sg.EffectsQuality).
 * Without the FX materials (Tools/SetupWeatherFX.py not run) a small CPU-animated fallback
 * with tinted meshes keeps rain, ash and fireflies visible.
 * Spawned by AMythEnvironmentDirector::BeginPlay. Console: MythWeather Clear|Overcast|Rain|Thunderstorm|AshStorm.
 */
UCLASS(NotPlaceable)
class MYTHFPS_API AMythWeatherFX : public AActor
{
	GENERATED_BODY()

public:
	AMythWeatherFX();

	virtual void Tick(float DeltaSeconds) override;

	/** 0 under the open sky .. 1 under a roof (smoothed). */
	float GetShelter() const { return Shelter; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Weather")
	TObjectPtr<USceneComponent> Root;

	/** Rings of vertical streak sheets around the camera. */
	UPROPERTY(VisibleAnywhere, Category = "Weather")
	TObjectPtr<UInstancedStaticMeshComponent> RainSheets;

	/** Big far quads: rain or ash curtains on the horizon. */
	UPROPERTY(VisibleAnywhere, Category = "Weather")
	TObjectPtr<UInstancedStaticMeshComponent> DistantSheets;

	/** Splash rings on the ground near the camera. */
	UPROPERTY(VisibleAnywhere, Category = "Weather")
	TObjectPtr<UInstancedStaticMeshComponent> Splashes;

	UPROPERTY(VisibleAnywhere, Category = "Weather")
	TObjectPtr<UInstancedStaticMeshComponent> RainDrops;

	/** A few big, soft drops rushing past right in front of the camera. */
	UPROPERTY(VisibleAnywhere, Category = "Weather")
	TObjectPtr<UInstancedStaticMeshComponent> NearDrops;

	UPROPERTY(VisibleAnywhere, Category = "Weather")
	TObjectPtr<UInstancedStaticMeshComponent> AshFlakes;

	UPROPERTY(VisibleAnywhere, Category = "Weather")
	TObjectPtr<UInstancedStaticMeshComponent> Motes;

	UPROPERTY(VisibleAnywhere, Category = "Weather")
	TObjectPtr<UInstancedStaticMeshComponent> Fireflies;

	/** Every dynamic material of the layers (kept alive here). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;

private:
	/** A box of particles wrapped around the camera. */
	struct FMoteLayer
	{
		UInstancedStaticMeshComponent* Mesh = nullptr;
		UMaterialInstanceDynamic* MID = nullptr;
		FVector BoxHalf = FVector(1000.f);
		FVector InstanceScale = FVector(0.01f);
		FLinearColor FallbackColor = FLinearColor::White;
		int32 BaseCount = 100;
		bool bRandomRotation = false;
		/** Material look: opacity, emissive multiplier, sway amplitude (cm), blink amount (fireflies). */
		float Opacity = 0.5f;
		float Emissive = 1.f;
		float Sway = 0.f;
		float Glow = 0.f;
		/** Rain readability (M_MythAmbientMote): pixel-width floor, soft edges, rim glint, near shrink (cm). */
		float PixelCover = 0.f;
		float Thickness = 1.f;
		float SoftEdge = 0.f;
		float Rim = 0.f;
		float NearFade = 40.f;
		/** Round mesh (cylinder) instead of a cube: soft edges need curved normals. */
		bool bRound = false;
		/** Rain layers use the rain brightness (sky light, lightning) and the rain colour. */
		bool bRain = false;
		/** World time of the last Offset/Velocity write (the material extrapolates from it). */
		float Stamp = 0.f;
		int32 Seed = 0;
		/** Drift so far (cm), wrapped by 16 box periods: continuous when the velocity changes. */
		FVector Offset = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float Level = 0.f;
		float Target = 0.f;
		FIntVector Cell = FIntVector(MAX_int32, MAX_int32, MAX_int32);
		/** CPU fallback only (no FX material): world positions and speed factors. */
		TArray<FVector> CpuPositions;
		TArray<float> CpuSpeed;
	};

	void BuildAll();
	void BuildSheets();
	void BuildSplashes();
	void BuildLayer(FMoteLayer& Layer);
	void UpdateLayer(FMoteLayer& Layer, const FVector& Camera, float DeltaSeconds, bool bWriteParams);
	void UpdateCpuLayer(FMoteLayer& Layer, const FVector& Camera, float DeltaSeconds);
	void UpdateShelter(const FVector& Camera);
	void UpdateSplashes(const FVector& Camera);
	void UpdateMaterials();
	UInstancedStaticMeshComponent* MakeLayerMesh(const TCHAR* Name);
	static int32 ReadEffectsQuality();
	float DensityScale() const;

	FMoteLayer DropLayer;
	FMoteLayer NearDropLayer;
	FMoteLayer AshLayer;
	FMoteLayer MoteLayer;
	FMoteLayer FireflyLayer;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SheetMID;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DistantMID;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SplashMID;

	TWeakObjectPtr<AMythEnvironmentDirector> Director;
	bool bMoteMaterial = false;
	bool bSheetMaterial = false;
	bool bSplashMaterial = false;
	int32 EffectsQuality = 3;
	float QualityTimer = 2.f;
	float ShelterTimer = 0.f;
	float ParamTimer = 0.f;
	float SplashTimer = 0.f;
	float CpuTimer = 0.f;
	int32 NextSplash = 0;
	float Shelter = 0.f;
	float ShelterTarget = 0.f;
	float RainLevel = 0.f;
	float SheetLevel = 0.f;
	float DistantLevel = 0.f;
	float Brightness = 1.f;
	/** Rain is lit by the sky: brighter than the motes under clouds, flares with lightning. */
	float RainBrightness = 1.f;
	FLinearColor RainColor = FLinearColor(0.75f, 0.8f, 0.86f);
	FVector2D Wind = FVector2D::ZeroVector;
	FVector LastCamera = FVector::ZeroVector;
};
