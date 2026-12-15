#include "World/Ambient/MythLifeBanner.h"
#include "World/Ambient/MythLifeCommon.h"
#include "World/Ambient/MythLifeLights.h"
#include "World/MythFireSubsystem.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythAudio.h"
#include "Core/MythFx.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace MythBannerLocal
{
	struct FPantheonLook
	{
		FLinearColor Field;
		FLinearColor Trim;
		FLinearColor Emblem;
		/** Number of rays of the emblem drawn by M_MythBanner (sun, star, triskele, ...). */
		float Rays;
	};

	FPantheonLook Look(uint8 Pantheon)
	{
		switch (Pantheon)
		{
		case 1: // Mesopotamian: lapis lazuli and gold, an eight-pointed star.
			return { FLinearColor(0.035f, 0.07f, 0.36f), FLinearColor(0.85f, 0.6f, 0.18f), FLinearColor(0.95f, 0.72f, 0.25f), 8.f };
		case 2: // Norse: blood red with a black border, a bone-white three-armed whirl.
			return { FLinearColor(0.34f, 0.028f, 0.02f), FLinearColor(0.025f, 0.022f, 0.02f), FLinearColor(0.62f, 0.55f, 0.4f), 3.f };
		case 3: // Slavic: bleached linen with red embroidery, a six-petalled thunder sign.
			return { FLinearColor(0.78f, 0.75f, 0.66f), FLinearColor(0.5f, 0.035f, 0.025f), FLinearColor(0.55f, 0.04f, 0.03f), 6.f };
		case 4: // Egyptian: ochre with turquoise, a twelve-rayed disc.
			return { FLinearColor(0.58f, 0.34f, 0.08f), FLinearColor(0.06f, 0.5f, 0.45f), FLinearColor(0.08f, 0.55f, 0.5f), 12.f };
		default: // Greek: royal purple and gold, a radiant sun.
			return { FLinearColor(0.2f, 0.035f, 0.22f), FLinearColor(0.85f, 0.62f, 0.2f), FLinearColor(0.92f, 0.7f, 0.25f), 16.f };
		}
	}

	const FLinearColor PoleColor(0.2f, 0.12f, 0.06f);
}

// ---------------------------------------------------------------------------
// Banner
// ---------------------------------------------------------------------------

AMythBanner::AMythBanner()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Cloth = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Cloth"));
	Cloth->SetupAttachment(Root);
	Cloth->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Cloth->SetGenerateOverlapEvents(false);
	Cloth->SetCanEverAffectNavigation(false);
	Cloth->bUseAsyncCooking = true;
	Cloth->SetCastShadow(true);
	Cloth->SetCullDistance(12000.f);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(Root);
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldDynamic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	// Hitscan shots and the heroine's fire hit the cloth; bolts fly through it.
	HitBox->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Block);
	HitBox->SetGenerateOverlapEvents(false);
	HitBox->SetCanEverAffectNavigation(false);
}

void AMythBanner::BeginPlay()
{
	Super::BeginPlay();
	Seed = FMath::FRandRange(0.f, 100.f);
	Width = FMath::Max(Width, 20.f);
	Length = FMath::Max(Length, 30.f);
	// Finer grid for long cloths so the waves stay smooth.
	GridColumns = FMath::Clamp(FMath::RoundToInt(Width / 30.f), 4, 10);
	GridRows = FMath::Clamp(FMath::RoundToInt(Length / 30.f), 6, 16);

	HitBox->SetBoxExtent(FVector(6.f, Width * 0.5f, Length * 0.5f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, -Length * 0.5f));

	ApplyLook();
	BuildCloth();
	BuildPole();

	if (UMythLifeLightManager* LifeManager = UMythLifeLightManager::Get(this))
	{
		Manager = LifeManager;
		LifeManager->RegisterBanner(this);
	}
	UpdateTickRate();
}

void AMythBanner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UMythLifeLightManager* LifeManager = Manager.Get())
	{
		LifeManager->UnregisterBanner(this);
	}
	if (AMythFlame* Flame = BurnFlame.Get())
	{
		Flame->Extinguish(0.3f);
	}
	Super::EndPlay(EndPlayReason);
}

