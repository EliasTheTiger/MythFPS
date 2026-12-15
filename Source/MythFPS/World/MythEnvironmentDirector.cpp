#include "World/MythEnvironmentDirector.h"
#include "World/MythFireSubsystem.h"
#include "Core/MythAssetSettings.h"
#include "Core/MythVisuals.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "Core/MythAudio.h"
// --- Weather FX (rain / thunderstorm) ---
#include "World/Ambient/MythWeatherFX.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "EngineUtils.h"

#define LOCTEXT_NAMESPACE "MythEnvironment"

AMythEnvironmentDirector::AMythEnvironmentDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AMythEnvironmentDirector::Initialize(ADirectionalLight* InSun, ASkyLight* InSky, AExponentialHeightFog* InFog)
{
	Sun = InSun;
	Sky = InSky;
	Fog = InFog;
	UpdateSun();
}

void AMythEnvironmentDirector::BeginPlay()
{
	Super::BeginPlay();

	// Volumetric clouds from the engine sky content (needs the SkyAtmosphere the arena spawns).
	UMaterialInterface* CloudMaterial = UMythAssetSettings::Get().VolumetricCloudMaterial.LoadSynchronous();
	if (!CloudMaterial)
	{
		CloudMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineSky/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
	}
	if (CloudMaterial)
	{
		FActorSpawnParameters Params;
		Params.Owner = this;
		if (AVolumetricCloud* CloudActor = GetWorld()->SpawnActor<AVolumetricCloud>(FVector::ZeroVector, FRotator::ZeroRotator, Params))
		{
			if (UVolumetricCloudComponent* CloudComponent = CloudActor->FindComponentByClass<UVolumetricCloudComponent>())
			{
				// --- Weather FX: a dynamic instance so rain fronts can thicken the cloud cover.
				// Only parameters the cloud material really has are driven (names differ between versions).
				CloudMID = UMaterialInstanceDynamic::Create(CloudMaterial, this);
				if (CloudMID)
				{
					TArray<FMaterialParameterInfo> ScalarInfos;
					TArray<FGuid> ScalarIds;
					CloudMaterial->GetAllScalarParameterInfo(ScalarInfos, ScalarIds);
					for (const TCHAR* Candidate : { TEXT("CloudCoverage"), TEXT("Cloud Coverage"), TEXT("Coverage"), TEXT("CoverageScale") })
					{
						const FName CandidateName(Candidate);
						if (ScalarInfos.ContainsByPredicate([&CandidateName](const FMaterialParameterInfo& Info) { return Info.Name == CandidateName; }))
						{
							CloudCoverageParams.Add(CandidateName, CloudMID->K2_GetScalarParameterValue(CandidateName));
						}
					}
				}
				CloudComponent->SetMaterial(CloudMID ? static_cast<UMaterialInterface*>(CloudMID) : CloudMaterial);
			}
			Clouds = CloudActor;
		}
	}

	WindAngle = FMath::FRandRange(0.f, 360.f);
	NextLightningTime = 5.f;
	WeatherTimer = WeatherChangeIntervalSeconds;

	// --- Weather FX: rain, ash, motes and fireflies around the camera (one per world).
	bool bHasWeatherFX = false;
	for (TActorIterator<AMythWeatherFX> It(GetWorld()); It; ++It)
	{
		bHasWeatherFX = true;
		break;
	}
	if (!bHasWeatherFX && GetNetMode() != NM_DedicatedServer)
	{
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GetWorld()->SpawnActor<AMythWeatherFX>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	}
}

