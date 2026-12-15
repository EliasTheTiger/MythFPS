#include "World/Ambient/MythLifeLights.h"
#include "World/Ambient/MythLifeCommon.h"
#include "World/Ambient/MythLifeBanner.h"
#include "World/MythEnvironmentDirector.h"
#include "World/MythFireSubsystem.h"
#include "Core/MythAssetSettings.h"
#include "Core/MythAudio.h"
#include "Core/MythFx.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "Combat/MythCombatFeedback.h"
#include "Player/MythCharacter.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

namespace MythLifeLightsLocal
{
	constexpr float BudgetPeriod = 0.2f;

	UMaterialParameterCollection* WorldCollection()
	{
		static TWeakObjectPtr<UMaterialParameterCollection> Cache;
		static bool bTried = false;
		if (!Cache.IsValid() && !bTried)
		{
			bTried = true;
			const TSoftObjectPtr<UMaterialParameterCollection>& Soft = UMythAssetSettings::Get().WorldParameters;
			if (!Soft.IsNull())
			{
				Cache = Soft.LoadSynchronous();
			}
		}
		return Cache.Get();
	}

	/** Collision used by hit volumes of props: hitscan always hits them, bolts only when asked. */
	void SetupHitVolume(UPrimitiveComponent* Volume, bool bBlockProjectiles)
	{
		Volume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Volume->SetCollisionObjectType(ECC_WorldDynamic);
		Volume->SetCollisionResponseToAllChannels(ECR_Ignore);
		Volume->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Block);
		if (bBlockProjectiles)
		{
			Volume->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Block);
		}
		Volume->SetGenerateOverlapEvents(false);
		Volume->SetCanEverAffectNavigation(false);
	}

	const FLinearColor Iron(0.07f, 0.065f, 0.06f);
}

// ---------------------------------------------------------------------------
// Manager
// ---------------------------------------------------------------------------

UMythLifeLightManager* UMythLifeLightManager::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UMythLifeLightManager>() : nullptr;
}

bool UMythLifeLightManager::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UMythLifeLightManager::Deinitialize()
{
	UnbindPlayerFeedback();
	OnNoise.Clear();
	Lights.Reset();
	Banners.Reset();
	Super::Deinitialize();
}

TStatId UMythLifeLightManager::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMythLifeLightManager, STATGROUP_Tickables);
}

void UMythLifeLightManager::Tick(float DeltaTime)
{
	Accumulator += DeltaTime;
	if (Accumulator < MythLifeLightsLocal::BudgetPeriod)
	{
		return;
	}
	const float Step = Accumulator;
	Accumulator = 0.f;

	UpdateView();
	UpdateWeather();
	UpdateBudget();

	FeedbackSearchTimer -= Step;
	if (FeedbackSearchTimer <= 0.f)
	{
		FeedbackSearchTimer = 1.f;
		BindPlayerFeedback();
	}
}

void UMythLifeLightManager::RegisterLight(UMythFlickerLightComponent* Light)
{
	if (Light)
	{
		Lights.AddUnique(Light);
	}
}

void UMythLifeLightManager::UnregisterLight(UMythFlickerLightComponent* Light)
{
	Lights.Remove(Light);
}

void UMythLifeLightManager::RegisterBanner(AMythBanner* Banner)
{
	if (Banner)
	{
		Banners.AddUnique(Banner);
	}
}

void UMythLifeLightManager::UnregisterBanner(AMythBanner* Banner)
{
	Banners.Remove(Banner);
}

void UMythLifeLightManager::GetBannersNear(const FVector& Location, float Radius, TArray<AMythBanner*>& OutBanners) const
{
	const float RadiusSq = Radius * Radius;
	for (const TWeakObjectPtr<AMythBanner>& Banner : Banners)
	{
		if (AMythBanner* Ptr = Banner.Get())
		{
			if (FVector::DistSquared(Ptr->GetClothCenter(), Location) <= RadiusSq)
			{
				OutBanners.Add(Ptr);
			}
		}
	}
}

void UMythLifeLightManager::ReportNoise(const FVector& Location, float Radius)
{
	OnNoise.Broadcast(Location, Radius);
}

void UMythLifeLightManager::UpdateView()
{
	FVector Location;
	bHasView = MythLifeUtil::GetViewLocation(GetWorld(), Location);
	if (bHasView)
	{
		ViewLocation = Location;
	}
}