void AMythBanner::ApplyLook()
{
	const MythBannerLocal::FPantheonLook Look = MythBannerLocal::Look(Pantheon);
	UMaterialInterface* BannerMaterial = MythLifeUtil::LifeMaterial(TEXT("M_MythBanner"));
	UMaterialInstanceDynamic* BannerMID = BannerMaterial ? UMaterialInstanceDynamic::Create(BannerMaterial, this) : nullptr;
	if (BannerMID)
	{
		bGpuWave = true;
		ClothMaterial = BannerMID;
		ClothMaterial->SetVectorParameterValue(TEXT("FieldColor"), Look.Field);
		ClothMaterial->SetVectorParameterValue(TEXT("TrimColor"), Look.Trim);
		ClothMaterial->SetVectorParameterValue(TEXT("EmblemColor"), Look.Emblem);
		ClothMaterial->SetScalarParameterValue(TEXT("Rays"), Look.Rays);
		ClothMaterial->SetScalarParameterValue(TEXT("Pattern"), static_cast<float>(Pantheon));
		ClothMaterial->SetScalarParameterValue(TEXT("Aspect"), Width / Length);
		ClothMaterial->SetScalarParameterValue(TEXT("ClothLength"), Length);
		ClothMaterial->SetScalarParameterValue(TEXT("WaveAmplitude"), FMath::Clamp(Length * 0.06f, 6.f, 30.f));
		ClothMaterial->SetScalarParameterValue(TEXT("WaveFrequency"), FMath::Max(Length / 160.f, 1.f));
		ClothMaterial->SetScalarParameterValue(TEXT("WindExposure"), WindExposure);
		ClothMaterial->SetScalarParameterValue(TEXT("Flutter"), Flutter);
		ClothMaterial->SetScalarParameterValue(TEXT("Burn"), 0.f);
		ClothMaterial->SetScalarParameterValue(TEXT("Seed"), Seed);
	}
	else
	{
		// No cloth material: lit, tinted surface (never black), waved on the CPU, burnt by shrinking.
		bGpuWave = false;
		// Dyed cloth still reads in shade: keep the albedo out of the near-black range.
		const FLinearColor Dyed(FMath::Max(Look.Field.R, 0.05f), FMath::Max(Look.Field.G, 0.05f), FMath::Max(Look.Field.B, 0.05f), 1.f);
		ClothMaterial = MythVisuals::MakeSurface(this, EMythSurface::Plain, Dyed);
		FallbackTint = Dyed;
		if (ClothMaterial)
		{
			// MakeSurface may hand back a textured master whose "Color" is a tint relative to the
			// texture: remember what it set so the burn darkens that value, not an absolute colour.
			FLinearColor Current;
			if (ClothMaterial->GetVectorParameterValue(FName(TEXT("Color")), Current) && Current.R + Current.G + Current.B > 0.03f)
			{
				FallbackTint = Current;
			}
		}
	}
}

void AMythBanner::BuildCloth()
{
	const int32 Cols = GridColumns + 1;
	const int32 Rows = GridRows + 1;
	ClothVertexCount = Cols * Rows;
	// Without the two-sided material the back side is real geometry (a duplicated, flipped sheet).
	const int32 Sheets = bGpuWave ? 1 : 2;

	RestVertices.Reset();
	Normals.Reset();
	UVs.Reset();
	Colors.Reset();
	TArray<int32> Triangles;
	TArray<FProcMeshTangent> Tangents;

	for (int32 Sheet = 0; Sheet < Sheets; ++Sheet)
	{
		const float NormalSign = Sheet == 0 ? 1.f : -1.f;
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			const float V = static_cast<float>(Row) / GridRows;
			for (int32 Col = 0; Col < Cols; ++Col)
			{
				const float U = static_cast<float>(Col) / GridColumns;
				RestVertices.Add(FVector(0.f, (U - 0.5f) * Width, -V * Length));
				Normals.Add(FVector(NormalSign, 0.f, 0.f));
				UVs.Add(FVector2D(U, V));
				Colors.Add(FLinearColor::White);
				Tangents.Add(FProcMeshTangent(0.f, 1.f, 0.f));
			}
		}
		const int32 Base = Sheet * ClothVertexCount;
		for (int32 Row = 0; Row < GridRows; ++Row)
		{
			for (int32 Col = 0; Col < GridColumns; ++Col)
			{
				const int32 A = Base + Row * Cols + Col;
				const int32 B = A + 1;
				const int32 C = A + Cols;
				const int32 D = C + 1;
				// Unreal's front face is the one whose normal is (V2 - V0) x (V1 - V0) (same order as
				// UKismetProceduralMeshLibrary::GenerateBoxMesh). The winding must agree with the
				// supplied normals: when it did not, the sheet was lit from behind and the two-sided
				// material flipped the normal away from the viewer, so the banner rendered black.
				if (Sheet == 0)
				{
					Triangles.Append({ A, B, C, B, D, C }); // faces +X, matches Normal (+1, 0, 0)
				}
				else
				{
					Triangles.Append({ A, C, B, B, C, D }); // faces -X, matches Normal (-1, 0, 0)
				}
			}
		}
	}
	Vertices = RestVertices;
	Cloth->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, Colors, Tangents, false);
	if (ClothMaterial)
	{
		Cloth->SetMaterial(0, ClothMaterial);
	}
	// The GPU waves move the cloth out of its flat bounds.
	Cloth->SetBoundsScale(bGpuWave ? 2.f : 1.2f);
}

