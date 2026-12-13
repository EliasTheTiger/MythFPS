#include "World/Ambient/MythWaterBody.h"
#include "World/Ambient/MythWeatherWorld.h"
#include "World/MythEnvironmentDirector.h"
#include "Core/MythAudio.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"

namespace MythWaterLocal
{
	/**
	 * Wading slowdown shared by every water body: characters write their own MaxWalkSpeed
	 * (sprint, AI states, bosses), so the water never stores a fixed value. It remembers the
	 * last value it wrote; when the owner has written a new one since, that becomes the new base.
	 * Overlapping pools count references; the base is restored when the last one lets go.
	 */
	struct FWadeState
	{
		int32 Count = 0;
		float Base = 0.f;
		float Written = -1.f;
	};

	TMap<TWeakObjectPtr<UCharacterMovementComponent>, FWadeState>& Registry()
	{
		static TMap<TWeakObjectPtr<UCharacterMovementComponent>, FWadeState> Map;
		return Map;
	}

	void ApplySlow(UCharacterMovementComponent* Move, float Scale)
	{
		FWadeState* State = Registry().Find(Move);
		if (!State)
		{
			return;
		}
		const float Current = Move->MaxWalkSpeed;
		if (!FMath::IsNearlyEqual(Current, State->Written, 0.5f))
		{
			State->Base = Current;
			State->Written = Current * Scale;
			Move->MaxWalkSpeed = State->Written;
		}
	}

	void Acquire(UCharacterMovementComponent* Move)
	{
		// Drop entries whose characters are gone (level restarts).
		for (auto It = Registry().CreateIterator(); It; ++It)
		{
			if (!It->Key.IsValid())
			{
				It.RemoveCurrent();
			}
		}
		FWadeState& State = Registry().FindOrAdd(Move);
		++State.Count;
	}

	void Release(UCharacterMovementComponent* Move)
	{
		FWadeState* State = Registry().Find(Move);
		if (!State)
		{
			return;
		}
		if (--State->Count <= 0)
		{
			if (FMath::IsNearlyEqual(Move->MaxWalkSpeed, State->Written, 0.5f))
			{
				Move->MaxWalkSpeed = State->Base;
			}
			Registry().Remove(Move);
		}
	}

	constexpr float FloatInterval = 0.05f; // 20 Hz
	constexpr float MaxFloatMass = 400.f;  // statues and heavy debris sink
}

// ---------------------------------------------------------------------------
// AMythWaterBody
// ---------------------------------------------------------------------------

AMythWaterBody::AMythWaterBody()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false; // ticks only while someone wades

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Surface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Surface"));
	Surface->SetupAttachment(Root);
	Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Surface->SetGenerateOverlapEvents(false);
	Surface->SetCastShadow(false);
	Surface->SetCanEverAffectNavigation(false);

	HitSurface = CreateDefaultSubobject<UBoxComponent>(TEXT("HitSurface"));
	HitSurface->SetupAttachment(Root);
	HitSurface->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitSurface->SetCollisionObjectType(ECC_WorldDynamic);
	HitSurface->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitSurface->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Block);
	HitSurface->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Block);
	HitSurface->SetGenerateOverlapEvents(false);
	HitSurface->SetCanEverAffectNavigation(false);

	WadeVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("WadeVolume"));
	WadeVolume->SetupAttachment(Root);
	WadeVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	WadeVolume->SetCollisionObjectType(ECC_WorldDynamic);
	WadeVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	WadeVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	WadeVolume->SetGenerateOverlapEvents(true);
	WadeVolume->SetCanEverAffectNavigation(false);
}

