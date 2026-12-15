#include "Core/MythVisuals.h"
#include "Core/MythAssetSettings.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Components/MeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/DecalComponent.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/AssetData.h"
#include "Modules/ModuleManager.h"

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

	/** Generated surface a CC0 surface falls back to when its MI_PBR_* instance is not installed. */
	EMythSurface LegacySurface(EMythSurface Surface)
	{
		switch (Surface)
		{
		case EMythSurface::Moss: return EMythSurface::Rock;
		case EMythSurface::Sand: return EMythSurface::Ground;
		case EMythSurface::Mud: return EMythSurface::Ground;
		case EMythSurface::Cobble: return EMythSurface::Paving;
		case EMythSurface::Plaster: return EMythSurface::Stone;
		case EMythSurface::RoofTile: return EMythSurface::Stone;
		case EMythSurface::Bark: return EMythSurface::Wood;
		case EMythSurface::RustMetal: return EMythSurface::Bronze;
		case EMythSurface::Sandstone: return EMythSurface::Stone;
		case EMythSurface::Gravel: return EMythSurface::Ground;
		default: return Surface;
		}
	}

	/** Material instance /Game/Myth/Materials/<AssetName> (cached, misses too). */
	UMaterialInterface* LoadMaterialCached(const FString& AssetName)
	{
		static TMap<FString, TWeakObjectPtr<UMaterialInterface>> Cache;
		static TSet<FString> Missing;
		if (Missing.Contains(AssetName))
		{
			return nullptr;
		}
		if (TWeakObjectPtr<UMaterialInterface>* Found = Cache.Find(AssetName))
		{
			if (Found->IsValid())
			{
				return Found->Get();
			}
		}
		const FString Path = FString::Printf(TEXT("/Game/Myth/Materials/%s.%s"), *AssetName, *AssetName);
		UMaterialInterface* Loaded = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Loaded)
		{
			Missing.Add(AssetName);
			return nullptr;
		}
		Cache.Add(AssetName, Loaded);
		return Loaded;
	}

	/** Generated textured instance name (MI_<Name>) and its reference albedo, for the generated surfaces. */
	const TCHAR* TexturedName(EMythSurface Surface, FLinearColor& OutReference)
	{
		switch (Surface)
		{
		case EMythSurface::Marble: OutReference = MythPalette::Marble; return TEXT("Marble");
		case EMythSurface::Stone: OutReference = FLinearColor(0.38f, 0.35f, 0.31f); return TEXT("Ashlar");
		case EMythSurface::Rock: OutReference = FLinearColor(0.3f, 0.28f, 0.25f); return TEXT("Rock");
		case EMythSurface::Paving: OutReference = MythPalette::MarbleDark; return TEXT("Paving");
		case EMythSurface::Ground: OutReference = FLinearColor(0.3f, 0.28f, 0.25f); return TEXT("Ground");
		case EMythSurface::Bronze: OutReference = MythPalette::Bronze; return TEXT("Bronze");
		case EMythSurface::HeroArmor: OutReference = MythPalette::Bronze; return TEXT("Bronze");
		case EMythSurface::Basalt: OutReference = MythPalette::Basalt; return TEXT("Basalt");
		case EMythSurface::Wood: OutReference = MythPalette::Wood; return TEXT("Wood");
		case EMythSurface::Leather: OutReference = FLinearColor(0.11f, 0.065f, 0.04f); return TEXT("Leather");
		default: return nullptr;
		}
	}

	/** MI_PBR_<Name> base name (Tools/cc0_curated.json "materials" keys without _A/_B) and reference albedo. */
	const TCHAR* PbrName(EMythSurface Surface, FLinearColor& OutReference)
	{
		switch (Surface)
		{
		case EMythSurface::Moss: OutReference = FLinearColor(0.2f, 0.24f, 0.14f); return TEXT("Moss");
		case EMythSurface::Sand: OutReference = FLinearColor(0.55f, 0.48f, 0.36f); return TEXT("Sand");
		case EMythSurface::Mud: OutReference = FLinearColor(0.18f, 0.14f, 0.1f); return TEXT("Mud");
		case EMythSurface::Cobble: OutReference = FLinearColor(0.35f, 0.33f, 0.3f); return TEXT("Cobble");
		case EMythSurface::Plaster: OutReference = FLinearColor(0.62f, 0.58f, 0.5f); return TEXT("Plaster");
		case EMythSurface::RoofTile: OutReference = FLinearColor(0.5f, 0.25f, 0.15f); return TEXT("RoofTile");
		case EMythSurface::Bark: OutReference = FLinearColor(0.2f, 0.14f, 0.09f); return TEXT("Bark");
		case EMythSurface::RustMetal: OutReference = MythPalette::Rust; return TEXT("RustMetal");
		case EMythSurface::Sandstone: OutReference = FLinearColor(0.6f, 0.48f, 0.34f); return TEXT("Sandstone");
		case EMythSurface::Gravel: OutReference = FLinearColor(0.35f, 0.33f, 0.3f); return TEXT("Gravel");
		default: return TexturedName(Surface, OutReference);
		}
	}

	/**
	 * Photoscanned instance MI_PBR_<Name>_A / _B (variant by world location) or MI_PBR_<Name>
	 * (Tools/SetupArt.py, CC0 layer), else the generated MI_<Name>. OutReference is the albedo the
	 * caller's colour is compared with to keep per-object shading as a tint.
	 */
	UMaterialInterface* TexturedInstance(EMythSurface Surface, const FVector& Location, FLinearColor& OutReference)
	{
		if (const TCHAR* Pbr = PbrName(Surface, OutReference))
		{
			const FString Base = FString(TEXT("MI_PBR_")) + Pbr;
			UMaterialInterface* A = LoadMaterialCached(Base + TEXT("_A"));
			UMaterialInterface* B = LoadMaterialCached(Base + TEXT("_B"));
			if (A && B)
			{
				return MythVisuals::SurfaceVariant(Location, 2) == 0 ? A : B;
			}
			if (A || B)
			{
				return A ? A : B;
			}
			if (UMaterialInterface* Single = LoadMaterialCached(Base))
			{
				return Single;
			}
		}
		const TCHAR* Name = TexturedName(LegacySurface(Surface), OutReference);
		return Name ? LoadMaterialCached(FString(TEXT("MI_")) + Name) : nullptr;
	}

	/** Where a material is going to be used, for the location-hashed variants. */
	FVector OuterLocation(const UObject* Outer)
	{
		if (const USceneComponent* Scene = Cast<USceneComponent>(Outer))
		{
			return Scene->GetComponentLocation();
		}
		if (const AActor* Actor = Cast<AActor>(Outer))
		{
			return Actor->GetActorLocation();
		}
		if (const UActorComponent* Component = Cast<UActorComponent>(Outer))
		{
			if (const AActor* Owner = Component->GetOwner())
			{
				return Owner->GetActorLocation();
			}
		}
		return FVector::ZeroVector;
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
	if (UMaterialInterface* Textured = TexturedInstance(Surface, OuterLocation(Outer), Reference))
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
	return Build(Outer, MakeParams(LegacySurface(Surface), Color));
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

int32 MythVisuals::SurfaceVariant(const FVector& Location, int32 Count)
{
	if (Count <= 1)
	{
		return 0;
	}
	// 1 m grid: pieces of one wall share a variant, neighbouring structures differ.
	const int32 X = FMath::FloorToInt32(Location.X / 100.0);
	const int32 Y = FMath::FloorToInt32(Location.Y / 100.0);
	const int32 Z = FMath::FloorToInt32(Location.Z / 100.0);
	uint32 Hash = HashCombine(HashCombine(GetTypeHash(X), GetTypeHash(Y)), GetTypeHash(Z));
	Hash ^= Hash >> 16;
	Hash *= 0x7feb352dU;
	Hash ^= Hash >> 15;
	return static_cast<int32>(Hash % static_cast<uint32>(Count));
}

UStaticMesh* MythVisuals::PropMesh(FName Id)
{
	if (Id.IsNone())
	{
		return nullptr;
	}
	static TMap<FName, TWeakObjectPtr<UStaticMesh>> Cache;
	static TSet<FName> Missing;
	if (Missing.Contains(Id))
	{
		return nullptr;
	}
	if (TWeakObjectPtr<UStaticMesh>* Found = Cache.Find(Id))
	{
		if (Found->IsValid())
		{
			return Found->Get();
		}
	}
	const FString Name = Id.ToString();
	const FString Folder = FString::Printf(TEXT("/Game/Myth/CC0/Props/%s"), *Name);
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), *Folder, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh)
	{
		// The importer could not rename the mesh to <Id> (or a multi-part model was not combined):
		// prefer SM_<Id> (the editor merge tool's naming), then the largest top-level static mesh;
		// the originals kept in <Folder>/_Parts are only used when nothing else exists.
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> Assets;
		Registry.GetAssetsByPath(FName(*Folder), Assets, /*bRecursive=*/true);
		const FName Prefixed(*FString::Printf(TEXT("SM_%s"), *Name));
		UStaticMesh* Largest = nullptr;
		UStaticMesh* LargestPart = nullptr;
		double BestSize = -1.0;
		double BestPartSize = -1.0;
		int32 NumMeshes = 0;
		for (const FAssetData& Asset : Assets)
		{
			if (Asset.AssetClassPath != UStaticMesh::StaticClass()->GetClassPathName())
			{
				continue;
			}
			++NumMeshes;
			const bool bPart = Asset.PackagePath.ToString().Contains(TEXT("/_Parts"));
			if (!bPart && Asset.AssetName == Prefixed)
			{
				Mesh = Cast<UStaticMesh>(Asset.GetAsset());
				continue;
			}
			if (Mesh || Asset.AssetName == Prefixed)
			{
				continue;
			}
			if (UStaticMesh* Candidate = Cast<UStaticMesh>(Asset.GetAsset()))
			{
				const double Size = Candidate->GetBounds().BoxExtent.SizeSquared();
				double& Best = bPart ? BestPartSize : BestSize;
				if (Size > Best)
				{
					Best = Size;
					(bPart ? LargestPart : Largest) = Candidate;
				}
			}
		}
		if (!Mesh)
		{
			Mesh = Largest ? Largest : LargestPart;
		}
		static TSet<FName> Logged;
		if (Mesh && NumMeshes > 1 && !Logged.Contains(Id))
		{
			Logged.Add(Id);
			UE_LOG(LogTemp, Warning, TEXT("MythVisuals::PropMesh: %s has no combined mesh '%s' (%d static meshes): using %s"),
				*Folder, *Name, NumMeshes, *Mesh->GetName());
		}
	}
	if (!Mesh)
	{
		Missing.Add(Id);
		return nullptr;
	}
	Cache.Add(Id, Mesh);
	return Mesh;
}

