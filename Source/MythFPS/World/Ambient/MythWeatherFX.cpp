#include "World/Ambient/MythWeatherFX.h"
#include "World/Ambient/MythWeatherWorld.h"
#include "World/MythEnvironmentDirector.h"
#include "Core/MythVisuals.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "CollisionQueryParams.h"
#include "HAL/IConsoleManager.h"
#include "Math/RandomStream.h"

namespace MythWeatherFXLocal
{
	constexpr float ParamInterval = 0.1f;   // material parameters, levels, splash relocation
	constexpr float ShelterInterval = 0.25f;
	constexpr float CpuInterval = 0.05f;    // fallback layers only
	constexpr float ShelterRayLength = 4000.f;

	/** Rings of rain sheets: radius (cm) and minimum Effects quality. */
	struct FSheetRing { float Radius; int32 MinQuality; };
	constexpr FSheetRing SheetRings[] = { { 260.f, 0 }, { 600.f, 1 }, { 1100.f, 0 }, { 1800.f, 2 } };
	constexpr float SheetHeight = 2600.f;
	constexpr float SheetCenterZ = 350.f;
	constexpr int32 DistantCount = 10;
	constexpr float DistantRadius = 5200.f;

	/** Wraps every component of V into [-Period/2 * 16, +Period/2 * 16): keeps the drift small. */
	FVector WrapOffset(const FVector& V, const FVector& Period)
	{
		FVector Out = V;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const double Range = FMath::Max(Period[Axis] * 16.0, 1.0);
			Out[Axis] = FMath::Fmod(Out[Axis], Range);
		}
		return Out;
	}

	void ForceWeatherCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() == 0)
		{
			UE_LOG(LogTemp, Display, TEXT("MythWeather Clear|Overcast|Rain|Thunderstorm|AshStorm"));
			return;
		}
		struct FEntry { const TCHAR* Name; EMythWeather Weather; };
		static const FEntry Entries[] = {
			{ TEXT("Clear"), EMythWeather::Clear },
			{ TEXT("Overcast"), EMythWeather::Overcast },
			{ TEXT("Rain"), EMythWeather::Rain },
			{ TEXT("Thunderstorm"), EMythWeather::Thunderstorm },
			{ TEXT("AshStorm"), EMythWeather::AshStorm },
		};
		for (const FEntry& Entry : Entries)
		{
			if (Args[0].Equals(Entry.Name, ESearchCase::IgnoreCase))
			{
				for (TActorIterator<AMythEnvironmentDirector> It(World); It; ++It)
				{
					It->ForceWeather(Entry.Weather);
				}
				return;
			}
		}
		UE_LOG(LogTemp, Warning, TEXT("MythWeather: unknown weather '%s'"), *Args[0]);
	}

	static FAutoConsoleCommandWithWorldAndArgs GForceWeatherCommand(
		TEXT("MythWeather"),
		TEXT("Switches the weather now: MythWeather Clear|Overcast|Rain|Thunderstorm|AshStorm"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ForceWeatherCommand));
}

AMythWeatherFX::AMythWeatherFX()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the camera has moved this frame.
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	SetActorEnableCollision(false);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Root->SetMobility(EComponentMobility::Movable);

	// Sheets follow the camera with the root; everything else is placed in world space.
	RainSheets = MakeLayerMesh(TEXT("RainSheets"));
	DistantSheets = MakeLayerMesh(TEXT("DistantSheets"));
	Splashes = MakeLayerMesh(TEXT("Splashes"));
	RainDrops = MakeLayerMesh(TEXT("RainDrops"));
	AshFlakes = MakeLayerMesh(TEXT("AshFlakes"));
	Motes = MakeLayerMesh(TEXT("Motes"));
	Fireflies = MakeLayerMesh(TEXT("Fireflies"));
	for (UInstancedStaticMeshComponent* Mesh : { Splashes.Get(), RainDrops.Get(), AshFlakes.Get(), Motes.Get(), Fireflies.Get() })
	{
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteRotation(true);
		Mesh->SetUsingAbsoluteScale(true);
	}
}