void AMythEnvironmentDirector::UpdateSun()
{
	ADirectionalLight* SunActor = Sun.Get();
	if (!SunActor)
	{
		return;
	}
	UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(SunActor->GetLightComponent());
	if (!Light)
	{
		return;
	}

	// Elevation follows a sine over the day: sunrise 6:00, noon 12:00 at 62 degrees, sunset 18:00.
	const float DayPhase = (TimeOfDay - 6.f) / 12.f * PI;
	const float SunElevation = FMath::Sin(DayPhase) * 62.f;
	const bool bNight = SunElevation < -2.f;
	// At night the same light becomes the moon, on the opposite side of the sky.
	const float Elevation = bNight ? FMath::Clamp(-SunElevation * 0.7f, 8.f, 45.f) : FMath::Max(SunElevation, 2.f);
	const float Azimuth = (TimeOfDay / 24.f) * 360.f + (bNight ? 180.f : 0.f);
	SunActor->SetActorRotation(FRotator(-Elevation, Azimuth, 0.f));

	const float Golden = 1.f - FMath::Clamp(SunElevation / 25.f, 0.f, 1.f);
	const FLinearColor DayColor = FMath::Lerp(FLinearColor(1.f, 0.96f, 0.9f), FLinearColor(1.f, 0.62f, 0.35f), Golden);
	const FLinearColor MoonColor(0.55f, 0.65f, 1.f);
	const float DayIntensity = FMath::Lerp(10.f, 4.f, Golden);
	const float StormDim = FMath::Max(0.12f, 1.f - 0.65f * Ash - 0.5f * Thunder - 0.15f * Rain - 0.35f * Overcast);
	float Intensity = bNight ? 0.35f : DayIntensity;
	Intensity *= StormDim;
	Intensity += LightningFlash * 25.f;

	Light->SetIntensity(Intensity);
	Light->SetLightColor(LightningFlash > 0.05f ? FLinearColor(0.8f, 0.9f, 1.f) : (bNight ? MoonColor : DayColor));

	MythVisuals::SetWorldScalar(this, TEXT("TimeOfDay"), TimeOfDay);
	MythVisuals::SetWorldScalar(this, TEXT("Night"), bNight ? 1.f : 0.f);
}

void AMythEnvironmentDirector::PickNextWeather()
{
	// Clear is the most common; rain comes from overcast skies, thunderstorms and ash storms are rare and dramatic.
	const float Roll = FMath::FRand();
	EMythWeather Next = EMythWeather::Clear;
	if (Roll >= 0.38f) { Next = EMythWeather::Overcast; }
	if (Roll >= 0.60f) { Next = EMythWeather::Rain; }
	if (Roll >= 0.78f) { Next = EMythWeather::Thunderstorm; }
	if (Roll >= 0.88f) { Next = EMythWeather::AshStorm; }
	// A storm never jumps straight to the other kind of storm: the sky clears in between.
	const bool bWetStorm = TargetWeather == EMythWeather::Rain || TargetWeather == EMythWeather::Thunderstorm;
	if ((bWetStorm && Next == EMythWeather::AshStorm) || (TargetWeather == EMythWeather::AshStorm && (Next == EMythWeather::Rain || Next == EMythWeather::Thunderstorm)))
	{
		Next = EMythWeather::Overcast;
	}
	if (Next != TargetWeather)
	{
		TargetWeather = Next;
		AnnounceWeather(Next);
	}
}

void AMythEnvironmentDirector::AnnounceWeather(EMythWeather Next)
{
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	if (!Progression)
	{
		return;
	}
	switch (Next)
	{
	case EMythWeather::AshStorm:
		Progression->Toast(LOCTEXT("Storm", "С гор идёт пепельная буря"), FLinearColor(0.7f, 0.75f, 0.85f));
		break;
	case EMythWeather::Clear:
		Progression->Toast(LOCTEXT("Clear", "Небо проясняется"), FLinearColor(0.9f, 0.85f, 0.7f));
		break;
	case EMythWeather::Rain:
		Progression->Toast(LOCTEXT("Rain", "Начинается дождь"), FLinearColor(0.6f, 0.75f, 0.9f));
		break;
	case EMythWeather::Thunderstorm:
		Progression->Toast(LOCTEXT("Thunderstorm", "Зевс гневается: надвигается гроза"), FLinearColor(0.75f, 0.8f, 1.f));
		break;
	default:
		break;
	}
}

void AMythEnvironmentDirector::ForceWeather(EMythWeather NewWeather)
{
	WeatherTimer = WeatherChangeIntervalSeconds;
	// Console / scripted switches must show at once: ~3 s to full rain instead of ~30 s.
	FastBlendTime = 6.f;
	MaterialTimer = 0.f;
	if (NewWeather != TargetWeather)
	{
		TargetWeather = NewWeather;
		AnnounceWeather(NewWeather);
	}
}

float AMythEnvironmentDirector::GetDaylight() const
{
	const float SunElevation = FMath::Sin((TimeOfDay - 6.f) / 12.f * PI) * 62.f;
	return FMath::Clamp((SunElevation + 4.f) / 14.f, 0.f, 1.f);
}

