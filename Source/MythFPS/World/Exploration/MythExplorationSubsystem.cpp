#include "World/Exploration/MythExplorationSubsystem.h"
#include "World/Exploration/MythExplorationObjects.h"
#include "World/MythWorldObjects.h"
#include "Core/MythGameMode.h"
#include "Core/MythVisuals.h"
#include "Progression/MythProgressionSubsystem.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "MythExploration"

namespace MythExplorationLocal
{
	constexpr float BannerDuration = 5.5f;
	constexpr float ResonanceRadius = 1500.f;
	constexpr float FadeTime = 0.45f;
	constexpr int32 FirstVisitExperience = 40;

	FName VisitedKey(FName RegionId)
	{
		return FName(*FString::Printf(TEXT("Visited_%s"), *RegionId.ToString()));
	}
}

UMythExplorationSubsystem* UMythExplorationSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UMythExplorationSubsystem>() : nullptr;
}

bool UMythExplorationSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UMythExplorationSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Hand-made maps: pick up whatever exploration actors the designers placed.
	RescanWorld();
}

TStatId UMythExplorationSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMythExplorationSubsystem, STATGROUP_Tickables);
}

void UMythExplorationSubsystem::RegisterRegion(const FMythRegionInfo& Region)
{
	Regions.RemoveAll([&Region](const FMythRegionInfo& Existing) { return Existing.Id == Region.Id; });
	Regions.Add(Region);
}

const FMythRegionInfo* UMythExplorationSubsystem::FindRegion(FName RegionId) const
{
	if (RegionId.IsNone())
	{
		return nullptr;
	}
	return Regions.FindByPredicate([RegionId](const FMythRegionInfo& Region) { return Region.Id == RegionId; });
}

FName UMythExplorationSubsystem::FindRegionAt(const FVector& Location) const
{
	for (const FMythRegionInfo& Region : Regions)
	{
		if (Region.Contains(Location))
		{
			return Region.Id;
		}
	}
	return NAME_None;
}

void UMythExplorationSubsystem::RescanWorld()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	Markers.Reset();
	bScanned = true;

	auto Add = [this](AActor* Actor, EMythMarkerKind Kind, const FText& Label, FName Key)
	{
		FMythMapMarker Marker;
		Marker.Actor = Actor;
		Marker.Location = Actor->GetActorLocation();
		Marker.Kind = Kind;
		Marker.Label = Label;
		Marker.CompletionKey = Key;
		Marker.RegionId = FindRegionAt(Marker.Location);
		Markers.Add(Marker);
	};

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (const AMythPointOfInterest* Poi = Cast<AMythPointOfInterest>(Actor))
		{
			Add(Actor, EMythMarkerKind::Landmark, Poi->DisplayName, Poi->PersistentId);
		}
		else if (const AMythGodShard* Shard = Cast<AMythGodShard>(Actor))
		{
			Add(Actor, EMythMarkerKind::Shard, LOCTEXT("ShardLabel", "Осколок бога"), Shard->PersistentId);
		}
		else if (const AMythZoneGate* Gate = Cast<AMythZoneGate>(Actor))
		{
			Add(Actor, EMythMarkerKind::Gate, Gate->ObjectName, NAME_None);
		}
		else if (const AMythAltar* Altar = Cast<AMythAltar>(Actor))
		{
			Add(Actor, EMythMarkerKind::Landmark, Altar->ObjectName, Altar->PersistentId);
		}
		else if (const AMythLoreTablet* Tablet = Cast<AMythLoreTablet>(Actor))
		{
			Add(Actor, EMythMarkerKind::Lore, Tablet->ObjectName, Tablet->PersistentId);
		}
		else if (const AMythTreasury* Treasury = Cast<AMythTreasury>(Actor))
		{
			Add(Actor, EMythMarkerKind::Cache, Treasury->ObjectName, Treasury->PersistentId);
		}
	}
}

bool UMythExplorationSubsystem::IsMarkerDone(const FMythMapMarker& Marker) const
{
	if (Marker.CompletionKey.IsNone())
	{
		return false;
	}
	const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	return Progression && Progression->IsInteractableUsed(Marker.CompletionKey);
}

