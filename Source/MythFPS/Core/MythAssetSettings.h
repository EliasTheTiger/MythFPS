#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "MythAssetSettings.generated.h"

class USkeletalMesh;
class UAnimInstance;
class UAnimSequence;
class UMaterialInterface;
class UMaterialParameterCollection;

/**
 * Content hooks for the visual layer (Project Settings > Game > Myth Assets).
 * Everything is optional: when an asset is missing, the game falls back to the
 * procedural primitives, so code and content can evolve independently.
 * Defaults point at the content installed by Tools/SetupAssets.py.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Myth Assets"))
class MYTHFPS_API UMythAssetSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UMythAssetSettings();

	static const UMythAssetSettings& Get() { return *GetDefault<UMythAssetSettings>(); }

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	// --- Master materials (created by Tools/SetupAssets.py) ---
	UPROPERTY(Config, EditAnywhere, Category = "Materials") TSoftObjectPtr<UMaterialInterface> SurfaceMaterial;
	UPROPERTY(Config, EditAnywhere, Category = "Materials") TSoftObjectPtr<UMaterialInterface> CreatureMaterial;
	UPROPERTY(Config, EditAnywhere, Category = "Materials") TSoftObjectPtr<UMaterialInterface> GlowMaterial;
	UPROPERTY(Config, EditAnywhere, Category = "Materials") TSoftObjectPtr<UMaterialInterface> FoliageMaterial;
	UPROPERTY(Config, EditAnywhere, Category = "Materials") TSoftObjectPtr<UMaterialInterface> VolumetricCloudMaterial;
	UPROPERTY(Config, EditAnywhere, Category = "Materials") TSoftObjectPtr<UMaterialParameterCollection> WorldParameters;

	// --- Heroine ---
	UPROPERTY(Config, EditAnywhere, Category = "Heroine") TSoftObjectPtr<USkeletalMesh> HeroBodyMesh;
	UPROPERTY(Config, EditAnywhere, Category = "Heroine") TSoftClassPtr<UAnimInstance> HeroBodyAnimClass;
	UPROPERTY(Config, EditAnywhere, Category = "Heroine") TSoftObjectPtr<USkeletalMesh> HeroHandLeft;
	UPROPERTY(Config, EditAnywhere, Category = "Heroine") TSoftObjectPtr<USkeletalMesh> HeroHandRight;
	/** Hand placement relative to the weapon anchor (right hand on the grip, left one supporting). */
	UPROPERTY(Config, EditAnywhere, Category = "Heroine") FTransform HeroHandLeftTransform;
	UPROPERTY(Config, EditAnywhere, Category = "Heroine") FTransform HeroHandRightTransform;
	UPROPERTY(Config, EditAnywhere, Category = "Heroine") bool bShowHeroHands = true;
	/** Hand-built gauntlets that actually grip the weapon (used when skeletal hands are off). */
	UPROPERTY(Config, EditAnywhere, Category = "Heroine") bool bProceduralGauntlets = true;
	/** Bracer placement relative to each hand mesh (forearm). */
	UPROPERTY(Config, EditAnywhere, Category = "Heroine") FVector BracerOffset = FVector(-14.f, 0.f, 0.f);
	UPROPERTY(Config, EditAnywhere, Category = "Heroine") FRotator BracerRotation = FRotator(90.f, 0.f, 0.f);

	// --- Enemies ---
	UPROPERTY(Config, EditAnywhere, Category = "Enemies") TSoftObjectPtr<USkeletalMesh> EnemyMesh;
	UPROPERTY(Config, EditAnywhere, Category = "Enemies") TSoftObjectPtr<USkeletalMesh> EnemyMeshAlt;
	UPROPERTY(Config, EditAnywhere, Category = "Enemies") TSoftClassPtr<UAnimInstance> EnemyAnimClass;
	UPROPERTY(Config, EditAnywhere, Category = "Enemies") TArray<TSoftObjectPtr<UAnimSequence>> MeleeAttackAnims;
	UPROPERTY(Config, EditAnywhere, Category = "Enemies") TSoftObjectPtr<UAnimSequence> RangedAttackAnim;
	UPROPERTY(Config, EditAnywhere, Category = "Enemies") TArray<TSoftObjectPtr<UAnimSequence>> HitReactAnims;

	/** Montage slot used by the anim blueprint for attacks and hit reactions. */
	UPROPERTY(Config, EditAnywhere, Category = "Enemies") FName MontageSlot = TEXT("DefaultSlot");
};