UInstancedStaticMeshComponent* AMythWeatherFX::MakeLayerMesh(const TCHAR* Name)
{
	UInstancedStaticMeshComponent* Mesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
	Mesh->SetupAttachment(Root);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->SetVisibility(false);
	return Mesh;
}

int32 AMythWeatherFX::ReadEffectsQuality()
{
	// The settings menu (UMythSettingsSubsystem) writes the engine scalability groups.
	if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.EffectsQuality")))
	{
		return FMath::Clamp(Var->GetInt(), 0, 4);
	}
	return 3;
}

float AMythWeatherFX::DensityScale() const
{
	switch (EffectsQuality)
	{
	case 0: return 0.3f;
	case 1: return 0.5f;
	case 2: return 0.75f;
	case 3: return 1.f;
	default: return 1.25f;
	}
}

void AMythWeatherFX::BeginPlay()
{
	Super::BeginPlay();

	Director = Cast<AMythEnvironmentDirector>(GetOwner());
	if (!Director.IsValid())
	{
		for (TActorIterator<AMythEnvironmentDirector> It(GetWorld()); It; ++It)
		{
			Director = *It;
			break;
		}
	}

	// Layer looks. Box half sizes are the wrap volume around the camera (cm).
	DropLayer.Mesh = RainDrops;
	DropLayer.BoxHalf = FVector(900.f, 900.f, 700.f);
	DropLayer.InstanceScale = FVector(0.0035f, 0.0035f, 0.38f);
	DropLayer.FallbackColor = FLinearColor(0.55f, 0.6f, 0.66f);
	DropLayer.BaseCount = 1400;
	DropLayer.Opacity = 0.28f;
	DropLayer.Emissive = 0.9f;
	DropLayer.Seed = 11;

	AshLayer.Mesh = AshFlakes;
	AshLayer.BoxHalf = FVector(1200.f, 1200.f, 800.f);
	AshLayer.InstanceScale = FVector(0.03f, 0.022f, 0.003f);
	AshLayer.FallbackColor = FLinearColor(0.16f, 0.15f, 0.14f);
	AshLayer.BaseCount = 700;
	AshLayer.bRandomRotation = true;
	AshLayer.Opacity = 0.85f;
	AshLayer.Emissive = 0.25f;
	AshLayer.Sway = 45.f;
	AshLayer.Seed = 23;

	MoteLayer.Mesh = Motes;
	MoteLayer.BoxHalf = FVector(700.f, 700.f, 400.f);
	MoteLayer.InstanceScale = FVector(0.007f);
	MoteLayer.FallbackColor = FLinearColor(0.9f, 0.85f, 0.7f);
	MoteLayer.BaseCount = 260;
	MoteLayer.bRandomRotation = true;
	MoteLayer.Opacity = 0.35f;
	MoteLayer.Emissive = 0.8f;
	MoteLayer.Sway = 25.f;
	MoteLayer.Seed = 37;

	FireflyLayer.Mesh = Fireflies;
	FireflyLayer.BoxHalf = FVector(1600.f, 1600.f, 280.f);
	FireflyLayer.InstanceScale = FVector(0.012f);
	FireflyLayer.FallbackColor = FLinearColor(0.8f, 1.f, 0.3f);
	FireflyLayer.BaseCount = 170;
	FireflyLayer.Opacity = 1.f;
	FireflyLayer.Emissive = 9.f;
	FireflyLayer.Sway = 80.f;
	FireflyLayer.Glow = 1.f;
	FireflyLayer.Seed = 53;

	EffectsQuality = ReadEffectsQuality();
	BuildAll();
}