void UMythLifeLightManager::UpdateWeather()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (!Director.IsValid())
	{
		DirectorSearchTimer -= MythLifeLightsLocal::BudgetPeriod;
		if (DirectorSearchTimer <= 0.f)
		{
			// Looked up once; retried rarely in case the director spawns later.
			DirectorSearchTimer = 5.f;
			for (TActorIterator<AMythEnvironmentDirector> It(World); It; ++It)
			{
				Director = *It;
				break;
			}
		}
	}
	if (const AMythEnvironmentDirector* EnvDirector = Director.Get())
	{
		Weather.Wind = EnvDirector->GetWind();
		Weather.Storm = EnvDirector->GetStorminess();
	}
	else if (const UMythFireSubsystem* Fire = UMythFireSubsystem::Get(World))
	{
		Weather.Wind = Fire->GetWind();
		Weather.Storm = 0.f;
	}
	Weather.WindStrength = Weather.Wind.Size();

	// Rain lives in the world parameter collection (written by the weather system when present).
	float Rain = 0.f;
	if (UMaterialParameterCollection* Collection = MythLifeLightsLocal::WorldCollection())
	{
		if (UMaterialParameterCollectionInstance* Instance = World->GetParameterCollectionInstance(Collection))
		{
			static const FName RainNames[] = { FName(TEXT("Rain")), FName(TEXT("RainIntensity")), FName(TEXT("Wetness")) };
			static const float RainWeights[] = { 1.f, 1.f, 0.5f };
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(RainNames); ++Index)
			{
				if (Collection->GetScalarParameterByName(RainNames[Index]))
				{
					float Value = 0.f;
					if (Instance->GetScalarParameterValue(RainNames[Index], Value))
					{
						Rain = FMath::Max(Rain, Value * RainWeights[Index]);
					}
				}
			}
		}
	}
	Weather.Rain = FMath::Clamp(Rain, 0.f, 1.f);
}

void UMythLifeLightManager::UpdateBudget()
{
	struct FEntry
	{
		float DistSq;
		UMythFlickerLightComponent* Light;
	};
	TArray<FEntry, TInlineAllocator<64>> Entries;
	for (int32 Index = Lights.Num() - 1; Index >= 0; --Index)
	{
		UMythFlickerLightComponent* Light = Lights[Index].Get();
		if (!Light)
		{
			Lights.RemoveAtSwap(Index);
			continue;
		}
		const float DistSq = bHasView ? FVector::DistSquared(ViewLocation, Light->GetComponentLocation()) : 0.f;
		Entries.Add({ DistSq, Light });
	}
	Entries.Sort([](const FEntry& A, const FEntry& B) { return A.DistSq < B.DistSq; });

	int32 ShadowCount = 0;
	for (const FEntry& Entry : Entries)
	{
		const float Distance = FMath::Sqrt(Entry.DistSq);
		const bool bVisible = !bHasView || Distance < HideDistance;
		const bool bShadows = bVisible && bHasView && Distance < ShadowDistance && ShadowCount < MaxShadowLights && Entry.Light->bAllowBudgetShadows;
		if (bShadows)
		{
			++ShadowCount;
		}
		Entry.Light->ApplyBudget(bVisible, bShadows, bHasView ? Distance : 1.0e7f);
	}
}

void UMythLifeLightManager::BindPlayerFeedback()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AMythCharacter* Hero = PC ? Cast<AMythCharacter>(PC->GetPawn()) : nullptr;
	UMythCombatFeedbackComponent* Feedback = Hero ? Hero->GetCombatFeedback() : nullptr;
	if (Feedback == BoundFeedback.Get() && (Feedback == nullptr || FeedbackHandle.IsValid()))
	{
		return;
	}
	UnbindPlayerFeedback();
	if (Feedback)
	{
		FeedbackHandle = Feedback->OnCombatEvent.AddUObject(this, &UMythLifeLightManager::HandleCombatEvent);
		BoundFeedback = Feedback;
	}
}

void UMythLifeLightManager::UnbindPlayerFeedback()
{
	if (UMythCombatFeedbackComponent* Feedback = BoundFeedback.Get())
	{
		Feedback->OnCombatEvent.Remove(FeedbackHandle);
	}
	FeedbackHandle.Reset();
	BoundFeedback.Reset();
}

void UMythLifeLightManager::HandleCombatEvent(EMythCombatEvent Event, const FVector& Location, float Magnitude)
{
	switch (Event)
	{
	case EMythCombatEvent::WeaponFired:
		ReportNoise(Location, 3000.f);
		break;
	case EMythCombatEvent::Hit:
	case EMythCombatEvent::WeakPointHit:
	case EMythCombatEvent::Headshot:
	case EMythCombatEvent::Kill:
	case EMythCombatEvent::Finisher:
	case EMythCombatEvent::PoiseBreak:
		ReportNoise(Location, 1500.f);
		break;
	case EMythCombatEvent::MeleeHit:
	case EMythCombatEvent::PlayerHurt:
		ReportNoise(Location, 1000.f);
		break;
	case EMythCombatEvent::HeavyLanding:
		ReportNoise(Location, 700.f);
		break;
	default:
		break;
	}
}

// ---------------------------------------------------------------------------
// Flickering light
// ---------------------------------------------------------------------------

