#include "World/Ambient/MythLifeCreatures.h"
#include "World/Ambient/MythLifeCommon.h"
#include "World/Ambient/MythLifeLights.h"
#include "Core/MythAudio.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace MythCreaturesLocal
{
	constexpr float FlightStep = 1.f / 30.f;
	/** Body: elongated sphere (cm). Wings: a thin box across Y (cm). */
	const FVector BodySize(24.f, 8.f, 8.f);
	const FVector WingSize(11.f, 52.f, 1.2f);
	const float FoldedSpan = 0.22f;

	FRotator BirdRotation(const FVector& Velocity, float FallbackYaw)
	{
		if (Velocity.SizeSquared2D() < 25.f)
		{
			return FRotator(0.f, FallbackYaw, 0.f);
		}
		const float Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Velocity.Z, Velocity.Size2D())), -35.f, 35.f);
		return FRotator(Pitch, Velocity.Rotation().Yaw, 0.f);
	}
}

// ---------------------------------------------------------------------------
// Bird flock
// ---------------------------------------------------------------------------

AMythBirdFlock::AMythBirdFlock()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.5f;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	auto SetupInstances = [](UInstancedStaticMeshComponent* Instances)
	{
		Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Instances->SetGenerateOverlapEvents(false);
		Instances->SetCanEverAffectNavigation(false);
		Instances->SetCastShadow(true);
		Instances->SetMobility(EComponentMobility::Movable);
		// Small and fast: no point in shadows from far away.
		Instances->bCastDynamicShadow = true;
		Instances->SetCullDistances(0, 9000);
	};
	Bodies = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Bodies"));
	Bodies->SetupAttachment(Root);
	SetupInstances(Bodies);
	Wings = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Wings"));
	Wings->SetupAttachment(Root);
	SetupInstances(Wings);
}

void AMythBirdFlock::BeginPlay()
{
	Super::BeginPlay();
	Count = FMath::Clamp(Count, 8, 20);
	BuildBirds();
	if (UMythLifeLightManager* LifeManager = UMythLifeLightManager::Get(this))
	{
		Manager = LifeManager;
		NoiseHandle = LifeManager->OnNoise.AddUObject(this, &AMythBirdFlock::HandleNoise);
	}
	CheckTimer = FMath::FRandRange(0.f, 0.5f);
}

void AMythBirdFlock::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UMythLifeLightManager* LifeManager = Manager.Get())
	{
		LifeManager->OnNoise.Remove(NoiseHandle);
	}
	NoiseHandle.Reset();
	Super::EndPlay(EndPlayReason);
}

void AMythBirdFlock::BuildBirds()
{
	using namespace MythCreaturesLocal;
	UWorld* World = GetWorld();
	Bodies->SetStaticMesh(MythVisuals::Sphere());
	Wings->SetStaticMesh(MythVisuals::Cube());
	if (UMaterialInstanceDynamic* BodyMaterial = MythVisuals::MakeSurface(this, EMythSurface::Plain, Plumage))
	{
		Bodies->SetMaterial(0, BodyMaterial);
	}
	if (UMaterialInterface* BirdMaterial = MythLifeUtil::LifeMaterial(TEXT("M_MythBird")))
	{
		bGpuFlap = true;
		UMaterialInstanceDynamic* WingMaterial = UMaterialInstanceDynamic::Create(BirdMaterial, this);
		WingMaterial->SetVectorParameterValue(TEXT("Color"), Plumage);
		Wings->SetMaterial(0, WingMaterial);
		// 0: flap amount (0 folded .. 1 full beat), 1: phase.
		Wings->SetNumCustomDataFloats(2);
	}
	else if (UMaterialInstanceDynamic* WingMaterial = MythVisuals::MakeSurface(this, EMythSurface::Plain, Plumage * 0.8f))
	{
		Wings->SetMaterial(0, WingMaterial);
	}

	const FVector Center = GetActorLocation();
	Birds.SetNum(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FMythLifeBird& Bird = Birds[Index];
		const float Angle = (Index + FMath::FRandRange(-0.3f, 0.3f)) * (2.f * PI / Count);
		const float Radius = PerchRadius * FMath::FRandRange(0.35f, 1.f);
		FVector Perch = Center + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.f);
		// Settle on whatever is below (wall top, rubble, ground).
		if (World)
		{
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(MythBirdPerch), false, this);
			if (World->LineTraceSingleByChannel(Hit, Perch + FVector(0.f, 0.f, 150.f), Perch - FVector(0.f, 0.f, 600.f), ECC_Visibility, Params))
			{
				Perch = Hit.ImpactPoint;
			}
		}
		Bird.Perch = Perch + FVector(0.f, 0.f, BodySize.Z * 0.5f + 1.f);
		Bird.Location = Bird.Perch;
		Bird.Yaw = FMath::FRandRange(0.f, 360.f);
		Bird.Phase = FMath::FRand();
		Bird.bLanded = true;

		const FTransform Body(FRotator(0.f, Bird.Yaw, 0.f), Bird.Location, BodySize / 100.f);
		Bodies->AddInstance(Body, true);
		const FTransform Wing(FRotator(0.f, Bird.Yaw, 0.f), Bird.Location + FVector(0.f, 0.f, 2.f), FVector(WingSize.X, WingSize.Y * FoldedSpan, WingSize.Z) / 100.f);
		const int32 WingIndex = Wings->AddInstance(Wing, true);
		if (bGpuFlap)
		{
			Wings->SetCustomDataValue(WingIndex, 0, 0.f, false);
			Wings->SetCustomDataValue(WingIndex, 1, Bird.Phase, false);
		}
	}
	Wings->MarkRenderStateDirty();
	RoamCenter = Center + FVector(0.f, 0.f, FlightHeight);
}

