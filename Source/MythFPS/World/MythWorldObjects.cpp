#include "World/MythWorldObjects.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythSparkPowerComponent.h"
#include "Player/MythCharacter.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "MythWorldObjects"

// ---------------------------------------------------------------------------
// Altar
// ---------------------------------------------------------------------------

AMythAltar::AMythAltar()
{
	ObjectName = LOCTEXT("AltarName", "Алтарь павшего бога");
	ActionText = LOCTEXT("AltarAction", "Принять дар");
	InteractSound = TEXT("Altar");
	GlowColor = MythPalette::DivineGold;
	GlowIntensity = 20000.f;

	Pillar = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pillar"));
	Pillar->SetupAttachment(Root);
	Flame = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Flame"));
	Flame->SetupAttachment(Root);
	Flame->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flame->SetCastShadow(false);
}

void AMythAltar::BeginPlay()
{
	BaseMesh->SetStaticMesh(MythVisuals::Cube());
	BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 20.f));
	BaseMesh->SetRelativeScale3D(FVector(2.2f, 2.2f, 0.4f));
	MythVisuals::Tint(BaseMesh, MythPalette::Marble);

	Pillar->SetStaticMesh(MythVisuals::Cylinder());
	Pillar->SetRelativeLocation(FVector(0.f, 0.f, 90.f));
	Pillar->SetRelativeScale3D(FVector(0.9f, 0.9f, 1.0f));
	MythVisuals::Tint(Pillar, MythPalette::MarbleDark);

	Flame->SetStaticMesh(MythVisuals::Sphere());
	Flame->SetRelativeLocation(FVector(0.f, 0.f, 175.f));
	Flame->SetRelativeScale3D(FVector(0.5f));
	MythVisuals::Tint(Flame, MythPalette::DivineGold * 6.f);

	Glow->SetRelativeLocation(FVector(0.f, 0.f, 190.f));
	Super::BeginPlay();
}

void AMythAltar::OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression)
{
	if (Progression)
	{
		Progression->AddSparkPoints(SparkPointsReward);
		Progression->Toast(FText::Format(LOCTEXT("AltarGift", "Искра впитала дар павшего бога: +{0} Очко Искры"), SparkPointsReward), MythPalette::DivineGold);
	}
	if (AMythCharacter* Hero = Cast<AMythCharacter>(InteractingPawn))
	{
		Hero->GetHealth()->Heal(Hero->GetHealth()->MaxHealth);
		Hero->GetSparkPower()->AddEnergy(EnergyReward);
	}
	AMythBurst::Spawn(GetWorld(), Flame->GetComponentLocation(), MythPalette::DivineGold, 220.f, 0.8f, 80000.f);
}

void AMythAltar::OnUsedStateChanged(bool bInstant)
{
	Super::OnUsedStateChanged(bInstant);
	MythVisuals::Tint(Flame, MythPalette::Soot);
}

// ---------------------------------------------------------------------------
// Lore tablet
// ---------------------------------------------------------------------------

AMythLoreTablet::AMythLoreTablet()
{
	ObjectName = LOCTEXT("TabletName", "Глиняная табличка");
	ActionText = LOCTEXT("TabletAction", "Прочесть");
	InteractSound = TEXT("Lore");
	GlowColor = MythPalette::Ichor;
	GlowIntensity = 2500.f;
}

void AMythLoreTablet::BeginPlay()
{
	BaseMesh->SetStaticMesh(MythVisuals::Cube());
	BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 70.f));
	BaseMesh->SetRelativeRotation(FRotator(0.f, 0.f, -8.f));
	BaseMesh->SetRelativeScale3D(FVector(0.15f, 0.9f, 1.3f));
	MythVisuals::Tint(BaseMesh, FLinearColor(0.42f, 0.26f, 0.16f));
	Glow->SetRelativeLocation(FVector(60.f, 0.f, 90.f));
	Glow->SetAttenuationRadius(300.f);
	Super::BeginPlay();
}

void AMythLoreTablet::OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression)
{
	if (Progression)
	{
		Progression->AddExperience(ExperienceReward);
	}
}

// ---------------------------------------------------------------------------
// Treasury
// ---------------------------------------------------------------------------

AMythTreasury::AMythTreasury()
{
	PrimaryActorTick.bCanEverTick = true;
	ObjectName = LOCTEXT("TreasuryName", "Сокровищница Гильдии");
	ActionText = LOCTEXT("TreasuryAction", "Открыть");
	GlowColor = MythPalette::Ichor;
	GlowIntensity = 4000.f;

	LidHinge = CreateDefaultSubobject<USceneComponent>(TEXT("LidHinge"));
	LidHinge->SetupAttachment(Root);
	LidHinge->SetRelativeLocation(FVector(-40.f, 0.f, 70.f));

	Lid = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lid"));
	Lid->SetupAttachment(LidHinge);
	Lid->SetRelativeLocation(FVector(40.f, 0.f, 5.f));
	Lid->SetRelativeScale3D(FVector(0.85f, 1.25f, 0.12f));
}