UMythFlickerLightComponent::UMythFlickerLightComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	Mobility = EComponentMobility::Movable;
	IntensityUnits = ELightUnits::Unitless;
	Intensity = BaseIntensity;
	AttenuationRadius = 900.f;
	SourceRadius = 3.f;
	CastShadows = false;
	bUseTemperature = true;
	Temperature = BaseTemperature;
	LightColor = FColor(255, 222, 186);
	MaxDrawDistance = 6500.f;
	MaxDistanceFadeRange = 900.f;
	VolumetricScatteringIntensity = 0.6f;
}

void UMythFlickerLightComponent::BeginPlay()
{
	Super::BeginPlay();
	Seed = FMath::FRandRange(0.f, 100.f);
	SputterTimer = FMath::FRandRange(0.5f, 2.f);
	CaptureBaseLocation();
	if (UMythLifeLightManager* LifeManager = UMythLifeLightManager::Get(this))
	{
		Manager = LifeManager;
		LifeManager->RegisterLight(this);
	}
}

void UMythFlickerLightComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UMythLifeLightManager* LifeManager = Manager.Get())
	{
		LifeManager->UnregisterLight(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UMythFlickerLightComponent::ApplyBudget(bool bInVisible, bool bShadows, float Distance)
{
	ViewDistance = Distance;
	if (bInVisible != bBudgetVisible)
	{
		bBudgetVisible = bInVisible;
		SetVisibility(bInVisible);
		SetComponentTickEnabled(bInVisible);
	}
	if (bShadows != bBudgetShadows)
	{
		bBudgetShadows = bShadows;
		SetCastShadows(bShadows);
		if (!bShadows && bJittered)
		{
			SetRelativeLocation(BaseLocation);
			bJittered = false;
		}
	}
	// Full rate close by, slower further away (the eye cannot tell at that distance).
	const float Interval = Distance < 2000.f ? 0.f : (Distance < 4000.f ? 0.033f : 0.1f);
	if (Interval != AppliedTickInterval)
	{
		AppliedTickInterval = Interval;
		SetComponentTickInterval(Interval);
	}
}

void UMythFlickerLightComponent::Disturb(float Amount)
{
	Sputter = FMath::Max(Sputter, FMath::Clamp(Amount, 0.f, 0.9f));
}

void UMythFlickerLightComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bBudgetVisible)
	{
		return;
	}

	FMythLifeWeather Weather;
	if (const UMythLifeLightManager* LifeManager = Manager.Get())
	{
		Weather = LifeManager->GetWeather();
	}
	const float WindK = FMath::Clamp((Weather.WindStrength - 0.25f) * 1.6f, 0.f, 1.f) * Exposure;
	const float Rain = FMath::Clamp(Weather.Rain, 0.f, 1.f) * Exposure;
	const float Storm = FMath::Clamp(Weather.Storm, 0.f, 1.f) * Exposure;

	Time += DeltaTime * (1.f + WindK * 0.8f);
	// Three octaves: slow breathing, licking tongues, fast crackle.
	const float Noise = 0.55f * FMath::PerlinNoise1D(Time * 2.1f + Seed)
		+ 0.3f * FMath::PerlinNoise1D(Time * 6.3f + Seed * 1.7f)
		+ 0.15f * FMath::PerlinNoise1D(Time * 14.f + Seed * 3.1f);

	// Gutters now and then; much more often in rain and wind.
	SputterTimer -= DeltaTime;
	if (SputterTimer <= 0.f)
	{
		SputterTimer = FMath::FRandRange(0.5f, 2.5f);
		const float Chance = 0.06f + 0.5f * Rain + 0.35f * WindK;
		if (FMath::FRand() < Chance)
		{
			Sputter = FMath::Max(Sputter, FMath::FRandRange(0.2f, 0.5f));
		}
	}
	Sputter = FMath::FInterpTo(Sputter, 0.f, DeltaTime, 5.f);

	const float TargetLevel = FMath::Clamp(1.f - 0.45f * Rain - 0.12f * Storm, 0.35f, 1.f);
	FireLevel = FMath::FInterpTo(FireLevel, TargetLevel, DeltaTime, 0.6f);

	const float Flicker = FMath::Max(0.2f, 1.f + Noise * 1.6f * FlickerAmount * (1.f + WindK));
	SetIntensity(BaseIntensity * FireLevel * Flicker * (1.f - Sputter));
	SetTemperature(BaseTemperature + Noise * 180.f - Sputter * 300.f);

	// Moving the light only matters for its shadows: skip the transform update otherwise.
	if (bBudgetShadows && JitterRadius > 0.f)
	{
		const FVector Wobble(
			FMath::PerlinNoise1D(Time * 3.3f + Seed + 11.f),
			FMath::PerlinNoise1D(Time * 3.1f + Seed + 23.f),
			0.6f * FMath::PerlinNoise1D(Time * 2.7f + Seed + 37.f));
		FVector Lean = FVector(Weather.Wind.X, Weather.Wind.Y, 0.f) * (WindK * JitterRadius * 2.f);
		if (const USceneComponent* Parent = GetAttachParent())
		{
			Lean = Parent->GetComponentTransform().InverseTransformVectorNoScale(Lean);
		}
		SetRelativeLocation(BaseLocation + Wobble * (2.f * JitterRadius * (1.f + WindK)) + Lean);
		bJittered = true;
	}
}

