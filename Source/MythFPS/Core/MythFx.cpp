#include "Core/MythFx.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Core/MythVisuals.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Core/MythAudio.h"
#include "Components/AudioComponent.h"

namespace MythFxPrivate
{
	// Effect meshes move and flicker every frame: keep them out of Lumen's surface cache and the
	// global distance field, or each burning tuft forces card re-captures (10+ ms on a grass fire).
	static void MakeFxOnly(UPrimitiveComponent* Component)
	{
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCastShadow(false);
		Component->SetGenerateOverlapEvents(false);
		Component->SetAffectDynamicIndirectLighting(false);
		Component->SetAffectDistanceFieldLighting(false);
		Component->bVisibleInRayTracing = false;
		Component->bVisibleInReflectionCaptures = false;
		Component->SetCanEverAffectNavigation(false);
	}
}

AMythTracer::AMythTracer()
{
	PrimaryActorTick.bCanEverTick = true;

	Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beam"));
	Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beam->SetCastShadow(false);
	MythFxPrivate::MakeFxOnly(Beam);
	Beam->SetGenerateOverlapEvents(false);
	RootComponent = Beam;
}

void AMythTracer::Spawn(UWorld* World, const FVector& Start, const FVector& End, const FLinearColor& Color, float Thickness, float InDuration)
{
	if (!World)
	{
		return;
	}
	const FVector Delta = End - Start;
	const float Length = Delta.Size();
	if (Length < 1.f)
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform Transform(Delta.Rotation(), Start + Delta * 0.5f);
	if (AMythTracer* Tracer = World->SpawnActor<AMythTracer>(AMythTracer::StaticClass(), Transform, Params))
	{
		Tracer->Beam->SetStaticMesh(MythVisuals::Cube());
		MythVisuals::Tint(Tracer->Beam, Color * 4.f);
		Tracer->BaseScale = FVector(Length / 100.f, Thickness / 100.f, Thickness / 100.f);
		Tracer->Beam->SetWorldScale3D(Tracer->BaseScale);
		Tracer->Duration = InDuration;
		Tracer->SetLifeSpan(InDuration + 0.05f);
	}
}

void AMythTracer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float Alpha = FMath::Clamp(1.f - Age / FMath::Max(Duration, KINDA_SMALL_NUMBER), 0.f, 1.f);
	Beam->SetWorldScale3D(FVector(BaseScale.X, BaseScale.Y * Alpha, BaseScale.Z * Alpha));
}

AMythBurst::AMythBurst()
{
	PrimaryActorTick.bCanEverTick = true;

	Ball = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ball"));
	Ball->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ball->SetCastShadow(false);
	MythFxPrivate::MakeFxOnly(Ball);
	Ball->SetGenerateOverlapEvents(false);
	RootComponent = Ball;

	Flash = CreateDefaultSubobject<UPointLightComponent>(TEXT("Flash"));
	Flash->SetupAttachment(Ball);
	Flash->SetCastShadows(false);
}

AMythBurst* AMythBurst::Spawn(UWorld* World, const FVector& Location, const FLinearColor& Color, float InRadius, float InDuration, float LightIntensity)
{
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMythBurst* Burst = World->SpawnActor<AMythBurst>(AMythBurst::StaticClass(), FTransform(Location), Params);
	if (Burst)
	{
		Burst->Radius = InRadius;
		Burst->Duration = InDuration;
		Burst->PeakIntensity = LightIntensity;
		Burst->Ball->SetStaticMesh(MythVisuals::Sphere());
		MythVisuals::Tint(Burst->Ball, Color * 3.f);
		Burst->Ball->SetWorldScale3D(FVector(0.01f));
		// Light budget: past it the burst still glows (bloom) but adds no dynamic light.
		if (LightIntensity > 0.f && ActiveLights < MaxLights)
		{
			++ActiveLights;
			Burst->bOwnsLight = true;
			Burst->Flash->SetLightColor(Color);
			Burst->Flash->SetAttenuationRadius(InRadius * 4.f);
			Burst->Flash->SetIntensity(LightIntensity);
		}
		else
		{
			Burst->Flash->SetVisibility(false);
		}
		Burst->SetLifeSpan(InDuration + 0.05f);
	}
	return Burst;
}