float AMythBirdFlock::GetViewDistance(FVector* OutView) const
{
	FVector View;
	bool bHasView = false;
	if (const UMythLifeLightManager* LifeManager = Manager.Get())
	{
		bHasView = LifeManager->GetCachedViewLocation(View);
	}
	else
	{
		bHasView = MythLifeUtil::GetViewLocation(GetWorld(), View);
	}
	if (!bHasView)
	{
		return 1.0e7f;
	}
	if (OutView)
	{
		*OutView = View;
	}
	return FVector::Dist(View, GetActorLocation());
}

void AMythBirdFlock::HandleNoise(const FVector& Location, float Radius)
{
	if (State == EMythFlockState::Flying)
	{
		return;
	}
	if (FVector::DistSquared(Location, GetActorLocation()) <= FMath::Square(FMath::Min(Radius, HearingRadius)))
	{
		Scatter(Location);
	}
}

void AMythBirdFlock::Scatter(const FVector& Threat)
{
	const bool bWasPerched = State == EMythFlockState::Perched;
	State = EMythFlockState::Flying;
	ThreatLocation = Threat;
	FlightTimer = FMath::FRandRange(20.f, 40.f);
	const FVector Center = GetActorLocation();
	FVector Away = (Center - Threat).GetSafeNormal2D();
	if (Away.IsNearlyZero())
	{
		Away = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f).GetSafeNormal();
	}
	// Circle somewhere away from the threat.
	RoamCenter = Center + Away * 1200.f + FVector(0.f, 0.f, FlightHeight);
	for (FMythLifeBird& Bird : Birds)
	{
		if (Bird.bLanded)
		{
			const FVector Spread(FMath::FRandRange(-0.6f, 0.6f), FMath::FRandRange(-0.6f, 0.6f), 0.f);
			Bird.Velocity = ((Away + Spread).GetSafeNormal() + FVector(0.f, 0.f, FMath::FRandRange(1.1f, 1.8f))).GetSafeNormal() * FMath::FRandRange(450.f, 700.f);
		}
		Bird.bLanded = false;
	}
	if (bWasPerched)
	{
		// The clatter of a flock taking off: quick whooshes, pitched up.
		UMythAudioSubsystem::PlayAt(this, TEXT("MeleeWhiff"), Center, 0.9f, 1.7f);
		UMythAudioSubsystem::PlayAt(this, TEXT("Dash"), Center, 0.45f, 1.6f);
	}
	StepAccumulator = 0.f;
	SetActorTickInterval(0.f);
}