void AMythWaterBody::BeginPlay()
{
	Super::BeginPlay();
	ApplyShape();
	BuildRim();
	WadeVolume->OnComponentBeginOverlap.AddDynamic(this, &AMythWaterBody::OnWadeBegin);
	WadeVolume->OnComponentEndOverlap.AddDynamic(this, &AMythWaterBody::OnWadeEnd);
	// Characters already standing in the water when it appears.
	TArray<AActor*> Inside;
	WadeVolume->GetOverlappingActors(Inside, ACharacter::StaticClass());
	for (AActor* Actor : Inside)
	{
		StartWading(Cast<ACharacter>(Actor));
	}
	GetWorldTimerManager().SetTimer(FloatTimer, this, &AMythWaterBody::UpdateFloaters, MythWaterLocal::FloatInterval, true, FMath::FRandRange(0.f, MythWaterLocal::FloatInterval));
}

void AMythWaterBody::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(FloatTimer);
	for (int32 Index = Waders.Num() - 1; Index >= 0; --Index)
	{
		StopWading(Waders[Index].Character.Get());
	}
	Waders.Reset();
	Super::EndPlay(EndPlayReason);
}

void AMythWaterBody::ApplyShape()
{
	HalfExtent.X = FMath::Max(HalfExtent.X, 20.f);
	HalfExtent.Y = FMath::Max(HalfExtent.Y, 20.f);
	const float Below = FMath::Clamp(Depth, 40.f, 250.f);

	// Engine plane: 100 x 100 cm, normal +Z.
	Surface->SetStaticMesh(MythVisuals::Plane());
	Surface->SetRelativeScale3D(FVector(HalfExtent.X / 50.f, HalfExtent.Y / 50.f, 1.f));
	Surface->SetRelativeLocation(FVector::ZeroVector);

	if (UMaterialInterface* WaterMaterial = MythWeatherWorld::FxMaterial(TEXT("M_MythWater")))
	{
		SurfaceMID = UMaterialInstanceDynamic::Create(WaterMaterial, this);
		bUsingWaterMaterial = SurfaceMID != nullptr;
	}
	if (SurfaceMID && bUsingWaterMaterial)
	{
		SurfaceMID->SetVectorParameterValue(TEXT("ShallowColor"), ShallowColor);
		SurfaceMID->SetVectorParameterValue(TEXT("DeepColor"), DeepColor);
		SurfaceMID->SetScalarParameterValue(TEXT("ExtraDepth"), Depth);
		SurfaceMID->SetVectorParameterValue(TEXT("Flow"), FLinearColor(Flow.X, Flow.Y, 0.f, 0.f));
	}
	else
	{
		// No water material installed: a dark glossy sheet still reads as still water.
		SurfaceMID = MythVisuals::MakeSurface(this, EMythSurface::Plain, FMath::Lerp(ShallowColor, DeepColor, 0.6f));
		if (SurfaceMID)
		{
			SurfaceMID->SetScalarParameterValue(TEXT("Roughness"), 0.06f);
			SurfaceMID->SetScalarParameterValue(TEXT("Metallic"), 0.f);
			SurfaceMID->SetScalarParameterValue(TEXT("Bumpiness"), 0.05f);
		}
	}
	if (SurfaceMID)
	{
		Surface->SetMaterial(0, SurfaceMID);
	}

	HitSurface->SetBoxExtent(FVector(HalfExtent.X, HalfExtent.Y, 4.f), false);
	HitSurface->SetRelativeLocation(FVector(0.f, 0.f, -4.f));

	// From the bottom of the water to just above the surface: feet in the water count.
	const float Top = 30.f;
	WadeVolume->SetBoxExtent(FVector(HalfExtent.X, HalfExtent.Y, (Below + Top) * 0.5f), false);
	WadeVolume->SetRelativeLocation(FVector(0.f, 0.f, (Top - Below) * 0.5f));
	WadeVolume->UpdateOverlaps();
	UpdateWeatherParams();
}

