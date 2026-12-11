#include "Core/MythVisuals.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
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

UMaterialInterface* MythVisuals::BaseMaterial()
{
	static TWeakObjectPtr<UMaterialInterface> Cache;
	return LoadCached(Cache, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
}

UMaterialInstanceDynamic* MythVisuals::MakeTint(UObject* Outer, const FLinearColor& Color)
{
	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMaterial(), Outer);
	if (MID)
	{
		MID->SetVectorParameterValue(TEXT("Color"), Color);
	}
	return MID;
}

UMaterialInstanceDynamic* MythVisuals::Tint(UMeshComponent* Mesh, const FLinearColor& Color)
{
	if (!Mesh)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* MID = MakeTint(Mesh, Color);
	const int32 NumSlots = FMath::Max(1, Mesh->GetNumMaterials());
	for (int32 Slot = 0; Slot < NumSlots; ++Slot)
	{
		Mesh->SetMaterial(Slot, MID);
	}
	return MID;
}
