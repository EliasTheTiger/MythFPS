#include "Core/MythGameMode.h"
#include "Core/MythHUD.h"
#include "Core/MythVisuals.h"
#include "AI/MythEnemy.h"
#include "AI/MythEncounter.h"
#include "AI/Bosses/MythBossArena.h"
#include "Player/MythCharacter.h"
#include "Player/MythPlayerController.h"
#include "Progression/MythProgressionSubsystem.h"
#include "World/MythArenaBuilder.h"
#include "World/Exploration/MythRegionBuilder.h"
#include "World/Exploration/MythExplorationSubsystem.h"
#include "GameFramework/PlayerStart.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "UObject/Package.h"

#define LOCTEXT_NAMESPACE "MythGameMode"

const FName AMythGameMode::EventAltarActivated(TEXT("AltarActivated"));
const FName AMythGameMode::EventSecretFound(TEXT("SecretFound"));

AMythGameMode::AMythGameMode()
{
	DefaultPawnClass = AMythCharacter::StaticClass();
	PlayerControllerClass = AMythPlayerController::StaticClass();
	HUDClass = AMythHUD::StaticClass();
}

void AMythGameMode::StartPlay()
{
	Super::StartPlay();

	if (!bBuildTestArenaWhenLevelIsEmpty)
	{
		return;
	}
	UWorld* World = GetWorld();
	// Engine stock maps (e.g. /Engine/Maps/Entry, the slice's default map) ship with their own
	// PlayerStart, so only a PlayerStart on a project map means "hand-built level".
	const bool bIsEngineMap = World->GetOutermost()->GetName().StartsWith(TEXT("/Engine/"));
	const bool bHasPlayerStart = !bIsEngineMap && (TActorIterator<APlayerStart>(World) ? true : false);
	const bool bHasBuilder = TActorIterator<AMythArenaBuilder>(World) ? true : false;
	if (bHasPlayerStart || bHasBuilder)
	{
		UE_LOG(LogTemp, Log, TEXT("MythGameMode: level has its own PlayerStart or arena builder, skipping generated arena."));
		return;
	}
	UE_LOG(LogTemp, Log, TEXT("MythGameMode: building generated arena on map %s."), *World->GetOutermost()->GetName());

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AMythArenaBuilder* Builder = World->SpawnActor<AMythArenaBuilder>(AMythArenaBuilder::StaticClass(), FTransform::Identity, Params))
	{
		Arena = Builder;
		Builder->Build();
		Builder->PlacePlayers();
	}

	// The rest of the Woven Lands: regions linked by Gates of the Weave.
	if (AMythRegionBuilder* Regions = World->SpawnActor<AMythRegionBuilder>(AMythRegionBuilder::StaticClass(), FTransform::Identity, Params))
	{
		Regions->BuildRegions();
	}
	// After a death (the level restarts) continue from the region the heroine was exploring.
	if (UMythExplorationSubsystem* Exploration = UMythExplorationSubsystem::Get(this))
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			Exploration->ApplyCheckpoint(It->Get());
		}
	}
}

void AMythGameMode::RestartPlayer(AController* NewPlayer)
{
	Super::RestartPlayer(NewPlayer);
	if (Arena.IsValid())
	{
		Arena->PlacePlayers();
		if (UMythExplorationSubsystem* Exploration = UMythExplorationSubsystem::Get(this))
		{
			Exploration->ApplyCheckpoint(NewPlayer);
		}
	}
}

void AMythGameMode::RegisterEnemy(AMythEnemy* Enemy)
{
	if (Enemy)
	{
		Enemies.AddUnique(Enemy);
	}
}

int32 AMythGameMode::GetAliveEnemyCount() const
{
	int32 Alive = 0;
	for (const TWeakObjectPtr<AMythEnemy>& Enemy : Enemies)
	{
		if (Enemy.IsValid() && !Enemy->IsDead())
		{
			++Alive;
		}
	}
	return Alive;
}

void AMythGameMode::NotifyEnemyKilled(AMythEnemy* Enemy)
{
	++EnemiesKilled;
	if (!bCompletionAnnounced && HasObjectiveEvent(EventAltarActivated) && GetAliveEnemyCount() == 0)
	{
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			Progression->Toast(LOCTEXT("Cleared", "Святилище очищено. Обыщите руины: за бронзовой печатью что-то есть"), MythPalette::DivineGold);
		}
	}
}

void AMythGameMode::NotifyObjectiveEvent(FName EventId)
{
	if (EventId.IsNone() || ObjectiveEvents.Contains(EventId))
	{
		return;
	}
	ObjectiveEvents.Add(EventId);

	// Wake up encounters bound to this event (e.g. the ambush at the altar).
	for (TActorIterator<AMythEncounter> It(GetWorld()); It; ++It)
	{
		if (It->ActivationEvent == EventId)
		{
			It->Activate();
		}
	}

	if (HasObjectiveEvent(EventAltarActivated) && HasObjectiveEvent(EventSecretFound) && !bCompletionAnnounced)
	{
		bCompletionAnnounced = true;
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			Progression->Toast(LOCTEXT("SliceDone", "Вертикальный срез пройден. Спасибо за игру!"), MythPalette::DivineGold);
		}
	}
}

FText AMythGameMode::GetObjectiveText() const
{
	const int32 Alive = GetAliveEnemyCount();
	const AMythBossArena* BossArena = nullptr;
	for (TActorIterator<AMythBossArena> It(GetWorld()); It; ++It)
	{
		BossArena = *It;
		break;
	}
	if (BossArena && BossArena->GetState() == EMythBossArenaState::Fight)
	{
		return LOCTEXT("ObjBoss", "Одолейте Ушумгаля, Стража кедровых врат. Прыгайте через ударные волны, бейте в светящееся слабое место");
	}
	if (!HasObjectiveEvent(EventAltarActivated))
	{
		return FText::Format(LOCTEXT("ObjAltar", "Пробейтесь к алтарю павшего бога в глубине святилища  ·  врагов рядом: {0}"), Alive);
	}
	if (Alive > 0)
	{
		return FText::Format(LOCTEXT("ObjAmbush", "Хтонийцы вырвались из-под земли! Отбейтесь  ·  осталось: {0}"), Alive);
	}
	if (!HasObjectiveEvent(EventSecretFound))
	{
		return LOCTEXT("ObjSecret", "Найдите тайник за бронзовой печатью (расплавьте её Кузнечным жаром, Q)");
	}
	if (BossArena && BossArena->GetState() == EMythBossArenaState::Open)
	{
		return LOCTEXT("ObjBossPortal", "В храме горит портал Кедровых врат: за ним ждёт страж (испытание для сильных)");
	}
	return LOCTEXT("ObjDone", "Святилище пройдено. Врата Сплетения у входа ведут дальше: Некрополь Ирсу и Велесово урочище");
}

#undef LOCTEXT_NAMESPACE
