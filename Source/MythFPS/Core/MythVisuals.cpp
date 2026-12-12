#include "Core/MythVisuals.h"
#include "Core/MythAssetSettings.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Components/MeshComponent.h"

namespace
{
	template <typename T>
	T* LoadCached(TWeakObjectPtr<T>& Cache, const TCHAR* Path)
	{
		if (!Cache.IsValid())
		{
			Cache = LoadObject<T>(nullptr, Path);
		}
		return Cache.Get();
	}

	template <typename T>
	T* LoadSoft(TWeakObjectPtr<T>& Cache, bool& bTried, const TSoftObjectPtr<T>& Soft)
	{
		if (!Cache.IsValid() && !bTried)
		{
			bTried = true;
			if (!Soft.IsNull())
			{
				Cache = Soft.LoadSynchronous();
			}
		}
		return Cache.Get();
	}

	UMaterialInterface* SurfaceMaster()
	{
		static TWeakObjectPtr<UMaterialInterface> Cache;
		static bool bTried = false;
		return LoadSoft(Cache, bTried, UMythAssetSettings::Get().SurfaceMaterial);
	}

	UMaterialInterface* CreatureMaster()
	{
		static TWeakObjectPtr<UMaterialInterface> Cache;
		static bool bTried = false;
		return LoadSoft(Cache, bTried, UMythAssetSettings::Get().CreatureMaterial);
	}

	UMaterialInterface* GlowMaster()
	{
		static TWeakObjectPtr<UMaterialInterface> Cache;
		static bool bTried = false;
		return LoadSoft(Cache, bTried, UMythAssetSettings::Get().GlowMaterial);
	}

	UMaterialInterface* FoliageMaster()
	{
		static TWeakObjectPtr<UMaterialInterface> Cache;
		static bool bTried = false;
		return LoadSoft(Cache, bTried, UMythAssetSettings::Get().FoliageMaterial);
	}

	UMaterialParameterCollection* WorldCollection()
	{
		static TWeakObjectPtr<UMaterialParameterCollection> Cache;
		static bool bTried = false;
		return LoadSoft(Cache, bTried, UMythAssetSettings::Get().WorldParameters);
	}

	float Luminance(const FLinearColor& Color)
	{
		return Color.R * 0.3f + Color.G * 0.59f + Color.B * 0.11f;
	}

	struct FSurfaceParams
	{
		FLinearColor Color;
		FLinearColor Color2;
		FLinearColor VeinColor;
		FLinearColor Emissive = FLinearColor::Black;
		float VeinAmount = 0.f;
		float Metallic = 0.f;
		float Roughness = 0.75f;
		float EmissiveStrength = 0.f;
		float NoiseScale = 0.01f;
		float PulseSpeed = 0.f;
		bool bCreature = false;
		bool bGlow = false;
	};

