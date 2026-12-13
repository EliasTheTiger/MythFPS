#include "World/Ambient/MythLifeDressing.h"
#include "World/Ambient/MythLifeBanner.h"
#include "World/Ambient/MythLifeCreatures.h"
#include "World/Ambient/MythLifeLights.h"
#include "Engine/World.h"

namespace MythLifeDressingLocal
{
	template <typename T>
	T* Begin(UWorld* World, const FTransform& Transform)
	{
		return World ? World->SpawnActorDeferred<T>(T::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn) : nullptr;
	}

	template <typename T>
	T* Finish(T* Actor, const FTransform& Transform)
	{
		if (Actor)
		{
			Actor->FinishSpawning(Transform);
		}
		return Actor;
	}
}

AActor* MythLife::SpawnWallTorch(UWorld* World, const FVector& Location, const FRotator& Rotation)
{
	using namespace MythLifeDressingLocal;
	const FTransform Transform(FRotator(0.f, Rotation.Yaw, 0.f), Location);
	return Finish(Begin<AMythWallTorch>(World, Transform), Transform);
}

AActor* MythLife::SpawnHangingLantern(UWorld* World, const FVector& Anchor)
{
	using namespace MythLifeDressingLocal;
	const FTransform Transform(FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), Anchor);
	AMythHangingLantern* Lantern = Begin<AMythHangingLantern>(World, Transform);
	if (Lantern)
	{
		Lantern->ChainLinks = FMath::RandRange(3, 6);
		Lantern->WindExposure = 0.6f;
	}
	return Finish(Lantern, Transform);
}

AActor* MythLife::SpawnWallLantern(UWorld* World, const FVector& Anchor, float Yaw, float ArmLength)
{
	using namespace MythLifeDressingLocal;
	const FTransform Transform(FRotator(0.f, Yaw, 0.f), Anchor);
	AMythHangingLantern* Lantern = Begin<AMythHangingLantern>(World, Transform);
	if (Lantern)
	{
		Lantern->ArmLength = FMath::Max(ArmLength, 10.f);
		Lantern->ChainLinks = 2;
	}
	return Finish(Lantern, Transform);
}

AActor* MythLife::SpawnBanner(UWorld* World, const FVector& Top, const FRotator& Rotation, float Width, float Length, uint8 Pantheon)
{
	using namespace MythLifeDressingLocal;
	const FTransform Transform(FRotator(0.f, Rotation.Yaw, 0.f), Top);
	AMythBanner* Banner = Begin<AMythBanner>(World, Transform);
	if (Banner)
	{
		Banner->Width = FMath::Max(Width, 20.f);
		Banner->Length = FMath::Max(Length, 30.f);
		Banner->Pantheon = Pantheon % 5;
	}
	return Finish(Banner, Transform);
}

AActor* MythLife::SpawnBannerStandard(UWorld* World, const FVector& GroundLocation, float Yaw, uint8 Pantheon, float PostHeight)
{
	using namespace MythLifeDressingLocal;
	const float Height = FMath::Max(PostHeight, 150.f);
	const FTransform Transform(FRotator(0.f, Yaw, 0.f), GroundLocation + FVector(0.f, 0.f, Height));
	AMythBanner* Banner = Begin<AMythBanner>(World, Transform);
	if (Banner)
	{
		Banner->bFreeStanding = true;
		Banner->PostHeight = Height;
		Banner->Width = 110.f;
		Banner->Length = FMath::Min(260.f, Height - 120.f);
		Banner->Pantheon = Pantheon % 5;
	}
	return Finish(Banner, Transform);
}

AActor* MythLife::SpawnBirdFlock(UWorld* World, const FVector& Perch, int32 Count)
{
	using namespace MythLifeDressingLocal;
	const FTransform Transform(Perch);
	AMythBirdFlock* Flock = Begin<AMythBirdFlock>(World, Transform);
	if (Flock)
	{
		Flock->Count = FMath::Clamp(Count, 8, 20);
	}
	return Finish(Flock, Transform);
}

AActor* MythLife::SpawnRockTrickle(UWorld* World, const FVector& CliffTop, const FVector& Down)
{
	using namespace MythLifeDressingLocal;
	const FTransform Transform(CliffTop);
	AMythRockTrickle* Trickle = Begin<AMythRockTrickle>(World, Transform);
	if (Trickle)
	{
		Trickle->Down = Down.IsNearlyZero() ? FVector(0.f, 0.f, -1.f) : Down.GetSafeNormal();
	}
	return Finish(Trickle, Transform);
}