int32 AMythBurst::ActiveLights = 0;

void AMythBurst::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bOwnsLight)
	{
		bOwnsLight = false;
		ActiveLights = FMath::Max(ActiveLights - 1, 0);
	}
	Super::EndPlay(EndPlayReason);
}

void AMythBurst::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float T = FMath::Clamp(Age / FMath::Max(Duration, KINDA_SMALL_NUMBER), 0.f, 1.f);
	// Grow fast, then collapse.
	const float Grow = FMath::Sin(T * PI);
	const float Diameter = FMath::Max(Radius * 2.f * Grow, 1.f);
	Ball->SetWorldScale3D(FVector(Diameter / 100.f));
	if (bOwnsLight)
	{
		Flash->SetIntensity(PeakIntensity * (1.f - T));
	}
}

AMythFlame::AMythFlame()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	for (int32 Index = 0; Index < 3; ++Index)
	{
		UStaticMeshComponent* Tongue = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Tongue%d"), Index));
		Tongue->SetupAttachment(Root);
		Tongue->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Tongue->SetCastShadow(false);
	MythFxPrivate::MakeFxOnly(Tongue);
		Tongue->SetGenerateOverlapEvents(false);
		Tongues.Add(Tongue);
	}

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetCastShadows(false);
	Light->SetLightColor(FLinearColor(1.f, 0.5f, 0.15f));
}

AMythFlame* AMythFlame::Spawn(UWorld* World, const FVector& Location, float InSize, bool bCastLight)
{
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMythFlame* Flame = World->SpawnActor<AMythFlame>(AMythFlame::StaticClass(), FTransform(Location), Params);
	if (Flame)
	{
		Flame->Size = InSize;
		Flame->Light->SetVisibility(bCastLight);
	}
	return Flame;
}

void AMythFlame::BeginPlay()
{
	Super::BeginPlay();
	Seed = FMath::FRandRange(0.f, 100.f);
	UMaterialInterface* FireMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Myth/Materials/M_MythFire.M_MythFire"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* SmokeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Myth/Materials/M_MythSmoke.M_MythSmoke"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	bQuadFire = FireMaterial != nullptr && MythVisuals::Plane() != nullptr;
	if (bQuadFire)
	{
		// Three crossed vertical quads with the rising-noise flame material read as a volume from any side.
		for (int32 Index = 0; Index < Tongues.Num(); ++Index)
		{
			Tongues[Index]->SetStaticMesh(MythVisuals::Plane());
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(FireMaterial, this);
			Mid->SetScalarParameterValue(TEXT("Seed"), Seed + Index * 3.1f);
			// Additive and many tufts overlap on a grass fire: the material default (12) blooms into a white wall.
			Mid->SetScalarParameterValue(TEXT("Intensity"), 3.f);
			Tongues[Index]->SetMaterial(0, Mid);
			Tongues[Index]->SetRelativeRotation(FRotator(0.f, Index * 60.f, 90.f));
			Tongues[Index]->SetTranslucentSortPriority(1);
		}
		if (SmokeMaterial)
		{
			for (int32 Index = 0; Index < 2; ++Index)
			{
				UStaticMeshComponent* Quad = NewObject<UStaticMeshComponent>(this);
				Quad->SetupAttachment(Root);
				Quad->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Quad->SetCastShadow(false);
	MythFxPrivate::MakeFxOnly(Quad);
				Quad->SetGenerateOverlapEvents(false);
				Quad->SetStaticMesh(MythVisuals::Plane());
				UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(SmokeMaterial, this);
				Mid->SetScalarParameterValue(TEXT("Seed"), Seed + 7.f + Index * 5.3f);
				Mid->SetScalarParameterValue(TEXT("Opacity"), 0.85f);
				Quad->SetMaterial(0, Mid);
				Quad->SetRelativeRotation(FRotator(0.f, 30.f + Index * 90.f, 90.f));
				Quad->RegisterComponent();
				SmokeQuads.Add(Quad);
			}
		}
	}
	else
	{
		const FLinearColor Colors[3] = { MythPalette::Ember * 6.f, FLinearColor(1.f, 0.6f, 0.15f) * 8.f, FLinearColor(1.f, 0.85f, 0.5f) * 10.f };
		for (int32 Index = 0; Index < Tongues.Num(); ++Index)
		{
			Tongues[Index]->SetStaticMesh(MythVisuals::Cone());
			MythVisuals::Paint(Tongues[Index], EMythSurface::Glow, Colors[Index]);
		}
	}
	Light->SetAttenuationRadius(Size * 8.f);
	Sound = UMythAudioSubsystem::PlayAttached(this, TEXT("FireLoop"), Root, FMath::Clamp(Size / 80.f, 0.5f, 1.3f), 0.6f);
}