	FSurfaceParams MakeParams(EMythSurface Surface, const FLinearColor& Color)
	{
		FSurfaceParams P;
		P.Color = Color;
		P.Color2 = Color * 0.75f;
		P.VeinColor = Color * 0.3f;
		switch (Surface)
		{
		case EMythSurface::Marble:
			P.Color2 = Color * 0.9f; P.VeinColor = FLinearColor(0.12f, 0.11f, 0.1f); P.VeinAmount = 0.55f; P.Roughness = 0.35f; P.NoiseScale = 0.006f;
			break;
		case EMythSurface::Stone:
			P.Color2 = Color * FLinearColor(0.8f, 0.72f, 0.6f); P.VeinColor = Color * 0.5f; P.VeinAmount = 0.2f; P.Roughness = 0.9f; P.NoiseScale = 0.012f;
			break;
		case EMythSurface::Bronze:
			P.Color2 = MythPalette::Patina; P.VeinColor = Color * 1.4f; P.VeinAmount = 0.25f; P.Metallic = 1.f; P.Roughness = 0.38f; P.NoiseScale = 0.02f;
			break;
		case EMythSurface::Basalt:
			P.Color2 = Color * 1.6f; P.VeinColor = MythPalette::Ichor; P.VeinAmount = 0.35f; P.Roughness = 0.85f;
			P.Emissive = MythPalette::Ichor; P.EmissiveStrength = 6.f; P.PulseSpeed = 1.2f; P.NoiseScale = 0.01f;
			break;
		case EMythSurface::Wood:
			P.Color2 = Color * 0.6f; P.VeinColor = Color * 0.4f; P.VeinAmount = 0.4f; P.Roughness = 0.8f; P.NoiseScale = 0.05f;
			break;
		case EMythSurface::Flesh:
			P.bCreature = true; P.Color2 = MythPalette::Rust; P.VeinColor = MythPalette::Ichor; P.VeinAmount = 0.45f; P.Roughness = 0.55f;
			P.Emissive = MythPalette::Ichor; P.EmissiveStrength = 8.f; P.PulseSpeed = 2.f; P.NoiseScale = 0.03f;
			break;
		case EMythSurface::Automaton:
			P.bCreature = true; P.Color2 = MythPalette::Patina; P.VeinColor = MythPalette::Ember; P.VeinAmount = 0.15f; P.Metallic = 1.f; P.Roughness = 0.32f;
			P.Emissive = MythPalette::Ember; P.EmissiveStrength = 4.f; P.PulseSpeed = 0.6f; P.NoiseScale = 0.02f;
			break;
		case EMythSurface::Chthonian:
			P.bCreature = true; P.Color2 = Color * 2.f; P.VeinColor = MythPalette::Ichor; P.VeinAmount = 0.3f; P.Roughness = 0.9f;
			P.Emissive = MythPalette::Ichor; P.EmissiveStrength = 10.f; P.PulseSpeed = 0.8f; P.NoiseScale = 0.015f;
			break;
		case EMythSurface::HeroSkin:
			P.bCreature = true; P.Color2 = Color * 0.85f; P.VeinColor = MythPalette::DivineGold; P.VeinAmount = 0.f; P.Roughness = 0.5f; P.NoiseScale = 0.05f;
			break;
		case EMythSurface::HeroArmor:
			P.Color2 = MythPalette::Patina * 0.6f; P.VeinColor = MythPalette::DivineGold; P.VeinAmount = 0.12f; P.Metallic = 1.f; P.Roughness = 0.28f;
			P.Emissive = MythPalette::DivineGold; P.EmissiveStrength = 3.f; P.PulseSpeed = 1.5f; P.NoiseScale = 0.08f;
			break;
		case EMythSurface::Glow:
			P.bGlow = true; P.Emissive = Color; P.EmissiveStrength = 1.f;
			break;
		default:
			break;
		}
		return P;
	}

	UMaterialInstanceDynamic* Build(UObject* Outer, const FSurfaceParams& P)
	{
		UMaterialInterface* Parent = nullptr;
		if (P.bGlow)
		{
			Parent = GlowMaster();
		}
		else if (P.bCreature)
		{
			Parent = CreatureMaster();
		}
		if (!Parent)
		{
			Parent = SurfaceMaster();
		}
		const bool bMaster = Parent != nullptr;
		if (!Parent)
		{
			Parent = MythVisuals::BaseMaterial();
		}

		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Parent, Outer);
		if (!MID)
		{
			return nullptr;
		}
		MID->SetVectorParameterValue(TEXT("Color"), P.bGlow && !bMaster ? P.Emissive : P.Color);
		if (bMaster)
		{
			MID->SetVectorParameterValue(TEXT("Color2"), P.Color2);
			MID->SetVectorParameterValue(TEXT("VeinColor"), P.VeinColor);
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), P.Emissive);
			MID->SetScalarParameterValue(TEXT("VeinAmount"), P.VeinAmount);
			MID->SetScalarParameterValue(TEXT("Metallic"), P.Metallic);
			MID->SetScalarParameterValue(TEXT("Roughness"), P.Roughness);
			MID->SetScalarParameterValue(TEXT("EmissiveStrength"), P.EmissiveStrength);
			MID->SetScalarParameterValue(TEXT("NoiseScale"), P.NoiseScale);
			MID->SetScalarParameterValue(TEXT("PulseSpeed"), P.PulseSpeed);
		}
		return MID;
	}
}

