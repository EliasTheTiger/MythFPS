#include "World/MythBreakable.h"
#include "World/MythIchorPool.h"
#include "World/MythFireSubsystem.h"
#include "World/Dressing/MythDebrisSubsystem.h"
#include "World/Interaction/MythPickup.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Core/MythAudio.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "Perception/AISense_Hearing.h"
#include "TimerManager.h"

namespace MythBreakableLook
{
	const FLinearColor Clay(0.55f, 0.25f, 0.12f);
	const FLinearColor ClayLight(0.66f, 0.42f, 0.26f);
	const FLinearColor Charred(0.06f, 0.05f, 0.045f);

	/** Poly Haven vases used for amphorae and urns (first installed one wins for a given index). */
	const TCHAR* const VaseIds[] = {
		TEXT("antique_ceramic_vase_01"), TEXT("ceramic_vase_01"), TEXT("ceramic_vase_02"),
		TEXT("ceramic_vase_03"), TEXT("ceramic_vase_04"), TEXT("brass_vase_01") };
	constexpr int32 NumVases = UE_ARRAY_COUNT(VaseIds);

	UStaticMesh* PickVase(int32 Index)
	{
		// Try the requested one first, then any other that is installed.
		for (int32 Offset = 0; Offset < NumVases; ++Offset)
		{
			if (UStaticMesh* Mesh = MythVisuals::PropMesh(FName(VaseIds[(Index + Offset) % NumVases])))
			{
				return Mesh;
			}
		}
		return nullptr;
	}

	bool IsOfType(const FDamageEvent& Event, const UClass* Base)
	{
		return Event.DamageTypeClass && Base && Event.DamageTypeClass->IsChildOf(Base);
	}
}

AMythBreakable::AMythBreakable()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Health = CreateDefaultSubobject<UMythHealthComponent>(TEXT("Health"));
}

float AMythBreakable::GetEffectiveHeight() const
{
	if (Height > 0.f)
	{
		return Height;
	}
	switch (Kind)
	{
	case EMythBreakableKind::Column:      return 500.f;
	case EMythBreakableKind::Statue:      return 300.f;
	case EMythBreakableKind::WallSection: return 200.f;
	case EMythBreakableKind::Barricade:   return 160.f;
	default:                              return 100.f;
	}
}

float AMythBreakable::GetEffectiveWidth() const
{
	if (Width > 0.f)
	{
		return Width;
	}
	return Kind == EMythBreakableKind::Barricade ? 300.f : 400.f;
}

FLinearColor AMythBreakable::GetStoneTint(const FLinearColor& Default) const
{
	return Tint.Equals(FLinearColor::Black) ? Default : Tint;
}

int32 AMythBreakable::GetPlankCount() const
{
	return FMath::Clamp(FMath::RoundToInt(GetEffectiveHeight() / 27.f), 3, 9);
}

void AMythBreakable::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	switch (Kind)
	{
	case EMythBreakableKind::Column:
		Health->MaxHealth = 220.f;
		Health->RequiredDamageType = UMythDamageType_Explosive::StaticClass();
		break;
	case EMythBreakableKind::Amphora:
		Health->MaxHealth = 8.f;
		Health->RequiredDamageType = nullptr;
		break;
	case EMythBreakableKind::Crate:
		Health->MaxHealth = 45.f;
		Health->RequiredDamageType = nullptr;
		break;
	case EMythBreakableKind::Statue:
		Health->MaxHealth = 90.f;
		Health->RequiredDamageType = nullptr;
		break;
	case EMythBreakableKind::Barricade:
		Health->MaxHealth = GetPlankCount() * 20.f;
		Health->RequiredDamageType = nullptr;
		break;
	case EMythBreakableKind::Brazier:
		Health->MaxHealth = 20.f;
		Health->RequiredDamageType = nullptr;
		break;
	case EMythBreakableKind::WallSection:
	case EMythBreakableKind::UrnCluster:
		// Break locally (block by block, urn by urn): the health pool never empties,
		// it only marks the actor as damageable for melee and explosions.
		Health->MaxHealth = 1000000.f;
		Health->RequiredDamageType = nullptr;
		break;
	}
}

void AMythBreakable::BeginPlay()
{
	Super::BeginPlay();
	BuildPieces();
	Health->OnDeath.AddDynamic(this, &AMythBreakable::HandleBroken);
	Health->OnHealthChanged.AddDynamic(this, &AMythBreakable::HandleHealthChanged);
	// Health only ticks for burning: off until a barricade catches fire (dozens of props, zero ticks).
	Health->SetComponentTickEnabled(false);

	if (Kind == EMythBreakableKind::Barricade)
	{
		if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
		{
			Fire->RegisterFlammable(this);
		}
	}
	if (Kind == EMythBreakableKind::Brazier)
	{
		Flame = AMythFlame::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 128.f), 30.f, false);
		if (Flame)
		{
			// The flame material animates itself; the actor only breathes its size.
			Flame->SetActorTickInterval(0.05f);
		}
	}
}

void AMythBreakable::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Kind == EMythBreakableKind::Barricade)
	{
		if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
		{
			Fire->UnregisterFlammable(this);
		}
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BurnTimer);
		World->GetTimerManager().ClearTimer(CoalTimer);
	}
	if (Flame)
	{
		Flame->Extinguish(0.3f);
		Flame = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

UStaticMeshComponent* AMythBreakable::AddPiece(UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FRotator& Rotation)
{
	UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this);
	Piece->SetStaticMesh(Mesh);
	Piece->SetupAttachment(Root);
	Piece->SetRelativeTransform(FTransform(Rotation, Location, Scale));
	Piece->SetCollisionProfileName(TEXT("BlockAll"));
	// Dynamic object type so radial damage (explosions) finds the intact prop.
	Piece->SetCollisionObjectType(ECC_WorldDynamic);
	// Draw distance by size: big ruins stay visible, small pottery fades early.
	float Cull = 9000.f;
	switch (Kind)
	{
	case EMythBreakableKind::Column:      Cull = 30000.f; break;
	case EMythBreakableKind::WallSection:
	case EMythBreakableKind::Statue:      Cull = 18000.f; break;
	case EMythBreakableKind::Barricade:
	case EMythBreakableKind::Brazier:     Cull = 12000.f; break;
	default:                              Cull = 8000.f; break;
	}
	Piece->SetCullDistance(Cull);
	Piece->RegisterComponent();
	AddInstanceComponent(Piece);
	Pieces.Add(Piece);
	return Piece;
}

UStaticMeshComponent* AMythBreakable::AddPropPiece(UStaticMesh* Mesh, const FVector& Location, float TargetHeight, float Yaw)
{
	if (!Mesh)
	{
		return nullptr;
	}
	// Poly Haven props are real-world size with the pivot near the base: use the bounds
	// to stand the prop on the ground and scale it to the wanted height.
	const FBoxSphereBounds Bounds = Mesh->GetBounds();
	const float MeshHeight = FMath::Max(Bounds.BoxExtent.Z * 2.f, 1.f);
	const float S = TargetHeight > 0.f ? FMath::Clamp(TargetHeight / MeshHeight, 0.05f, 20.f) : 1.f;
	const FRotator Rotation(0.f, Yaw, 0.f);
	const FVector Offset(-Bounds.Origin.X * S, -Bounds.Origin.Y * S, -(Bounds.Origin.Z - Bounds.BoxExtent.Z) * S);
	UStaticMeshComponent* Piece = AddPiece(Mesh, Location + Rotation.RotateVector(Offset), FVector(S), Rotation);
	PropPieces.Add(Piece);
	return Piece;
}

