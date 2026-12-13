#include "World/Ambient/MythWeatherWorld.h"
#include "World/Ambient/MythWaterBody.h"
#include "Core/MythVisuals.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"

UMaterialInterface* MythWeatherWorld::FxMaterial(const TCHAR* Name)
{
	static TMap<FString, TWeakObjectPtr<UMaterialInterface>> Cache;
	static TSet<FString> Missing;
	const FString Key(Name);
	if (Missing.Contains(Key))
	{
		return nullptr;
	}
	if (const TWeakObjectPtr<UMaterialInterface>* Found = Cache.Find(Key))
	{
		if (Found->IsValid())
		{
			return Found->Get();
		}
	}
	const FString Path = FString::Printf(TEXT("/Game/Myth/Materials/FX/%s.%s"), Name, Name);
	UMaterialInterface* Loaded = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Loaded)
	{
		Missing.Add(Key);
		return nullptr;
	}
	Cache.Add(Key, Loaded);
	return Loaded;
}

AMythWaterBody* MythWeatherWorld::SpawnWater(UWorld* World, const FVector& Center, const FVector2D& HalfExtent, float Yaw, EMythWaterStyle Style)
{
	if (!World)
	{
		return nullptr;
	}
	float RimHeight = 0.f;
	float Depth = 45.f;
	FLinearColor Shallow(0.08f, 0.2f, 0.22f);
	FLinearColor Deep(0.01f, 0.05f, 0.07f);
	FVector2D Flow = FVector2D::ZeroVector;
	EMythSurface RimSurface = EMythSurface::Marble;
	FLinearColor RimColor = MythPalette::Marble;
	switch (Style)
	{
	case EMythWaterStyle::Reflecting:
		RimHeight = 28.f;
		break;
	case EMythWaterStyle::Stream:
		Depth = 35.f;
		Shallow = FLinearColor(0.12f, 0.2f, 0.13f);
		Deep = FLinearColor(0.02f, 0.06f, 0.04f);
		Flow = FVector2D(FRotator(0.f, Yaw, 0.f).Vector()) * 60.f;
		break;
	case EMythWaterStyle::Black:
		RimHeight = 30.f;
		Depth = 400.f;
		Shallow = FLinearColor(0.02f, 0.02f, 0.03f);
		Deep = FLinearColor(0.f, 0.f, 0.004f);
		RimSurface = EMythSurface::Basalt;
		RimColor = MythPalette::Basalt;
		break;
	}

	// Pools: the surface sits 5 cm below the curb top. Streams: just above the ground.
	const float SurfaceOffset = RimHeight > 0.f ? RimHeight - 5.f : 3.f;
	const FTransform Transform(FRotator(0.f, Yaw, 0.f), Center + FVector(0.f, 0.f, SurfaceOffset));
	AMythWaterBody* Water = World->SpawnActorDeferred<AMythWaterBody>(AMythWaterBody::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Water)
	{
		return nullptr;
	}
	Water->HalfExtent = HalfExtent;
	Water->Depth = Depth;
	Water->ShallowColor = Shallow;
	Water->DeepColor = Deep;
	Water->Flow = Flow;
	Water->RimHeight = RimHeight;
	Water->RimSurface = RimSurface;
	Water->RimColor = RimColor;
	Water->FinishSpawning(Transform);
	return Water;
}

AMythWaterBody* MythWeatherWorld::SpawnPool(UWorld* World, const FVector& Center, const FVector2D& HalfExtent, float Yaw)
{
	return SpawnWater(World, Center, HalfExtent, Yaw, EMythWaterStyle::Reflecting);
}