UMaterialInterface* MythVisuals::DecalMaterial(EMythDecal Kind)
{
	const TCHAR* Name = nullptr;
	switch (Kind)
	{
	case EMythDecal::Cracks: Name = TEXT("Cracks"); break;
	case EMythDecal::Moss: Name = TEXT("Moss"); break;
	case EMythDecal::Dirt: Name = TEXT("Dirt"); break;
	case EMythDecal::Scorch: Name = TEXT("Scorch"); break;
	case EMythDecal::IchorStain: Name = TEXT("IchorStain"); break;
	case EMythDecal::Blood: Name = TEXT("Blood"); break;
	default: return nullptr;
	}
	return LoadMaterialCached(FString(TEXT("MI_Decal_")) + Name);
}

UDecalComponent* MythVisuals::SpawnDecal(UObject* WorldContext, EMythDecal Kind, const FVector& Location, const FRotator& Rotation, const FVector& Size, float LifeSpan)
{
	UMaterialInterface* Material = DecalMaterial(Kind);
	if (!Material || !WorldContext)
	{
		return nullptr;
	}
	UDecalComponent* Decal = UGameplayStatics::SpawnDecalAtLocation(WorldContext, Material, Size, Location, Rotation, LifeSpan);
	if (Decal)
	{
		Decal->SetFadeScreenSize(0.002f);
	}
	return Decal;
}