// ---------------------------------------------------------------------------
// Building
// ---------------------------------------------------------------------------

void AMythBreakable::BuildPieces()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;

	switch (Kind)
	{
	case EMythBreakableKind::Column:      BuildColumn(); break;
	case EMythBreakableKind::Amphora:     BuildAmphora(); break;
	case EMythBreakableKind::Crate:       BuildCrate(); break;
	case EMythBreakableKind::Statue:      BuildStatue(); break;
	case EMythBreakableKind::WallSection: BuildWallSection(); break;
	case EMythBreakableKind::Barricade:   BuildBarricade(); break;
	case EMythBreakableKind::Brazier:     BuildBrazier(); break;
	case EMythBreakableKind::UrnCluster:  BuildUrnCluster(); break;
	}
}

void AMythBreakable::BuildColumn()
{
	// Plinth, drums and a capital: each drum falls separately.
	const float ColumnHeight = GetEffectiveHeight();
	const float Diameter = Radius * 2.f;
	if (UStaticMesh* DrumMesh = MythVisuals::ArtMesh(TEXT("SM_ColumnShaft")))
	{
		const float S = Radius / 50.f;
		UStaticMeshComponent* Base = AddPiece(MythVisuals::ArtMesh(TEXT("SM_ColumnBase")), FVector::ZeroVector, FVector(S));
		MythVisuals::Paint(Base, EMythSurface::Marble, MythPalette::Marble * 0.85f);
		const int32 Drums = FMath::Max(2, FMath::RoundToInt(ColumnHeight / 110.f));
		const float DrumHeight = ColumnHeight / Drums;
		for (int32 Index = 0; Index < Drums; ++Index)
		{
			UStaticMeshComponent* Drum = AddPiece(DrumMesh, FVector(0.f, 0.f, 26.f * S + DrumHeight * Index), FVector(S, S, (DrumHeight - 1.5f) / 100.f), FRotator(0.f, Index * 17.f, 0.f));
			// The lowest drum of an old column is mossy where rain runs off.
			const EMythSurface Surface = Index == 0 && MythVisuals::SurfaceVariant(GetActorLocation(), 3) == 0 ? EMythSurface::Moss : EMythSurface::Marble;
			MythVisuals::Paint(Drum, Surface, MythPalette::Marble * (0.94f + 0.03f * (Index % 3)));
		}
		const float Top = 26.f * S + ColumnHeight;
		UStaticMeshComponent* Echinus = AddPiece(MythVisuals::ArtMesh(TEXT("SM_CapitalEchinus")), FVector(0.f, 0.f, Top), FVector(S));
		MythVisuals::Paint(Echinus, EMythSurface::Marble, MythPalette::Marble * 0.95f);
		UStaticMeshComponent* Abacus = AddPiece(MythVisuals::ArtMesh(TEXT("SM_CapitalAbacus")), FVector(0.f, 0.f, Top + 41.f * S), FVector(S));
		MythVisuals::Paint(Abacus, EMythSurface::Marble, MythPalette::Marble * 0.9f);
		return;
	}
	UStaticMeshComponent* Plinth = AddPiece(MythVisuals::Cube(), FVector(0.f, 0.f, 15.f), FVector(Diameter * 1.3f / 100.f, Diameter * 1.3f / 100.f, 0.3f));
	MythVisuals::Paint(Plinth, EMythSurface::Marble, MythPalette::Marble * 0.85f);
	const int32 Drums = FMath::Max(2, FMath::RoundToInt(ColumnHeight / 110.f));
	const float DrumHeight = ColumnHeight / Drums;
	for (int32 Index = 0; Index < Drums; ++Index)
	{
		const FRotator Twist(0.f, Index * 17.f, 0.f);
		UStaticMeshComponent* Drum = AddPiece(MythVisuals::Cylinder(), FVector(0.f, 0.f, 30.f + DrumHeight * (Index + 0.5f)), FVector(Diameter / 100.f, Diameter / 100.f, (DrumHeight - 3.f) / 100.f), Twist);
		MythVisuals::Paint(Drum, EMythSurface::Marble, MythPalette::Marble);
	}
	UStaticMeshComponent* Capital = AddPiece(MythVisuals::Cube(), FVector(0.f, 0.f, 30.f + ColumnHeight + 15.f), FVector(Diameter * 1.4f / 100.f, Diameter * 1.4f / 100.f, 0.3f));
	MythVisuals::Paint(Capital, EMythSurface::Marble, MythPalette::Marble * 0.9f);
}

void AMythBreakable::BuildAmphora()
{
	using namespace MythBreakableLook;
	const float Yaw = FMath::FRandRange(0.f, 360.f);
	if (UStaticMesh* Vase = PickVase(Seed))
	{
		AddPropPiece(Vase, FVector::ZeroVector, 90.f, Yaw);
		return;
	}
	if (UStaticMesh* AmphoraMesh = MythVisuals::ArtMesh(TEXT("SM_Amphora")))
	{
		UStaticMeshComponent* Jar = AddPiece(AmphoraMesh, FVector::ZeroVector, FVector(1.f), FRotator(0.f, Yaw, 0.f));
		MythVisuals::Paint(Jar, EMythSurface::Stone, Clay);
		return;
	}
	UStaticMeshComponent* Body = AddPiece(MythVisuals::Sphere(), FVector(0.f, 0.f, 45.f), FVector(0.6f, 0.6f, 0.85f));
	MythVisuals::Paint(Body, EMythSurface::Stone, Clay);
	UStaticMeshComponent* Neck = AddPiece(MythVisuals::Cylinder(), FVector(0.f, 0.f, 92.f), FVector(0.22f, 0.22f, 0.25f));
	MythVisuals::Paint(Neck, EMythSurface::Stone, Clay * 0.9f);
	UStaticMeshComponent* Band = AddPiece(MythVisuals::Cylinder(), FVector(0.f, 0.f, 50.f), FVector(0.62f, 0.62f, 0.06f));
	MythVisuals::Paint(Band, EMythSurface::Plain, MythPalette::Soot);
}

void AMythBreakable::BuildCrate()
{
	const FName CrateId = (Seed % 2) ? FName(TEXT("wooden_crate_02")) : FName(TEXT("wooden_crate_01"));
	UStaticMesh* CrateMesh = MythVisuals::PropMesh(CrateId);
	if (!CrateMesh)
	{
		CrateMesh = MythVisuals::PropMesh((Seed % 2) ? FName(TEXT("wooden_crate_01")) : FName(TEXT("wooden_crate_02")));
	}
	if (CrateMesh)
	{
		AddPropPiece(CrateMesh, FVector::ZeroVector, 95.f, 0.f);
		return;
	}
	AddCratePlanks();
}

void AMythBreakable::AddCratePlanks()
{
	for (int32 Index = 0; Index < 4; ++Index)
	{
		UStaticMeshComponent* Plank = AddPiece(MythVisuals::Cube(), FVector(0.f, 0.f, 12.f + Index * 25.f), FVector(1.f, 1.f, 0.23f), FRotator(0.f, Index % 2 ? 0.f : 90.f, 0.f));
		MythVisuals::Paint(Plank, EMythSurface::Wood, MythPalette::Wood);
	}
	UStaticMeshComponent* Strap = AddPiece(MythVisuals::Cube(), FVector(0.f, 0.f, 50.f), FVector(1.02f, 0.12f, 1.02f));
	MythVisuals::Paint(Strap, EMythSurface::RustMetal, MythPalette::Bronze);
}