bool AMythEnvironmentDirector::HasWorldScalar(FName Name)
{
	// Writing a parameter the collection lacks logs a warning every frame: check once.
	if (const bool* Cached = WorldScalarCache.Find(Name))
	{
		return *Cached;
	}
	bool bFound = false;
	if (UMaterialParameterCollection* Collection = UMythAssetSettings::Get().WorldParameters.LoadSynchronous())
	{
		bFound = Collection->GetScalarParameterByName(Name) != nullptr;
	}
	WorldScalarCache.Add(Name, bFound);
	return bFound;
}

void AMythEnvironmentDirector::UpdateWeatherMaterials(float DeltaSeconds)
{
	// Surfaces and water read these; 5 Hz is plenty for values that change over tens of seconds.
	MaterialTimer -= DeltaSeconds;
	if (MaterialTimer > 0.f)
	{
		return;
	}
	MaterialTimer = 0.2f;
	if (HasWorldScalar(TEXT("Wetness")))
	{
		MythVisuals::SetWorldScalar(this, TEXT("Wetness"), Wetness);
	}
	if (HasWorldScalar(TEXT("RainIntensity")))
	{
		MythVisuals::SetWorldScalar(this, TEXT("RainIntensity"), Rain);
	}
	if (CloudMID)
	{
		// Heavier cover when overcast and in storms, relative to the cloud material's own default.
		const float CoverScale = 1.f + 0.5f * Overcast + 0.3f * FMath::Max(Thunder, Ash);
		for (const TPair<FName, float>& Param : CloudCoverageParams)
		{
			CloudMID->SetScalarParameterValue(Param.Key, FMath::Clamp(Param.Value * CoverScale, 0.f, FMath::Max(1.f, Param.Value)));
		}
	}
}

void AMythEnvironmentDirector::Lightning()
{
	// Thunderstorms: frequent, blinding, short double strokes with close thunder.
	// Ash storms: rarer, softer flashes inside the ash cloud.
	const bool bThunderstorm = Thunder > Ash;
	LightningFlash = bThunderstorm ? 1.6f : 1.f;
	LightningDecay = bThunderstorm ? 9.f : 4.f;
	SecondStrokeTime = (bThunderstorm && FMath::FRand() < 0.6f) ? Elapsed + FMath::FRandRange(0.12f, 0.22f) : -1.f;
	if (UMythAudioSubsystem* Audio = UMythAudioSubsystem::Get(this))
	{
		Audio->NotifyLightning(bThunderstorm && FMath::FRand() < 0.55f);
	}
	NextLightningTime = Elapsed + (bThunderstorm ? FMath::FRandRange(2.5f, 7.f) : FMath::FRandRange(4.f, 12.f));
}