void AMythBirdFlock::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;

	if (State == EMythFlockState::Perched)
	{
		StepPerched(DeltaSeconds);
		return;
	}

	// Flight: fixed 30 Hz steps (10 Hz far away), transforms pushed once per step.
	FVector View;
	const float Distance = GetViewDistance(&View);
	const float Step = Distance > 6000.f ? 0.1f : MythCreaturesLocal::FlightStep;
	StepAccumulator += FMath::Min(DeltaSeconds, 0.25f);
	if (StepAccumulator < Step)
	{
		return;
	}
	const float Dt = StepAccumulator;
	StepAccumulator = 0.f;

	FlightTimer -= Dt;
	if (State == EMythFlockState::Flying && FlightTimer <= 0.f)
	{
		if (Distance < ScatterRadius * 1.3f)
		{
			// Someone still stands under the perch: keep circling a bit longer.
			FlightTimer = FMath::FRandRange(6.f, 10.f);
		}
		else
		{
			State = EMythFlockState::Landing;
		}
	}
	else if (State == EMythFlockState::Landing && Distance < ScatterRadius)
	{
		Scatter(View);
	}
	StepFlight(Dt);
	PushTransforms();
}

void AMythBirdFlock::StepPerched(float Dt)
{
	CheckTimer -= Dt;
	if (CheckTimer > 0.f)
	{
		return;
	}
	CheckTimer = 0.25f;
	FVector View;
	const float Distance = GetViewDistance(&View);
	if (Distance < ScatterRadius)
	{
		Scatter(View);
		return;
	}
	// Idle life only where someone can see it: a bird turns its head, another hops round.
	if (Distance < 2500.f && Birds.Num() > 0)
	{
		IdleTimer -= 0.25f;
		if (IdleTimer <= 0.f)
		{
			IdleTimer = FMath::FRandRange(0.3f, 1.2f);
			FMythLifeBird& Bird = Birds[FMath::RandRange(0, Birds.Num() - 1)];
			Bird.Yaw += FMath::FRandRange(-120.f, 120.f);
			bDirty = true;
		}
	}
	if (bDirty)
	{
		PushTransforms();
	}
	SetActorTickInterval(Distance > 4000.f ? 1.f : 0.25f);
	CheckTimer = Distance > 4000.f ? 0.f : 0.25f;
}

void AMythBirdFlock::StepFlight(float Dt)
{
	const int32 Num = Birds.Num();
	if (Num == 0)
	{
		return;
	}
	FVector Centroid = FVector::ZeroVector;
	FVector Heading = FVector::ZeroVector;
	for (const FMythLifeBird& Bird : Birds)
	{
		Centroid += Bird.Location;
		Heading += Bird.Velocity;
	}
	Centroid /= Num;
	Heading /= Num;

	int32 Landed = 0;
	for (int32 Index = 0; Index < Num; ++Index)
	{
		FMythLifeBird& Bird = Birds[Index];
		if (Bird.bLanded)
		{
			++Landed;
			continue;
		}
		FVector Steer = FVector::ZeroVector;
		// Separation (n^2 is fine for 20 birds at 30 Hz).
		for (int32 Other = 0; Other < Num; ++Other)
		{
			if (Other == Index || Birds[Other].bLanded)
			{
				continue;
			}
			const FVector Delta = Bird.Location - Birds[Other].Location;
			const float DistSq = Delta.SizeSquared();
			if (DistSq < 150.f * 150.f && DistSq > 1.f)
			{
				Steer += Delta / DistSq * 9000.f;
			}
		}

		if (State == EMythFlockState::Flying)
		{
			// Cohesion, alignment and a slow wheel around the roam centre.
			Steer += (Centroid - Bird.Location) * 0.35f;
			Steer += (Heading - Bird.Velocity) * 0.6f;
			const float OrbitAngle = Time * 0.35f + Bird.Phase * 0.8f;
			const FVector Goal = RoamCenter + FVector(FMath::Cos(OrbitAngle) * 900.f, FMath::Sin(OrbitAngle) * 900.f, FMath::Sin(Time * 0.5f + Bird.Phase * 6.f) * 200.f);
			Steer += (Goal - Bird.Location).GetClampedToMaxSize(1500.f) * 0.9f;
			// Keep away from the threat for the first seconds.
			const FVector FromThreat = Bird.Location - ThreatLocation;
			if (FromThreat.SizeSquared() < 1500.f * 1500.f)
			{
				Steer += FromThreat.GetSafeNormal() * 500.f;
			}
			// Never skim the ground.
			if (Bird.Location.Z < Bird.Perch.Z + 300.f)
			{
				Steer.Z += 900.f;
			}
			Bird.Velocity += Steer * Dt;
			const float Speed = FMath::Clamp(Bird.Velocity.Size(), 500.f, 1000.f);
			Bird.Velocity = Bird.Velocity.GetSafeNormal() * Speed;
			Bird.Flap = 1.f;
		}
		else
		{
			// Landing: glide to the own perch, slowing down on the approach.
			const FVector ToPerch = Bird.Perch - Bird.Location;
			const float Dist = ToPerch.Size();
			if (Dist < 40.f)
			{
				Bird.Location = Bird.Perch;
				Bird.Velocity = FVector::ZeroVector;
				Bird.bLanded = true;
				Bird.Flap = 0.f;
				++Landed;
				continue;
			}
			// Come in from above: aim at a point over the perch until close.
			const FVector Approach = Dist > 400.f ? Bird.Perch + FVector(0.f, 0.f, 250.f) : Bird.Perch;
			const float DesiredSpeed = FMath::Clamp(Dist * 1.4f, 120.f, 800.f);
			const FVector Desired = (Approach - Bird.Location).GetSafeNormal() * DesiredSpeed;
			Bird.Velocity += ((Desired - Bird.Velocity) * 3.f + Steer * 0.3f) * Dt;
			Bird.Flap = Dist < 300.f ? 1.f : 0.45f;
		}
		Bird.Location += Bird.Velocity * Dt;
		Bird.Yaw = Bird.Velocity.Rotation().Yaw;
	}
	if (State == EMythFlockState::Landing && Landed == Num)
	{
		State = EMythFlockState::Perched;
		CheckTimer = 1.f;
		SetActorTickInterval(0.25f);
	}
	bDirty = true;
}

