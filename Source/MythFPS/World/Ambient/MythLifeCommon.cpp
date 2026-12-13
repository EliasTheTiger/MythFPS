#include "World/Ambient/MythLifeCommon.h"
#include "Core/MythVisuals.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	template <typename T>
	T* LoadCachedByPath(TMap<FString, TWeakObjectPtr<T>>& Cache, TSet<FString>& Missing, const FString& Path)
	{
		if (Missing.Contains(Path))
		{
			return nullptr;
		}
		if (TWeakObjectPtr<T>* Found = Cache.Find(Path))
		{
			if (Found->IsValid())
			{
				return Found->Get();
			}
		}
		T* Loaded = LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Loaded)
		{
			Missing.Add(Path);
			return nullptr;
		}
		Cache.Add(Path, Loaded);
		return Loaded;
	}
}

UStaticMesh* MythLifeUtil::PropMesh(const TCHAR* Id)
{
	static TMap<FString, TWeakObjectPtr<UStaticMesh>> Cache;
	static TSet<FString> Missing;
	if (!Id || !*Id)
	{
		return nullptr;
	}
	// Poly Haven imports live under /Game/Myth/CC0/Props; older installs used /Game/Myth/Props.
	if (UStaticMesh* Mesh = LoadCachedByPath(Cache, Missing, FString::Printf(TEXT("/Game/Myth/CC0/Props/%s/%s.%s"), Id, Id, Id)))
	{
		return Mesh;
	}
	return LoadCachedByPath(Cache, Missing, FString::Printf(TEXT("/Game/Myth/Props/%s/%s.%s"), Id, Id, Id));
}

UMaterialInterface* MythLifeUtil::LifeMaterial(const TCHAR* Name)
{
	static TMap<FString, TWeakObjectPtr<UMaterialInterface>> Cache;
	static TSet<FString> Missing;
	return LoadCachedByPath(Cache, Missing, FString::Printf(TEXT("/Game/Myth/Materials/Life/%s.%s"), Name, Name));
}

UMaterialInterface* MythLifeUtil::MythMaterial(const TCHAR* Name)
{
	static TMap<FString, TWeakObjectPtr<UMaterialInterface>> Cache;
	static TSet<FString> Missing;
	return LoadCachedByPath(Cache, Missing, FString::Printf(TEXT("/Game/Myth/Materials/%s.%s"), Name, Name));
}

UStaticMeshComponent* MythLifeUtil::AddPart(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& RelativeLocation,
	const FVector& SizeCm, const FRotator& RelativeRotation, EMythSurface Surface, const FLinearColor& Color, bool bCastShadow)
{
	if (!Owner || !Mesh)
	{
		return nullptr;
	}
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Owner);
	if (!Part)
	{
		return nullptr;
	}
	Part->SetStaticMesh(Mesh);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetCastShadow(bCastShadow);
	Part->SetCanEverAffectNavigation(false);
	if (Parent)
	{
		Part->SetupAttachment(Parent);
	}
	Part->SetRelativeLocation(RelativeLocation);
	Part->SetRelativeRotation(RelativeRotation);
	Part->SetRelativeScale3D(SizeCm / 100.f);
	// Small dressing parts vanish with distance (a bracket is invisible at 60 m anyway).
	Part->SetCullDistance(FMath::Clamp(SizeCm.GetMax() * 120.f, 3000.f, 15000.f));
	Part->RegisterComponent();
	MythVisuals::Paint(Part, Surface, Color);
	return Part;
}

UStaticMeshComponent* MythLifeUtil::AddHangingProp(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& TopRelativeLocation,
	float TargetHeightCm, bool bCastShadow)
{
	if (!Owner || !Mesh)
	{
		return nullptr;
	}
	const FBox Box = Mesh->GetBoundingBox();
	const float Height = Box.Max.Z - Box.Min.Z;
	const float Scale = Height > KINDA_SMALL_NUMBER ? TargetHeightCm / Height : 1.f;
	const FVector Center = Box.GetCenter();
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Owner);
	if (!Part)
	{
		return nullptr;
	}
	Part->SetStaticMesh(Mesh);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetCastShadow(bCastShadow);
	Part->SetCanEverAffectNavigation(false);
	if (Parent)
	{
		Part->SetupAttachment(Parent);
	}
	Part->SetRelativeScale3D(FVector(Scale));
	Part->SetRelativeLocation(TopRelativeLocation - FVector(Center.X, Center.Y, Box.Max.Z) * Scale);
	Part->SetCullDistance(8000.f);
	Part->RegisterComponent();
	return Part;
}

bool MythLifeUtil::GetViewLocation(const UWorld* World, FVector& OutLocation)
{
	if (!World)
	{
		return false;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC)
	{
		return false;
	}
	if (PC->PlayerCameraManager)
	{
		OutLocation = PC->PlayerCameraManager->GetCameraLocation();
		return true;
	}
	if (const APawn* Pawn = PC->GetPawn())
	{
		OutLocation = Pawn->GetActorLocation();
		return true;
	}
	return false;
}