void AMythEnvironmentDirector::UpdateWeather(float DeltaSeconds)
{
	WeatherTimer -= DeltaSeconds;
	if (WeatherTimer <= 0.f)
	{
		WeatherTimer = WeatherChangeIntervalSeconds * FMath::FRandRange(0.7f, 1.3f);
		PickNextWeather();
	}

	// --- Weather FX: every weather is a mix of a few smoothed layers.
	float TargetAsh = 0.f, TargetRain = 0.f, TargetThunder = 0.f;
	switch (TargetWeather)
	{
	case EMythWeather::AshStorm: TargetAsh = 1.f; break;
	case EMythWeather::Rain: TargetRain = 0.6f; break;
	case EMythWeather::Thunderstorm: TargetRain = 1.f; TargetThunder = 1.f; break;
	default: break;
	}
	const float TargetOvercast = TargetWeather == EMythWeather::Clear ? 0.f : 1.f;
	// After ForceWeather every layer blends about eight times faster and rain does not wait for clouds.
	const bool bFast = FastBlendTime > 0.f;
	FastBlendTime = FMath::Max(0.f, FastBlendTime - DeltaSeconds);
	const float Speed = bFast ? 8.f : 1.f;
	Overcast = FMath::FInterpConstantTo(Overcast, TargetOvercast, DeltaSeconds, Speed / 20.f);
	Ash = FMath::FInterpConstantTo(Ash, TargetAsh, DeltaSeconds, Speed / 25.f);
	Thunder = FMath::FInterpConstantTo(Thunder, TargetThunder, DeltaSeconds, Speed / 20.f);
	// Rain waits for the clouds to gather, and stops a little faster than it starts.
	const float RainGate = (TargetRain > Rain && !bFast) ? FMath::Clamp((Overcast - 0.5f) * 2.f, 0.f, 1.f) : 1.f;
	Rain = FMath::FInterpConstantTo(Rain, TargetRain * RainGate, DeltaSeconds, bFast ? 0.45f : (TargetRain > Rain ? 1.f / 18.f : 1.f / 12.f));
	Storminess = FMath::Max3(Ash, Thunder * 0.75f, Rain * 0.25f);
	// Soaks fast: ~0.6 after 20 s of rain (0.6), full in ~35 s; dries over a few minutes
	// (faster under a clear sky).
	if (Rain > 0.05f)
	{
		Wetness = FMath::Min(1.f, Wetness + DeltaSeconds * FMath::Min(Rain * 1.7f, 1.f) / 33.f);
	}
	else
	{
		Wetness = FMath::Max(0.f, Wetness - DeltaSeconds * FMath::Lerp(1.f / 120.f, 1.f / 300.f, Overcast));
	}

	// Gusting wind that slowly veers; much stronger in a storm.
	GustPhase += DeltaSeconds;
	WindAngle += DeltaSeconds * FMath::Sin(GustPhase * 0.05f) * 3.f;
	const float Gust = 0.5f + 0.5f * FMath::Sin(GustPhase * 0.7f) * FMath::Sin(GustPhase * 0.23f + 1.3f);
	// Thunderstorms add sharp gust peaks on top of the slow swell.
	const float GustPeak = FMath::Pow(Gust, 4.f);
	const float Strength = FMath::Lerp(0.2f, 0.45f, Gust) + Ash * 0.5f + Thunder * (0.25f + 0.45f * GustPeak) + Rain * 0.1f;
	Wind = FVector2D(FMath::Cos(FMath::DegreesToRadians(WindAngle)), FMath::Sin(FMath::DegreesToRadians(WindAngle))) * Strength;
	if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
	{
		Fire->SetWind(Wind);
	}
	MythVisuals::SetWorldScalar(this, TEXT("WindStrength"), Strength);
	MythVisuals::SetWorldVector(this, TEXT("WindDirection"), FLinearColor(Wind.X, Wind.Y, 0.f, 0.f));
	MythVisuals::SetWorldScalar(this, TEXT("Storm"), Ash); // ash settles on surfaces: only in ash storms
	UpdateWeatherMaterials(DeltaSeconds);

	if (AExponentialHeightFog* FogActor = Fog.Get())
	{
		if (UExponentialHeightFogComponent* FogComponent = FogActor->GetComponent())
		{
			FogComponent->SetFogDensity(0.0035f + 0.01f * Overcast + 0.05f * Ash + 0.018f * Rain + 0.008f * Thunder);
			const FLinearColor RainFog = FMath::Lerp(FLinearColor(0.32f, 0.34f, 0.4f), FLinearColor(0.22f, 0.25f, 0.3f), Rain);
			FogComponent->SetFogInscatteringColor(FMath::Lerp(RainFog, FLinearColor(0.3f, 0.28f, 0.27f), Ash));
		}
	}

	if ((Ash > 0.6f || Thunder > 0.5f) && Elapsed >= NextLightningTime)
	{
		Lightning();
	}
	if (SecondStrokeTime > 0.f && Elapsed >= SecondStrokeTime)
	{
		SecondStrokeTime = -1.f;
		LightningFlash = FMath::Max(LightningFlash, 1.3f);
	}
	LightningFlash = FMath::FInterpConstantTo(LightningFlash, 0.f, DeltaSeconds, LightningDecay);
}

void AMythEnvironmentDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Elapsed += DeltaSeconds;

	// Nights pass 2.5x faster than days: moonlit fights, but most of the session in daylight.
	const bool bNightHours = TimeOfDay < 5.5f || TimeOfDay > 18.5f;
	const float Rate = bNightHours ? 2.5f : 1.f;
	TimeOfDay = FMath::Fmod(TimeOfDay + Rate * DeltaSeconds * 24.f / FMath::Max(DayLengthMinutes * 60.f, 1.f), 24.f);
	UpdateWeather(DeltaSeconds);
	UpdateSun();

	// Keep sky lighting in sync with the moving sun.
	SkyRecaptureTimer -= DeltaSeconds;
	if (SkyRecaptureTimer <= 0.f)
	{
		SkyRecaptureTimer = 4.f;
		if (ASkyLight* SkyActor = Sky.Get())
		{
			if (USkyLightComponent* SkyComponent = SkyActor->GetLightComponent())
			{
				SkyComponent->SetIntensity(FMath::Lerp(1.f, 0.6f, Storminess));
				if (!SkyComponent->bRealTimeCapture)
				{
					SkyComponent->RecaptureSky();
				}
			}
		}
	}
}

#undef LOCTEXT_NAMESPACE