// ---------------------------------------------------------------------------
// Wall torch
// ---------------------------------------------------------------------------

namespace MythTorchShape
{
	// The torch leans 25 degrees away from the wall.
	const float Tilt = 25.f;
	const FVector StickBase(14.f, 0.f, -18.f);
	const float StickLength = 56.f;

	FVector Axis()
	{
		const float Rad = FMath::DegreesToRadians(Tilt);
		return FVector(FMath::Sin(Rad), 0.f, FMath::Cos(Rad));
	}

	FVector AlongStick(float Distance)
	{
		return StickBase + Axis() * Distance;
	}
}

AMythWallTorch::AMythWallTorch()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	FlameRoot = CreateDefaultSubobject<USceneComponent>(TEXT("FlameRoot"));
	FlameRoot->SetupAttachment(Root);
	FlameRoot->SetRelativeLocation(MythTorchShape::AlongStick(MythTorchShape::StickLength) + FVector(0.f, 0.f, 1.f));

	Light = CreateDefaultSubobject<UMythFlickerLightComponent>(TEXT("Light"));
	Light->SetupAttachment(FlameRoot);
	// A little in front of the flame so the bracket does not shadow the whole wall.
	Light->SetRelativeLocation(FVector(4.f, 0.f, 16.f));
	Light->BaseIntensity = 3400.f;
	Light->AttenuationRadius = 950.f;
	Light->JitterRadius = 2.5f;

	HitSphere = CreateDefaultSubobject<USphereComponent>(TEXT("HitSphere"));
	HitSphere->SetupAttachment(FlameRoot);
	HitSphere->InitSphereRadius(14.f);
	HitSphere->SetRelativeLocation(FVector(0.f, 0.f, 4.f));
	MythLifeLightsLocal::SetupHitVolume(HitSphere, false);
}

void AMythWallTorch::BeginPlay()
{
	Super::BeginPlay();
	Seed = FMath::FRandRange(0.f, 100.f);
	using namespace MythTorchShape;
	const FRotator Lean(-Tilt, 0.f, 0.f);
	const FLinearColor Iron = MythLifeLightsLocal::Iron;

	// Bracket: wall plate, arm and a ring holding the torch.
	MythLifeUtil::AddPart(this, Root, MythVisuals::Cube(), FVector(2.f, 0.f, -12.f), FVector(4.f, 12.f, 32.f), FRotator::ZeroRotator, EMythSurface::Bronze, Iron);
	MythLifeUtil::AddPart(this, Root, MythVisuals::Cube(), FVector(8.f, 0.f, -20.f), FVector(14.f, 3.f, 3.f), FRotator::ZeroRotator, EMythSurface::Bronze, Iron);
	MythLifeUtil::AddPart(this, Root, MythVisuals::Cylinder(), AlongStick(10.f), FVector(10.f, 10.f, 4.f), Lean, EMythSurface::Bronze, Iron);
	// Wooden handle and the pitch-soaked head.
	MythLifeUtil::AddPart(this, Root, MythVisuals::Cylinder(), AlongStick(StickLength * 0.5f), FVector(5.f, 5.f, StickLength), Lean, EMythSurface::Wood, MythPalette::Wood);
	MythLifeUtil::AddPart(this, Root, MythVisuals::Cylinder(), AlongStick(StickLength - 5.f), FVector(8.5f, 8.5f, 12.f), Lean, EMythSurface::Plain, MythPalette::Soot, false);
	MythLifeUtil::AddPart(this, FlameRoot, MythVisuals::Sphere(), FVector(0.f, 0.f, -1.f), FVector(8.f, 8.f, 4.f), FRotator::ZeroRotator, EMythSurface::Glow, MythPalette::Ember * 4.f, false);

	UMaterialInterface* FireMaterial = MythLifeUtil::MythMaterial(TEXT("M_MythFire"));
	UMaterialInterface* SmokeMaterial = MythLifeUtil::MythMaterial(TEXT("M_MythSmoke"));
	bQuadFire = FireMaterial && MythVisuals::Plane();
	if (bQuadFire)
	{
		// Crossed vertical quads with the rising-noise flame material (same look as AMythFlame).
		for (int32 Index = 0; Index < 3; ++Index)
		{
			UStaticMeshComponent* Quad = MythLifeUtil::AddPart(this, FlameRoot, MythVisuals::Plane(), FVector::ZeroVector, FVector(100.f), FRotator(0.f, Index * 60.f, 90.f), EMythSurface::Plain, FLinearColor::White, false);
			if (!Quad)
			{
				continue;
			}
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(FireMaterial, this);
			Mid->SetScalarParameterValue(TEXT("Seed"), Seed + Index * 3.1f);
			Quad->SetMaterial(0, Mid);
			Quad->SetTranslucentSortPriority(1);
			FlameParts.Add(Quad);
		}
		if (SmokeMaterial)
		{
			SmokePart = MythLifeUtil::AddPart(this, FlameRoot, MythVisuals::Plane(), FVector::ZeroVector, FVector(100.f), FRotator(0.f, 45.f, 90.f), EMythSurface::Plain, FLinearColor::White, false);
			if (SmokePart)
			{
				UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(SmokeMaterial, this);
				Mid->SetScalarParameterValue(TEXT("Seed"), Seed + 7.f);
				Mid->SetScalarParameterValue(TEXT("Opacity"), 0.22f);
				SmokePart->SetMaterial(0, Mid);
			}
		}
	}
	else
	{
		const FLinearColor Colors[3] = { MythPalette::Ember * 6.f, FLinearColor(1.f, 0.6f, 0.15f) * 8.f, FLinearColor(1.f, 0.85f, 0.5f) * 10.f };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			if (UStaticMeshComponent* Cone = MythLifeUtil::AddPart(this, FlameRoot, MythVisuals::Cone(), FVector::ZeroVector, FVector(10.f), FRotator::ZeroRotator, EMythSurface::Glow, Colors[Index], false))
			{
				FlameParts.Add(Cone);
			}
		}
	}
	UpdateFlame(0.f);
}

