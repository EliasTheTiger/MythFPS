#include "World/Interaction/MythInscription.h"
#include "World/Interaction/MythMechanisms.h"
#include "Narrative/MythLoreDocuments.h"
#include "Core/MythTutorialSubsystem.h"
#include "Core/MythAssetSettings.h"
#include "Core/MythGameMode.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "MythInscription"

// ---------------------------------------------------------------------------
// Inscription
// ---------------------------------------------------------------------------

AMythInscription::AMythInscription()
{
	bSingleUse = false;
	ActionText = LOCTEXT("Study", "Изучить");
	ObjectName = LOCTEXT("Inscription", "Надпись");
	GlowColor = MythPalette::DivineGold;
	GlowIntensity = 2500.f;

	MotifRoot = CreateDefaultSubobject<USceneComponent>(TEXT("MotifRoot"));
	MotifRoot->SetupAttachment(Root);

	Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Capture"));
	Capture->SetupAttachment(MotifRoot);
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	Capture->FOVAngle = 38.f;
}

const FMythLoreDocument* AMythInscription::GetDocument() const
{
	return MythLore::Find(DocumentId);
}

bool AMythInscription::IsRead() const
{
	const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	return Progression && Progression->IsInteractableUsed(DocumentId);
}

void AMythInscription::BeginPlay()
{
	const FMythLoreDocument* Document = GetDocument();
	if (Document)
	{
		ObjectName = Document->Title;
		GlowColor = MythLore::MotifColor(Document->Motif);
	}
	BuildBody(Document);
	Super::BeginPlay();
	if (IsRead())
	{
		Glow->SetIntensity(GlowIntensity * 0.35f);
	}

	MotifImage = NewObject<UTextureRenderTarget2D>(this);
	MotifImage->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8;
	MotifImage->ClearColor = FLinearColor(0.025f, 0.02f, 0.016f, 1.f);
	MotifImage->InitAutoFormat(512, 512);
	MotifImage->UpdateResourceImmediate(true);
	Capture->TextureTarget = MotifImage;
	for (UPrimitiveComponent* Part : MotifParts)
	{
		Capture->ShowOnlyComponent(Part);
	}
}