void AMythBreakable::BuildStatue()
{
	const FLinearColor Stone = GetStoneTint(MythPalette::Marble);
	const float TotalHeight = GetEffectiveHeight();

	UStaticMesh* Figure = MythVisuals::PropMesh(TEXT("gothic_statue"));
	UStaticMesh* Bust = MythVisuals::PropMesh(TEXT("marble_bust_01"));
	bBust = Bust && (!Figure || Seed % 3 == 2);

	// Plinth: a chipped ashlar (or a box), mossy at the foot on old statues.
	const float PlinthHeight = bBust ? 125.f : 80.f;
	UStaticMesh* BlockMesh = MythVisuals::ArtMesh(TEXT("SM_BlockChipped"));
	UStaticMeshComponent* Plinth = BlockMesh
		? AddPiece(BlockMesh, FVector(0.f, 0.f, PlinthHeight * 0.5f), FVector(1.05f, 1.05f, PlinthHeight / 104.f))
		: AddPiece(MythVisuals::Cube(), FVector(0.f, 0.f, PlinthHeight * 0.5f), FVector(1.1f, 1.1f, PlinthHeight / 100.f));
	MythVisuals::Paint(Plinth, MythVisuals::SurfaceVariant(GetActorLocation(), 2) == 0 ? EMythSurface::Moss : EMythSurface::Marble, Stone * 0.82f);
	AnchoredPieces = 1;

	FigureBottom = PlinthHeight;
	FigureHeight = bBust ? 75.f : FMath::Max(TotalHeight - PlinthHeight, 80.f);
	if (bBust)
	{
		AddPropPiece(Bust, FVector(0.f, 0.f, FigureBottom), FigureHeight, 0.f);
		return;
	}
	if (Figure)
	{
		AddPropPiece(Figure, FVector(0.f, 0.f, FigureBottom), FigureHeight, 0.f);
		return;
	}
	AddStatueChunks();
}

void AMythBreakable::AddStatueChunks()
{
	// Primitive figure (also the chunks a Poly Haven statue breaks into): legs, torso, arms, head.
	const FLinearColor Stone = GetStoneTint(MythPalette::Marble);
	const float Zb = FigureBottom;
	const float Fh = FigureHeight;
	auto Chunk = [this, &Stone](UStaticMesh* Mesh, const FVector& Location, const FVector& SizeCm, const FRotator& Rotation)
	{
		UStaticMeshComponent* Piece = AddPiece(Mesh, Location, SizeCm / 100.f, Rotation);
		MythVisuals::Paint(Piece, EMythSurface::Marble, Stone * FMath::FRandRange(0.92f, 1.02f));
		return Piece;
	};
	if (bBust)
	{
		Chunk(MythVisuals::Cube(), FVector(0.f, 0.f, Zb + Fh * 0.22f), FVector(Fh * 0.45f, Fh * 0.8f, Fh * 0.44f), FRotator::ZeroRotator);
		UStaticMeshComponent* Head = Chunk(MythVisuals::Sphere(), FVector(0.f, 0.f, Zb + Fh * 0.7f), FVector(Fh * 0.42f), FRotator::ZeroRotator);
		HeadPiece = Pieces.IndexOfByKey(Head);
		return;
	}
	for (const float Side : { -1.f, 1.f })
	{
		Chunk(MythVisuals::Cylinder(), FVector(0.f, Side * Fh * 0.065f, Zb + Fh * 0.21f), FVector(Fh * 0.11f, Fh * 0.11f, Fh * 0.42f), FRotator(0.f, 0.f, Side * 3.f));
	}
	Chunk(MythVisuals::Cube(), FVector(0.f, 0.f, Zb + Fh * 0.58f), FVector(Fh * 0.15f, Fh * 0.27f, Fh * 0.32f), FRotator::ZeroRotator);
	// One arm hangs, the other is raised as if it once held a spear.
	Chunk(MythVisuals::Cylinder(), FVector(0.f, -Fh * 0.17f, Zb + Fh * 0.55f), FVector(Fh * 0.07f, Fh * 0.07f, Fh * 0.3f), FRotator(0.f, 0.f, -8.f));
	Chunk(MythVisuals::Cylinder(), FVector(Fh * 0.04f, Fh * 0.19f, Zb + Fh * 0.78f), FVector(Fh * 0.07f, Fh * 0.07f, Fh * 0.3f), FRotator(0.f, 0.f, 25.f));
	UStaticMeshComponent* Head = Chunk(MythVisuals::Sphere(), FVector(0.f, 0.f, Zb + Fh * 0.83f), FVector(Fh * 0.13f, Fh * 0.12f, Fh * 0.15f), FRotator::ZeroRotator);
	HeadPiece = Pieces.IndexOfByKey(Head);
}

void AMythBreakable::BuildWallSection()
{
	const float W = GetEffectiveWidth();
	const float H = GetEffectiveHeight();
	const float T = FMath::Max(Thickness, 30.f);
	const FLinearColor Stone = GetStoneTint(FLinearColor(0.42f, 0.39f, 0.35f));
	const EMythSurface Surface = WallSurface == 255 ? EMythSurface::Stone : static_cast<EMythSurface>(WallSurface);
	const FVector Origin = GetActorLocation();
	FRandomStream Random(Seed * 7919 + FMath::RoundToInt(Origin.X * 0.31f) + FMath::RoundToInt(Origin.Y * 0.57f));

	UStaticMesh* BlockMesh = MythVisuals::ArtMesh(TEXT("SM_BlockChipped"));
	const float MeshSize = BlockMesh ? 104.f : 100.f;
	if (!BlockMesh)
	{
		BlockMesh = MythVisuals::Cube();
	}

	const int32 Rows = FMath::Max(2, FMath::RoundToInt(H / 50.f));
	const float Course = H / Rows;
	const int32 Cols = FMath::Max(2, FMath::RoundToInt(W / 100.f));
	const float Len = W / Cols;
	const float RuinSlope = Random.FRandRange(-0.3f, 0.3f); // which end has crumbled more

	TArray<int32> PreviousRow;
	for (int32 Row = 0; Row < Rows; ++Row)
	{
		// Running bond: odd courses start with a half block.
		TArray<FVector2D> Spans;
		float X = -W * 0.5f;
		if (Row % 2 == 1)
		{
			Spans.Add(FVector2D(X, X + Len * 0.5f));
			X += Len * 0.5f;
		}
		while (X < W * 0.5f - 1.f)
		{
			const float Next = FMath::Min(X + Len, W * 0.5f);
			Spans.Add(FVector2D(X, Next));
			X = Next;
		}

		TArray<int32> ThisRow;
		for (const FVector2D& Span : Spans)
		{
			const float Mid = (Span.X + Span.Y) * 0.5f;
			// Ruined top: the upper courses have gaps, more toward one end.
			if (Rows > 2 && Row >= Rows - 2)
			{
				const float Chance = (Row == Rows - 1 ? 0.4f : 0.15f) + RuinSlope * (Mid / W) * 2.f;
				if (Random.FRand() < Chance)
				{
					continue;
				}
			}
			// Every block must rest on something.
			bool bSupported = Row == 0;
			for (const int32 Below : PreviousRow)
			{
				bSupported |= FMath::Min(Units[Below].MaxX, Span.Y) - FMath::Max(Units[Below].MinX, Span.X) > 8.f;
			}
			if (!bSupported)
			{
				continue;
			}
			const FVector Size(Span.Y - Span.X - 2.f, T * Random.FRandRange(0.9f, 1.f), Course - 2.f);
			const FVector Location(Mid, Random.FRandRange(-3.f, 3.f), Course * (Row + 0.5f));
			UStaticMeshComponent* Block = AddPiece(BlockMesh, Location, Size / MeshSize, FRotator(0.f, Random.FRandRange(-1.5f, 1.5f), 0.f));
			// Moss creeps up the lowest course; the rest varies per block.
			EMythSurface BlockSurface = Surface;
			if (Row == 0 && Random.FRand() < 0.35f)
			{
				BlockSurface = EMythSurface::Moss;
			}
			MythVisuals::Paint(Block, BlockSurface, Stone * Random.FRandRange(0.86f, 1.08f));

			FUnit& Unit = Units.AddDefaulted_GetRef();
			Unit.PieceIndices.Add(Pieces.Num() - 1);
			Unit.Row = Row;
			Unit.MinX = Span.X;
			Unit.MaxX = Span.Y;
			Unit.HitPoints = 60.f;
			ThisRow.Add(Units.Num() - 1);
		}
		PreviousRow = ThisRow;
		if (PreviousRow.Num() == 0)
		{
			break;
		}
	}
}