void AMythBirdFlock::PushTransforms()
{
	using namespace MythCreaturesLocal;
	const int32 Num = Birds.Num();
	if (Num == 0 || Bodies->GetInstanceCount() != Num || Wings->GetInstanceCount() != Num)
	{
		return;
	}
	TArray<FTransform> BodyTransforms;
	TArray<FTransform> WingTransforms;
	BodyTransforms.Reserve(Num);
	WingTransforms.Reserve(Num);
	for (int32 Index = 0; Index < Num; ++Index)
	{
		const FMythLifeBird& Bird = Birds[Index];
		const FRotator Rotation = Bird.bLanded ? FRotator(0.f, Bird.Yaw, 0.f) : BirdRotation(Bird.Velocity, Bird.Yaw);
		BodyTransforms.Add(FTransform(Rotation, Bird.Location, BodySize / 100.f));
		float Span = FoldedSpan;
		if (!Bird.bLanded)
		{
			// GPU: the material beats the wings. CPU: pump the span instead.
			Span = bGpuFlap ? 1.f : 0.35f + 0.65f * FMath::Abs(FMath::Sin((Time * 2.2f + Bird.Phase) * PI * (Bird.Flap > 0.6f ? 3.f : 1.2f)));
		}
		WingTransforms.Add(FTransform(Rotation, Bird.Location + FVector(0.f, 0.f, 2.f), FVector(WingSize.X, WingSize.Y * Span, WingSize.Z) / 100.f));
		if (bGpuFlap)
		{
			Wings->SetCustomDataValue(Index, 0, Bird.bLanded ? 0.f : Bird.Flap, false);
		}
	}
	Bodies->BatchUpdateInstancesTransforms(0, BodyTransforms, true, true, true);
	Wings->BatchUpdateInstancesTransforms(0, WingTransforms, true, true, true);
	bDirty = false;
}

// ---------------------------------------------------------------------------
// Rock trickle
// ---------------------------------------------------------------------------

AMythRockTrickle::AMythRockTrickle()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 1.f;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

void AMythRockTrickle::BeginPlay()
{
	Super::BeginPlay();
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;
	// The first trickle comes a little sooner so the cliff reads as alive.
	NextEvent = Now + FMath::FRandRange(6.f, FMath::Max(Interval.X, 6.f));
	CheckTimer = FMath::FRandRange(0.f, 1.f);
}