void AMythInscription::BuildBody(const FMythLoreDocument* Document)
{
	const EMythLoreKind Kind = Document ? Document->Kind : EMythLoreKind::Tablet;
	const FName Motif = Document ? Document->Motif : FName(TEXT("Worker"));
	const FLinearColor Accent = MythLore::MotifColor(Motif);
	BaseMesh->SetStaticMesh(MythVisuals::Cube());

	switch (Kind)
	{
	case EMythLoreKind::Glyph:
		// Carved stele with the figure in a relief niche.
		BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 130.f));
		BaseMesh->SetRelativeScale3D(FVector(0.4f, 1.2f, 2.6f));
		MythVisuals::Paint(BaseMesh, EMythSurface::Stone, MythPalette::MarbleDark * 1.1f);
		MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, 0.f, 8.f), FVector(70.f, 150.f, 16.f), FRotator::ZeroRotator, EMythSurface::Stone, MythPalette::MarbleDark * 0.8f, true);
		MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(21.f, 0.f, 145.f), FVector(2.f, 90.f, 140.f), FRotator::ZeroRotator, EMythSurface::Plain, MythPalette::Soot, false);
		for (int32 Line = 0; Line < 4; ++Line)
		{
			MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(21.f, 0.f, 40.f + Line * 14.f), FVector(2.f, 70.f - Line * 8.f, 3.f), FRotator::ZeroRotator, EMythSurface::Glow, Accent * 1.5f, false);
		}
		BuildMotif(Motif, FVector(26.f, 0.f, 82.f), 120.f, FRotator::ZeroRotator);
		Glow->SetRelativeLocation(FVector(120.f, 0.f, 200.f));
		break;
	case EMythLoreKind::Scroll:
		// Lectern with an unrolled papyrus and a small bronze figure beside it.
		BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 50.f));
		BaseMesh->SetRelativeScale3D(FVector(0.35f, 0.35f, 1.f));
		MythVisuals::Paint(BaseMesh, EMythSurface::Wood, MythPalette::Wood);
		MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, 0.f, 104.f), FVector(60.f, 90.f, 6.f), FRotator(-25.f, 0.f, 0.f), EMythSurface::Wood, MythPalette::Wood * 1.2f, true);
		MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(2.f, 0.f, 108.f), FVector(48.f, 70.f, 1.f), FRotator(-25.f, 0.f, 0.f), EMythSurface::Plain, FLinearColor(0.75f, 0.65f, 0.45f), false);
		for (const float Y : { -38.f, 38.f })
		{
			MythMechanismParts::Add(this, Root, MythVisuals::Cylinder(), FVector(2.f, Y, 108.f), FVector(8.f, 8.f, 52.f), FRotator(-25.f, 0.f, 90.f) + FRotator(0.f, 90.f, 0.f), EMythSurface::Wood, MythPalette::Wood * 0.7f, false);
		}
		MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, 0.f, 3.f), FVector(60.f, 60.f, 6.f), FRotator::ZeroRotator, EMythSurface::Stone, MythPalette::MarbleDark, true);
		BuildMotif(Motif, FVector(0.f, 62.f, 0.f), 70.f, FRotator::ZeroRotator);
		MythMechanismParts::Add(this, Root, MythVisuals::Cylinder(), FVector(0.f, 62.f, 3.f), FVector(40.f, 40.f, 6.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze, true);
		Glow->SetRelativeLocation(FVector(70.f, 20.f, 170.f));
		break;
	case EMythLoreKind::Fresco:
		// Painted wall panel in a marble frame.
		BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 150.f));
		BaseMesh->SetRelativeScale3D(FVector(0.25f, 2.8f, 2.2f));
		MythVisuals::Paint(BaseMesh, EMythSurface::Stone, FLinearColor(0.55f, 0.4f, 0.28f));
		MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, 0.f, 150.f), FVector(20.f, 300.f, 240.f), FRotator::ZeroRotator, EMythSurface::Marble, MythPalette::Marble * 0.85f, true);
		MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(13.f, 0.f, 150.f), FVector(2.f, 270.f, 210.f), FRotator::ZeroRotator, EMythSurface::Plain, FLinearColor(0.5f, 0.12f, 0.06f), false);
		for (const float Y : { -100.f, 100.f })
		{
			MythMechanismParts::Add(this, Root, MythVisuals::Sphere(), FVector(15.f, Y, 150.f), FVector(4.f, 60.f, 60.f), FRotator::ZeroRotator, EMythSurface::Glow, MythPalette::Ember * 2.f, false);
		}
		BuildMotif(Motif, FVector(16.f, 0.f, 50.f), 170.f, FRotator::ZeroRotator);
		Glow->SetRelativeLocation(FVector(150.f, 0.f, 220.f));
		break;
	default:
		// Clay tablet on a stone stand.
		BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 45.f));
		BaseMesh->SetRelativeScale3D(FVector(0.5f, 1.1f, 0.9f));
		MythVisuals::Paint(BaseMesh, EMythSurface::Stone, MythPalette::MarbleDark);
		MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, 0.f, 150.f), FVector(16.f, 100.f, 120.f), FRotator(0.f, 0.f, 0.f), EMythSurface::Stone, FLinearColor(0.5f, 0.3f, 0.17f), true);
		for (int32 Line = 0; Line < 5; ++Line)
		{
			MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(9.f, 0.f, 100.f + Line * 9.f), FVector(1.f, 80.f, 2.f), FRotator::ZeroRotator, EMythSurface::Glow, Accent * 1.2f, false);
		}
		BuildMotif(Motif, FVector(10.f, 0.f, 145.f), 58.f, FRotator::ZeroRotator);
		Glow->SetRelativeLocation(FVector(90.f, 0.f, 190.f));
		break;
	}
	Glow->SetAttenuationRadius(420.f);
}

void AMythInscription::AddMotifPart(UStaticMesh* Mesh, const FVector& Location, const FVector& SizeCm, const FRotator& Rotation, const FLinearColor& Color)
{
	UStaticMeshComponent* Part = MythMechanismParts::Add(this, MotifRoot, Mesh, Location, SizeCm, Rotation, EMythSurface::Glow, Color, false);
	MotifParts.Add(Part);
}