FMythRegionStats UMythExplorationSubsystem::GetRegionStats(FName RegionId) const
{
	FMythRegionStats Stats;
	for (const FMythMapMarker& Marker : Markers)
	{
		if (Marker.RegionId != RegionId || Marker.CompletionKey.IsNone())
		{
			continue;
		}
		const int32 Done = IsMarkerDone(Marker) ? 1 : 0;
		switch (Marker.Kind)
		{
		case EMythMarkerKind::Landmark: Stats.Landmarks++; Stats.LandmarksDone += Done; break;
		case EMythMarkerKind::Cache:    Stats.Caches++;    Stats.CachesDone += Done;    break;
		case EMythMarkerKind::Shard:    Stats.Shards++;    Stats.ShardsDone += Done;    break;
		case EMythMarkerKind::Lore:     Stats.Lore++;      Stats.LoreDone += Done;      break;
		default: break;
		}
	}
	return Stats;
}

int32 UMythExplorationSubsystem::GetShardsCollected() const
{
	int32 Count = 0;
	for (const FMythMapMarker& Marker : Markers)
	{
		Count += (Marker.Kind == EMythMarkerKind::Shard && IsMarkerDone(Marker)) ? 1 : 0;
	}
	return Count;
}

int32 UMythExplorationSubsystem::GetShardsTotal() const
{
	int32 Count = 0;
	for (const FMythMapMarker& Marker : Markers)
	{
		Count += Marker.Kind == EMythMarkerKind::Shard ? 1 : 0;
	}
	return Count;
}

void UMythExplorationSubsystem::NotifyShardCollected()
{
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	if (!Progression)
	{
		return;
	}
	const int32 Collected = GetShardsCollected();
	const int32 Total = GetShardsTotal();
	Progression->Toast(FText::Format(LOCTEXT("ShardCount", "Осколок бога: {0} из {1}"), Collected, Total), MythPalette::DivineGold);
	if (Collected > 0 && Collected % ShardsPerSparkPoint == 0)
	{
		Progression->AddSparkPoints(1);
		Progression->Toast(LOCTEXT("ShardSpark", "Осколки сложились в искру: +1 Очко Искры"), MythPalette::DivineGold);
	}
	if (Total > 0 && Collected == Total)
	{
		Progression->Toast(LOCTEXT("ShardAll", "Все осколки в этих землях собраны. Искра помнит лицо мёртвого бога"), MythPalette::DivineGold);
	}
}

float UMythExplorationSubsystem::GetBannerAlpha() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}
	const float Age = World->GetTimeSeconds() - BannerStartTime;
	if (Age < 0.f || Age > MythExplorationLocal::BannerDuration)
	{
		return 0.f;
	}
	const float FadeIn = FMath::Clamp(Age / 0.8f, 0.f, 1.f);
	const float FadeOut = FMath::Clamp((MythExplorationLocal::BannerDuration - Age) / 1.2f, 0.f, 1.f);
	return FMath::Min(FadeIn, FadeOut);
}

void UMythExplorationSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (!World || !World->HasBegunPlay())
	{
		return;
	}
	if (!bScanned)
	{
		RescanWorld();
	}
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Pawn || bTraveling)
	{
		return;
	}
	const FVector Location = Pawn->GetActorLocation();

	const FName RegionId = FindRegionAt(Location);
	if (RegionId != CurrentRegion && !RegionId.IsNone())
	{
		EnterRegion(RegionId, Pawn);
	}

	// Fell off the edge of a floating region: the Weave pulls her back.
	if (const FMythRegionInfo* Region = GetCurrentRegion())
	{
		if (Location.Z < Region->KillZ)
		{
			if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
			{
				Progression->Toast(LOCTEXT("FallRescue", "Сплетение не отпускает: вас вернуло к вратам"), FLinearColor(0.7f, 0.8f, 1.f));
			}
			TravelTo(Pawn, Region->Entry);
			return;
		}
	}

	// Resonance with hidden things (cheap: a few times per second).
	const float Now = World->GetTimeSeconds();
	if (Now >= NextResonanceUpdate)
	{
		NextResonanceUpdate = Now + 0.25f;
		float Best = 0.f;
		for (const FMythMapMarker& Marker : Markers)
		{
			if ((Marker.Kind != EMythMarkerKind::Cache && Marker.Kind != EMythMarkerKind::Shard) || IsMarkerDone(Marker))
			{
				continue;
			}
			const float Distance = FVector::Dist(Marker.Location, Location);
			Best = FMath::Max(Best, 1.f - Distance / MythExplorationLocal::ResonanceRadius);
		}
		Resonance = FMath::Clamp(Best, 0.f, 1.f);
	}
}