void AMythWeatherFX::BuildAll()
{
	UMaterialInterface* MoteMaterial = MythWeatherWorld::FxMaterial(TEXT("M_MythAmbientMote"));
	UMaterialInterface* RainMaterial = MythWeatherWorld::FxMaterial(TEXT("M_MythRain"));
	UMaterialInterface* SplashMaterial = MythWeatherWorld::FxMaterial(TEXT("M_MythSplash"));
	bMoteMaterial = MoteMaterial != nullptr;
	bSheetMaterial = RainMaterial != nullptr;
	bSplashMaterial = SplashMaterial != nullptr;

	for (FMoteLayer* Layer : { &DropLayer, &AshLayer, &MoteLayer, &FireflyLayer })
	{
		if (!Layer->MID && Layer->Mesh)
		{
			Layer->MID = bMoteMaterial ? UMaterialInstanceDynamic::Create(MoteMaterial, this) : MythVisuals::MakeTint(this, Layer->FallbackColor);
			if (Layer->MID)
			{
				Materials.Add(Layer->MID);
			}
		}
	}
	if (!SheetMID && bSheetMaterial)
	{
		SheetMID = UMaterialInstanceDynamic::Create(RainMaterial, this);
		DistantMID = UMaterialInstanceDynamic::Create(RainMaterial, this);
	}
	if (!SplashMID && bSplashMaterial)
	{
		SplashMID = UMaterialInstanceDynamic::Create(SplashMaterial, this);
	}

	BuildSheets();
	BuildSplashes();
	BuildLayer(DropLayer);
	BuildLayer(AshLayer);
	if (bMoteMaterial)
	{
		BuildLayer(MoteLayer); // sunlit dust needs the translucent material; no fallback
	}
	BuildLayer(FireflyLayer);
	ParamTimer = 0.f;
}

void AMythWeatherFX::BuildSheets()
{
	using namespace MythWeatherFXLocal;
	RainSheets->ClearInstances();
	DistantSheets->ClearInstances();
	if (!bSheetMaterial || !SheetMID || !DistantMID)
	{
		// An opaque fallback sheet would be a wall: the fallback drops carry the rain alone.
		RainSheets->SetVisibility(false);
		DistantSheets->SetVisibility(false);
		return;
	}
	UStaticMesh* PlaneMesh = MythVisuals::Plane();
	RainSheets->SetStaticMesh(PlaneMesh);
	DistantSheets->SetStaticMesh(PlaneMesh);
	RainSheets->SetMaterial(0, SheetMID);
	DistantSheets->SetMaterial(0, DistantMID);

	// The engine plane is 100 x 100 cm with normal +Z; pitch 90 stands it up (local X becomes
	// vertical) facing the ring centre, local Y runs along the ring.
	FRandomStream Random(71);
	TArray<FTransform> Transforms;
	for (const FSheetRing& Ring : SheetRings)
	{
		if (EffectsQuality < Ring.MinQuality)
		{
			continue;
		}
		const int32 Count = FMath::Max(6, FMath::CeilToInt(2.f * PI * Ring.Radius / 420.f));
		const float Width = 2.f * PI * Ring.Radius / Count * 1.08f;
		const float Phase = Random.FRandRange(0.f, 360.f);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const float Yaw = Phase + 360.f * Index / Count;
			const FVector Dir = FRotator(0.f, Yaw, 0.f).Vector();
			const float Radius = Ring.Radius * Random.FRandRange(0.92f, 1.08f);
			Transforms.Emplace(FRotator(90.f, Yaw, 0.f), Dir * Radius + FVector(0.f, 0.f, SheetCenterZ + Random.FRandRange(-80.f, 80.f)),
				FVector(SheetHeight / 100.f, Width / 100.f, 1.f));
		}
	}
	RainSheets->AddInstances(Transforms, false);

	Transforms.Reset();
	for (int32 Index = 0; Index < DistantCount; ++Index)
	{
		const float Yaw = 360.f * Index / DistantCount + Random.FRandRange(-8.f, 8.f);
		const FVector Dir = FRotator(0.f, Yaw, 0.f).Vector();
		const float Width = 2.f * PI * DistantRadius / DistantCount * 1.2f;
		Transforms.Emplace(FRotator(90.f, Yaw, 0.f), Dir * DistantRadius * Random.FRandRange(0.9f, 1.1f) + FVector(0.f, 0.f, 1800.f),
			FVector(7000.f / 100.f, Width / 100.f, 1.f));
	}
	DistantSheets->AddInstances(Transforms, false);
	// The sheets lean in the wind in the material: keep them from being culled at the edges.
	RainSheets->SetBoundsScale(1.5f);
	DistantSheets->SetBoundsScale(1.2f);
}