void AMythWaterBody::BuildRim()
{
	if (RimHeight <= 0.f)
	{
		return;
	}
	UStaticMesh* CubeMesh = MythVisuals::Cube();
	UStaticMesh* PlaneMesh = MythVisuals::Plane();
	UMaterialInstanceDynamic* RimMaterial = MythVisuals::MakeSurface(this, RimSurface, RimColor);
	auto MakePiece = [this](UStaticMesh* Mesh, const FVector& Location, const FVector& Size, bool bCollide) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this);
		Piece->SetStaticMesh(Mesh);
		Piece->SetupAttachment(Root);
		Piece->SetRelativeLocation(Location);
		Piece->SetRelativeScale3D(Size / 100.f);
		Piece->SetCanEverAffectNavigation(false); // a low step: AI walks over it
		if (bCollide)
		{
			Piece->SetCollisionProfileName(TEXT("BlockAll"));
		}
		else
		{
			Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Piece->SetCastShadow(false);
		}
		Piece->RegisterComponent();
		RimPieces.Add(Piece);
		return Piece;
	};

	// The curb top is 5 cm above the water; the ground is RimHeight below the curb top.
	const float CenterZ = 5.f - RimHeight * 0.5f;
	const float W = RimWidth;
	const FVector LongSize(HalfExtent.X * 2.f + W * 2.f, W, RimHeight);
	const FVector ShortSize(W, HalfExtent.Y * 2.f, RimHeight);
	for (const float Side : { -1.f, 1.f })
	{
		if (UStaticMeshComponent* Piece = MakePiece(CubeMesh, FVector(0.f, Side * (HalfExtent.Y + W * 0.5f), CenterZ), LongSize, true))
		{
			Piece->SetMaterial(0, RimMaterial);
		}
		if (UStaticMeshComponent* Piece = MakePiece(CubeMesh, FVector(Side * (HalfExtent.X + W * 0.5f), 0.f, CenterZ), ShortSize, true))
		{
			Piece->SetMaterial(0, RimMaterial);
		}
	}

	// Dark basin floor just above the ground, so grass or paving does not show through the water.
	const FLinearColor FloorColor = RimSurface == EMythSurface::Basalt ? MythPalette::Basalt : MythPalette::MarbleDark * 0.5f;
	if (UStaticMeshComponent* Floor = MakePiece(PlaneMesh, FVector(0.f, 0.f, 5.f - RimHeight + 1.5f), FVector(HalfExtent.X * 2.f, HalfExtent.Y * 2.f, 100.f), false))
	{
		Floor->SetMaterial(0, MythVisuals::MakeSurface(this, RimSurface == EMythSurface::Basalt ? EMythSurface::Basalt : EMythSurface::Paving, FloorColor));
	}
}

bool AMythWaterBody::IsInside(const FVector& Location) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(Location);
	const float Below = FMath::Clamp(Depth, 40.f, 250.f);
	return FMath::Abs(Local.X) <= HalfExtent.X && FMath::Abs(Local.Y) <= HalfExtent.Y && Local.Z <= 0.f && Local.Z >= -Below;
}

void AMythWaterBody::OnWadeBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	ACharacter* Character = Cast<ACharacter>(OtherActor);
	if (!Character || OtherComp != Character->GetCapsuleComponent())
	{
		return;
	}
	const FVector Velocity = Character->GetVelocity();
	const FVector Feet = Character->GetActorLocation();
	Splash(GetWorld(), FVector(Feet.X, Feet.Y, GetSurfaceZ()), FMath::Clamp(FMath::Abs(Velocity.Z) / 600.f + Velocity.Size2D() / 900.f, 0.4f, 2.f));
	StartWading(Character);
}

void AMythWaterBody::OnWadeEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	ACharacter* Character = Cast<ACharacter>(OtherActor);
	if (Character && OtherComp == Character->GetCapsuleComponent())
	{
		StopWading(Character);
	}
}

void AMythWaterBody::StartWading(ACharacter* Character)
{
	if (!Character || Waders.ContainsByPredicate([Character](const FWader& W) { return W.Character.Get() == Character; }))
	{
		return;
	}
	UCharacterMovementComponent* Move = Character->GetCharacterMovement();
	if (!Move)
	{
		return;
	}
	FWader& Wader = Waders.AddDefaulted_GetRef();
	Wader.Character = Character;
	Wader.StepTimer = 0.3f;
	MythWaterLocal::Acquire(Move);
	// Order inside the frame: the character sets its speed, the water scales it, then the movement runs.
	PrimaryActorTick.AddPrerequisite(Character, Character->PrimaryActorTick);
	Move->PrimaryComponentTick.AddPrerequisite(this, PrimaryActorTick);
	MythWaterLocal::ApplySlow(Move, WadeSpeedScale);
	SetActorTickEnabled(true);
}