UStaticMesh* MythVisuals::Cube()
{
	static TWeakObjectPtr<UStaticMesh> Cache;
	return LoadCached(Cache, TEXT("/Engine/BasicShapes/Cube.Cube"));
}

UStaticMesh* MythVisuals::Sphere()
{
	static TWeakObjectPtr<UStaticMesh> Cache;
	return LoadCached(Cache, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
}

UStaticMesh* MythVisuals::Cylinder()
{
	static TWeakObjectPtr<UStaticMesh> Cache;
	return LoadCached(Cache, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
}

UStaticMesh* MythVisuals::Cone()
{
	static TWeakObjectPtr<UStaticMesh> Cache;
	return LoadCached(Cache, TEXT("/Engine/BasicShapes/Cone.Cone"));
}

UStaticMesh* MythVisuals::Plane()
{
	static TWeakObjectPtr<UStaticMesh> Cache;
	return LoadCached(Cache, TEXT("/Engine/BasicShapes/Plane.Plane"));
}

UMaterialInterface* MythVisuals::BaseMaterial()
{
	static TWeakObjectPtr<UMaterialInterface> Cache;
	return LoadCached(Cache, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
}

bool MythVisuals::HasMasterMaterials()
{
	return SurfaceMaster() != nullptr;
}

bool MythVisuals::HasCreatureMaster()
{
	return CreatureMaster() != nullptr;
}

UMaterialInstanceDynamic* MythVisuals::MakeTint(UObject* Outer, const FLinearColor& Color)
{
	const bool bGlow = Luminance(Color) > 1.f;
	return Build(Outer, MakeParams(bGlow ? EMythSurface::Glow : EMythSurface::Plain, Color));
}

UMaterialInstanceDynamic* MythVisuals::MakeSurface(UObject* Outer, EMythSurface Surface, const FLinearColor& Color)
{
	return Build(Outer, MakeParams(Surface, Color));
}

UMaterialInstanceDynamic* MythVisuals::Paint(UMeshComponent* Mesh, EMythSurface Surface, const FLinearColor& Color)
{
	if (!Mesh)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* MID = MakeSurface(Mesh, Surface, Color);
	const int32 NumSlots = FMath::Max(1, Mesh->GetNumMaterials());
	for (int32 Slot = 0; Slot < NumSlots; ++Slot)
	{
		Mesh->SetMaterial(Slot, MID);
	}
	return MID;
}

UMaterialInstanceDynamic* MythVisuals::Tint(UMeshComponent* Mesh, const FLinearColor& Color)
{
	const bool bGlow = Luminance(Color) > 1.f;
	return Paint(Mesh, bGlow ? EMythSurface::Glow : EMythSurface::Plain, Color);
}

UMaterialInstanceDynamic* MythVisuals::MakeFoliage(UObject* Outer, const FLinearColor& Color)
{
	UMaterialInterface* Parent = FoliageMaster();
	if (!Parent)
	{
		return MakeSurface(Outer, EMythSurface::Plain, Color);
	}
	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Parent, Outer);
	if (MID)
	{
		MID->SetVectorParameterValue(TEXT("Color"), Color);
	}
	return MID;
}

void MythVisuals::SetWorldScalar(const UObject* WorldContext, FName Name, float Value)
{
	if (UMaterialParameterCollection* Collection = WorldCollection())
	{
		UKismetMaterialLibrary::SetScalarParameterValue(const_cast<UObject*>(WorldContext), Collection, Name, Value);
	}
}

void MythVisuals::SetWorldVector(const UObject* WorldContext, FName Name, const FLinearColor& Value)
{
	if (UMaterialParameterCollection* Collection = WorldCollection())
	{
		UKismetMaterialLibrary::SetVectorParameterValue(const_cast<UObject*>(WorldContext), Collection, Name, Value);
	}
}