void AMythFlame::EndPlay(const EEndPlayReason::Type EndPlayReason)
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

void AMythFlame::Extinguish(float FadeTime)
{
	if (FadeLeft < 0.f)
	{
		FadeTotal = FMath::Max(FadeTime, 0.05f);
		FadeLeft = FadeTotal;
		if (Sound)
		{
			Sound->FadeOut(FadeTotal, 0.f);
		}
	}
}

void AMythFlame::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;

	float Fade = FMath::Clamp(Age / 0.4f, 0.f, 1.f);
	if (FadeLeft >= 0.f)
	{
		FadeLeft -= DeltaSeconds;
		Fade *= FMath::Clamp(FadeLeft / FadeTotal, 0.f, 1.f);
		if (FadeLeft <= 0.f)
		{
			Destroy();
			return;
		}
	}

	const float T = Age + Seed;
	if (bQuadFire)
	{
		// The material animates the flame; here only its size breathes and fades in/out.
		for (int32 Index = 0; Index < Tongues.Num(); ++Index)
		{
			const float Breath = 0.9f + 0.1f * FMath::Sin(T * (4.f + Index * 1.3f));
			const float Width = Size * 1.6f * Fade;
			const float Height = Size * 2.6f * Breath * Fade;
			Tongues[Index]->SetRelativeScale3D(FVector(FMath::Max(Width, 0.1f) / 100.f, FMath::Max(Height, 0.1f) / 100.f, 1.f));
			Tongues[Index]->SetRelativeLocation(FVector(0.f, 0.f, Height * 0.5f - Size * 0.1f));
		}
		for (int32 Index = 0; Index < SmokeQuads.Num(); ++Index)
		{
			const float Width = Size * 3.5f * Fade;
			const float Height = Size * 6.f * Fade;
			SmokeQuads[Index]->SetRelativeScale3D(FVector(FMath::Max(Width, 0.1f) / 100.f, FMath::Max(Height, 0.1f) / 100.f, 1.f));
			SmokeQuads[Index]->SetRelativeLocation(FVector(0.f, 0.f, Size * 1.2f + Height * 0.5f));
		}
		const float QuadFlicker = 0.75f + 0.25f * FMath::Sin(T * 17.f) * FMath::Sin(T * 7.3f);
		Light->SetIntensity(Size * 160.f * QuadFlicker * Fade);
		Light->SetRelativeLocation(FVector(0.f, 0.f, Size * 0.8f));
		return;
	}
	for (int32 Index = 0; Index < Tongues.Num(); ++Index)
	{
		const float Layer = 1.f - Index * 0.28f;
		const float Flicker = 0.75f + 0.25f * FMath::Sin(T * (11.f + Index * 3.7f)) * FMath::Sin(T * (5.3f + Index));
		const float Width = Size * Layer * 0.012f * Fade;
		const float Height = Size * Layer * 0.02f * Flicker * Fade;
		Tongues[Index]->SetRelativeScale3D(FVector(Width, Width, FMath::Max(Height, 0.001f)));
		Tongues[Index]->SetRelativeLocation(FVector(FMath::Sin(T * 7.f + Index) * Size * 0.05f, FMath::Cos(T * 6.f + Index) * Size * 0.05f, Height * 50.f));
		Tongues[Index]->SetRelativeRotation(FRotator(FMath::Sin(T * 3.f + Index) * 6.f, T * 40.f * (Index + 1), 0.f));
	}
	const float LightFlicker = 0.7f + 0.3f * FMath::Sin(T * 17.f) * FMath::Sin(T * 7.3f);
	Light->SetIntensity(Size * 160.f * LightFlicker * Fade);
	Light->SetRelativeLocation(FVector(0.f, 0.f, Size * 0.8f));
}