void AMythInscription::BuildMotif(FName Motif, const FVector& Location, float Height, const FRotator& Facing)
{
	MotifRoot->SetRelativeLocation(Location);
	MotifRoot->SetRelativeRotation(Facing);
	const float H = Height;
	const FLinearColor Accent = MythLore::MotifColor(Motif);
	const FLinearColor Glow3 = Accent * 3.f;

	// The figure: the enemies' own body model, cast as a bronze idol.
	USkeletalMesh* BodyMesh = UMythAssetSettings::Get().EnemyMesh.LoadSynchronous();
	if (BodyMesh)
	{
		USkeletalMeshComponent* Figure = NewObject<USkeletalMeshComponent>(this);
		Figure->SetSkeletalMesh(BodyMesh);
		Figure->SetupAttachment(MotifRoot);
		Figure->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
		Figure->SetRelativeScale3D(FVector(H / 180.f));
		Figure->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Figure->RegisterComponent();
		AddInstanceComponent(Figure);
		MythVisuals::Paint(Figure, EMythSurface::Automaton, FMath::Lerp(MythPalette::Bronze, Accent, 0.25f));
		MotifParts.Add(Figure);
	}
	else
	{
		AddMotifPart(MythVisuals::Cylinder(), FVector(0.f, 0.f, H * 0.42f), FVector(H * 0.22f, H * 0.3f, H * 0.6f), FRotator::ZeroRotator, MythPalette::Bronze * 1.2f);
		AddMotifPart(MythVisuals::Sphere(), FVector(0.f, 0.f, H * 0.86f), FVector(H * 0.16f), FRotator::ZeroRotator, MythPalette::Bronze * 1.3f);
	}

	// The attribute that names the creature, glowing in its colour.
	const FName M = Motif;
	if (M == TEXT("Harpy"))
	{
		for (const float Side : { 1.f, -1.f })
		{
			AddMotifPart(MythVisuals::Cube(), FVector(-H * 0.06f, Side * H * 0.36f, H * 0.78f), FVector(H * 0.04f, H * 0.6f, H * 0.22f), FRotator(0.f, 0.f, Side * -28.f), Glow3);
		}
	}
	else if (M == TEXT("Sentinel"))
	{
		AddMotifPart(MythVisuals::Sphere(), FVector(H * 0.08f, 0.f, H * 0.92f), FVector(H * 0.07f), FRotator::ZeroRotator, Glow3 * 2.f);
		AddMotifPart(MythVisuals::Cylinder(), FVector(0.f, 0.f, H * 1.02f), FVector(H * 0.2f, H * 0.2f, H * 0.03f), FRotator::ZeroRotator, Glow3);
	}
	else if (M == TEXT("BlindWarden"))
	{
		for (const float Side : { 1.f, -1.f })
		{
			AddMotifPart(MythVisuals::Sphere(), FVector(0.f, Side * H * 0.17f, H * 0.8f), FVector(H * 0.16f), FRotator::ZeroRotator, Glow3 * 0.6f);
		}
		AddMotifPart(MythVisuals::Sphere(), FVector(-H * 0.1f, 0.f, H * 0.65f), FVector(H * 0.08f), FRotator::ZeroRotator, Glow3 * 2.f);
	}
	else if (M == TEXT("ScarabPriest"))
	{
		AddMotifPart(MythVisuals::Cylinder(), FVector(-H * 0.06f, 0.f, H * 0.95f), FVector(H * 0.34f, H * 0.34f, H * 0.02f), FRotator(90.f, 0.f, 0.f), Glow3);
		AddMotifPart(MythVisuals::Sphere(), FVector(H * 0.08f, 0.f, H * 0.6f), FVector(H * 0.09f, H * 0.07f, H * 0.05f), FRotator::ZeroRotator, Glow3 * 1.5f);
	}
	else if (M == TEXT("NavkaWitch"))
	{
		AddMotifPart(MythVisuals::Cylinder(), FVector(0.f, 0.f, H * 1.02f), FVector(H * 0.24f, H * 0.24f, H * 0.03f), FRotator::ZeroRotator, Glow3);
		for (int32 Index = 0; Index < 3; ++Index)
		{
			AddMotifPart(MythVisuals::Cone(), FVector(-H * 0.07f, (Index - 1) * H * 0.07f, H * 0.62f), FVector(H * 0.05f, H * 0.05f, H * 0.4f), FRotator(180.f, 0.f, 0.f), Accent * 1.5f);
		}
	}
	else if (M == TEXT("Draugr"))
	{
		AddMotifPart(MythVisuals::Cube(), FVector(H * 0.12f, H * 0.14f, H * 0.5f), FVector(H * 0.04f, H * 0.34f, H * 0.6f), FRotator::ZeroRotator, Glow3 * 0.8f);
	}
	else if (M == TEXT("Ushumgal"))
	{
		for (const float Side : { 1.f, -1.f })
		{
			AddMotifPart(MythVisuals::Cone(), FVector(0.f, Side * H * 0.08f, H * 1.04f), FVector(H * 0.05f, H * 0.05f, H * 0.2f), FRotator(0.f, 0.f, Side * -30.f), Glow3);
		}
		AddMotifPart(MythVisuals::Cylinder(), FVector(-H * 0.05f, 0.f, H * 0.9f), FVector(H * 0.5f, H * 0.5f, H * 0.02f), FRotator(90.f, 0.f, 0.f), Accent * 1.5f);
	}
	else // Worker
	{
		AddMotifPart(MythVisuals::Sphere(), FVector(H * 0.09f, 0.f, H * 0.68f), FVector(H * 0.09f), FRotator::ZeroRotator, Glow3 * 2.f);
	}

	// The camera of the close-up looks at the figure from the front.
	Capture->SetRelativeLocation(FVector(H * 1.75f, 0.f, H * 0.6f));
	Capture->SetRelativeRotation(FRotator(-6.f, 180.f, 0.f));
}