void AMythWeatherFX::BuildSplashes()
{
	Splashes->ClearInstances();
	NextSplash = 0;
	if (!bSplashMaterial || !SplashMID)
	{
		Splashes->SetVisibility(false);
		return;
	}
	Splashes->SetStaticMesh(MythVisuals::Plane());
	Splashes->SetMaterial(0, SplashMID);
	Splashes->SetWorldLocation(FVector::ZeroVector);
	const int32 Count = FMath::Clamp(FMath::RoundToInt(48.f * DensityScale()), 12, 64);
	TArray<FTransform> Transforms;
	Transforms.Init(FTransform(FQuat::Identity, FVector(0.f, 0.f, -1.0e6f), FVector(0.001f)), Count);
	Splashes->AddInstances(Transforms, false, true);
}

void AMythWeatherFX::BuildLayer(FMoteLayer& Layer)
{
	UInstancedStaticMeshComponent* Mesh = Layer.Mesh;
	if (!Mesh)
	{
		return;
	}
	Mesh->ClearInstances();
	Layer.CpuPositions.Reset();
	Layer.CpuSpeed.Reset();
	Layer.Cell = FIntVector(MAX_int32, MAX_int32, MAX_int32);
	Mesh->SetStaticMesh(MythVisuals::Cube());
	if (Layer.MID)
	{
		Mesh->SetMaterial(0, Layer.MID);
	}

	FRandomStream Random(Layer.Seed);
	TArray<FTransform> Transforms;
	if (bMoteMaterial)
	{
		// Instances stay put; the material wraps them around the camera.
		const int32 Count = FMath::Max(8, FMath::RoundToInt(Layer.BaseCount * DensityScale()));
		Transforms.Reserve(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector Location(Random.FRandRange(-Layer.BoxHalf.X, Layer.BoxHalf.X), Random.FRandRange(-Layer.BoxHalf.Y, Layer.BoxHalf.Y), Random.FRandRange(-Layer.BoxHalf.Z, Layer.BoxHalf.Z));
			const FRotator Rotation = Layer.bRandomRotation ? FRotator(Random.FRandRange(0.f, 360.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(0.f, 360.f)) : FRotator::ZeroRotator;
			Transforms.Emplace(Rotation, Location, Layer.InstanceScale * Random.FRandRange(0.7f, 1.3f));
		}
		Mesh->AddInstances(Transforms, false);
		Mesh->SetBoundsScale(2.5f);
		if (Layer.MID)
		{
			Layer.MID->SetVectorParameterValue(TEXT("BoxHalf"), FLinearColor(Layer.BoxHalf.X, Layer.BoxHalf.Y, Layer.BoxHalf.Z, 0.f));
			Layer.MID->SetScalarParameterValue(TEXT("Opacity"), Layer.Opacity);
			Layer.MID->SetScalarParameterValue(TEXT("Emissive"), Layer.Emissive);
			Layer.MID->SetScalarParameterValue(TEXT("Sway"), Layer.Sway);
			Layer.MID->SetScalarParameterValue(TEXT("Glow"), Layer.Glow);
			Layer.MID->SetVectorParameterValue(TEXT("Color"), Layer.FallbackColor);
			Layer.MID->SetScalarParameterValue(TEXT("Level"), 0.f);
		}
	}
	else
	{
		// Fallback: a few dozen tinted cubes moved on the CPU at 20 Hz, in world space.
		const int32 Count = FMath::Clamp(FMath::RoundToInt(Layer.BaseCount * DensityScale() / 12.f), 12, 120);
		const FVector Center = LastCamera;
		Transforms.Reserve(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector Location = Center + FVector(Random.FRandRange(-Layer.BoxHalf.X, Layer.BoxHalf.X), Random.FRandRange(-Layer.BoxHalf.Y, Layer.BoxHalf.Y), Random.FRandRange(-Layer.BoxHalf.Z, Layer.BoxHalf.Z)) * 0.6f;
			Layer.CpuPositions.Add(Location);
			Layer.CpuSpeed.Add(Random.FRandRange(0.8f, 1.2f));
			Transforms.Emplace(FQuat::Identity, Location, FVector(0.001f));
		}
		Mesh->SetWorldLocation(FVector::ZeroVector);
		Mesh->AddInstances(Transforms, false, true);
		Mesh->SetBoundsScale(1.f);
	}
	Mesh->SetVisibility(false);
	Layer.Level = 0.f;
}

void AMythWeatherFX::UpdateLayer(FMoteLayer& Layer, const FVector& Camera, float DeltaSeconds, bool bWriteParams)
{
	UInstancedStaticMeshComponent* Mesh = Layer.Mesh;
	if (!Mesh || Mesh->GetInstanceCount() == 0)
	{
		return;
	}
	// Fade in over ~2 s, out over ~3 s.
	Layer.Level = FMath::FInterpConstantTo(Layer.Level, Layer.Target, DeltaSeconds, Layer.Target > Layer.Level ? 0.5f : 0.35f);
	const bool bVisible = Layer.Level > 0.01f;
	if (Mesh->IsVisible() != bVisible)
	{
		Mesh->SetVisibility(bVisible);
	}
	if (!bVisible)
	{
		return;
	}
	if (!bMoteMaterial)
	{
		return; // UpdateCpuLayer moves the fallback
	}

	// The component only follows the camera in whole wrap periods (bounds and culling).
	const FVector Period = Layer.BoxHalf * 2.f;
	const FIntVector Cell(FMath::RoundToInt(Camera.X / Period.X), FMath::RoundToInt(Camera.Y / Period.Y), FMath::RoundToInt(Camera.Z / Period.Z));
	if (Cell != Layer.Cell)
	{
		Layer.Cell = Cell;
		Mesh->SetWorldLocation(FVector(Cell.X * Period.X, Cell.Y * Period.Y, Cell.Z * Period.Z));
	}

	if (bWriteParams && Layer.MID)
	{
		// Continuous drift: bank what the material extrapolated since the last write, then restart from now.
		const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
		Layer.Offset = MythWeatherFXLocal::WrapOffset(Layer.Offset + Layer.Velocity * (Now - Layer.Stamp), Period);
		Layer.Stamp = Now;
		Layer.MID->SetVectorParameterValue(TEXT("Offset"), FLinearColor(Layer.Offset.X, Layer.Offset.Y, Layer.Offset.Z, 0.f));
		Layer.MID->SetScalarParameterValue(TEXT("TimeStamp"), Now);
		Layer.MID->SetVectorParameterValue(TEXT("Velocity"), FLinearColor(Layer.Velocity.X, Layer.Velocity.Y, Layer.Velocity.Z, 0.f));
		Layer.MID->SetScalarParameterValue(TEXT("Level"), Layer.Level);
		Layer.MID->SetScalarParameterValue(TEXT("Brightness"), Brightness);
		// Streaks lean along their fall: the top of a drop trails behind it.
		const FVector2D Tilt = Layer.Velocity.Z < -1.f ? FVector2D(Layer.Velocity.X, Layer.Velocity.Y) / Layer.Velocity.Z : FVector2D::ZeroVector;
		Layer.MID->SetVectorParameterValue(TEXT("Tilt"), FLinearColor(Tilt.X, Tilt.Y, 0.f, 0.f));
	}
}

void AMythWeatherFX::UpdateCpuLayer(FMoteLayer& Layer, const FVector& Camera, float DeltaSeconds)
{
	UInstancedStaticMeshComponent* Mesh = Layer.Mesh;
	if (!Mesh || !Mesh->IsVisible() || Layer.CpuPositions.Num() == 0)
	{
		return;
	}
	const float Time = static_cast<float>(GetWorld()->GetTimeSeconds());
	const FVector Box = Layer.BoxHalf * 0.6f;
	TArray<FTransform> Transforms;
	Transforms.Reserve(Layer.CpuPositions.Num());
	for (int32 Index = 0; Index < Layer.CpuPositions.Num(); ++Index)
	{
		FVector& Position = Layer.CpuPositions[Index];
		Position += Layer.Velocity * (Layer.CpuSpeed[Index] * DeltaSeconds);
		// Wrap around the camera.
		FVector Rel = Position - Camera;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const double Span = FMath::Max(2.0 * Box[Axis], 1.0);
			Rel[Axis] -= Span * FMath::RoundToDouble(Rel[Axis] / Span);
		}
		Position = Camera + Rel;
		FVector Shown = Position;
		if (Layer.Sway > 0.f)
		{
			const float Phase = Index * 1.7f;
			Shown += FVector(FMath::Sin(Time * 0.7f + Phase), FMath::Cos(Time * 0.5f + Phase * 1.3f), 0.4f * FMath::Sin(Time * 0.9f + Phase)) * Layer.Sway;
		}
		// Opaque fallback: shrink instead of fading. Fireflies blink by scale.
		float Scale = Layer.Level;
		if (Layer.Glow > 0.f)
		{
			Scale *= FMath::Clamp(FMath::Sin(Time * 2.1f + Index * 2.39f) * 2.f - 0.4f, 0.f, 1.f);
		}
		Transforms.Emplace(FQuat::Identity, Shown, Layer.InstanceScale * FMath::Max(Scale, 0.001f));
	}
	Mesh->BatchUpdateInstancesTransforms(0, Transforms, true, true, true);
}