void AMythWaterBody::StopWading(ACharacter* Character)
{
	const int32 Index = Waders.IndexOfByPredicate([Character](const FWader& W) { return W.Character.Get() == Character; });
	if (Index == INDEX_NONE)
	{
		return;
	}
	Waders.RemoveAtSwap(Index);
	if (Character)
	{
		if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
		{
			Move->PrimaryComponentTick.RemovePrerequisite(this, PrimaryActorTick);
			MythWaterLocal::Release(Move);
		}
		PrimaryActorTick.RemovePrerequisite(Character, Character->PrimaryActorTick);
	}
	if (Waders.Num() == 0)
	{
		SetActorTickEnabled(false);
	}
}

void AMythWaterBody::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float SurfaceZ = GetSurfaceZ();
	for (int32 Index = Waders.Num() - 1; Index >= 0; --Index)
	{
		FWader& Wader = Waders[Index];
		ACharacter* Character = Wader.Character.Get();
		if (!Character)
		{
			Waders.RemoveAtSwap(Index);
			continue;
		}
		UCharacterMovementComponent* Move = Character->GetCharacterMovement();
		if (!Move)
		{
			continue;
		}
		MythWaterLocal::ApplySlow(Move, WadeSpeedScale);

		// Wading steps throw small splashes.
		const float Speed = Character->GetVelocity().Size2D();
		Wader.StepTimer -= DeltaSeconds;
		if (Speed > 120.f && Move->IsMovingOnGround() && Wader.StepTimer <= 0.f)
		{
			Wader.StepTimer = FMath::Clamp(140.f / Speed, 0.28f, 0.6f);
			const FVector Feet = Character->GetActorLocation();
			Splash(GetWorld(), FVector(Feet.X, Feet.Y, SurfaceZ), 0.35f);
		}
	}
	if (Waders.Num() == 0)
	{
		SetActorTickEnabled(false);
	}
}

void AMythWaterBody::UpdateWeatherParams()
{
	if (!SurfaceMID || !bUsingWaterMaterial)
	{
		return;
	}
	// Fallback for a world collection without RainIntensity (the material then reads this parameter).
	for (TActorIterator<AMythEnvironmentDirector> It(GetWorld()); It; ++It)
	{
		SurfaceMID->SetScalarParameterValue(TEXT("RainIntensity"), It->GetRainIntensity());
		break;
	}
}

void AMythWaterBody::UpdateFloaters()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	WeatherTimer -= MythWaterLocal::FloatInterval;
	if (WeatherTimer <= 0.f)
	{
		WeatherTimer = 0.5f;
		UpdateWeatherParams();
	}

	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_Destructible);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MythWaterFloat), false, this);
	if (!World->OverlapMultiByObjectType(Overlaps, WadeVolume->GetComponentLocation(), WadeVolume->GetComponentQuat(), Objects, WadeVolume->GetCollisionShape(), Params))
	{
		return;
	}

	const float SurfaceZ = GetSurfaceZ();
	const float Gravity = -World->GetGravityZ();
	const float Dt = MythWaterLocal::FloatInterval;
	TSet<UPrimitiveComponent*> Done;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		UPrimitiveComponent* Component = Overlap.GetComponent();
		if (!Component || Done.Contains(Component) || !Component->IsSimulatingPhysics() || Cast<APawn>(Component->GetOwner()))
		{
			continue;
		}
		Done.Add(Component);
		const float Mass = Component->GetMass();
		if (Mass <= 0.f || Mass > MythWaterLocal::MaxFloatMass)
		{
			continue;
		}
		const FBoxSphereBounds& Bounds = Component->Bounds;
		const float Bottom = Bounds.Origin.Z - Bounds.BoxExtent.Z;
		const float Height = FMath::Max(Bounds.BoxExtent.Z * 2.f, 1.f);
		const float Submerged = FMath::Clamp((SurfaceZ - Bottom) / Height, 0.f, 1.f);
		if (Submerged <= 0.f)
		{
			continue;
		}
		const FVector Velocity = Component->GetPhysicsLinearVelocity();
		// Lift by the submerged fraction, water drag, and a push along the current.
		FVector Impulse(0.f, 0.f, Gravity * Buoyancy * Submerged);
		Impulse -= Velocity * (1.6f * Submerged);
		Impulse += FVector(Flow.X, Flow.Y, 0.f) * (0.8f * Submerged);
		Component->AddImpulse(Impulse * Mass * Dt, NAME_None, false);
		if (Velocity.Z < -250.f && Submerged < 0.6f)
		{
			Splash(World, FVector(Bounds.Origin.X, Bounds.Origin.Y, SurfaceZ), FMath::Clamp(Mass / 60.f, 0.4f, 1.6f));
		}
	}
}