FText AMythInscription::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	const UMythTutorialSubsystem* Tutorial = UMythTutorialSubsystem::Get(this);
	if (Tutorial && Tutorial->GetStudy() == this)
	{
		return FText::Format(LOCTEXT("Close", "[E] Отойти: {0}"), ObjectName);
	}
	return FText::Format(IsRead() ? LOCTEXT("Reread", "[E] Перечитать: {0}") : LOCTEXT("Read", "[E] Изучить: {0}"), ObjectName);
}

void AMythInscription::OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression)
{
	UMythTutorialSubsystem* Tutorial = UMythTutorialSubsystem::Get(this);
	if (!Tutorial)
	{
		return;
	}
	if (Tutorial->GetStudy() == this)
	{
		Tutorial->EndStudy();
		return;
	}
	Capture->CaptureScene();
	Tutorial->BeginStudy(this, IsRead());
}

void AMythInscription::CompleteStudy(APawn* Reader)
{
	const FMythLoreDocument* Document = GetDocument();
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	if (!Document || !Progression || IsRead())
	{
		return;
	}
	Progression->MarkInteractableUsed(DocumentId);
	Progression->AddExperience(20);

	FMythCodexEntry Entry;
	Entry.Id = DocumentId;
	Entry.Title = Document->Title;
	Entry.Body = Document->Clue.IsEmpty() ? Document->Body : FText::Format(LOCTEXT("CodexBody", "{0}\n\n{1}"), Document->Body, Document->Clue);
	Progression->AddCodexEntry(Entry);

	if (!Document->Unlocks.IsNone())
	{
		Progression->MarkInteractableUsed(Document->Unlocks);
		if (AMythGameMode* GameMode = GetWorld()->GetAuthGameMode<AMythGameMode>())
		{
			GameMode->NotifyObjectiveEvent(Document->Unlocks);
		}
	}
	Progression->Toast(Document->Clue.IsEmpty()
		? FText::Format(LOCTEXT("Deciphered", "Расшифровано: {0}"), Document->Title)
		: FText::Format(LOCTEXT("DecipheredClue", "Расшифровано. {0}"), Document->Clue), GlowColor);
	Glow->SetIntensity(GlowIntensity * 0.35f);
	AMythBurst::Spawn(GetWorld(), MotifRoot->GetComponentLocation() + FVector(0.f, 0.f, 50.f), GlowColor, 80.f, 0.4f, 15000.f);
}

// ---------------------------------------------------------------------------
// Glyph dial
// ---------------------------------------------------------------------------

AMythGlyphDial::AMythGlyphDial()
{
	PrimaryActorTick.bCanEverTick = true;
	bSingleUse = false;
	ObjectName = LOCTEXT("Dial", "Глиф круга");
	ActionText = LOCTEXT("Turn", "Повернуть");
	GlowIntensity = 1500.f;

	Disc = CreateDefaultSubobject<USceneComponent>(TEXT("Disc"));
	Disc->SetupAttachment(Root);
	Disc->SetRelativeLocation(FVector(18.f, 0.f, 150.f));
}