void AMythWallTorch::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Sound)
	{
		Sound->Stop();
		Sound = nullptr;
		if (UMythAudioSubsystem* Audio = UMythAudioSubsystem::Get(this))
		{
			Audio->ReleaseFireLoop();
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AMythWallTorch::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	UpdateFlame(DeltaSeconds);
	UpdateSound();
}

void AMythWallTorch::UpdateFlame(float DeltaSeconds)
{
	const float Level = Light ? Light->GetFireLevel() : 1.f;
	const float Distance = Light ? Light->GetViewDistance() : 0.f;
	if (bQuadFire)
	{
		// The material animates the fire; only rain and gusts change its size.
		const float Scale = 0.55f + 0.45f * Level;
		if (FMath::Abs(Scale - AppliedScale) > 0.02f)
		{
			AppliedScale = Scale;
			const float Width = FlameSize * 2.2f * Scale;
			const float Height = FlameSize * 3.2f * Scale;
			for (UStaticMeshComponent* Quad : FlameParts)
			{
				Quad->SetRelativeScale3D(FVector(Width / 100.f, Height / 100.f, 1.f));
				Quad->SetRelativeLocation(FVector(0.f, 0.f, Height * 0.5f - FlameSize * 0.15f));
			}
			if (SmokePart)
			{
				const float SmokeHeight = FlameSize * 5.f;
				SmokePart->SetRelativeScale3D(FVector(FlameSize * 2.4f / 100.f, SmokeHeight / 100.f, 1.f));
				SmokePart->SetRelativeLocation(FVector(0.f, 0.f, Height * 0.8f + SmokeHeight * 0.5f));
			}
		}
		SetActorTickInterval(0.25f);
		return;
	}

	// Fallback cones: animated by hand, but only when someone is close enough to see it.
	const bool bNear = Distance < 2500.f;
	SetActorTickInterval(bNear ? 0.05f : 0.25f);
	if (!bNear && AppliedScale > 0.f)
	{
		return;
	}
	AppliedScale = 1.f;
	const float T = Age + Seed;
	for (int32 Index = 0; Index < FlameParts.Num(); ++Index)
	{
		const float Layer = 1.f - Index * 0.28f;
		const float Flicker = 0.75f + 0.25f * FMath::Sin(T * (11.f + Index * 3.7f)) * FMath::Sin(T * (5.3f + Index));
		const float Width = FlameSize * Layer * 0.012f * (0.6f + 0.4f * Level);
		const float Height = FlameSize * Layer * 0.03f * Flicker * (0.5f + 0.5f * Level);
		FlameParts[Index]->SetRelativeScale3D(FVector(Width, Width, FMath::Max(Height, 0.001f)));
		FlameParts[Index]->SetRelativeLocation(FVector(FMath::Sin(T * 7.f + Index) * FlameSize * 0.05f, FMath::Cos(T * 6.f + Index) * FlameSize * 0.05f, Height * 50.f));
	}
}

void AMythWallTorch::UpdateSound()
{
	const float Distance = Light ? Light->GetViewDistance() : 1.0e7f;
	if (!Sound && Distance < 700.f)
	{
		Sound = UMythAudioSubsystem::PlayAttached(this, TEXT("FireLoop"), FlameRoot, 0.35f, 0.8f);
	}
	else if (Sound && Distance > 1100.f)
	{
		Sound->FadeOut(0.6f, 0.f);
		Sound = nullptr;
		if (UMythAudioSubsystem* Audio = UMythAudioSubsystem::Get(this))
		{
			Audio->ReleaseFireLoop();
		}
	}
}

float AMythWallTorch::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (Light)
	{
		Light->Disturb(DamageEvent.IsOfType(FRadialDamageEvent::ClassID) ? 0.85f : 0.55f);
	}
	// A shower of sparks from the struck head.
	if (UWorld* World = GetWorld())
	{
		AMythBurst::Spawn(World, FlameRoot->GetComponentLocation(), MythPalette::Ember, 14.f, 0.18f, 2500.f);
	}
	return Applied;
}

