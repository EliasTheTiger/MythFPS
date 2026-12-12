#pragma once

#include "CoreMinimal.h"
#include "World/MythInteractableBase.h"
#include "World/Interaction/MythSwitchable.h"
#include "MythInscription.generated.h"

class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class USkeletalMeshComponent;
class UStaticMeshComponent;
struct FMythLoreDocument;

/**
 * A written document to study: a carved glyph stele, a clay tablet, a scroll on a
 * lectern or a fresco. Its drawing is a figure of an enemy of the Woven Lands
 * (the enemies' own body model, cast in bronze and glowing in the motif colour).
 * [E] opens a close-up: the drawing, the text deciphering itself, then the clue.
 * Reading it the first time unlocks its knowledge (see FMythLoreDocument::Unlocks).
 */
UCLASS()
class MYTHFPS_API AMythInscription : public AMythInteractableBase
{
	GENERATED_BODY()

public:
	AMythInscription();

	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inscription") FName DocumentId;

	const FMythLoreDocument* GetDocument() const;
	bool IsRead() const;
	/** Close-up drawing of the motif (rendered when the study view opens). */
	UTextureRenderTarget2D* GetMotifImage() const { return MotifImage; }

	/** Called by the study view when the text is fully deciphered. */
	void CompleteStudy(APawn* Reader);

protected:
	virtual void BeginPlay() override;
	virtual void OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression) override;
	void BuildBody(const FMythLoreDocument* Document);
	void BuildMotif(FName Motif, const FVector& Location, float Height, const FRotator& Facing);
	void AddMotifPart(UStaticMesh* Mesh, const FVector& Location, const FVector& SizeCm, const FRotator& Rotation, const FLinearColor& Color);

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> MotifRoot;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneCaptureComponent2D> Capture;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> MotifImage;
	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> MotifParts;
};

/**
 * A stone disc carved with motif glyphs. [E] turns it to the next motif.
 * Several dials form a glyph lock; the right order is written in a document.
 */
UCLASS()
class MYTHFPS_API AMythGlyphDial : public AMythInteractableBase
{
	GENERATED_BODY()

public:
	AMythGlyphDial();

	virtual void Tick(float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph") int32 StartIndex = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph") TObjectPtr<class AMythGlyphLock> Lock;

	FName GetMotif() const;
	void Freeze() { bFrozen = true; }

protected:
	virtual void BeginPlay() override;
	virtual void OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression) override;
	void ApplyMotifLook();

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Disc;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Face;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Emblem;

	int32 Index = 0;
	float DiscAngle = 0.f;
	float LastTurnTime = -1000.f;
	bool bFrozen = false;
};

/**
 * Checks its dials against the Solution of a document. Turning them right
 * switches on the targets (a sealed chest, a gate). The order is only known
 * from the document, so the document must be read first.
 */
UCLASS()
class MYTHFPS_API AMythGlyphLock : public AActor
{
	GENERATED_BODY()

public:
	AMythGlyphLock();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph") FName DocumentId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph") TArray<TObjectPtr<AMythGlyphDial>> Dials;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph") TArray<TObjectPtr<AActor>> Targets;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glyph") FName PersistentId;

	void NotifyDialTurned();
	bool IsSolved() const { return bSolved; }

protected:
	virtual void BeginPlay() override;
	void Solve(bool bInstant);

	bool bSolved = false;
};