void AMythWeatherFX::UpdateShelter(const FVector& Camera)
{
	UWorld* World = GetWorld();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MythWeatherShelter), false, this);
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (APawn* Pawn = PC->GetPawn())
		{
			Params.AddIgnoredActor(Pawn);
		}
	}
	FHitResult Hit;
	const bool bRoof = World->LineTraceSingleByChannel(Hit, Camera, Camera + FVector(0.f, 0.f, MythWeatherFXLocal::ShelterRayLength), ECC_Visibility, Params);
	ShelterTarget = bRoof ? 1.f : 0.f;
}

void AMythWeatherFX::UpdateSplashes(const FVector& Camera)
{
	const int32 Count = Splashes->GetInstanceCount();
	if (Count == 0)
	{
		return;
	}
	UWorld* World = GetWorld();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MythWeatherSplash), false, this);
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (APawn* Pawn = PC->GetPawn())
		{
			Params.AddIgnoredActor(Pawn);
		}
	}
	// A few rings per update find new ground spots around the camera; the rest keep looping.
	const int32 PerUpdate = FMath::Clamp(Count / 8, 2, 6);
	for (int32 Step = 0; Step < PerUpdate; ++Step)
	{
		const int32 Index = NextSplash;
		NextSplash = (NextSplash + 1) % Count;
		const float Angle = FMath::FRandRange(0.f, 2.f * PI);
		const float Distance = FMath::Sqrt(FMath::FRand()) * 850.f + 60.f;
		const FVector Probe = Camera + FVector(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, 0.f);
		FHitResult Hit;
		FTransform Transform(FQuat::Identity, FVector(0.f, 0.f, -1.0e6f), FVector(0.001f));
		if (World->LineTraceSingleByChannel(Hit, Probe + FVector(0.f, 0.f, 120.f), Probe - FVector(0.f, 0.f, 1500.f), ECC_Visibility, Params)
			&& Hit.ImpactNormal.Z > 0.6f && Hit.ImpactPoint.Z < Camera.Z - 30.f)
		{
			const float Size = FMath::FRandRange(0.16f, 0.32f);
			Transform = FTransform(FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), Hit.ImpactPoint + Hit.ImpactNormal * 1.5f, FVector(Size, Size, 1.f));
		}
		Splashes->UpdateInstanceTransform(Index, Transform, true, false, true);
	}
	Splashes->MarkRenderStateDirty();
}