// ---------------------------------------------------------------------------
// Hanging lantern
// ---------------------------------------------------------------------------

AMythHangingLantern::AMythHangingLantern()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Pivot = CreateDefaultSubobject<USceneComponent>(TEXT("Pivot"));
	Pivot->SetupAttachment(Root);

	Light = CreateDefaultSubobject<UMythFlickerLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Pivot);
	Light->BaseIntensity = 2300.f;
	Light->AttenuationRadius = 800.f;
	Light->FlickerAmount = 0.15f;
	Light->JitterRadius = 0.8f;
	Light->Exposure = 0.3f; // behind glass

	HitSphere = CreateDefaultSubobject<USphereComponent>(TEXT("HitSphere"));
	HitSphere->SetupAttachment(Pivot);
	HitSphere->InitSphereRadius(22.f);
	MythLifeLightsLocal::SetupHitVolume(HitSphere, true);
}

void AMythHangingLantern::BeginPlay()
{
	// Place the light before the components' BeginPlay so the flicker captures the right rest position.
	const float ChainLength = FMath::Max(ChainLinks, 1) * LinkLength;
	const FVector LanternCenter(0.f, 0.f, -ChainLength - 25.f);
	Light->SetRelativeLocation(LanternCenter);
	HitSphere->SetRelativeLocation(LanternCenter);
	PendulumLength = ChainLength + 25.f;

	Super::BeginPlay();

	Light->CaptureBaseLocation();
	Seed = FMath::FRandRange(0.f, 100.f);
	// Start with a small random swing so a row of lanterns never moves in unison.
	Angle = FVector2D(FMath::FRandRange(-0.05f, 0.05f), FMath::FRandRange(-0.05f, 0.05f));
	BuildLantern();
}