void AMythWaterBody::Splash(UWorld* World, const FVector& Location, float Strength)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	// Shotgun pellets land together: one splash per spot and moment.
	static TWeakObjectPtr<UWorld> LastWorld;
	static double LastTime = -1.0;
	static FVector LastLocation = FVector::ZeroVector;
	const double Now = World->GetTimeSeconds();
	if (LastWorld.Get() == World && Now - LastTime < 0.06 && FVector::DistSquared(LastLocation, Location) < FMath::Square(90.f))
	{
		return;
	}
	LastWorld = World;
	LastTime = Now;
	LastLocation = Location;

	Strength = FMath::Clamp(Strength, 0.1f, 3.f);
	UMythAudioSubsystem::PlayAt(World, TEXT("Splash"), Location, FMath::Clamp(0.45f + 0.35f * Strength, 0.35f, 1.2f), FMath::Clamp(1.25f - 0.2f * Strength, 0.8f, 1.3f));
	if (AMythWaterSplash::LiveCount >= 14)
	{
		return;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AMythWaterSplash* Fx = World->SpawnActor<AMythWaterSplash>(Location, FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), SpawnParams))
	{
		Fx->Init(Strength);
	}
}

// ---------------------------------------------------------------------------
// AMythWaterSplash
// ---------------------------------------------------------------------------

int32 AMythWaterSplash::LiveCount = 0;

AMythWaterSplash::AMythWaterSplash()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	auto Setup = [this](UStaticMeshComponent* Mesh)
	{
		Mesh->SetupAttachment(Root);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCastShadow(false);
		Mesh->SetCanEverAffectNavigation(false);
	};
	Ring = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ring"));
	Setup(Ring);
	Spout = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Spout"));
	Setup(Spout);
}

void AMythWaterSplash::BeginPlay()
{
	Super::BeginPlay();
	++LiveCount;
}

void AMythWaterSplash::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	LiveCount = FMath::Max(0, LiveCount - 1);
	Super::EndPlay(EndPlayReason);
}