void AMythBanner::BuildPole()
{
	const FLinearColor Wood = MythBannerLocal::PoleColor;
	const FLinearColor Gold = MythBannerLocal::Look(Pantheon).Trim;
	if (bPole)
	{
		// Cross bar with two finials, a cord to the top of the post when free-standing.
		if (UStaticMeshComponent* Bar = MythLifeUtil::AddPart(this, Root, MythVisuals::Cylinder(), FVector(0.f, 0.f, 3.f), FVector(6.f, 6.f, Width + 24.f), FRotator(0.f, 0.f, 90.f), EMythSurface::Wood, Wood))
		{
			PoleParts.Add(Bar);
		}
		for (const float Side : { -1.f, 1.f })
		{
			if (UStaticMeshComponent* Finial = MythLifeUtil::AddPart(this, Root, MythVisuals::Sphere(), FVector(0.f, Side * (Width * 0.5f + 14.f), 3.f), FVector(9.f), FRotator::ZeroRotator, EMythSurface::Bronze, Gold * 0.8f))
			{
				PoleParts.Add(Finial);
			}
		}
	}
	if (bFreeStanding)
	{
		const float Height = FMath::Max(PostHeight, 50.f);
		// The post stands behind the cloth and rises a little above the bar, crowned by a finial.
		if (UStaticMeshComponent* Post = MythLifeUtil::AddPart(this, Root, MythVisuals::Cylinder(), FVector(-6.f, 0.f, -Height * 0.5f + 20.f), FVector(9.f, 9.f, Height + 40.f), FRotator::ZeroRotator, EMythSurface::Wood, Wood))
		{
			PoleParts.Add(Post);
		}
		if (UStaticMeshComponent* Crown = MythLifeUtil::AddPart(this, Root, MythVisuals::Cone(), FVector(-6.f, 0.f, 48.f), FVector(14.f, 14.f, 22.f), FRotator::ZeroRotator, EMythSurface::Bronze, Gold * 0.8f))
		{
			PoleParts.Add(Crown);
		}
		if (UStaticMeshComponent* Foot = MythLifeUtil::AddPart(this, Root, MythVisuals::Cylinder(), FVector(-6.f, 0.f, -Height + 10.f), FVector(40.f, 40.f, 20.f), FRotator::ZeroRotator, EMythSurface::Stone, MythPalette::MarbleDark))
		{
			PoleParts.Add(Foot);
		}
	}
}

FVector AMythBanner::GetClothCenter() const
{
	return GetActorLocation() - GetActorUpVector() * (Length * 0.5f);
}

void AMythBanner::Disturb(float Amount)
{
	Flutter = FMath::Clamp(Flutter + Amount * 2.f, 1.f, 3.5f);
	// Respond right away even if the cloth was idling at the slow rate.
	SetActorTickInterval(bGpuWave ? 0.1f : 0.05f);
	AppliedTickInterval = -1.f;
}

void AMythBanner::Ignite(AController* InInstigator)
{
	if (bBurning || bBurnt)
	{
		return;
	}
	bBurning = true;
	// Burn is kept: a banner the rain put out goes on burning from its charred edge.
	BurnInstigator = InInstigator;
	// In the rain the flame still catches, but only for about half a second.
	RainCheckTimer = 0.6f;
	Flutter = FMath::Max(Flutter, 2.f);
	// Fire climbs from the bottom hem.
	const FVector Hem = GetActorLocation() - GetActorUpVector() * (Length * 0.92f);
	BurnFlame = AMythFlame::Spawn(GetWorld(), Hem, FMath::Clamp(Width * 0.35f, 25.f, 60.f), true);
	UMythAudioSubsystem::PlayAt(this, TEXT("FireIgnite"), Hem, 0.8f, 1.1f);
	SetActorTickInterval(0.f);
	AppliedTickInterval = 0.f;
}