void AMythBreakable::BuildBarricade()
{
	const float W = GetEffectiveWidth();
	const float H = GetEffectiveHeight();
	FRandomStream Random(Seed * 131 + FMath::RoundToInt(GetActorLocation().X + GetActorLocation().Y));

	// Two posts driven into the ground.
	for (const float Side : { -1.f, 1.f })
	{
		UStaticMeshComponent* Post = AddPiece(MythVisuals::Cylinder(), FVector(Side * W * 0.5f, 0.f, (H + 30.f) * 0.5f), FVector(0.22f, 0.22f, (H + 30.f) / 100.f), FRotator(Random.FRandRange(-3.f, 3.f), 0.f, Random.FRandRange(-3.f, 3.f)));
		MythVisuals::Paint(Post, EMythSurface::Bark, MythPalette::Wood * 0.9f);
	}
	// Planks nailed across, uneven like a hasty Guild job; each one is a unit.
	TotalPlanks = GetPlankCount();
	const float Step = H / TotalPlanks;
	for (int32 Index = 0; Index < TotalPlanks; ++Index)
	{
		const float Length = W * Random.FRandRange(1.02f, 1.12f);
		const FVector Location(Random.FRandRange(-12.f, 12.f), (Index % 2 ? 6.f : -6.f), Step * (Index + 0.5f));
		UStaticMeshComponent* Plank = AddPiece(MythVisuals::Cube(), Location, FVector(Length / 100.f, 0.06f, (Step - 4.f) / 100.f), FRotator(0.f, 0.f, 0.f) + FRotator(Random.FRandRange(-4.f, 4.f), 0.f, 0.f));
		MythVisuals::Paint(Plank, EMythSurface::Wood, MythPalette::Wood * Random.FRandRange(0.85f, 1.35f));
		FUnit& Unit = Units.AddDefaulted_GetRef();
		Unit.PieceIndices.Add(Pieces.Num() - 1);
		Unit.Row = Index;
		Unit.MinX = -Length * 0.5f;
		Unit.MaxX = Length * 0.5f;
	}
	// Diagonal brace on the far side (falls with the posts).
	const float Diagonal = FMath::Sqrt(W * W + H * H) * 0.95f;
	UStaticMeshComponent* Brace = AddPiece(MythVisuals::Cube(), FVector(0.f, -14.f, H * 0.5f), FVector(Diagonal / 100.f, 0.05f, 0.16f), FRotator(FMath::RadiansToDegrees(FMath::Atan2(H, W)), 0.f, 0.f));
	MythVisuals::Paint(Brace, EMythSurface::Wood, MythPalette::Wood * 0.8f);
}

void AMythBreakable::BuildBrazier()
{
	// Bronze tripod with a shallow bowl of glowing coals.
	for (int32 Leg = 0; Leg < 3; ++Leg)
	{
		const float Angle = FMath::DegreesToRadians(Leg * 120.f + 30.f);
		const FVector Foot(FMath::Cos(Angle) * 36.f, FMath::Sin(Angle) * 36.f, 0.f);
		const FVector Top(FMath::Cos(Angle) * 14.f, FMath::Sin(Angle) * 14.f, 104.f);
		const FVector Direction = (Top - Foot).GetSafeNormal();
		const float Length = FVector::Dist(Top, Foot);
		UStaticMeshComponent* LegPiece = AddPiece(MythVisuals::Cylinder(), (Top + Foot) * 0.5f, FVector(0.07f, 0.07f, Length / 100.f), FRotationMatrix::MakeFromZ(Direction).Rotator());
		MythVisuals::Paint(LegPiece, EMythSurface::Bronze, MythPalette::Bronze * 0.85f);
	}
	UStaticMeshComponent* Bowl = AddPiece(MythVisuals::Sphere(), FVector(0.f, 0.f, 112.f), FVector(0.9f, 0.9f, 0.38f));
	MythVisuals::Paint(Bowl, EMythSurface::Bronze, MythPalette::Bronze);
	UStaticMeshComponent* Rim = AddPiece(MythVisuals::Cylinder(), FVector(0.f, 0.f, 124.f), FVector(0.92f, 0.92f, 0.04f));
	MythVisuals::Paint(Rim, EMythSurface::Bronze, MythPalette::Patina);
	for (int32 Index = 0; Index < 6; ++Index)
	{
		const float Angle = Index * (2.f * PI / 6.f) + FMath::FRandRange(-0.3f, 0.3f);
		const float R = Index == 0 ? 0.f : FMath::FRandRange(14.f, 26.f);
		UStaticMeshComponent* Coal = AddPiece(MythVisuals::Sphere(), FVector(FMath::Cos(Angle) * R, FMath::Sin(Angle) * R, 127.f), FVector(FMath::FRandRange(0.12f, 0.18f), FMath::FRandRange(0.12f, 0.18f), 0.1f), FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f));
		Coal->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Coal->SetCastShadow(false);
		MythVisuals::Paint(Coal, EMythSurface::Glow, FireColor * 5.f);
		Coals.Add(Coal);
	}
}