void AMythTreasury::BeginPlay()
{
	BaseMesh->SetStaticMesh(MythVisuals::Cube());
	BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 35.f));
	BaseMesh->SetRelativeScale3D(FVector(0.8f, 1.2f, 0.7f));
	MythVisuals::Tint(BaseMesh, MythPalette::Bronze);
	Lid->SetStaticMesh(MythVisuals::Cube());
	MythVisuals::Tint(Lid, MythPalette::Rust);
	Glow->SetRelativeLocation(FVector(0.f, 0.f, 90.f));
	Glow->SetAttenuationRadius(350.f);
	Super::BeginPlay();
}

void AMythTreasury::OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression)
{
	if (Progression)
	{
		Progression->AddIchor(IchorReward);
		Progression->Toast(FText::Format(LOCTEXT("TreasuryLoot", "+{0} ихора"), IchorReward), MythPalette::Ichor);
	}
	if (AMythCharacter* Hero = Cast<AMythCharacter>(InteractingPawn))
	{
		Hero->GiveAmmoFraction(0.3f);
	}
}

void AMythTreasury::OnUsedStateChanged(bool bInstant)
{
	Super::OnUsedStateChanged(bInstant);
	if (bInstant)
	{
		LidOpenAlpha = 1.f;
		LidHinge->SetRelativeRotation(FRotator(-110.f, 0.f, 0.f));
	}
	else
	{
		bOpening = true;
	}
}

void AMythTreasury::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bOpening)
	{
		LidOpenAlpha = FMath::Min(1.f, LidOpenAlpha + DeltaSeconds * 1.8f);
		const float Eased = FMath::InterpEaseOut(0.f, 1.f, LidOpenAlpha, 2.f);
		LidHinge->SetRelativeRotation(FRotator(-110.f * Eased, 0.f, 0.f));
		bOpening = LidOpenAlpha < 1.f;
	}
}

// ---------------------------------------------------------------------------
// Ichor spring
// ---------------------------------------------------------------------------

AMythIchorSpring::AMythIchorSpring()
{
	bSingleUse = false;
	ObjectName = LOCTEXT("SpringName", "Источник ихора");
	ActionText = LOCTEXT("SpringAction", "Испить");
	GlowColor = MythPalette::Ichor;
	GlowIntensity = 9000.f;

	Pool = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pool"));
	Pool->SetupAttachment(Root);
	Pool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AMythIchorSpring::BeginPlay()
{
	BaseMesh->SetStaticMesh(MythVisuals::Cylinder());
	BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 30.f));
	BaseMesh->SetRelativeScale3D(FVector(1.6f, 1.6f, 0.6f));
	MythVisuals::Tint(BaseMesh, MythPalette::MarbleDark);
	Pool->SetStaticMesh(MythVisuals::Cylinder());
	Pool->SetRelativeLocation(FVector(0.f, 0.f, 58.f));
	Pool->SetRelativeScale3D(FVector(1.35f, 1.35f, 0.05f));
	MythVisuals::Tint(Pool, MythPalette::Ichor * 4.f);
	Glow->SetRelativeLocation(FVector(0.f, 0.f, 100.f));
	Super::BeginPlay();
}

bool AMythIchorSpring::CanInteract_Implementation(APawn* InteractingPawn) const
{
	return GetWorld()->GetTimeSeconds() - LastUseTime >= Cooldown;
}

FText AMythIchorSpring::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	const float Remaining = Cooldown - (GetWorld()->GetTimeSeconds() - LastUseTime);
	if (Remaining > 0.f)
	{
		return FText::Format(LOCTEXT("SpringWait", "{0} наполняется… {1} с"), ObjectName, FMath::CeilToInt(Remaining));
	}
	return Super::GetInteractionPrompt_Implementation(InteractingPawn);
}

void AMythIchorSpring::OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression)
{
	LastUseTime = GetWorld()->GetTimeSeconds();
	if (AMythCharacter* Hero = Cast<AMythCharacter>(InteractingPawn))
	{
		Hero->GetHealth()->Heal(Hero->GetHealth()->MaxHealth);
		Hero->RefillAllAmmo();
		Hero->GetSparkPower()->AddEnergy(50.f);
	}
	if (Progression)
	{
		Progression->Toast(LOCTEXT("SpringUsed", "Ихор восстановил силы и боезапас"), MythPalette::Ichor);
	}
	Pool->SetVisibility(false);
	Glow->SetIntensity(GlowIntensity * 0.1f);
	GetWorldTimerManager().SetTimer(RechargeTimer, this, &AMythIchorSpring::Recharge, Cooldown, false);
}

void AMythIchorSpring::Recharge()
{
	Pool->SetVisibility(true);
	Glow->SetIntensity(GlowIntensity);
}

#undef LOCTEXT_NAMESPACE