void UMythExplorationSubsystem::EnterRegion(FName RegionId, APawn* Pawn)
{
	CurrentRegion = RegionId;
	const FMythRegionInfo* Region = FindRegion(RegionId);
	if (!Region)
	{
		return;
	}

	BannerTitle = Region->DisplayName;
	BannerSubtitle = Region->Subtitle;
	BannerColor = Region->Accent;
	BannerStartTime = GetWorld()->GetTimeSeconds();

	if (UGameInstance* GameInstance = GetWorld()->GetGameInstance())
	{
		if (UMythJourneySubsystem* Journey = GameInstance->GetSubsystem<UMythJourneySubsystem>())
		{
			Journey->CheckpointRegion = Region->bIsCheckpoint ? RegionId : NAME_None;
		}
	}

	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		const FName Key = MythExplorationLocal::VisitedKey(RegionId);
		if (!Progression->IsInteractableUsed(Key))
		{
			Progression->MarkInteractableUsed(Key);
			if (Region->bIsCheckpoint)
			{
				Progression->AddExperience(MythExplorationLocal::FirstVisitExperience);
				Progression->Toast(FText::Format(LOCTEXT("NewRegion", "Новые земли: {0}  +{1} опыта"), Region->DisplayName, MythExplorationLocal::FirstVisitExperience), Region->Accent);
			}
		}
	}

	// Encounters and scripted beats can listen for "Region_<Id>".
	if (AMythGameMode* GameMode = GetWorld()->GetAuthGameMode<AMythGameMode>())
	{
		GameMode->NotifyObjectiveEvent(FName(*FString::Printf(TEXT("Region_%s"), *RegionId.ToString())));
	}
	OnRegionEntered.Broadcast(RegionId);
}

void UMythExplorationSubsystem::TravelTo(APawn* Pawn, const FTransform& Destination)
{
	if (!Pawn || bTraveling)
	{
		return;
	}
	APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	if (!PC || !PC->PlayerCameraManager)
	{
		TeleportNow(Pawn, Destination);
		return;
	}
	bTraveling = true;
	PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, MythExplorationLocal::FadeTime, FLinearColor(0.02f, 0.06f, 0.06f), false, true);

	TWeakObjectPtr<APawn> WeakPawn = Pawn;
	FTimerHandle Handle;
	GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, WeakPawn, Destination]()
	{
		bTraveling = false;
		APawn* TravelPawn = WeakPawn.Get();
		if (!TravelPawn)
		{
			return;
		}
		TeleportNow(TravelPawn, Destination);
		if (APlayerController* TravelPC = Cast<APlayerController>(TravelPawn->GetController()))
		{
			if (TravelPC->PlayerCameraManager)
			{
				TravelPC->PlayerCameraManager->StartCameraFade(1.f, 0.f, MythExplorationLocal::FadeTime * 1.6f, FLinearColor(0.02f, 0.06f, 0.06f), false, false);
			}
		}
	}), MythExplorationLocal::FadeTime + 0.05f, false);
}

void UMythExplorationSubsystem::TeleportNow(APawn* Pawn, const FTransform& Destination)
{
	const FRotator Facing(0.f, Destination.Rotator().Yaw, 0.f);
	if (ACharacter* Character = Cast<ACharacter>(Pawn))
	{
		Character->GetCharacterMovement()->StopMovementImmediately();
	}
	Pawn->TeleportTo(Destination.GetLocation(), Facing, false, true);
	if (AController* Controller = Pawn->GetController())
	{
		Controller->SetControlRotation(Facing);
	}
	// Region change is detected on the next tick (banner, checkpoint).
}

bool UMythExplorationSubsystem::ApplyCheckpoint(AController* Controller)
{
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	const UMythJourneySubsystem* Journey = GameInstance ? GameInstance->GetSubsystem<UMythJourneySubsystem>() : nullptr;
	if (!Pawn || !Journey)
	{
		return false;
	}
	const FMythRegionInfo* Region = FindRegion(Journey->CheckpointRegion);
	if (!Region || !Region->bIsCheckpoint)
	{
		return false;
	}
	TeleportNow(Pawn, Region->Entry);
	return true;
}

#undef LOCTEXT_NAMESPACE