void AMythGlyphDial::BeginPlay()
{
	BaseMesh->SetStaticMesh(MythVisuals::Cube());
	BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 110.f));
	BaseMesh->SetRelativeScale3D(FVector(0.3f, 1.1f, 2.2f));
	MythVisuals::Paint(BaseMesh, EMythSurface::Stone, MythPalette::MarbleDark);
	Face = MythMechanismParts::Add(this, Disc, MythVisuals::Cylinder(), FVector::ZeroVector, FVector(90.f, 90.f, 10.f), FRotator(90.f, 0.f, 0.f), EMythSurface::Stone, MythPalette::Marble * 0.8f, true);
	// Four notches so the turn is visible.
	for (int32 Notch = 0; Notch < 4; ++Notch)
	{
		const FRotator Roll(0.f, 0.f, Notch * 90.f);
		MythMechanismParts::Add(this, Disc, MythVisuals::Cube(), Roll.RotateVector(FVector(6.f, 0.f, 38.f)), FVector(3.f, 6.f, 12.f), Roll, EMythSurface::Bronze, MythPalette::Bronze, false);
	}
	Emblem = MythMechanismParts::Add(this, Disc, MythVisuals::Sphere(), FVector(6.f, 0.f, 0.f), FVector(6.f, 34.f, 34.f), FRotator::ZeroRotator, EMythSurface::Glow, FLinearColor::White, false);
	Glow->SetRelativeLocation(FVector(70.f, 0.f, 160.f));
	Glow->SetAttenuationRadius(260.f);
	Index = FMath::Clamp(StartIndex, 0, MythLore::Motifs().Num() - 1);
	if (Lock && Lock->IsSolved())
	{
		// Solved in an earlier life: show the answer, frozen.
		if (const FMythLoreDocument* Document = MythLore::Find(Lock->DocumentId))
		{
			const int32 Slot = Lock->Dials.IndexOfByKey(this);
			if (Document->Solution.IsValidIndex(Slot))
			{
				Index = FMath::Max(0, MythLore::Motifs().IndexOfByKey(Document->Solution[Slot]));
			}
		}
		Freeze();
	}
	ApplyMotifLook();
	Super::BeginPlay();
}

FName AMythGlyphDial::GetMotif() const
{
	const TArray<FName>& Motifs = MythLore::Motifs();
	return Motifs.IsValidIndex(Index) ? Motifs[Index] : NAME_None;
}

void AMythGlyphDial::ApplyMotifLook()
{
	const FLinearColor Color = MythLore::MotifColor(GetMotif());
	if (Emblem)
	{
		MythVisuals::Paint(Emblem, EMythSurface::Glow, Color * 4.f);
	}
	GlowColor = Color;
	Glow->SetLightColor(Color);
}

FText AMythGlyphDial::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	if (bFrozen)
	{
		return FText::Format(LOCTEXT("DialSolved", "Глиф: {0} (печать снята)"), MythLore::MotifName(GetMotif()));
	}
	return FText::Format(LOCTEXT("DialPrompt", "[E] Повернуть глиф: сейчас {0}"), MythLore::MotifName(GetMotif()));
}

bool AMythGlyphDial::CanInteract_Implementation(APawn* InteractingPawn) const
{
	return !bFrozen && GetWorld()->GetTimeSeconds() - LastTurnTime > 0.35f;
}

void AMythGlyphDial::OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression)
{
	LastTurnTime = GetWorld()->GetTimeSeconds();
	Index = (Index + 1) % MythLore::Motifs().Num();
	ApplyMotifLook();
	if (Lock)
	{
		Lock->NotifyDialTurned();
	}
}

void AMythGlyphDial::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Target = Index * (360.f / FMath::Max(1, MythLore::Motifs().Num()));
	DiscAngle = FMath::FInterpTo(DiscAngle, Target, DeltaSeconds, 10.f);
	Disc->SetRelativeRotation(FRotator(0.f, 0.f, DiscAngle));
	Glow->SetIntensity(GlowIntensity * (bFrozen ? 3.f : 1.f));
}

// ---------------------------------------------------------------------------
// Glyph lock
// ---------------------------------------------------------------------------

AMythGlyphLock::AMythGlyphLock()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AMythGlyphLock::BeginPlay()
{
	Super::BeginPlay();
	for (AMythGlyphDial* Dial : Dials)
	{
		if (Dial)
		{
			Dial->Lock = this;
		}
	}
	const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	if (Progression && Progression->IsInteractableUsed(PersistentId))
	{
		Solve(true);
	}
}

void AMythGlyphLock::NotifyDialTurned()
{
	const FMythLoreDocument* Document = MythLore::Find(DocumentId);
	if (bSolved || !Document || Document->Solution.Num() != Dials.Num() || Dials.Num() == 0)
	{
		return;
	}
	for (int32 Index = 0; Index < Dials.Num(); ++Index)
	{
		if (!Dials[Index] || Dials[Index]->GetMotif() != Document->Solution[Index])
		{
			return;
		}
	}
	Solve(false);
}

void AMythGlyphLock::Solve(bool bInstant)
{
	if (bSolved)
	{
		return;
	}
	bSolved = true;
	for (AMythGlyphDial* Dial : Dials)
	{
		if (Dial)
		{
			Dial->Freeze();
		}
	}
	MythSwitch::Broadcast(Targets, true, this);
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->MarkInteractableUsed(PersistentId);
		if (!bInstant)
		{
			Progression->AddExperience(30);
			Progression->Toast(LOCTEXT("GlyphSolved", "Глифы сложились: печать круга снята"), MythPalette::DivineGold);
		}
	}
}

#undef LOCTEXT_NAMESPACE