// ---------------------------------------------------------------------------
// Steam (fire put out by rain)
// ---------------------------------------------------------------------------

int32 AMythSteamPuff::Active = 0;

AMythSteamPuff::AMythSteamPuff()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		UStaticMeshComponent* Quad = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Steam%d"), Index));
		Quad->SetupAttachment(Root);
		MythFxPrivate::MakeFxOnly(Quad);
		Quad->SetRelativeRotation(FRotator(0.f, 30.f + Index * 90.f, 90.f));
		Quad->SetRelativeScale3D(FVector(0.01f));
		Quads.Add(Quad);
	}
}

AMythSteamPuff* AMythSteamPuff::Spawn(UWorld* World, const FVector& Location, float InSize, float InDuration)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer || Active >= MaxActive)
	{
		return nullptr;
	}
	UMaterialInterface* SmokeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Myth/Materials/M_MythSmoke.M_MythSmoke"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!SmokeMaterial || !MythVisuals::Plane())
	{
		// No smoke material: a short pale puff instead (no light).
		AMythBurst::Spawn(World, Location + FVector(0.f, 0.f, InSize * 0.5f), FLinearColor(0.16f, 0.17f, 0.18f), InSize * 0.8f, 0.7f, 0.f);
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMythSteamPuff* Puff = World->SpawnActor<AMythSteamPuff>(AMythSteamPuff::StaticClass(), FTransform(Location), Params);
	if (!Puff)
	{
		return nullptr;
	}
	++Active;
	Puff->bCounted = true;
	Puff->Size = FMath::Max(InSize, 10.f);
	Puff->Duration = FMath::Max(InDuration, 0.3f);
	const float Seed = FMath::FRandRange(0.f, 100.f);
	for (int32 Index = 0; Index < Puff->Quads.Num(); ++Index)
	{
		UStaticMeshComponent* Quad = Puff->Quads[Index];
		Quad->SetStaticMesh(MythVisuals::Plane());
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(SmokeMaterial, Puff);
		Mid->SetScalarParameterValue(TEXT("Seed"), Seed + Index * 4.7f);
		Mid->SetScalarParameterValue(TEXT("RiseSpeed"), 120.f);
		Mid->SetScalarParameterValue(TEXT("Opacity"), 0.f);
		// Pale steam, not the dark soot of a fire.
		Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.42f, 0.44f, 0.46f));
		Quad->SetMaterial(0, Mid);
		Puff->Mids.Add(Mid);
	}
	Puff->SetLifeSpan(Puff->Duration + 0.1f);
	return Puff;
}

void AMythSteamPuff::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bCounted)
	{
		bCounted = false;
		Active = FMath::Max(Active - 1, 0);
	}
	Super::EndPlay(EndPlayReason);
}

void AMythSteamPuff::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float T = FMath::Clamp(Age / Duration, 0.f, 1.f);
	// Fast billow, slow fade while it swells and rises.
	const float Fade = FMath::Clamp(T * 8.f, 0.f, 1.f) * (1.f - T) * (1.f - T);
	const float Width = Size * (1.4f + 2.2f * T);
	const float Height = Size * (2.2f + 3.5f * T);
	for (int32 Index = 0; Index < Quads.Num(); ++Index)
	{
		Quads[Index]->SetRelativeScale3D(FVector(Width / 100.f, Height / 100.f, 1.f));
		Quads[Index]->SetRelativeLocation(FVector(0.f, 0.f, Height * 0.5f + Size * 0.6f * T));
	}
	for (UMaterialInstanceDynamic* Mid : Mids)
	{
		if (Mid)
		{
			Mid->SetScalarParameterValue(TEXT("Opacity"), 0.9f * Fade);
		}
	}
	if (Age >= Duration)
	{
		Destroy();
	}
}
