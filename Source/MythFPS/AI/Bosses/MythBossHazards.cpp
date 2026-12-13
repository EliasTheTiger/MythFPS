#include "AI/Bosses/MythBossHazards.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Core/MythAudio.h"

namespace
{
	constexpr int32 ShockwaveSegments = 36;

	UStaticMeshComponent* MakeFxMesh(AActor* Owner, FName Name, USceneComponent* Parent)
	{
		UStaticMeshComponent* Mesh = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		if (Parent)
		{
			Mesh->SetupAttachment(Parent);
		}
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetGenerateOverlapEvents(false);
		return Mesh;
	}

	/** The heroine, if she is standing on the ground (not jumping or dashing through the air). */
	ACharacter* GroundedPlayer(UWorld* World)
	{
		ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
		if (Player && Player->GetCharacterMovement() && Player->GetCharacterMovement()->IsMovingOnGround())
		{
			return Player;
		}
		return nullptr;
	}
}

// ---------------------------------------------------------------------------
// Shockwave
// ---------------------------------------------------------------------------

AMythShockwave::AMythShockwave()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	for (int32 Index = 0; Index < ShockwaveSegments; ++Index)
	{
		UStaticMeshComponent* Segment = MakeFxMesh(this, *FString::Printf(TEXT("Segment%d"), Index), Root);
		Segment->SetStaticMesh(MythVisuals::Cube());
		Segments.Add(Segment);
	}
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetCastShadows(false);
	Light->SetIntensity(30000.f);
	Light->SetAttenuationRadius(900.f);
	InitialLifeSpan = 6.f;
}

AMythShockwave* AMythShockwave::Spawn(UWorld* World, const FVector& Origin, float MaxRadius, float Speed, float Damage, AActor* Source, const FLinearColor& Color)
{
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMythShockwave* Wave = World->SpawnActor<AMythShockwave>(AMythShockwave::StaticClass(), FTransform(Origin), Params);
	if (Wave)
	{
		Wave->Setup(MaxRadius, Speed, Damage, Source, Color);
	}
	return Wave;
}

void AMythShockwave::Setup(float InMaxRadius, float InSpeed, float InDamage, AActor* InSource, const FLinearColor& Color)
{
	MaxRadius = InMaxRadius;
	Speed = InSpeed;
	Damage = InDamage;
	Source = InSource;
	Light->SetLightColor(Color);
	for (UStaticMeshComponent* Segment : Segments)
	{
		MythVisuals::Tint(Segment, Color * 4.f);
	}
}

void AMythShockwave::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Radius += Speed * DeltaSeconds;
	const float Fade = 1.f - FMath::Clamp(Radius / MaxRadius, 0.f, 1.f);

	// A ring of glowing slabs at ankle height, thinning as it travels.
	const float SegmentLength = 2.f * PI * Radius / ShockwaveSegments * 1.05f;
	for (int32 Index = 0; Index < Segments.Num(); ++Index)
	{
		const float Angle = 2.f * PI * Index / Segments.Num();
		const FVector Offset(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 20.f);
		Segments[Index]->SetRelativeLocationAndRotation(Offset, FRotator(0.f, FMath::RadiansToDegrees(Angle) + 90.f, 0.f));
		Segments[Index]->SetRelativeScale3D(FVector(SegmentLength / 100.f, 0.25f, 0.5f * Fade + 0.05f));
	}
	Light->SetIntensity(30000.f * Fade);

	if (!bHitPlayer)
	{
		if (ACharacter* Player = GroundedPlayer(GetWorld()))
		{
			const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
			const float Feet = Player->GetActorLocation().Z - Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const bool bOnRing = FMath::Abs(ToPlayer.Size2D() - Radius) < 70.f;
			const bool bLevel = FMath::Abs(Feet - GetActorLocation().Z) < 120.f;
			if (bOnRing && bLevel)
			{
				bHitPlayer = true;
				AActor* SourceActor = Source.Get();
				APawn* SourcePawn = Cast<APawn>(SourceActor);
				UGameplayStatics::ApplyDamage(Player, Damage, SourcePawn ? SourcePawn->GetController() : nullptr, SourceActor, UMythDamageType_Physical::StaticClass());
				Player->LaunchCharacter(ToPlayer.GetSafeNormal2D() * 700.f + FVector(0.f, 0.f, 450.f), true, true);
			}
		}
	}
	if (Radius >= MaxRadius)
	{
		Destroy();
	}
}

