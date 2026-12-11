#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"

AMythTracer::AMythTracer()
{
	PrimaryActorTick.bCanEverTick = true;

	Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beam"));
	Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beam->SetCastShadow(false);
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
		Burst->Flash->SetLightColor(Color);
		Burst->Flash->SetAttenuationRadius(InRadius * 4.f);
		Burst->Flash->SetIntensity(LightIntensity);
		Burst->SetLifeSpan(InDuration + 0.05f);
	}
	return Burst;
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
	Flash->SetIntensity(PeakIntensity * (1.f - T));
}