void AMythWeatherFX::UpdateMaterials()
{
	const float Lean = 0.12f;
	if (SheetMID)
	{
		SheetMID->SetScalarParameterValue(TEXT("Intensity"), SheetLevel * 0.55f);
		SheetMID->SetScalarParameterValue(TEXT("Brightness"), Brightness);
		SheetMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.62f, 0.66f, 0.72f));
		SheetMID->SetVectorParameterValue(TEXT("Tilt"), FLinearColor(-Wind.X * Lean, -Wind.Y * Lean, 0.f, 0.f));
	}
	if (DistantMID && Director.IsValid())
	{
		// Rain curtains, or brown ash walls in an ash storm.
		const float AshShare = Director->GetAshLevel() / FMath::Max(Director->GetAshLevel() + Director->GetRainIntensity(), 0.01f);
		DistantMID->SetScalarParameterValue(TEXT("Intensity"), DistantLevel * 0.45f);
		DistantMID->SetScalarParameterValue(TEXT("Brightness"), Brightness);
		DistantMID->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(FLinearColor(0.5f, 0.54f, 0.6f), FLinearColor(0.3f, 0.27f, 0.24f), AshShare));
		DistantMID->SetScalarParameterValue(TEXT("Speed"), FMath::Lerp(14.f, 2.f, AshShare));
		DistantMID->SetScalarParameterValue(TEXT("Columns"), 0.25f);
		DistantMID->SetScalarParameterValue(TEXT("Rows"), 0.02f);
		DistantMID->SetVectorParameterValue(TEXT("Tilt"), FLinearColor(-Wind.X * Lean, -Wind.Y * Lean, 0.f, 0.f));
	}
	if (SplashMID)
	{
		SplashMID->SetScalarParameterValue(TEXT("Loop"), 1.f);
		SplashMID->SetScalarParameterValue(TEXT("Spout"), 0.f);
		SplashMID->SetScalarParameterValue(TEXT("Intensity"), RainLevel);
		SplashMID->SetScalarParameterValue(TEXT("Brightness"), Brightness);
	}
}