void AMythHangingLantern::BuildLantern()
{
	const FLinearColor Iron = MythLifeLightsLocal::Iron;
	const float ChainLength = FMath::Max(ChainLinks, 1) * LinkLength;

	if (ArmLength > 0.f)
	{
		// Wall arm (fixed to the wall, does not swing): bar, diagonal brace and a plate.
		const float A = ArmLength;
		MythLifeUtil::AddPart(this, Root, MythVisuals::Cube(), FVector(-A * 0.5f, 0.f, 2.f), FVector(A, 3.f, 3.f), FRotator::ZeroRotator, EMythSurface::Bronze, Iron);
		const FVector BraceFrom(-A, 0.f, -A * 0.6f), BraceTo(-A * 0.35f, 0.f, 1.f);
		const FVector Brace = BraceTo - BraceFrom;
		MythLifeUtil::AddPart(this, Root, MythVisuals::Cube(), (BraceFrom + BraceTo) * 0.5f, FVector(Brace.Size(), 2.f, 2.f), Brace.Rotation(), EMythSurface::Bronze, Iron);
		MythLifeUtil::AddPart(this, Root, MythVisuals::Cube(), FVector(-A + 1.5f, 0.f, -A * 0.25f), FVector(3.f, 10.f, A * 0.8f + 10.f), FRotator::ZeroRotator, EMythSurface::Bronze, Iron);
		// Scroll at the tip.
		MythLifeUtil::AddPart(this, Root, MythVisuals::Sphere(), FVector(3.f, 0.f, 2.f), FVector(5.f), FRotator::ZeroRotator, EMythSurface::Bronze, Iron);
	}
	else
	{
		// Ceiling rose and hook.
		MythLifeUtil::AddPart(this, Root, MythVisuals::Cylinder(), FVector(0.f, 0.f, -1.f), FVector(12.f, 12.f, 3.f), FRotator::ZeroRotator, EMythSurface::Bronze, Iron);
	}
	MythLifeUtil::AddPart(this, Pivot, MythVisuals::Sphere(), FVector(0.f, 0.f, -2.f), FVector(4.f), FRotator::ZeroRotator, EMythSurface::Bronze, Iron, false);

	// Chain: flat links turned 90 degrees to each other.
	for (int32 Link = 0; Link < FMath::Max(ChainLinks, 1); ++Link)
	{
		const FVector At(0.f, 0.f, -(Link + 0.5f) * LinkLength);
		MythLifeUtil::AddPart(this, Pivot, MythVisuals::Cube(), At, FVector(1.6f, LinkLength * 0.5f, LinkLength * 1.12f), FRotator(0.f, (Link % 2) * 90.f, 0.f), EMythSurface::Bronze, Iron, false);
	}

	const FVector Top(0.f, 0.f, -ChainLength);
	const FVector Center(0.f, 0.f, -ChainLength - 25.f);
	static const TCHAR* const PropIds[] = { TEXT("Lantern_01"), TEXT("wooden_lantern_01"), TEXT("vintage_oil_lamp") };
	UStaticMesh* PropMesh = nullptr;
	for (const TCHAR* Id : PropIds)
	{
		PropMesh = MythLifeUtil::PropMesh(Id);
		if (PropMesh)
		{
			break;
		}
	}
	if (PropMesh && MythLifeUtil::AddHangingProp(this, Pivot, PropMesh, Top, 48.f))
	{
		// A hot core so the lantern reads as lit even if the prop's glass is opaque.
		MythLifeUtil::AddPart(this, Pivot, MythVisuals::Sphere(), Center, FVector(5.f, 5.f, 8.f), FRotator::ZeroRotator, EMythSurface::Glow, FLinearColor(1.f, 0.6f, 0.22f) * 6.f, false);
		return;
	}

	// Primitive lantern: ring, conical cap, glowing glass between four posts, base and finial.
	const FLinearColor Bronze = MythPalette::Bronze * 0.7f;
	MythLifeUtil::AddPart(this, Pivot, MythVisuals::Sphere(), Top + FVector(0.f, 0.f, -2.f), FVector(5.f), FRotator::ZeroRotator, EMythSurface::Bronze, Bronze, false);
	MythLifeUtil::AddPart(this, Pivot, MythVisuals::Cone(), Top + FVector(0.f, 0.f, -9.f), FVector(22.f, 22.f, 12.f), FRotator::ZeroRotator, EMythSurface::Bronze, Bronze, false);
	MythLifeUtil::AddPart(this, Pivot, MythVisuals::Cylinder(), Top + FVector(0.f, 0.f, -15.f), FVector(24.f, 24.f, 2.f), FRotator::ZeroRotator, EMythSurface::Bronze, Bronze, false);
	MythLifeUtil::AddPart(this, Pivot, MythVisuals::Cylinder(), Center + FVector(0.f, 0.f, -2.f), FVector(17.f, 17.f, 22.f), FRotator::ZeroRotator, EMythSurface::Glow, FLinearColor(1.f, 0.62f, 0.28f) * 1.6f, false);
	MythLifeUtil::AddPart(this, Pivot, MythVisuals::Cone(), Center + FVector(0.f, 0.f, -6.f), FVector(5.f, 5.f, 9.f), FRotator::ZeroRotator, EMythSurface::Glow, FLinearColor(1.f, 0.75f, 0.35f) * 8.f, false);
	for (int32 Post = 0; Post < 4; ++Post)
	{
		const FRotator Yaw(0.f, 45.f + Post * 90.f, 0.f);
		MythLifeUtil::AddPart(this, Pivot, MythVisuals::Cube(), Center + FVector(0.f, 0.f, -2.f) + Yaw.RotateVector(FVector(11.f, 0.f, 0.f)), FVector(2.f, 2.f, 24.f), Yaw, EMythSurface::Bronze, Bronze, false);
	}
	MythLifeUtil::AddPart(this, Pivot, MythVisuals::Cylinder(), Center + FVector(0.f, 0.f, -14.f), FVector(24.f, 24.f, 3.f), FRotator::ZeroRotator, EMythSurface::Bronze, Bronze, false);
	MythLifeUtil::AddPart(this, Pivot, MythVisuals::Sphere(), Center + FVector(0.f, 0.f, -18.f), FVector(6.f), FRotator::ZeroRotator, EMythSurface::Bronze, Bronze, false);
}

void AMythHangingLantern::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Distance = Light ? Light->GetViewDistance() : 0.f;
	if (Distance > 4000.f)
	{
		// Too far to notice: freeze and check again twice a second.
		SetActorTickInterval(0.5f);
		return;
	}
	SetActorTickInterval(Distance < 2500.f ? 0.f : 1.f / 30.f);
	Simulate(DeltaSeconds);
}