void AMythBanner::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bBurnt)
	{
		SetActorTickEnabled(false);
		return;
	}
	Time += DeltaSeconds;
	Flutter = FMath::FInterpTo(Flutter, 1.f, DeltaSeconds, 0.8f);

	if (bBurning)
	{
		UpdateBurn(DeltaSeconds);
		if (bBurnt)
		{
			return;
		}
	}

	RateTimer -= DeltaSeconds;
	if (RateTimer <= 0.f)
	{
		RateTimer = 0.25f;
		UpdateTickRate();
	}

	if (bGpuWave)
	{
		if (ClothMaterial)
		{
			ClothMaterial->SetScalarParameterValue(TEXT("Flutter"), Flutter);
		}
	}
	else if (bNear || bBurning)
	{
		UpdateCpuWave(DeltaSeconds);
	}
}

void AMythBanner::UpdateTickRate()
{
	FVector View;
	float Distance = 0.f;
	if (const UMythLifeLightManager* LifeManager = Manager.Get())
	{
		if (LifeManager->GetCachedViewLocation(View))
		{
			Distance = FVector::Dist(View, GetClothCenter());
		}
	}
	else if (MythLifeUtil::GetViewLocation(GetWorld(), View))
	{
		Distance = FVector::Dist(View, GetClothCenter());
	}
	bNear = Distance < 2500.f;

	float Interval;
	if (bBurning)
	{
		Interval = 0.f;
	}
	else if (bGpuWave)
	{
		// The GPU does the waving; only the flutter decay is ours.
		Interval = Flutter > 1.05f && Distance < 4000.f ? 0.1f : 0.5f;
	}
	else
	{
		Interval = bNear ? 0.05f : (Distance < 4000.f ? 0.25f : 1.f);
	}
	if (Interval != AppliedTickInterval)
	{
		AppliedTickInterval = Interval;
		SetActorTickInterval(Interval);
	}
}

void AMythBanner::UpdateCpuWave(float DeltaSeconds)
{
	CpuAccumulator += DeltaSeconds;
	if (CpuAccumulator < 0.045f && !bBurning)
	{
		return;
	}
	CpuAccumulator = 0.f;

	FMythLifeWeather Weather;
	if (const UMythLifeLightManager* LifeManager = Manager.Get())
	{
		Weather = LifeManager->GetWeather();
	}
	const FVector Forward = GetActorForwardVector();
	const float WindAcross = FVector::DotProduct(FVector(Weather.Wind.X, Weather.Wind.Y, 0.f), Forward);
	const float Strength = (0.35f + Weather.WindStrength) * WindExposure * Flutter;
	const float Amplitude = FMath::Clamp(Length * 0.05f, 5.f, 25.f) * Strength;
	const float Frequency = FMath::Max(Length / 160.f, 1.f) * 2.f * PI;
	const float Speed = 3.f + 2.f * Weather.WindStrength;
	const int32 Cols = GridColumns + 1;

	for (int32 Index = 0; Index < ClothVertexCount; ++Index)
	{
		const FVector2D& UV = UVs[Index];
		// Offset grows with distance from the pole; the free hem whips the most.
		const float Reach = UV.Y * UV.Y * 0.7f + UV.Y * 0.3f;
		const float Wave = FMath::Sin(Time * Speed - UV.Y * Frequency + UV.X * 1.7f + Seed)
			+ 0.35f * FMath::Sin(Time * Speed * 2.3f - UV.Y * Frequency * 2.f + Seed * 1.3f);
		FVector Vertex = RestVertices[Index];
		Vertex.X = Wave * Amplitude * Reach + WindAcross * Reach * Length * 0.12f * WindExposure;
		Vertices[Index] = Vertex;
	}
	// Normals from the neighbours (cheap central differences).
	for (int32 Index = 0; Index < ClothVertexCount; ++Index)
	{
		const int32 Row = Index / Cols;
		const int32 Col = Index % Cols;
		const int32 Left = Row * Cols + FMath::Max(Col - 1, 0);
		const int32 Right = Row * Cols + FMath::Min(Col + 1, GridColumns);
		const int32 Up = FMath::Max(Row - 1, 0) * Cols + Col;
		const int32 Down = FMath::Min(Row + 1, GridRows) * Cols + Col;
		const FVector AcrossY = Vertices[Right] - Vertices[Left];
		const FVector AlongZ = Vertices[Up] - Vertices[Down];
		FVector Normal = FVector::CrossProduct(AcrossY, AlongZ).GetSafeNormal();
		if (Normal.X < 0.f)
		{
			Normal = -Normal;
		}
		Normals[Index] = Normal.IsNearlyZero() ? FVector::ForwardVector : Normal;
	}
	// Mirror onto the back sheet.
	if (Vertices.Num() >= ClothVertexCount * 2)
	{
		for (int32 Index = 0; Index < ClothVertexCount; ++Index)
		{
			Vertices[ClothVertexCount + Index] = Vertices[Index];
			Normals[ClothVertexCount + Index] = -Normals[Index];
		}
	}
	Cloth->UpdateMeshSection_LinearColor(0, Vertices, Normals, UVs, Colors, TArray<FProcMeshTangent>());
}

