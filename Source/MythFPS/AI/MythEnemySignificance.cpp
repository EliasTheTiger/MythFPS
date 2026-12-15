#include "AI/MythEnemySignificance.h"
#include "AI/MythEnemy.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

TStatId UMythEnemySignificance::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMythEnemySignificance, STATGROUP_Tickables);
}

bool UMythEnemySignificance::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UMythEnemySignificance::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	SinceUpdate += DeltaTime;
	if (SinceUpdate < 0.2f)
	{
		return;
	}
	SinceUpdate = 0.f;

	UWorld* World = GetWorld();
	const APlayerCameraManager* Camera = World ? UGameplayStatics::GetPlayerCameraManager(World, 0) : nullptr;
	if (!Camera)
	{
		return;
	}
	const FVector Eye = Camera->GetCameraLocation();

	struct FRanked
	{
		AMythEnemy* Enemy = nullptr;
		float DistSq = 0.f;
		bool bSeen = false;
	};
	TArray<FRanked, TInlineAllocator<64>> Ranked;
	for (TActorIterator<AMythEnemy> It(World); It; ++It)
	{
		AMythEnemy* Enemy = *It;
		if (!IsValid(Enemy))
		{
			continue;
		}
		if (const USkeletalMeshComponent* Body = Enemy->GetMesh())
		{
			if (USkinnedAsset* Asset = Body->GetSkinnedAsset())
			{
				KeepLoaded.AddUnique(Asset);
			}
		}
		if (Enemy->IsDead())
		{
			Enemy->ApplySignificance(0, false);
			continue;
		}
		FRanked Entry;
		Entry.Enemy = Enemy;
		Entry.DistSq = FVector::DistSquared(Eye, Enemy->GetActorLocation());
		Entry.bSeen = Enemy->WasRecentlyRendered(0.3f);
		Ranked.Add(Entry);
	}
	Ranked.Sort([](const FRanked& A, const FRanked& B) { return A.DistSq < B.DistSq; });

	int32 Lights = 0;
	for (const FRanked& Entry : Ranked)
	{
		const float Distance = FMath::Sqrt(Entry.DistSq);
		int32 Tier = 2;
		if (Entry.Enemy->IsBoss())
		{
			Tier = 0;
		}
		else if (Distance < 3000.f)
		{
			// Close behind the heroine still counts: it may strike any moment.
			Tier = Entry.bSeen ? 0 : 1;
		}
		else if (Distance < 7000.f && Entry.bSeen)
		{
			Tier = 1;
		}
		const bool bLight = (Entry.bSeen || Entry.Enemy->IsBoss()) && Distance < 4500.f && Lights < MaxGlowLights;
		Lights += bLight ? 1 : 0;
		Entry.Enemy->ApplySignificance(Tier, bLight);
	}
}