void AMythHangingLantern::Simulate(float DeltaSeconds)
{
	const float Gravity = 980.f;
	const float Length = FMath::Max(PendulumLength, 10.f);
	FMythLifeWeather Weather;
	if (const UMythLifeLightManager* LifeManager = UMythLifeLightManager::Get(this))
	{
		Weather = LifeManager->GetWeather();
	}
	Time += DeltaSeconds;

	// Gusts: slow swell plus a quicker shiver, scaled by the wind (stronger in an ash storm).
	const float Gust = 0.55f + 0.45f * FMath::PerlinNoise1D(Time * 0.6f + Seed) + 0.25f * FMath::PerlinNoise1D(Time * 2.3f + Seed * 2.f);
	const FVector WindWorld = FVector(Weather.Wind.X, Weather.Wind.Y, 0.f) * (140.f * Gust * WindExposure);
	const FVector WindLocal = Root->GetComponentTransform().InverseTransformVectorNoScale(WindWorld);

	// Analytic damped oscillator per axis (small angles), with the wind held constant over the step:
	//   theta'' + c theta' + w^2 (theta - theta_eq) = 0,  theta_eq = wind acceleration / g.
	// Exact for any step length, so a lantern ticking at 2 Hz far away stays stable.
	const float Dt = FMath::Min(DeltaSeconds, 0.5f);
	const float Omega2 = Gravity / Length;
	const float Gamma = 0.5f * FMath::Max(Damping, 0.f);
	const float OmegaD2 = Omega2 - Gamma * Gamma;
	const FVector2D Equilibrium(FMath::Clamp(WindLocal.X / Gravity, -0.6f, 0.6f), FMath::Clamp(WindLocal.Y / Gravity, -0.6f, 0.6f));
	if (OmegaD2 > KINDA_SMALL_NUMBER)
	{
		const float OmegaD = FMath::Sqrt(OmegaD2);
		const float Decay = FMath::Exp(-Gamma * Dt);
		float Sin, Cos;
		FMath::SinCos(&Sin, &Cos, OmegaD * Dt);
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			const float Y0 = Angle[Axis] - Equilibrium[Axis];
			const float V0 = AngularVelocity[Axis];
			Angle[Axis] = Equilibrium[Axis] + Decay * (Y0 * Cos + (V0 + Gamma * Y0) / OmegaD * Sin);
			AngularVelocity[Axis] = Decay * (V0 * Cos - (Omega2 * Y0 + Gamma * V0) / OmegaD * Sin);
		}
	}
	else
	{
		// Over-damped setting: plain sub-stepped integration.
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt * 60.f), 1, 30);
		const float H = Dt / Steps;
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			const FVector2D Acceleration = (Equilibrium - Angle) * Omega2 - AngularVelocity * Damping;
			AngularVelocity += Acceleration * H;
			Angle += AngularVelocity * H;
		}
	}
	Angle.X = FMath::Clamp(Angle.X, -1.1f, 1.1f);
	Angle.Y = FMath::Clamp(Angle.Y, -1.1f, 1.1f);

	if (FMath::Abs(Angle.X - AppliedAngle.X) > 0.0015f || FMath::Abs(Angle.Y - AppliedAngle.Y) > 0.0015f)
	{
		AppliedAngle = Angle;
		const FQuat Swing = FQuat(FVector::YAxisVector, -Angle.X) * FQuat(FVector::XAxisVector, Angle.Y);
		Pivot->SetRelativeRotation(Swing);
	}
}

void AMythHangingLantern::AddSwingImpulse(const FVector& WorldVelocityChange)
{
	const float Length = FMath::Max(PendulumLength, 10.f);
	const FVector Local = Root->GetComponentTransform().InverseTransformVectorNoScale(WorldVelocityChange);
	AngularVelocity += FVector2D(Local.X, Local.Y) / Length;
	AngularVelocity.X = FMath::Clamp(AngularVelocity.X, -8.f, 8.f);
	AngularVelocity.Y = FMath::Clamp(AngularVelocity.Y, -8.f, 8.f);
}

float AMythHangingLantern::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	const FVector LanternLocation = HitSphere ? HitSphere->GetComponentLocation() : GetActorLocation();
	FVector Direction = FVector::ZeroVector;
	float Strength = 0.f;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		Direction = FVector(Point.ShotDirection);
		Strength = FMath::Clamp(150.f + DamageAmount * 6.f, 150.f, 450.f);
	}
	else if (DamageEvent.IsOfType(FRadialDamageEvent::ClassID))
	{
		const FRadialDamageEvent& Radial = static_cast<const FRadialDamageEvent&>(DamageEvent);
		Direction = (LanternLocation - Radial.Origin).GetSafeNormal();
		Strength = 520.f;
	}
	else if (DamageCauser)
	{
		Direction = (LanternLocation - DamageCauser->GetActorLocation()).GetSafeNormal();
		Strength = 250.f;
	}
	if (!Direction.IsNearlyZero())
	{
		AddSwingImpulse(Direction * Strength);
		// Wake up immediately even if the budget pass has not caught up yet.
		SetActorTickInterval(0.f);
	}
	if (Light)
	{
		Light->Disturb(0.5f);
	}
	return Applied;
}