void AMythWeatherFX::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager)
	{
		return;
	}
	const FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
	LastCamera = Camera;

	if (!Director.IsValid())
	{
		for (TActorIterator<AMythEnvironmentDirector> It(World); It; ++It)
		{
			Director = *It;
			break;
		}
	}

	// Graphics settings may change from the menu.
	QualityTimer -= DeltaSeconds;
	if (QualityTimer <= 0.f)
	{
		QualityTimer = 2.f;
		const int32 Quality = ReadEffectsQuality();
		if (Quality != EffectsQuality)
		{
			EffectsQuality = Quality;
			BuildAll();
		}
	}

	// Roofs: one upward ray four times a second, faded over half a second.
	ShelterTimer -= DeltaSeconds;
	if (ShelterTimer <= 0.f)
	{
		ShelterTimer = MythWeatherFXLocal::ShelterInterval;
		UpdateShelter(Camera);
	}
	Shelter = FMath::FInterpConstantTo(Shelter, ShelterTarget, DeltaSeconds, 2.f);

	// The near sheets ride on the root, which follows the camera every frame (one transform).
	if (RainSheets->IsVisible() || DistantSheets->IsVisible())
	{
		Root->SetWorldLocation(Camera);
	}

	ParamTimer -= DeltaSeconds;
	if (ParamTimer <= 0.f)
	{
		const float Step = MythWeatherFXLocal::ParamInterval - ParamTimer;
		ParamTimer = MythWeatherFXLocal::ParamInterval;

		AMythEnvironmentDirector* Env = Director.Get();
		const float Rain = Env ? Env->GetRainIntensity() : 0.f;
		const float Ash = Env ? Env->GetAshLevel() : 0.f;
		const float Overcast = Env ? Env->GetOvercast() : 0.f;
		const float Daylight = Env ? Env->GetDaylight() : 1.f;
		const float Flash = Env ? Env->GetLightningFlash() : 0.f;
		Wind = Env ? Env->GetWind() : FVector2D(0.3f, 0.1f);
		if (Env)
		{
			Env->SetCameraShelter(Shelter);
		}
		const float Open = 1.f - Shelter;
		Brightness = FMath::Lerp(0.1f, 1.f, Daylight) * FMath::Lerp(1.f, 0.6f, Overcast) + Flash * 0.8f;

		RainLevel = FMath::FInterpConstantTo(RainLevel, Rain * Open, Step, 0.6f);
		SheetLevel = RainLevel;
		DistantLevel = FMath::FInterpConstantTo(DistantLevel, FMath::Max(Rain, Ash * 0.8f) * (1.f - 0.6f * Shelter), Step, 0.4f);

		DropLayer.Target = Rain * Open;
		DropLayer.Velocity = FVector(Wind.X * 350.f, Wind.Y * 350.f, -1050.f);
		AshLayer.Target = Ash * (1.f - 0.7f * Shelter);
		AshLayer.Velocity = FVector(Wind.X * 260.f, Wind.Y * 260.f, -70.f);
		MoteLayer.Target = Daylight * (1.f - Rain) * (1.f - Ash) * (1.f - 0.6f * Overcast);
		MoteLayer.Velocity = FVector(Wind.X * 20.f, Wind.Y * 20.f, 3.f);
		FireflyLayer.Target = (1.f - Daylight) * (1.f - Rain) * (1.f - Ash);
		FireflyLayer.Velocity = FVector(Wind.X * 8.f, Wind.Y * 8.f, 0.f);

		for (FMoteLayer* Layer : { &DropLayer, &AshLayer, &MoteLayer, &FireflyLayer })
		{
			UpdateLayer(*Layer, Camera, Step, true);
		}

		const bool bSheets = bSheetMaterial && SheetLevel > 0.01f;
		if (RainSheets->IsVisible() != bSheets)
		{
			RainSheets->SetVisibility(bSheets);
			Root->SetWorldLocation(Camera);
		}
		const bool bDistant = bSheetMaterial && DistantLevel > 0.01f;
		if (DistantSheets->IsVisible() != bDistant)
		{
			DistantSheets->SetVisibility(bDistant);
			Root->SetWorldLocation(Camera);
		}
		const bool bSplashes = bSplashMaterial && RainLevel > 0.05f;
		if (Splashes->IsVisible() != bSplashes)
		{
			Splashes->SetVisibility(bSplashes);
		}
		if (bSplashes)
		{
			UpdateSplashes(Camera);
		}
		UpdateMaterials();
	}

	if (!bMoteMaterial)
	{
		CpuTimer -= DeltaSeconds;
		if (CpuTimer <= 0.f)
		{
			const float Step = MythWeatherFXLocal::CpuInterval - CpuTimer;
			CpuTimer = MythWeatherFXLocal::CpuInterval;
			UpdateCpuLayer(DropLayer, Camera, Step);
			UpdateCpuLayer(AshLayer, Camera, Step);
			UpdateCpuLayer(FireflyLayer, Camera, Step);
		}
	}
}