void AMythWaterSplash::Init(float InStrength)
{
	Strength = InStrength;
	Duration = FMath::Lerp(0.6f, 1.1f, FMath::Clamp(Strength / 2.f, 0.f, 1.f));
	const FLinearColor Foam(0.85f, 0.9f, 0.95f);

	UMaterialInterface* SplashMaterial = MythWeatherWorld::FxMaterial(TEXT("M_MythSplash"));
	Ring->SetStaticMesh(MythVisuals::Plane());
	Ring->SetRelativeLocation(FVector(0.f, 0.f, 1.f));
	Ring->SetRelativeScale3D(FVector(1.4f * Strength + 0.3f));
	RingMID = SplashMaterial ? UMaterialInstanceDynamic::Create(SplashMaterial, this) : nullptr;
	if (RingMID)
	{
		RingMID->SetScalarParameterValue(TEXT("Loop"), 0.f);
		RingMID->SetScalarParameterValue(TEXT("Spout"), 0.f);
		RingMID->SetScalarParameterValue(TEXT("Progress"), 0.f);
		Ring->SetMaterial(0, RingMID);
	}
	else
	{
		Ring->SetVisibility(false); // an opaque disc would look like a lid
	}

	Spout->SetStaticMesh(MythVisuals::Cylinder());
	SpoutMID = SplashMaterial ? UMaterialInstanceDynamic::Create(SplashMaterial, this) : nullptr;
	if (SpoutMID)
	{
		SpoutMID->SetScalarParameterValue(TEXT("Loop"), 0.f);
		SpoutMID->SetScalarParameterValue(TEXT("Spout"), 1.f);
		Spout->SetMaterial(0, SpoutMID);
	}
	else
	{
		MythVisuals::Tint(Spout, Foam);
	}
	Spout->SetRelativeScale3D(FVector(0.01f));

	// Droplets thrown up and out.
	UMaterialInstanceDynamic* DropMaterial = MythVisuals::MakeTint(this, Foam);
	const int32 NumDrops = FMath::Clamp(FMath::RoundToInt(3.f + 3.f * Strength), 3, 9);
	const float Lift = FMath::Sqrt(FMath::Max(Strength, 0.1f));
	for (int32 Index = 0; Index < NumDrops; ++Index)
	{
		UStaticMeshComponent* Drop = NewObject<UStaticMeshComponent>(this);
		Drop->SetStaticMesh(MythVisuals::Sphere());
		Drop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Drop->SetGenerateOverlapEvents(false);
		Drop->SetCastShadow(false);
		Drop->SetCanEverAffectNavigation(false);
		Drop->SetupAttachment(Root);
		Drop->SetRelativeScale3D(FVector(FMath::FRandRange(0.025f, 0.05f) * FMath::Clamp(Strength, 0.6f, 1.5f)));
		Drop->SetRelativeLocation(FVector(0.f, 0.f, 4.f));
		if (DropMaterial)
		{
			Drop->SetMaterial(0, DropMaterial);
		}
		Drop->RegisterComponent();
		Drops.Add(Drop);
		const float Angle = FMath::FRandRange(0.f, 2.f * PI);
		const float Out = FMath::FRandRange(60.f, 170.f) * Lift;
		DropVelocity.Add(FVector(FMath::Cos(Angle) * Out, FMath::Sin(Angle) * Out, FMath::FRandRange(220.f, 430.f) * Lift));
	}
}

void AMythWaterSplash::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float T = FMath::Clamp(Age / Duration, 0.f, 1.f);
	if (T >= 1.f)
	{
		Destroy();
		return;
	}
	if (RingMID)
	{
		RingMID->SetScalarParameterValue(TEXT("Progress"), T);
	}

	// The spout shoots up and collapses within the first ~60% of the splash.
	const float SpoutT = FMath::Clamp(T * 1.7f, 0.f, 1.f);
	const float Height = 75.f * Strength * FMath::Sin(SpoutT * PI);
	const float Radius = (0.1f + 0.08f * SpoutT) * FMath::Clamp(Strength, 0.4f, 2.f);
	Spout->SetVisibility(Height > 1.f);
	Spout->SetRelativeScale3D(FVector(Radius, Radius, FMath::Max(Height, 1.f) / 100.f));
	Spout->SetRelativeLocation(FVector(0.f, 0.f, Height * 0.5f));
	if (SpoutMID)
	{
		SpoutMID->SetScalarParameterValue(TEXT("Progress"), SpoutT);
	}

	for (int32 Index = 0; Index < Drops.Num(); ++Index)
	{
		UStaticMeshComponent* Drop = Drops[Index];
		if (!Drop || !Drop->IsVisible())
		{
			continue;
		}
		FVector& Velocity = DropVelocity[Index];
		Velocity.Z -= 980.f * DeltaSeconds;
		const FVector Location = Drop->GetRelativeLocation() + Velocity * DeltaSeconds;
		Drop->SetRelativeLocation(Location);
		if (Location.Z < 0.f && Velocity.Z < 0.f)
		{
			Drop->SetVisibility(false);
		}
	}
}