void AMythBanner::UpdateBurn(float DeltaSeconds)
{
	RainCheckTimer -= DeltaSeconds;
	if (RainCheckTimer <= 0.f)
	{
		RainCheckTimer = 0.5f;
		UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this);
		if (Fire && Fire->GetRainDouse(GetClothCenter(), this) > 0.f)
		{
			DouseBurn();
			return;
		}
	}
	Burn = FMath::Clamp(Burn + DeltaSeconds / FMath::Max(BurnDuration, 0.5f), 0.f, 1.f);

	if (bGpuWave && ClothMaterial)
	{
		ClothMaterial->SetScalarParameterValue(TEXT("Burn"), Burn);
		ClothMaterial->SetScalarParameterValue(TEXT("Flutter"), Flutter);
	}
	else if (Cloth)
	{
		// Fallback: the cloth shrinks toward the pole and chars.
		Cloth->SetRelativeScale3D(FVector(1.f, 1.f, FMath::Max(1.f - Burn, 0.02f)));
		if (ClothMaterial)
		{
			// Char toward a dark (never zero) soot tone of the same tint.
			const FLinearColor Charred = FallbackTint * 0.12f + FLinearColor(0.01f, 0.009f, 0.008f, 0.f);
			FLinearColor Tint = FMath::Lerp(FallbackTint, Charred, FMath::Min(Burn * 1.6f, 1.f));
			Tint.A = 1.f;
			ClothMaterial->SetVectorParameterValue(TEXT("Color"), Tint);
		}
	}

	// The flame climbs with the burning edge.
	const FVector Top = GetActorLocation();
	const FVector Up = GetActorUpVector();
	const float EdgeDepth = Length * FMath::Lerp(0.92f, 0.1f, Burn);
	if (AMythFlame* Flame = BurnFlame.Get())
	{
		Flame->SetActorLocation(Top - Up * EdgeDepth);
		Flame->SetSize(FMath::Clamp(Width * 0.35f, 25.f, 60.f) * (0.8f + 0.6f * FMath::Sin(Burn * PI)));
	}

	if (!bGroundIgnited && Burn > 0.25f)
	{
		bGroundIgnited = true;
		// Burning scraps fall: dry grass right below catches.
		if (UWorld* World = GetWorld())
		{
			FHitResult Hit;
			const FVector From = Top - Up * Length;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(MythBannerGround), false, this);
			if (World->LineTraceSingleByChannel(Hit, From, From - FVector(0.f, 0.f, 800.f), ECC_Visibility, Params))
			{
				if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
				{
					Fire->IgniteAt(Hit.ImpactPoint, 120.f, BurnInstigator.Get());
				}
			}
		}
	}
	if (!bSpreadDone && Burn > 0.5f)
	{
		bSpreadDone = true;
		// Neighbouring cloth catches (rows of banners go up one after another).
		if (UMythLifeLightManager* LifeManager = Manager.Get())
		{
			TArray<AMythBanner*> Near;
			LifeManager->GetBannersNear(GetClothCenter(), FMath::Max(Width, Length * 0.5f) + 200.f, Near);
			for (AMythBanner* Other : Near)
			{
				if (Other && Other != this)
				{
					Other->Ignite(BurnInstigator.Get());
				}
			}
		}
	}
	if (Burn >= 1.f)
	{
		FinishBurn();
	}
}

void AMythBanner::DouseBurn()
{
	bBurning = false;
	if (AMythFlame* Flame = BurnFlame.Get())
	{
		if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
		{
			Fire->NotifyDoused(Flame->GetActorLocation(), FMath::Clamp(Width * 0.35f, 25.f, 60.f));
		}
		Flame->Extinguish(0.4f);
	}
	BurnFlame.Reset();
	UpdateTickRate();
}