void AMythBreakable::BuildUrnCluster()
{
	using namespace MythBreakableLook;
	FRandomStream Random(Seed * 977 + FMath::RoundToInt(GetActorLocation().X * 0.7f - GetActorLocation().Y * 0.3f));
	const int32 Num = FMath::Clamp(Count, 1, 7);
	UStaticMesh* ArtAmphora = MythVisuals::ArtMesh(TEXT("SM_Amphora"));
	for (int32 Index = 0; Index < Num; ++Index)
	{
		const float Angle = Index * (2.f * PI / Num) + Random.FRandRange(-0.4f, 0.4f);
		const float Distance = (Index == 0 && Num > 3) ? 0.f : Random.FRandRange(42.f, 68.f);
		const FVector Location(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, 0.f);
		const float UrnHeight = Random.FRandRange(42.f, 85.f);
		const float Yaw = Random.FRandRange(0.f, 360.f);
		UStaticMeshComponent* Urn = nullptr;
		if (UStaticMesh* Vase = PickVase(Seed + Index))
		{
			Urn = AddPropPiece(Vase, Location, UrnHeight, Yaw);
		}
		else if (ArtAmphora)
		{
			Urn = AddPiece(ArtAmphora, Location, FVector(UrnHeight / 100.f * Random.FRandRange(0.9f, 1.3f), UrnHeight / 100.f * Random.FRandRange(0.9f, 1.3f), UrnHeight / 100.f), FRotator(0.f, Yaw, 0.f));
			MythVisuals::Paint(Urn, EMythSurface::Stone, (Index % 2 ? Clay : ClayLight) * Random.FRandRange(0.8f, 1.1f));
		}
		else
		{
			Urn = AddPiece(MythVisuals::Sphere(), Location + FVector(0.f, 0.f, UrnHeight * 0.5f), FVector(UrnHeight * 0.6f, UrnHeight * 0.6f, UrnHeight) / 100.f);
			MythVisuals::Paint(Urn, EMythSurface::Stone, Clay * Random.FRandRange(0.8f, 1.1f));
		}
		if (Urn)
		{
			Urn->SetCastShadow(UrnHeight > 60.f);
			FUnit& Unit = Units.AddDefaulted_GetRef();
			Unit.PieceIndices.Add(Pieces.Num() - 1);
			Unit.Row = 0;
		}
	}
}

// ---------------------------------------------------------------------------
// Damage
// ---------------------------------------------------------------------------

float AMythBreakable::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	using namespace MythBreakableLook;
	if (bBroken)
	{
		return 0.f;
	}
	FVector HitNormal = FVector::ZeroVector;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		LastHitLocation = Point.HitInfo.ImpactPoint;
		HitNormal = Point.HitInfo.ImpactNormal;
		LastHitStrength = 0.6f;
	}
	else if (DamageEvent.IsOfType(FRadialDamageEvent::ClassID))
	{
		LastHitLocation = static_cast<const FRadialDamageEvent&>(DamageEvent).Origin;
		LastHitStrength = 1.5f;
	}
	else if (DamageCauser)
	{
		LastHitLocation = DamageCauser->GetActorLocation();
		LastHitStrength = 1.f;
	}

	if (Kind == EMythBreakableKind::WallSection || Kind == EMythBreakableKind::UrnCluster)
	{
		return TakeLocalDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	}

	const bool bExplosive = IsOfType(DamageEvent, UMythDamageType_Explosive::StaticClass());
	const bool bMelee = IsOfType(DamageEvent, UMythDamageType_Melee::StaticClass());
	const bool bFire = IsOfType(DamageEvent, UMythDamageType_Fire::StaticClass());
	const bool bBurn = IsOfType(DamageEvent, UMythDamageType_Burn::StaticClass());

	// Shots leave small cracks on intact stone (rate-limited per prop and globally).
	const bool bStone = Kind == EMythBreakableKind::Column || Kind == EMythBreakableKind::Statue;
	if (bStone && !HitNormal.IsNearlyZero())
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - LastChipTime > 0.12)
		{
			LastChipTime = Now;
			UMythDebrisSubsystem::Chip(this, LastHitLocation, HitNormal);
		}
	}

	float Scaled = DamageAmount;
	switch (Kind)
	{
	case EMythBreakableKind::Statue:
		// Marble shrugs off bullets: blows, bolts and blasts break it.
		Scaled *= bExplosive ? 1.5f : (bMelee ? 1.f : (bFire ? 0.f : 0.5f));
		break;
	case EMythBreakableKind::Barricade:
		if (bFire)
		{
			Ignite(EventInstigator);
		}
		Scaled *= bExplosive ? 2.f : (bMelee ? 1.2f : (bBurn ? 1.f : (bFire ? 0.5f : 0.6f)));
		break;
	default:
		break;
	}
	if (Scaled <= 0.f)
	{
		return 0.f;
	}
	return Super::TakeDamage(Scaled, DamageEvent, EventInstigator, DamageCauser);
}

float AMythBreakable::TakeLocalDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	using namespace MythBreakableLook;
	const bool bWall = Kind == EMythBreakableKind::WallSection;
	const bool bExplosive = IsOfType(DamageEvent, UMythDamageType_Explosive::StaticClass());
	const bool bMelee = IsOfType(DamageEvent, UMythDamageType_Melee::StaticClass());
	const bool bFire = IsOfType(DamageEvent, UMythDamageType_Fire::StaticClass());
	int32 Broken = 0;

	if (DamageEvent.IsOfType(FRadialDamageEvent::ClassID))
	{
		const FRadialDamageEvent& Radial = static_cast<const FRadialDamageEvent&>(DamageEvent);
		// Walls only yield to blasts; urns crack from any shockwave (fire bursts included).
		if (bWall && !bExplosive)
		{
			return 0.f;
		}
		const float KnockRadius = bWall ? FMath::Clamp(DamageAmount * 2.5f, 110.f, 260.f) : FMath::Max(Radial.Params.OuterRadius * 0.8f, 150.f);
		for (int32 Index = 0; Index < Units.Num(); ++Index)
		{
			if (!Units[Index].bIntact || Units[Index].PieceIndices.Num() == 0 || !Pieces.IsValidIndex(Units[Index].PieceIndices[0]))
			{
				continue;
			}
			const UStaticMeshComponent* Piece = Pieces[Units[Index].PieceIndices[0]];
			if (!IsValid(Piece))
			{
				continue;
			}
			const float Distance = FVector::Dist(Piece->Bounds.Origin, Radial.Origin);
			if (Distance <= KnockRadius)
			{
				BreakUnit(Index, Radial.Origin, FMath::Lerp(650.f, 300.f, Distance / KnockRadius));
				++Broken;
			}
		}
	}
	else if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		const FHitResult& Hit = Point.HitInfo;
		int32 UnitIndex = FindUnit(Hit.GetComponent());
		if (UnitIndex == INDEX_NONE)
		{
			UnitIndex = FindNearestUnit(Hit.ImpactPoint);
		}
		const FVector From = Hit.ImpactPoint - Point.ShotDirection.GetSafeNormal() * 80.f;
		if (bWall)
		{
			if (!Hit.ImpactNormal.IsNearlyZero())
			{
				const double Now = GetWorld()->GetTimeSeconds();
				if (Now - LastChipTime > 0.1)
				{
					LastChipTime = Now;
					UMythDebrisSubsystem::Chip(this, Hit.ImpactPoint, Hit.ImpactNormal, 20.f);
				}
			}
			if (UnitIndex != INDEX_NONE && !bFire)
			{
				FUnit& Unit = Units[UnitIndex];
				Unit.HitPoints -= DamageAmount * (bExplosive ? 3.f : (bMelee ? 1.f : 0.3f));
				if (Unit.HitPoints <= 0.f)
				{
					BreakUnit(UnitIndex, From, bMelee ? 480.f : 260.f);
					++Broken;
					// A heavy blow (dash ram) takes the neighbouring block too.
					if (bMelee && DamageAmount >= 55.f)
					{
						int32 Neighbour = INDEX_NONE;
						float Best = TNumericLimits<float>::Max();
						for (int32 Index = 0; Index < Units.Num(); ++Index)
						{
							if (Index != UnitIndex && Units[Index].bIntact && Units[Index].Row == Units[UnitIndex].Row)
							{
								const float Gap = FMath::Abs((Units[Index].MinX + Units[Index].MaxX) - (Units[UnitIndex].MinX + Units[UnitIndex].MaxX));
								if (Gap < Best)
								{
									Best = Gap;
									Neighbour = Index;
								}
							}
						}
						if (Neighbour != INDEX_NONE)
						{
							BreakUnit(Neighbour, From, 420.f);
							++Broken;
						}
					}
				}
			}
		}
		else if (UnitIndex != INDEX_NONE && DamageAmount > 0.f)
		{
			BreakUnit(UnitIndex, From, 300.f);
			++Broken;
			if (bMelee)
			{
				// A swing sweeps the urns standing right beside the struck one.
				const FVector Struck = Hit.ImpactPoint;
				for (int32 Index = 0; Index < Units.Num(); ++Index)
				{
					const UStaticMeshComponent* Piece = Units[Index].bIntact && Units[Index].PieceIndices.Num() > 0 && Pieces.IsValidIndex(Units[Index].PieceIndices[0]) ? Pieces[Units[Index].PieceIndices[0]].Get() : nullptr;
					if (IsValid(Piece) && FVector::Dist2D(Piece->Bounds.Origin, Struck) < 70.f)
					{
						BreakUnit(Index, From, 300.f);
						++Broken;
					}
				}
			}
		}
	}
	else if (DamageCauser && DamageAmount >= 20.f && !(bWall && bFire))
	{
		const int32 UnitIndex = FindNearestUnit(DamageCauser->GetActorLocation());
		if (UnitIndex != INDEX_NONE)
		{
			BreakUnit(UnitIndex, DamageCauser->GetActorLocation(), 300.f);
			++Broken;
		}
	}

	if (Broken > 0)
	{
		if (bWall)
		{
			DropUnsupportedBlocks(LastHitLocation);
		}
		UAISense_Hearing::ReportNoiseEvent(GetWorld(), GetActorLocation(), bWall ? 0.8f : 0.5f, EventInstigator ? EventInstigator->GetPawn() : nullptr, bWall ? 2500.f : 1500.f);
		if (CountIntactUnits() == 0)
		{
			bBroken = true;
			SetLifeSpan(30.f);
		}
	}
	return DamageAmount;
}