// ---------------------------------------------------------------------------
// Geyser
// ---------------------------------------------------------------------------

AMythGeyser::AMythGeyser()
{
	PrimaryActorTick.bCanEverTick = true;
	Disk = MakeFxMesh(this, TEXT("Disk"), nullptr);
	Disk->SetStaticMesh(MythVisuals::Cylinder());
	RootComponent = Disk;
	Column = MakeFxMesh(this, TEXT("Column"), Disk);
	Column->SetStaticMesh(MythVisuals::Cylinder());
	Column->SetVisibility(false);
	Column->SetUsingAbsoluteScale(true);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Disk);
	Light->SetCastShadows(false);
	Light->SetAttenuationRadius(500.f);
	Light->SetIntensity(0.f);
	InitialLifeSpan = 8.f;
}

AMythGeyser* AMythGeyser::Spawn(UWorld* World, const FVector& GroundLocation, float Radius, float TelegraphTime, float Damage, AActor* Source, const FLinearColor& Color)
{
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMythGeyser* Geyser = World->SpawnActor<AMythGeyser>(AMythGeyser::StaticClass(), FTransform(GroundLocation + FVector(0.f, 0.f, 3.f)), Params);
	if (Geyser)
	{
		Geyser->Radius = Radius;
		Geyser->TelegraphTime = TelegraphTime;
		Geyser->Damage = Damage;
		Geyser->Source = Source;
		Geyser->Color = Color;
		Geyser->Disk->SetRelativeScale3D(FVector(Radius * 2.f / 100.f, Radius * 2.f / 100.f, 0.03f));
		Geyser->Light->SetLightColor(Color);
		MythVisuals::Tint(Geyser->Disk, Color * 2.f);
		MythVisuals::Tint(Geyser->Column, Color * 5.f);
		// The boiling under the floor is timed to end as it bursts.
		UMythAudioSubsystem::PlayAt(World, TEXT("GeyserWarn"), GroundLocation, 1.f, FMath::Clamp(1.4f / FMath::Max(TelegraphTime, 0.1f), 0.8f, 1.6f));
	}
	return Geyser;
}

void AMythGeyser::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (!bErupted)
	{
		// The crack pulses faster and brighter right before it bursts.
		const float Progress = FMath::Clamp(Age / FMath::Max(TelegraphTime, 0.01f), 0.f, 1.f);
		const float Pulse = 0.5f + 0.5f * FMath::Sin(Age * (6.f + 24.f * Progress));
		Light->SetIntensity((2000.f + 18000.f * Progress) * (0.6f + 0.4f * Pulse));
		if (Age >= TelegraphTime)
		{
			Erupt();
		}
		return;
	}
	// The pillar of fire shrinks away.
	const float Since = Age - TelegraphTime;
	const float Shrink = 1.f - FMath::Clamp(Since / 0.6f, 0.f, 1.f);
	Column->SetWorldScale3D(FVector(Radius * 1.4f / 100.f * Shrink, Radius * 1.4f / 100.f * Shrink, 6.f));
	Light->SetIntensity(40000.f * Shrink);
	if (Shrink <= 0.f)
	{
		Destroy();
	}
}

void AMythGeyser::Erupt()
{
	bErupted = true;
	Disk->SetVisibility(false);
	Column->SetVisibility(true);
	Column->SetRelativeLocation(FVector(0.f, 0.f, 0.f));
	Column->SetWorldLocation(GetActorLocation() + FVector(0.f, 0.f, 300.f));
	AMythBurst::Spawn(GetWorld(), GetActorLocation(), Color, Radius * 1.2f, 0.4f, 30000.f);
	UMythAudioSubsystem::PlayAt(this, TEXT("GeyserErupt"), GetActorLocation());

	if (ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0)))
	{
		const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
		if (ToPlayer.Size2D() <= Radius + Player->GetCapsuleComponent()->GetScaledCapsuleRadius() && ToPlayer.Z < 400.f && ToPlayer.Z > -100.f)
		{
			AActor* SourceActor = Source.Get();
			APawn* SourcePawn = Cast<APawn>(SourceActor);
			UGameplayStatics::ApplyDamage(Player, Damage, SourcePawn ? SourcePawn->GetController() : nullptr, SourceActor, UMythDamageType_Fire::StaticClass());
			Player->LaunchCharacter(FVector(0.f, 0.f, 900.f), false, true);
		}
	}
}
