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

	/** Textured material instance for a surface (MI_<Name> from Tools/SetupArt.py), and its reference albedo. */
	UMaterialInterface* TexturedInstance(EMythSurface Surface, FLinearColor& OutReference)
	{
		const TCHAR* Name = nullptr;
		switch (Surface)
		{
		case EMythSurface::Marble: Name = TEXT("Marble"); OutReference = MythPalette::Marble; break;
		case EMythSurface::Stone: Name = TEXT("Ashlar"); OutReference = FLinearColor(0.38f, 0.35f, 0.31f); break;
		case EMythSurface::Rock: Name = TEXT("Rock"); OutReference = FLinearColor(0.3f, 0.28f, 0.25f); break;
		case EMythSurface::Paving: Name = TEXT("Paving"); OutReference = MythPalette::MarbleDark; break;
		case EMythSurface::Ground: Name = TEXT("Ground"); OutReference = FLinearColor(0.3f, 0.28f, 0.25f); break;
		case EMythSurface::Bronze: Name = TEXT("Bronze"); OutReference = MythPalette::Bronze; break;
		case EMythSurface::HeroArmor: Name = TEXT("Bronze"); OutReference = MythPalette::Bronze; break;
		case EMythSurface::Basalt: Name = TEXT("Basalt"); OutReference = MythPalette::Basalt; break;
		case EMythSurface::Wood: Name = TEXT("Wood"); OutReference = MythPalette::Wood; break;
		case EMythSurface::Leather: Name = TEXT("Leather"); OutReference = FLinearColor(0.11f, 0.065f, 0.04f); break;
		default: return nullptr;
		}
		static TMap<FString, TWeakObjectPtr<UMaterialInterface>> Cache;
		static TSet<FString> Missing;
		const FString Key(Name);
		if (Missing.Contains(Key))
		{
			return nullptr;
		}
		if (TWeakObjectPtr<UMaterialInterface>* Found = Cache.Find(Key))
		{
			if (Found->IsValid())
			{
				return Found->Get();
			}
		}
		const FString Path = FString::Printf(TEXT("/Game/Myth/Materials/MI_%s.MI_%s"), Name, Name);
		UMaterialInterface* Loaded = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Loaded)
		{
			Missing.Add(Key);
			return nullptr;
		}
		Cache.Add(Key, Loaded);
		return Loaded;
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
			P.bCreature = true; P.Color2 = MythPalette::Rust; P.VeinColor = MythPalette::Ichor; P.VeinAmount = 0.3f; P.Roughness = 0.55f;
			// Ichor shows in thin veins only: the body keeps its form and lit shading.
			P.Emissive = MythPalette::Ichor; P.EmissiveStrength = 1.6f; P.PulseSpeed = 2.f; P.NoiseScale = 0.03f;
			break;
		case EMythSurface::Automaton:
			P.bCreature = true; P.Color2 = MythPalette::Patina; P.VeinColor = MythPalette::Ember; P.VeinAmount = 0.15f; P.Metallic = 1.f; P.Roughness = 0.32f;
			P.Emissive = MythPalette::Ember; P.EmissiveStrength = 1.5f; P.PulseSpeed = 0.6f; P.NoiseScale = 0.02f;
			break;
		case EMythSurface::Chthonian:
			P.bCreature = true; P.Color2 = Color * 2.f; P.VeinColor = MythPalette::Ichor; P.VeinAmount = 0.3f; P.Roughness = 0.9f;
			P.Emissive = MythPalette::Ichor; P.EmissiveStrength = 2.f; P.PulseSpeed = 0.8f; P.NoiseScale = 0.015f;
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

UStaticMesh* MythVisuals::ArtMesh(const TCHAR* Name)
{
	static TMap<FString, TWeakObjectPtr<UStaticMesh>> Cache;
	static TSet<FString> Missing;
	const FString Key(Name);
	if (Missing.Contains(Key))
	{
		return nullptr;
	}
	if (TWeakObjectPtr<UStaticMesh>* Found = Cache.Find(Key))
	{
		if (Found->IsValid())
		{
			return Found->Get();
		}
	}
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Myth/Meshes/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Myth/Meshes/Creatures/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (!Mesh)
	{
		Missing.Add(Key);
		return nullptr;
	}
	Cache.Add(Key, Mesh);
	return Mesh;
}

UMaterialInstanceDynamic* MythVisuals::MakeSurface(UObject* Outer, EMythSurface Surface, const FLinearColor& Color)
{
	FLinearColor Reference;
	if (UMaterialInterface* Textured = TexturedInstance(Surface, Reference))
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Textured, Outer))
		{
			// Keep the builder's per-object shading (e.g. darker marble) as a tint on the texture.
			const FLinearColor Tint(
				Reference.R > 0.001f ? Color.R / Reference.R : 1.f,
				Reference.G > 0.001f ? Color.G / Reference.G : 1.f,
				Reference.B > 0.001f ? Color.B / Reference.B : 1.f, 1.f);
			MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(FMath::Clamp(Tint.R, 0.f, 3.f), FMath::Clamp(Tint.G, 0.f, 3.f), FMath::Clamp(Tint.B, 0.f, 3.f), 1.f));
			if (Surface == EMythSurface::HeroArmor)
			{
				MID->SetScalarParameterValue(TEXT("TileSize"), 40.f);
			}
			return MID;
		}
	}
	return Build(Outer, MakeParams(Surface, Color));
}

UMaterialInstanceDynamic* MythVisuals::Paint(UMeshComponent* Mesh, EMythSurface Surface, const FLinearColor& Color)
{
	if (!Mesh)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* MID = MakeSurface(Mesh, Surface, Color);
	if (MID && Mesh->Mobility == EComponentMobility::Movable)
	{
		MID->SetScalarParameterValue(TEXT("LocalSpace"), 1.f); // textured masters only; ignored elsewhere
	}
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