int32 AMythBreakable::FindUnit(const UPrimitiveComponent* Component) const
{
	if (!Component)
	{
		return INDEX_NONE;
	}
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		if (!Units[Index].bIntact)
		{
			continue;
		}
		for (const int32 PieceIndex : Units[Index].PieceIndices)
		{
			if (Pieces.IsValidIndex(PieceIndex) && Pieces[PieceIndex] == Component)
			{
				return Index;
			}
		}
	}
	return INDEX_NONE;
}

int32 AMythBreakable::FindNearestUnit(const FVector& WorldLocation) const
{
	int32 Best = INDEX_NONE;
	float BestDistance = TNumericLimits<float>::Max();
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		if (!Units[Index].bIntact || Units[Index].PieceIndices.Num() == 0 || !Pieces.IsValidIndex(Units[Index].PieceIndices[0]))
		{
			continue;
		}
		const UStaticMeshComponent* Piece = Pieces[Units[Index].PieceIndices[0]];
		if (!IsValid(Piece))
		{
			continue;
		}
		const float Distance = FVector::DistSquared(Piece->Bounds.Origin, WorldLocation);
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = Index;
		}
	}
	return Best;
}

int32 AMythBreakable::CountIntactUnits() const
{
	int32 Num = 0;
	for (const FUnit& Unit : Units)
	{
		Num += Unit.bIntact ? 1 : 0;
	}
	return Num;
}

void AMythBreakable::BreakUnit(int32 UnitIndex, const FVector& FromLocation, float Speed)
{
	using namespace MythBreakableLook;
	if (!Units.IsValidIndex(UnitIndex) || !Units[UnitIndex].bIntact)
	{
		return;
	}
	Units[UnitIndex].bIntact = false;
	const TArray<int32> PieceIndices = Units[UnitIndex].PieceIndices;

	if (Kind == EMythBreakableKind::UrnCluster)
	{
		// The urn bursts into shards; the intact mesh disappears.
		for (const int32 PieceIndex : PieceIndices)
		{
			UStaticMeshComponent* Urn = Pieces.IsValidIndex(PieceIndex) ? Pieces[PieceIndex].Get() : nullptr;
			if (!IsValid(Urn))
			{
				continue;
			}
			const FVector Center = Urn->Bounds.Origin;
			const FVector LocalCenter = GetActorTransform().InverseTransformPosition(Center);
			const float Size = FMath::Max(Urn->Bounds.BoxExtent.Z, 20.f);
			Urn->DestroyComponent();
			TArray<UStaticMeshComponent*> Shards;
			AddShards(LocalCenter, 6, Size * 0.6f, false, Clay, Shards);
			for (UStaticMeshComponent* Shard : Shards)
			{
				ThrowPiece(Shard, FromLocation, Speed);
			}
			UMythAudioSubsystem::PlayAt(this, TEXT("BreakPottery"), Center);
			AMythBurst::Spawn(GetWorld(), Center, Clay, Size, 0.3f, 0.f);
			MythVisuals::SpawnDecal(this, EMythDecal::Dirt, FVector(Center.X, Center.Y, GetActorLocation().Z), FRotator(-90.f, FMath::FRandRange(0.f, 360.f), 0.f), FVector(20.f, Size * 1.6f, Size * 1.6f), 40.f);
			MythLoot::SpawnBreakableLoot(GetWorld(), Center, false);
		}
		return;
	}

	FVector Center = FVector::ZeroVector;
	int32 Thrown = 0;
	for (const int32 PieceIndex : PieceIndices)
	{
		UStaticMeshComponent* Piece = Pieces.IsValidIndex(PieceIndex) ? Pieces[PieceIndex].Get() : nullptr;
		if (!IsValid(Piece))
		{
			continue;
		}
		Center += Piece->Bounds.Origin;
		++Thrown;
		if (Kind == EMythBreakableKind::Barricade && bBurning)
		{
			MythVisuals::Paint(Piece, EMythSurface::Wood, Charred);
		}
		ThrowPiece(Piece, FromLocation, Speed);
	}
	if (Thrown > 0)
	{
		Center /= Thrown;
		if (Kind == EMythBreakableKind::WallSection)
		{
			UMythAudioSubsystem::PlayAt(this, TEXT("BreakStone"), Center, 0.7f);
			AMythBurst::Spawn(GetWorld(), Center, GetStoneTint(FLinearColor(0.42f, 0.39f, 0.35f)) * 1.2f, 70.f, 0.35f, 0.f);
		}
		else
		{
			UMythAudioSubsystem::PlayAt(this, TEXT("BreakWood"), Center, 0.6f);
		}
	}
}

void AMythBreakable::DropUnsupportedBlocks(const FVector& FromLocation)
{
	// Rows bottom-up, so a missing block lets the whole stack above it fall.
	int32 MaxRow = 0;
	for (const FUnit& Unit : Units)
	{
		MaxRow = FMath::Max(MaxRow, Unit.Row);
	}
	for (int32 Row = 1; Row <= MaxRow; ++Row)
	{
		for (int32 Index = 0; Index < Units.Num(); ++Index)
		{
			const FUnit& Unit = Units[Index];
			if (!Unit.bIntact || Unit.Row != Row)
			{
				continue;
			}
			bool bSupported = false;
			for (const FUnit& Below : Units)
			{
				if (Below.bIntact && Below.Row == Row - 1 && FMath::Min(Below.MaxX, Unit.MaxX) - FMath::Max(Below.MinX, Unit.MinX) > 8.f)
				{
					bSupported = true;
					break;
				}
			}
			if (!bSupported)
			{
				BreakUnit(Index, FromLocation, 90.f);
			}
		}
	}
}