void AMythBanner::FinishBurn()
{
	bBurning = false;
	bBurnt = true;
	if (Cloth)
	{
		Cloth->SetVisibility(false);
		Cloth->SetCastShadow(false);
	}
	if (HitBox)
	{
		HitBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (AMythFlame* Flame = BurnFlame.Get())
	{
		Flame->Extinguish(0.8f);
	}
	BurnFlame.Reset();
	// Glowing scraps drift off the pole.
	AMythLifeEmbers::Spawn(GetWorld(), GetActorLocation() - GetActorUpVector() * 20.f, FVector(4.f, Width * 0.5f, 15.f), 12, 3.f);
	SetActorTickEnabled(false);
}

float AMythBanner::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (bBurnt)
	{
		return Applied;
	}
	const UClass* DamageClass = DamageEvent.DamageTypeClass.Get();
	const bool bFire = DamageClass && (DamageClass->IsChildOf(UMythDamageType_Fire::StaticClass()) || DamageClass->IsChildOf(UMythDamageType_Explosive::StaticClass()));
	const bool bBlast = DamageEvent.IsOfType(FRadialDamageEvent::ClassID);
	if (bFire || (bBlast && DamageAmount >= 15.f))
	{
		Ignite(EventInstigator);
	}
	else
	{
		Disturb(bBlast ? 0.8f : 0.45f);
	}
	return Applied;
}

// ---------------------------------------------------------------------------
// Embers
// ---------------------------------------------------------------------------

AMythLifeEmbers::AMythLifeEmbers()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

AMythLifeEmbers* AMythLifeEmbers::Spawn(UWorld* World, const FVector& Location, const FVector& Extent, int32 Count, float InLifetime)
{
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMythLifeEmbers* Embers = World->SpawnActor<AMythLifeEmbers>(AMythLifeEmbers::StaticClass(), FTransform(Location), Params);
	if (!Embers)
	{
		return nullptr;
	}
	Embers->Lifetime = FMath::Max(InLifetime, 0.3f);
	FVector2D Wind(0.3f, 0.1f);
	if (const UMythLifeLightManager* LifeManager = UMythLifeLightManager::Get(World))
	{
		Wind = LifeManager->GetWeather().Wind;
	}
	UMaterialInstanceDynamic* Glow = MythVisuals::MakeSurface(Embers, EMythSurface::Glow, MythPalette::Ember * 8.f);
	const int32 Total = FMath::Clamp(Count, 1, 24);
	for (int32 Index = 0; Index < Total; ++Index)
	{
		const FVector Offset(FMath::FRandRange(-Extent.X, Extent.X), FMath::FRandRange(-Extent.Y, Extent.Y), FMath::FRandRange(-Extent.Z, Extent.Z));
		const float Size = FMath::FRandRange(1.5f, 3.5f);
		UStaticMeshComponent* Spark = MythLifeUtil::AddPart(Embers, Embers->Root, MythVisuals::Sphere(), Offset, FVector(Size), FRotator::ZeroRotator, EMythSurface::Glow, MythPalette::Ember * 8.f, false);
		if (!Spark)
		{
			continue;
		}
		if (Glow)
		{
			Spark->SetMaterial(0, Glow);
		}
		Embers->Sparks.Add(Spark);
		Embers->Sizes.Add(Size);
		Embers->Velocities.Add(FVector(Wind.X * 120.f + FMath::FRandRange(-40.f, 40.f), Wind.Y * 120.f + FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(40.f, 140.f)));
	}
	return Embers;
}

void AMythLifeEmbers::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Age >= Lifetime)
	{
		Destroy();
		return;
	}
	const float Fade = 1.f - Age / Lifetime;
	for (int32 Index = 0; Index < Sparks.Num(); ++Index)
	{
		UStaticMeshComponent* Spark = Sparks[Index];
		if (!Spark)
		{
			continue;
		}
		FVector& Velocity = Velocities[Index];
		// Drift and swirl, slowly sinking once they cool.
		Velocity += FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), -30.f) * DeltaSeconds;
		Spark->AddRelativeLocation(Velocity * DeltaSeconds);
		Spark->SetRelativeScale3D(FVector(FMath::Max(Sizes[Index] * Fade, 0.1f) / 100.f));
	}
}
