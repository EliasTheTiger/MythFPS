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
				CloudComponent->SetMaterial(CloudMaterial);
			}
			Clouds = CloudActor;
		}
	}

	WindAngle = FMath::FRandRange(0.f, 360.f);
	NextLightningTime = 5.f;
	WeatherTimer = WeatherChangeIntervalSeconds;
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
	const float StormDim = 1.f - 0.65f * Storminess - 0.35f * Overcast;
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
	// Clear is the most common; ash storms are rare and dramatic.
	const float Roll = FMath::FRand();
	const EMythWeather Next = Roll < 0.5f ? EMythWeather::Clear : (Roll < 0.8f ? EMythWeather::Overcast : EMythWeather::AshStorm);
	if (Next != TargetWeather)
	{
		TargetWeather = Next;
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			if (Next == EMythWeather::AshStorm)
			{
				Progression->Toast(LOCTEXT("Storm", "С гор идёт пепельная буря"), FLinearColor(0.7f, 0.75f, 0.85f));
			}
			else if (Next == EMythWeather::Clear)
			{
				Progression->Toast(LOCTEXT("Clear", "Небо проясняется"), FLinearColor(0.9f, 0.85f, 0.7f));
			}
		}
	}
}

void AMythEnvironmentDirector::Lightning()
{
	LightningFlash = 1.f;
	if (UMythAudioSubsystem* Audio = UMythAudioSubsystem::Get(this))
	{
		Audio->NotifyLightning();
	}
	NextLightningTime = Elapsed + FMath::FRandRange(4.f, 12.f);
}

void AMythEnvironmentDirector::UpdateWeather(float DeltaSeconds)
{
	WeatherTimer -= DeltaSeconds;
	if (WeatherTimer <= 0.f)
	{
		WeatherTimer = WeatherChangeIntervalSeconds * FMath::FRandRange(0.7f, 1.3f);
		PickNextWeather();
	}

	const float TargetStorm = TargetWeather == EMythWeather::AshStorm ? 1.f : 0.f;
	const float TargetOvercast = TargetWeather == EMythWeather::Clear ? 0.f : 1.f;
	Storminess = FMath::FInterpConstantTo(Storminess, TargetStorm, DeltaSeconds, 1.f / 25.f);
	Overcast = FMath::FInterpConstantTo(Overcast, TargetOvercast, DeltaSeconds, 1.f / 20.f);

	// Gusting wind that slowly veers; much stronger in a storm.
	GustPhase += DeltaSeconds;
	WindAngle += DeltaSeconds * FMath::Sin(GustPhase * 0.05f) * 3.f;
	const float Gust = 0.5f + 0.5f * FMath::Sin(GustPhase * 0.7f) * FMath::Sin(GustPhase * 0.23f + 1.3f);
	const float Strength = FMath::Lerp(0.2f, 0.45f, Gust) + Storminess * 0.5f;
	Wind = FVector2D(FMath::Cos(FMath::DegreesToRadians(WindAngle)), FMath::Sin(FMath::DegreesToRadians(WindAngle))) * Strength;
	if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
	{
		Fire->SetWind(Wind);
	}
	MythVisuals::SetWorldScalar(this, TEXT("WindStrength"), Strength);
	MythVisuals::SetWorldVector(this, TEXT("WindDirection"), FLinearColor(Wind.X, Wind.Y, 0.f, 0.f));
	MythVisuals::SetWorldScalar(this, TEXT("Storm"), Storminess);

	if (AExponentialHeightFog* FogActor = Fog.Get())
	{
		if (UExponentialHeightFogComponent* FogComponent = FogActor->GetComponent())
		{
			FogComponent->SetFogDensity(0.0035f + 0.01f * Overcast + 0.05f * Storminess);
			FogComponent->SetFogInscatteringColor(FMath::Lerp(FLinearColor(0.32f, 0.34f, 0.4f), FLinearColor(0.3f, 0.28f, 0.27f), Storminess));
		}
	}

	if (Storminess > 0.6f && Elapsed >= NextLightningTime)
	{
		Lightning();
	}
	LightningFlash = FMath::FInterpConstantTo(LightningFlash, 0.f, DeltaSeconds, 4.f);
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