void AMythBreakable::HandleHealthChanged(UMythHealthComponent* HealthComponent, float NewHealth, float Delta, AActor* DamageCauser)
{
	if (Kind != EMythBreakableKind::Barricade || bBroken || Delta >= 0.f || TotalPlanks <= 0 || !Health)
	{
		return;
	}
	// Planks come off one by one as the barricade loses health (the nearest to the hit first).
	const int32 Expected = FMath::CeilToInt(NewHealth / FMath::Max(Health->MaxHealth, 1.f) * TotalPlanks);
	int32 Guard = TotalPlanks;
	while (CountIntactUnits() > Expected && Guard-- > 0)
	{
		const FVector Target = bBurning ? GetActorLocation() + FVector(0.f, 0.f, GetEffectiveHeight()) : LastHitLocation;
		const int32 UnitIndex = FindNearestUnit(Target);
		if (UnitIndex == INDEX_NONE)
		{
			break;
		}
		const FVector From = bBurning ? GetActorLocation() : LastHitLocation - GetActorRightVector() * 60.f;
		BreakUnit(UnitIndex, From, bBurning ? 120.f : 320.f);
	}
}

// ---------------------------------------------------------------------------
// Fire (barricades and braziers)
// ---------------------------------------------------------------------------

void AMythBreakable::Ignite(AController* InInstigator)
{
	if (Kind != EMythBreakableKind::Barricade || bBroken || bBurning)
	{
		return;
	}
	bBurning = true;
	FireInstigator = InInstigator;
	RainExposure = 0.f;
	const float H = GetEffectiveHeight();
	Flame = AMythFlame::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, H * 0.3f), GetEffectiveWidth() * 0.2f, true);
	Health->SetComponentTickEnabled(true);
	Health->ApplyBurn(10.f, 16.f, InInstigator, this);
	UMythAudioSubsystem::PlayAt(this, TEXT("FireIgnite"), GetActorLocation() + FVector(0.f, 0.f, H * 0.5f));
	// The fire jumps to dry grass around the posts.
	if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
	{
		Fire->IgniteAt(GetActorLocation(), GetEffectiveWidth() * 0.5f + 60.f, InInstigator);
	}
	GetWorld()->GetTimerManager().SetTimer(BurnTimer, FTimerDelegate::CreateUObject(this, &AMythBreakable::CheckBurning), 0.5f, true);
}

void AMythBreakable::CheckBurning()
{
	// Rain (open sky, > 0.3) puts a burning barricade out after ~2 s: steam and a hiss.
	if (!bBroken && Health && Health->IsBurning())
	{
		if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
		{
			if (Fire->GetRainDouse(GetActorLocation(), this) > 0.f)
			{
				RainExposure += 0.5f;
				if (RainExposure >= 2.f)
				{
					const FVector Where = Flame ? Flame->GetActorLocation() : GetActorLocation() + FVector(0.f, 0.f, GetEffectiveHeight() * 0.4f);
					Fire->NotifyDoused(Where, GetEffectiveWidth() * 0.25f);
					Health->ExtinguishBurn();
				}
			}
		}
	}
	if (bBroken || !Health || !Health->IsBurning())
	{
		GetWorld()->GetTimerManager().ClearTimer(BurnTimer);
		if (Flame)
		{
			Flame->Extinguish(1.f);
			Flame = nullptr;
		}
		bBurning = false;
		if (Health && !bBroken)
		{
			Health->SetComponentTickEnabled(false);
		}
	}
}

void AMythBreakable::SpillCoals()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this);
	// Coals spilled into the rain only flicker for a moment.
	const bool bRainOnCoals = Fire && Fire->GetRainDouse(GetActorLocation(), this) > 0.f;
	for (UStaticMeshComponent* Coal : Coals)
	{
		if (!IsValid(Coal))
		{
			continue;
		}
		const FVector Location = Coal->GetComponentLocation();
		if (Fire)
		{
			Fire->IgniteAt(Location, 170.f, FireInstigator.Get());
		}
		MythVisuals::SpawnDecal(this, EMythDecal::Scorch, Location, FRotator(-90.f, FMath::FRandRange(0.f, 360.f), 0.f), FVector(30.f, 55.f, 55.f), 45.f);
		if (AMythFlame* Small = AMythFlame::Spawn(World, Location, FMath::FRandRange(16.f, 24.f), false))
		{
			Small->SetActorTickInterval(0.05f);
			const TWeakObjectPtr<AMythFlame> Weak = Small;
			FTimerHandle Handle;
			World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([Weak]()
			{
				if (AMythFlame* Burning = Weak.Get())
				{
					Burning->Extinguish(1.f);
				}
			}), bRainOnCoals ? FMath::FRandRange(1.2f, 2.f) : FMath::FRandRange(5.f, 8.f), false);
		}
	}
	UMythAudioSubsystem::PlayAt(this, TEXT("FireIgnite"), GetActorLocation());
}

// ---------------------------------------------------------------------------
// Breaking
// ---------------------------------------------------------------------------

void AMythBreakable::HandleBroken(UMythHealthComponent* HealthComponent, AController* Killer)
{
	if (bBroken)
	{
		return;
	}
	bBroken = true;
	if (Killer)
	{
		FireInstigator = Killer;
	}
	Shatter(LastHitLocation.IsZero() ? GetActorLocation() - GetActorForwardVector() * 100.f : LastHitLocation, LastHitStrength);

	UAISense_Hearing::ReportNoiseEvent(GetWorld(), GetActorLocation(), 0.8f, Killer ? Killer->GetPawn() : nullptr, 2500.f);

	if ((Kind == EMythBreakableKind::Amphora || Kind == EMythBreakableKind::Crate) && !bContainsIchor)
	{
		MythLoot::SpawnBreakableLoot(GetWorld(), GetActorLocation(), Kind == EMythBreakableKind::Crate);
	}
	if (bContainsIchor)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GetWorld()->SpawnActor<AMythIchorPool>(AMythIchorPool::StaticClass(), FTransform(GetActorLocation() + FVector(0.f, 0.f, 2.f)), Params);
	}
	if (Flame)
	{
		Flame->Extinguish(Kind == EMythBreakableKind::Brazier ? 0.25f : 1.f);
		Flame = nullptr;
	}
	if (Kind == EMythBreakableKind::Brazier)
	{
		// The coals land, then the ground catches.
		GetWorld()->GetTimerManager().SetTimer(CoalTimer, FTimerDelegate::CreateUObject(this, &AMythBreakable::SpillCoals), 0.8f, false);
	}
}