void AMythRockTrickle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Age the pebbles; they vanish after PebbleLifetime.
	for (int32 Index = Pebbles.Num() - 1; Index >= 0; --Index)
	{
		FMythLifePebble& Pebble = Pebbles[Index];
		Pebble.Age += DeltaSeconds;
		UStaticMeshComponent* Mesh = Pebble.Mesh.Get();
		if (!Mesh || Pebble.Age >= PebbleLifetime)
		{
			if (Mesh)
			{
				LiveParts.Remove(Mesh);
				Mesh->DestroyComponent();
			}
			Pebbles.RemoveAtSwap(Index);
		}
	}
	UpdateDust(DeltaSeconds);

	CheckTimer -= DeltaSeconds;
	if (CheckTimer <= 0.f)
	{
		CheckTimer = 1.f;
		if (World->GetTimeSeconds() >= NextEvent)
		{
			FVector View;
			if (MythLifeUtil::GetViewLocation(World, View) && FVector::DistSquared(View, GetActorLocation()) <= FMath::Square(TriggerRadius))
			{
				Trigger();
				NextEvent = World->GetTimeSeconds() + FMath::FRandRange(Interval.X, FMath::Max(Interval.Y, Interval.X));
			}
		}
	}

	const bool bActive = Pebbles.Num() > 0 || Dust.Num() > 0;
	const float Wanted = bActive ? 0.05f : 1.f;
	if (Wanted != AppliedInterval)
	{
		AppliedInterval = Wanted;
		SetActorTickInterval(Wanted);
	}
}

void AMythRockTrickle::Trigger()
{
	UWorld* World = GetWorld();
	if (!World || Pebbles.Num() > 10)
	{
		return;
	}
	const FVector Top = GetActorLocation();
	const FVector Fall = Down.IsNearlyZero() ? FVector(0.f, 0.f, -1.f) : Down.GetSafeNormal();
	FVector Side = FVector::CrossProduct(Fall, FVector::UpVector).GetSafeNormal();
	if (Side.IsNearlyZero())
	{
		Side = FVector::RightVector;
	}

	static const TCHAR* const RockNames[] = { TEXT("SM_Rock1"), TEXT("SM_Rock2"), TEXT("SM_Rock3"), TEXT("SM_Rock4") };
	const int32 Total = FMath::RandRange(3, 6);
	for (int32 Index = 0; Index < Total; ++Index)
	{
		UStaticMesh* Mesh = MythVisuals::ArtMesh(RockNames[FMath::RandRange(0, 3)]);
		const bool bArt = Mesh != nullptr;
		if (!Mesh)
		{
			Mesh = MythVisuals::Sphere();
		}
		if (!Mesh)
		{
			return;
		}
		UStaticMeshComponent* Pebble = NewObject<UStaticMeshComponent>(this);
		if (!Pebble)
		{
			continue;
		}
		const float SizeCm = FMath::FRandRange(5.f, 14.f);
		const FVector Extent = Mesh->GetBounds().BoxExtent;
		const float MeshSize = FMath::Max(Extent.GetMax() * 2.f, 1.f);
		Pebble->SetStaticMesh(Mesh);
		Pebble->SetMobility(EComponentMobility::Movable);
		Pebble->SetWorldScale3D(FVector(SizeCm / MeshSize) * FVector(1.f, FMath::FRandRange(0.7f, 1.1f), FMath::FRandRange(0.6f, 1.f)));
		Pebble->SetWorldLocationAndRotation(Top + Side * FMath::FRandRange(-90.f, 90.f) + FVector(0.f, 0.f, FMath::FRandRange(5.f, 25.f)),
			FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f)));
		Pebble->SetCollisionProfileName(TEXT("PhysicsActor"));
		Pebble->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Pebble->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		Pebble->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Ignore);
		Pebble->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Ignore);
		Pebble->SetGenerateOverlapEvents(false);
		Pebble->SetCanEverAffectNavigation(false);
		Pebble->SetCastShadow(SizeCm > 9.f);
		Pebble->SetNotifyRigidBodyCollision(true);
		Pebble->OnComponentHit.AddDynamic(this, &AMythRockTrickle::HandlePebbleHit);
		Pebble->RegisterComponent();
		MythVisuals::Paint(Pebble, bArt ? EMythSurface::Rock : EMythSurface::Stone, StoneColor * FMath::FRandRange(0.8f, 1.1f));
		Pebble->SetMassOverrideInKg(NAME_None, 0.15f + SizeCm * 0.04f, true);
		Pebble->SetLinearDamping(0.15f);
		Pebble->SetAngularDamping(0.4f);
		Pebble->SetSimulatePhysics(true);
		Pebble->SetPhysicsLinearVelocity(Fall * FMath::FRandRange(120.f, 320.f) + Side * FMath::FRandRange(-60.f, 60.f));
		Pebble->SetPhysicsAngularVelocityInDegrees(FVector(FMath::FRandRange(-400.f, 400.f), FMath::FRandRange(-400.f, 400.f), FMath::FRandRange(-200.f, 200.f)));
		LiveParts.Add(Pebble);
		FMythLifePebble Entry;
		Entry.Mesh = Pebble;
		Pebbles.Add(Entry);
	}

	// A puff of dust where the edge crumbled (needs the smoke material; otherwise only stones).
	if (UMaterialInterface* Smoke = MythLifeUtil::MythMaterial(TEXT("M_MythSmoke")))
	{
		for (int32 Index = 0; Index < 2; ++Index)
		{
			UStaticMeshComponent* Puff = MythLifeUtil::AddPart(this, Root, MythVisuals::Plane(), FVector(0.f, 0.f, 20.f), FVector(60.f), FRotator(0.f, Index * 90.f + FMath::FRandRange(0.f, 45.f), 90.f), EMythSurface::Plain, FLinearColor::White, false);
			if (!Puff)
			{
				continue;
			}
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Smoke, this);
			Mid->SetScalarParameterValue(TEXT("Seed"), FMath::FRandRange(0.f, 50.f));
			Mid->SetScalarParameterValue(TEXT("Opacity"), 0.f);
			Mid->SetScalarParameterValue(TEXT("RiseSpeed"), 25.f);
			Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.32f, 0.28f, 0.22f));
			Puff->SetMaterial(0, Mid);
			LiveParts.Add(Puff);
			FMythLifeDust Entry;
			Entry.Mesh = Puff;
			Entry.Material = Mid;
			Entry.Velocity = Fall * 60.f + FVector(0.f, 0.f, 25.f);
			Entry.Lifetime = FMath::FRandRange(2.2f, 3.2f);
			Entry.Size = FMath::FRandRange(180.f, 280.f);
			Dust.Add(Entry);
		}
	}
	UMythAudioSubsystem::PlayAt(this, TEXT("ImpactStone"), Top, 0.5f, 0.75f);
	AppliedInterval = 0.05f;
	SetActorTickInterval(0.05f);
}

