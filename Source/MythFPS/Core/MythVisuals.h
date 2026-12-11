#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UMeshComponent;

/** Placeholder art: engine basic shapes tinted with the "bronze and ash" palette. */
namespace MythPalette
{
	inline const FLinearColor Marble(0.78f, 0.75f, 0.68f);
	inline const FLinearColor MarbleDark(0.45f, 0.43f, 0.40f);
	inline const FLinearColor Bronze(0.55f, 0.34f, 0.12f);
	inline const FLinearColor Rust(0.36f, 0.16f, 0.07f);
	inline const FLinearColor Soot(0.05f, 0.045f, 0.04f);
	inline const FLinearColor Basalt(0.035f, 0.04f, 0.05f);
	inline const FLinearColor Ichor(0.1f, 0.95f, 0.8f);
	inline const FLinearColor DivineGold(1.0f, 0.78f, 0.3f);
	inline const FLinearColor Ember(1.0f, 0.35f, 0.05f);
	inline const FLinearColor Flesh(0.38f, 0.24f, 0.2f);
	inline const FLinearColor Wood(0.22f, 0.13f, 0.07f);
}

namespace MythVisuals
{
	MYTHFPS_API UStaticMesh* Cube();
	MYTHFPS_API UStaticMesh* Sphere();
	MYTHFPS_API UStaticMesh* Cylinder();
	MYTHFPS_API UStaticMesh* Cone();
	MYTHFPS_API UMaterialInterface* BaseMaterial();

	/** Creates a tinted material instance from the engine's BasicShapeMaterial. */
	MYTHFPS_API UMaterialInstanceDynamic* MakeTint(UObject* Outer, const FLinearColor& Color);

	/** Tints every material slot of the mesh. Call at runtime (BeginPlay or later). */
	MYTHFPS_API UMaterialInstanceDynamic* Tint(UMeshComponent* Mesh, const FLinearColor& Color);
}