void AMythBreakable::BreakFeedback(const FVector& Location, float Size)
{
	using namespace MythBreakableLook;
	FName Sound = TEXT("BreakStone");
	FLinearColor Dust = MythPalette::Marble;
	EMythDecal Decal = EMythDecal::Cracks;
	switch (Kind)
	{
	case EMythBreakableKind::Crate:
	case EMythBreakableKind::Barricade:
		Sound = TEXT("BreakWood"); Dust = MythPalette::Wood; Decal = EMythDecal::Dirt; break;
	case EMythBreakableKind::Amphora:
	case EMythBreakableKind::UrnCluster:
		Sound = TEXT("BreakPottery"); Dust = Clay; Decal = EMythDecal::Dirt; break;
	case EMythBreakableKind::Brazier:
		Sound = TEXT("BreakWood"); Dust = MythPalette::Soot; Decal = EMythDecal::Scorch; break;
	case EMythBreakableKind::Statue:
		Dust = GetStoneTint(MythPalette::Marble); break;
	default:
		break;
	}
	UMythAudioSubsystem::PlayAt(this, Sound, Location);
	AMythBurst::Spawn(GetWorld(), Location, Dust, Size, 0.35f, 2000.f);
	const FVector Ground(Location.X, Location.Y, GetActorLocation().Z);
	MythVisuals::SpawnDecal(this, Decal, Ground, FRotator(-90.f, FMath::FRandRange(0.f, 360.f), 0.f), FVector(40.f, Size * 1.5f, Size * 1.5f), 45.f);
}

void AMythBreakable::AddShards(const FVector& LocalCenter, int32 Num, float Spread, bool bWood, const FLinearColor& Color, TArray<UStaticMeshComponent*>& OutShards)
{
	for (int32 Index = 0; Index < Num; ++Index)
	{
		const FVector Local = LocalCenter + FVector(FMath::FRandRange(-Spread, Spread), FMath::FRandRange(-Spread, Spread), FMath::FRandRange(-Spread * 0.5f, Spread));
		UStaticMeshComponent* Shard = AddPiece(MythVisuals::Cube(), FVector(Local.X, Local.Y, FMath::Max(Local.Z, 8.f)),
			FVector(FMath::FRandRange(0.08f, 0.2f), FMath::FRandRange(0.08f, 0.2f), FMath::FRandRange(0.03f, 0.08f)),
			FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0.f));
		Shard->SetCastShadow(false);
		MythVisuals::Paint(Shard, bWood ? EMythSurface::Wood : EMythSurface::Stone, Color * FMath::FRandRange(0.85f, 1.1f));
		OutShards.Add(Shard);
	}
}

void AMythBreakable::SwapPropsForChunks()
{
	using namespace MythBreakableLook;
	if (Kind == EMythBreakableKind::Amphora)
	{
		// Pottery never flies off whole: the jar is replaced by a neck, a foot and shards.
		const float JarHeight = 90.f;
		for (UStaticMeshComponent* Piece : Pieces)
		{
			if (IsValid(Piece))
			{
				Piece->DestroyComponent();
			}
		}
		Pieces.Reset();
		PropPieces.Reset();
		UStaticMeshComponent* Neck = AddPiece(MythVisuals::Cylinder(), FVector(0.f, 0.f, JarHeight * 0.85f), FVector(0.2f, 0.2f, 0.2f));
		MythVisuals::Paint(Neck, EMythSurface::Stone, Clay * 0.9f);
		UStaticMeshComponent* Foot = AddPiece(MythVisuals::Cylinder(), FVector(0.f, 0.f, 8.f), FVector(0.3f, 0.3f, 0.14f));
		MythVisuals::Paint(Foot, EMythSurface::Stone, Clay);
		return;
	}
	if (PropPieces.Num() == 0)
	{
		return;
	}
	for (UStaticMeshComponent* Prop : PropPieces)
	{
		if (IsValid(Prop))
		{
			Pieces.Remove(Prop);
			Prop->DestroyComponent();
		}
	}
	PropPieces.Reset();
	if (Kind == EMythBreakableKind::Crate)
	{
		AddCratePlanks();
	}
	else if (Kind == EMythBreakableKind::Statue)
	{
		AddStatueChunks();
	}
}

void AMythBreakable::ThrowPiece(UStaticMeshComponent* Piece, const FVector& FromLocation, float Speed)
{
	if (!IsValid(Piece) || Piece->IsSimulatingPhysics() || !Piece->GetAttachParent())
	{
		return;
	}
	Piece->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Piece->SetMobility(EComponentMobility::Movable);
	Piece->SetCollisionProfileName(TEXT("PhysicsActor"));
	Piece->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore); // debris must not trap the player
	Piece->SetSimulatePhysics(true);
	const FVector Away = (Piece->GetComponentLocation() - FromLocation).GetSafeNormal();
	const float Mass = FMath::Max(Piece->GetMass(), 1.f);
	Piece->AddImpulse((Away + FVector(0.f, 0.f, 0.4f)).GetSafeNormal() * Speed * Mass);
	Piece->AddAngularImpulseInDegrees(FMath::VRand() * 200.f * Mass);
	if (UMythDebrisSubsystem* Debris = UMythDebrisSubsystem::Get(this))
	{
		Debris->Register(Piece);
	}
}

void AMythBreakable::Shatter(const FVector& FromLocation, float Strength)
{
	using namespace MythBreakableLook;
	const float EffectiveHeight = GetEffectiveHeight();
	const bool bTall = Kind == EMythBreakableKind::Column || Kind == EMythBreakableKind::Statue;
	BreakFeedback(GetActorLocation() + FVector(0.f, 0.f, bTall ? EffectiveHeight * 0.4f : 40.f), bTall ? 160.f : 60.f);

	SwapPropsForChunks();

	TArray<UStaticMeshComponent*> ToSimulate;
	for (int32 Index = AnchoredPieces; Index < Pieces.Num(); ++Index)
	{
		if (IsValid(Pieces[Index]))
		{
			ToSimulate.Add(Pieces[Index]);
		}
	}

	// Small things break into extra shards.
	if (Kind == EMythBreakableKind::Amphora || Kind == EMythBreakableKind::Crate || Kind == EMythBreakableKind::Statue)
	{
		const int32 Shards = Kind == EMythBreakableKind::Amphora ? 11 : 6;
		const bool bWood = Kind == EMythBreakableKind::Crate;
		const FLinearColor Color = bWood ? MythPalette::Wood : (Kind == EMythBreakableKind::Amphora ? Clay : GetStoneTint(MythPalette::Marble));
		const FVector Center(0.f, 0.f, Kind == EMythBreakableKind::Statue ? FigureBottom + FigureHeight * 0.5f : 45.f);
		AddShards(Center, Shards, Kind == EMythBreakableKind::Statue ? 40.f : 30.f, bWood, Color, ToSimulate);
	}

	const float Speed = (Kind == EMythBreakableKind::Column ? 350.f : (Kind == EMythBreakableKind::Statue ? 300.f : 500.f)) * Strength;
	for (UStaticMeshComponent* Piece : ToSimulate)
	{
		const bool bCoal = Coals.Contains(Piece);
		ThrowPiece(Piece, FromLocation, bCoal ? Speed * 1.3f : Speed);
	}
	// The statue's head rolls away.
	if (Pieces.IsValidIndex(HeadPiece) && IsValid(Pieces[HeadPiece]) && Pieces[HeadPiece]->IsSimulatingPhysics())
	{
		UStaticMeshComponent* Head = Pieces[HeadPiece];
		Head->SetAngularDamping(0.05f);
		Head->SetLinearDamping(0.02f);
		const FVector Away = (Head->GetComponentLocation() - FromLocation).GetSafeNormal2D();
		Head->AddAngularImpulseInDegrees(FVector::CrossProduct(FVector::UpVector, Away) * 900.f * FMath::Max(Head->GetMass(), 1.f));
	}
	SetLifeSpan(30.f);
}