void AMythRockTrickle::UpdateDust(float DeltaSeconds)
{
	for (int32 Index = Dust.Num() - 1; Index >= 0; --Index)
	{
		FMythLifeDust& Puff = Dust[Index];
		Puff.Age += DeltaSeconds;
		UStaticMeshComponent* Mesh = Puff.Mesh.Get();
		if (!Mesh || Puff.Age >= Puff.Lifetime)
		{
			if (Mesh)
			{
				LiveParts.Remove(Mesh);
				Mesh->DestroyComponent();
			}
			Dust.RemoveAtSwap(Index);
			continue;
		}
		const float T = Puff.Age / Puff.Lifetime;
		const float Size = FMath::Lerp(60.f, Puff.Size, FMath::Sqrt(T));
		Mesh->SetRelativeScale3D(FVector(Size / 100.f, Size * 0.8f / 100.f, 1.f));
		Mesh->SetWorldLocation(GetActorLocation() + Puff.Velocity * Puff.Age + FVector(0.f, 0.f, Size * 0.3f));
		if (UMaterialInstanceDynamic* Mid = Puff.Material.Get())
		{
			// Quick bloom, long fade.
			Mid->SetScalarParameterValue(TEXT("Opacity"), 0.5f * FMath::Min(T * 6.f, 1.f) * (1.f - T));
		}
	}
}

void AMythRockTrickle::HandlePebbleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	for (FMythLifePebble& Pebble : Pebbles)
	{
		if (Pebble.Mesh.Get() != HitComponent)
		{
			continue;
		}
		// A few clicks per stone, only for real knocks (not rolling contact).
		if (Pebble.Clicks < 3 && NormalImpulse.Size() > 25.f)
		{
			++Pebble.Clicks;
			UMythAudioSubsystem::PlayAt(this, TEXT("ImpactStone"), Hit.ImpactPoint, 0.35f - Pebble.Clicks * 0.07f, FMath::FRandRange(1.3f, 1.7f));
		}
		break;
	}
}
