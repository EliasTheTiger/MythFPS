#include "Core/MythAudio.h"
#include "AI/MythEnemy.h"
#include "AI/MythEnemyAIController.h"
#include "AI/Bosses/MythBoss.h"
#include "Player/MythPlayerController.h"
#include "World/MythEnvironmentDirector.h"
#include "World/Ambient/MythWaterBody.h"
#include "World/Exploration/MythExplorationSubsystem.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"
#include "GameFramework/Pawn.h"

namespace MythAudioLocal
{
	const TCHAR* const Root = TEXT("/Game/Myth/Audio");
	constexpr int32 MaxVariants = 12;
	constexpr int32 MaxFireLoops = 6;
	constexpr float CombatHoldSeconds = 8.f;
	constexpr float CombatRange = 6000.f;

	struct FNamedCue
	{
		const TCHAR* Name;
		const TCHAR* Folder;
		float Volume;
		float PitchJitter;
		float Radius;
		float MinInterval;
	};

	// Every cue the game plays. Folder decides the sound class (see Tools/gen/audio.py).
	const FNamedCue Cues[] = {
		// weapons (the heroine's are 2D, enemies hear them as noise events)
		{ TEXT("SlingFire"),     TEXT("SFX"), 0.55f, 0.05f, 4000.f, 0.03f },
		{ TEXT("SlingRicochet"), TEXT("SFX"), 0.8f,  0.04f, 4000.f, 0.05f },
		{ TEXT("BoltFire"),      TEXT("SFX"), 0.8f,  0.04f, 4000.f, 0.05f },
		{ TEXT("BoltAlt"),       TEXT("SFX"), 0.85f, 0.03f, 4000.f, 0.05f },
		{ TEXT("ReloadSling"),   TEXT("SFX"), 0.6f,  0.02f, 1500.f, 0.2f },
		{ TEXT("ReloadBolt"),    TEXT("SFX"), 0.6f,  0.02f, 1500.f, 0.2f },
		{ TEXT("WeaponEquip"),   TEXT("SFX"), 0.5f,  0.05f, 1500.f, 0.1f },
		// impacts
		{ TEXT("ImpactStone"),   TEXT("SFX"), 0.6f,  0.08f, 2500.f, 0.02f },
		{ TEXT("ImpactFlesh"),   TEXT("SFX"), 0.75f, 0.08f, 2500.f, 0.02f },
		{ TEXT("ImpactWeak"),    TEXT("SFX"), 0.8f,  0.03f, 3000.f, 0.04f },
		{ TEXT("ImpactBolt"),    TEXT("SFX"), 0.8f,  0.06f, 3000.f, 0.03f },
		{ TEXT("Explosion"),     TEXT("SFX"), 1.f,   0.05f, 9000.f, 0.05f },
		// movement
		{ TEXT("StepStone"),     TEXT("SFX"), 0.35f, 0.07f, 1500.f, 0.08f },
		{ TEXT("StepGrass"),     TEXT("SFX"), 0.35f, 0.07f, 1500.f, 0.08f },
		{ TEXT("Jump"),          TEXT("SFX"), 0.45f, 0.05f, 1500.f, 0.1f },
		{ TEXT("Land"),          TEXT("SFX"), 0.6f,  0.05f, 1500.f, 0.15f },
		{ TEXT("Dash"),          TEXT("SFX"), 0.7f,  0.04f, 2000.f, 0.1f },
		{ TEXT("Slide"),         TEXT("SFX"), 0.5f,  0.04f, 1500.f, 0.2f },
		// world
		{ TEXT("BreakStone"),    TEXT("SFX"), 1.f,   0.05f, 7000.f, 0.1f },
		{ TEXT("BreakPottery"),  TEXT("SFX"), 0.8f,  0.06f, 3500.f, 0.05f },
		{ TEXT("BreakWood"),     TEXT("SFX"), 0.8f,  0.06f, 3500.f, 0.05f },
		{ TEXT("FireIgnite"),    TEXT("SFX"), 0.8f,  0.06f, 4000.f, 0.3f },
		{ TEXT("FireLoop"),      TEXT("SFX"), 0.45f, 0.08f, 1800.f, 0.f },
		{ TEXT("ForgeHeat"),     TEXT("SFX"), 0.9f,  0.03f, 4000.f, 0.2f },
		{ TEXT("ThunderNear"),   TEXT("SFX"), 0.9f,  0.05f, 0.f,    1.f },
		{ TEXT("ThunderFar"),    TEXT("SFX"), 0.7f,  0.06f, 0.f,    1.f },
		{ TEXT("Splash"),        TEXT("SFX"), 0.75f, 0.08f, 3000.f, 0.04f },
		{ TEXT("ShieldBreak"),   TEXT("SFX"), 0.9f,  0.03f, 4000.f, 0.1f },
		{ TEXT("OrbCast"),       TEXT("SFX"), 0.7f,  0.06f, 4000.f, 0.1f },
		{ TEXT("WispCast"),      TEXT("SFX"), 0.7f,  0.06f, 4000.f, 0.1f },
		{ TEXT("OrbImpact"),     TEXT("SFX"), 0.7f,  0.06f, 3000.f, 0.05f },
		{ TEXT("BossSlam"),      TEXT("SFX"), 1.f,   0.04f, 12000.f, 0.2f },
		{ TEXT("Shockwave"),     TEXT("SFX"), 0.8f,  0.04f, 9000.f, 0.2f },
		{ TEXT("GeyserWarn"),    TEXT("SFX"), 0.7f,  0.08f, 3500.f, 0.08f },
		{ TEXT("GeyserErupt"),   TEXT("SFX"), 0.8f,  0.06f, 4500.f, 0.08f },
		{ TEXT("Summon"),        TEXT("SFX"), 0.9f,  0.03f, 7000.f, 0.5f },
		{ TEXT("Altar"),         TEXT("SFX"), 0.9f,  0.f,   5000.f, 0.5f },
		{ TEXT("Pickup"),        TEXT("SFX"), 0.6f,  0.03f, 2000.f, 0.1f },
		{ TEXT("Lore"),          TEXT("SFX"), 0.7f,  0.f,   2000.f, 0.5f },
		// third weapon and close combat (wired to the combat feedback events)
		{ TEXT("BlunderbussFire"),   TEXT("SFX"), 0.9f, 0.04f, 6000.f, 0.05f },
		{ TEXT("ReloadBlunderbuss"), TEXT("SFX"), 0.6f, 0.02f, 1500.f, 0.2f },
		{ TEXT("MeleeHit"),      TEXT("SFX"), 0.9f,  0.06f, 2500.f, 0.05f },
		{ TEXT("MeleeWhiff"),    TEXT("SFX"), 0.5f,  0.08f, 1500.f, 0.05f },
		{ TEXT("Finisher"),      TEXT("SFX"), 1.f,   0.03f, 3000.f, 0.3f },
		{ TEXT("PerfectDodge"),  TEXT("SFX"), 0.8f,  0.f,   0.f,    0.3f },
		{ TEXT("PoiseBreak"),    TEXT("SFX"), 0.9f,  0.04f, 3500.f, 0.1f },
		{ TEXT("StreakUp"),      TEXT("UI"),  0.6f,  0.f,   0.f,    0.3f },
		// UI
		{ TEXT("UIClick"),       TEXT("UI"),  0.7f,  0.03f, 0.f, 0.f },
		{ TEXT("UIHover"),       TEXT("UI"),  0.5f,  0.05f, 0.f, 0.03f },
		{ TEXT("UIBack"),        TEXT("UI"),  0.7f,  0.f,   0.f, 0.f },
		{ TEXT("HitMarker"),     TEXT("UI"),  0.45f, 0.04f, 0.f, 0.03f },
		{ TEXT("KillMarker"),    TEXT("UI"),  0.7f,  0.02f, 0.f, 0.05f },
		{ TEXT("LevelUp"),       TEXT("UI"),  0.8f,  0.f,   0.f, 1.f },
		// heroine
		{ TEXT("HeroHurt"),      TEXT("Voice"), 0.8f, 0.04f, 0.f, 0.35f },
		{ TEXT("HeroDeath"),     TEXT("Voice"), 1.f,  0.f,   0.f, 1.f },
		{ TEXT("HeroEffort"),    TEXT("Voice"), 0.5f, 0.04f, 0.f, 0.4f },
		// stingers
		{ TEXT("Discovery"),     TEXT("Music"), 0.8f, 0.f, 0.f, 3.f },
	};

	// Creature voice sets: <Set><Kind>, all in Voice.
	const TCHAR* const VoiceSets[] = { TEXT("Ghoul"), TEXT("Harpy"), TEXT("Draugr"), TEXT("Navka"), TEXT("Scarab"), TEXT("Ushumgal") };
	const TCHAR* const VoiceKinds[] = { TEXT("Alert"), TEXT("Attack"), TEXT("Pain"), TEXT("Death") };

	// Loops
	const TCHAR* const MusicFolder = TEXT("Music");
	const TCHAR* const AmbienceFolder = TEXT("Ambience");

	const TCHAR* ClassForFolder(const FString& Folder)
	{
		if (Folder == TEXT("Voice")) return TEXT("SC_Voice");
		if (Folder == TEXT("Music")) return TEXT("SC_Music");
		if (Folder == TEXT("Ambience")) return TEXT("SC_Ambience");
		return TEXT("SC_Effects");
	}
}

// ---------------------------------------------------------------------------
// Cue table
// ---------------------------------------------------------------------------

const UMythAudioSubsystem::FCueDef* UMythAudioSubsystem::FindCue(FName Cue)
{
	static TMap<FName, FCueDef> Table;
	if (Table.Num() == 0)
	{
		using namespace MythAudioLocal;
		for (const FNamedCue& Entry : Cues)
		{
			Table.Add(FName(Entry.Name), FCueDef{ Entry.Folder, Entry.Volume, Entry.PitchJitter, Entry.Radius, Entry.MinInterval });
		}
		for (const TCHAR* Set : VoiceSets)
		{
			const bool bBoss = FCString::Strcmp(Set, TEXT("Ushumgal")) == 0;
			for (const TCHAR* Kind : VoiceKinds)
			{
				const bool bDeath = FCString::Strcmp(Kind, TEXT("Death")) == 0;
				const bool bAlert = FCString::Strcmp(Kind, TEXT("Alert")) == 0;
				const float Radius = bBoss ? 15000.f : (bAlert || bDeath ? 4500.f : 3500.f);
				Table.Add(FName(*FString::Printf(TEXT("%s%s"), Set, Kind)), FCueDef{ TEXT("Voice"), bBoss ? 1.f : 0.75f, 0.06f, Radius, bAlert ? 1.5f : 0.15f });
			}
		}
		Table.Add(TEXT("Theme"), FCueDef{ MusicFolder, 1.f, 0.f, 0.f, 0.f });
		Table.Add(TEXT("Combat"), FCueDef{ MusicFolder, 1.f, 0.f, 0.f, 0.f });
		Table.Add(TEXT("Boss"), FCueDef{ MusicFolder, 1.f, 0.f, 0.f, 0.f });
		for (const TCHAR* Amb : { TEXT("AmbSanctuary"), TEXT("AmbNecropolis"), TEXT("AmbGrove"), TEXT("AmbStorm"), TEXT("AmbRain") })
		{
			Table.Add(Amb, FCueDef{ AmbienceFolder, 1.f, 0.f, 0.f, 0.f });
		}
	}
	return Table.Find(Cue);
}

FMythSoundVariants& UMythAudioSubsystem::LoadVariants(FName Cue)
{
	if (FMythSoundVariants* Found = Variants.Find(Cue))
	{
		return *Found;
	}
	FMythSoundVariants& Entry = Variants.Add(Cue);
	const FCueDef* Def = FindCue(Cue);
	if (!Def)
	{
		return Entry;
	}
	const FString Folder = FString::Printf(TEXT("%s/%s"), MythAudioLocal::Root, Def->Folder);
	const FString Base = FString::Printf(TEXT("S_%s"), *Cue.ToString());
	auto TryLoad = [&Folder](const FString& Name) -> USoundBase*
	{
		const FString Path = FString::Printf(TEXT("%s/%s.%s"), *Folder, *Name, *Name);
		return LoadObject<USoundBase>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	};
	if (USoundBase* Single = TryLoad(Base))
	{
		Entry.Sounds.Add(Single);
	}
	else
	{
		for (int32 Index = 1; Index <= MythAudioLocal::MaxVariants; ++Index)
		{
			USoundBase* Sound = TryLoad(FString::Printf(TEXT("%s_%02d"), *Base, Index));
			if (!Sound)
			{
				break;
			}
			Entry.Sounds.Add(Sound);
		}
	}

	// Safety net when the import script could not set these on the asset.
	USoundClass* SoundClass = LoadObject<USoundClass>(nullptr,
		*FString::Printf(TEXT("%s/%s.%s"), MythAudioLocal::Root, MythAudioLocal::ClassForFolder(Def->Folder), MythAudioLocal::ClassForFolder(Def->Folder)),
		nullptr, LOAD_NoWarn | LOAD_Quiet);
	const bool bLoop = FCString::Strcmp(Def->Folder, MythAudioLocal::AmbienceFolder) == 0 || Cue == FName(TEXT("FireLoop"))
		|| Cue == FName(TEXT("Theme")) || Cue == FName(TEXT("Combat")) || Cue == FName(TEXT("Boss"));
	for (USoundBase* Sound : Entry.Sounds)
	{
		if (SoundClass && !Sound->SoundClassObject)
		{
			Sound->SoundClassObject = SoundClass;
		}
		if (bLoop)
		{
			if (USoundWave* Wave = Cast<USoundWave>(Sound))
			{
				Wave->bLooping = true;
			}
		}
	}
	return Entry;
}

USoundBase* UMythAudioSubsystem::PickSound(FName Cue)
{
	FMythSoundVariants& Entry = LoadVariants(Cue);
	const int32 Count = Entry.Sounds.Num();
	if (Count == 0)
	{
		return nullptr;
	}
	int32 Index = FMath::RandRange(0, Count - 1);
	if (Count > 1 && Index == Entry.LastIndex)
	{
		Index = (Index + 1 + FMath::RandRange(0, Count - 2)) % Count;
	}
	Entry.LastIndex = Index;
	return Entry.Sounds[Index];
}

USoundAttenuation* UMythAudioSubsystem::GetAttenuation(float Radius)
{
	const int32 Key = FMath::RoundToInt(Radius);
	if (TObjectPtr<USoundAttenuation>* Found = Attenuations.Find(Key))
	{
		return *Found;
	}
	USoundAttenuation* Attenuation = NewObject<USoundAttenuation>(this);
	FSoundAttenuationSettings& S = Attenuation->Attenuation;
	S.bAttenuate = true;
	S.bSpatialize = true;
	S.AttenuationShape = EAttenuationShape::Sphere;
	S.AttenuationShapeExtents = FVector(Radius * 0.06f, 0.f, 0.f);
	S.FalloffDistance = Radius;
	S.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	S.dBAttenuationAtMax = -50.f;
	// Far sounds lose their top end, like through air.
	S.bAttenuateWithLPF = true;
	S.LPFRadiusMin = Radius * 0.25f;
	S.LPFRadiusMax = Radius;
	S.LPFFrequencyAtMin = 20000.f;
	S.LPFFrequencyAtMax = 2500.f;
	Attenuations.Add(Key, Attenuation);
	return Attenuation;
}

bool UMythAudioSubsystem::PassesInterval(FName Cue, float MinInterval)
{
	const double Now = FPlatformTime::Seconds();
	double& Last = LastPlayTime.FindOrAdd(Cue, -1000.0);
	if (Now - Last < MinInterval)
	{
		return false;
	}
	Last = Now;
	return true;
}

void UMythAudioSubsystem::PreloadAll()
{
	// Everything is small and loaded once per level, so nothing hitches mid-fight.
	using namespace MythAudioLocal;
	for (const FNamedCue& Entry : Cues)
	{
		LoadVariants(Entry.Name);
	}
	for (const TCHAR* Set : VoiceSets)
	{
		for (const TCHAR* Kind : VoiceKinds)
		{
			LoadVariants(FName(*FString::Printf(TEXT("%s%s"), Set, Kind)));
		}
	}
	for (const TCHAR* Loop : { TEXT("Theme"), TEXT("Combat"), TEXT("Boss"), TEXT("AmbSanctuary"), TEXT("AmbNecropolis"), TEXT("AmbGrove"), TEXT("AmbStorm"), TEXT("AmbRain") })
	{
		LoadVariants(Loop);
	}
}

// ---------------------------------------------------------------------------
// Playback
// ---------------------------------------------------------------------------

UMythAudioSubsystem* UMythAudioSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UMythAudioSubsystem>() : nullptr;
}

void UMythAudioSubsystem::PlayAt(const UObject* WorldContextObject, FName Cue, const FVector& Location, float VolumeScale, float PitchScale)
{
	UMythAudioSubsystem* Audio = Get(WorldContextObject);
	const FCueDef* Def = FindCue(Cue);
	if (!Audio || !Def || !Audio->PassesInterval(Cue, Def->MinInterval))
	{
		return;
	}
	if (USoundBase* Sound = Audio->PickSound(Cue))
	{
		const float Pitch = PitchScale * (1.f + FMath::FRandRange(-Def->PitchJitter, Def->PitchJitter));
		USoundAttenuation* Attenuation = Def->Radius > 0.f ? Audio->GetAttenuation(Def->Radius) : nullptr;
		UGameplayStatics::PlaySoundAtLocation(Audio->GetWorld(), Sound, Location, FRotator::ZeroRotator, Def->Volume * VolumeScale, Pitch, 0.f, Attenuation);
	}
}

void UMythAudioSubsystem::Play2D(const UObject* WorldContextObject, FName Cue, float VolumeScale, float PitchScale)
{
	UMythAudioSubsystem* Audio = Get(WorldContextObject);
	const FCueDef* Def = FindCue(Cue);
	if (!Audio || !Def || !Audio->PassesInterval(Cue, Def->MinInterval))
	{
		return;
	}
	if (USoundBase* Sound = Audio->PickSound(Cue))
	{
		const float Pitch = PitchScale * (1.f + FMath::FRandRange(-Def->PitchJitter, Def->PitchJitter));
		// UI sounds keep playing while the game is paused under a menu.
		UGameplayStatics::PlaySound2D(Audio->GetWorld(), Sound, Def->Volume * VolumeScale, Pitch, 0.f, nullptr, nullptr, true);
	}
}

UAudioComponent* UMythAudioSubsystem::PlayAttached(const UObject* WorldContextObject, FName Cue, USceneComponent* AttachTo, float VolumeScale, float FadeIn)
{
	UMythAudioSubsystem* Audio = Get(WorldContextObject);
	const FCueDef* Def = FindCue(Cue);
	if (!Audio || !Def || !AttachTo)
	{
		return nullptr;
	}
	const bool bFire = Cue == FName(TEXT("FireLoop"));
	if (bFire && Audio->ActiveFireLoops >= MythAudioLocal::MaxFireLoops)
	{
		return nullptr;
	}
	USoundBase* Sound = Audio->PickSound(Cue);
	if (!Sound)
	{
		return nullptr;
	}
	const float Pitch = 1.f + FMath::FRandRange(-Def->PitchJitter, Def->PitchJitter);
	UAudioComponent* Component = UGameplayStatics::SpawnSoundAttached(Sound, AttachTo, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset,
		true, Def->Volume * VolumeScale, Pitch, 0.f, Def->Radius > 0.f ? Audio->GetAttenuation(Def->Radius) : nullptr, nullptr, true);
	if (Component)
	{
		if (FadeIn > 0.f)
		{
			Component->FadeIn(FadeIn, 1.f, FMath::FRandRange(0.f, 4.f));
		}
		if (bFire)
		{
			++Audio->ActiveFireLoops;
		}
	}
	return Component;
}

void UMythAudioSubsystem::PlayImpact(const UObject* WorldContextObject, const FHitResult& Hit, bool bWeakPoint, FName SurfaceCue)
{
	const FVector Location = Hit.ImpactPoint;
	if (Cast<AMythWaterBody>(Hit.GetActor()))
	{
		return; // water plays its own splash (MythCombat::DealPointDamage -> AMythWaterBody::Splash)
	}
	if (bWeakPoint)
	{
		PlayAt(WorldContextObject, TEXT("ImpactWeak"), Location);
	}
	else if (Cast<APawn>(Hit.GetActor()))
	{
		PlayAt(WorldContextObject, TEXT("ImpactFlesh"), Location);
	}
	else
	{
		PlayAt(WorldContextObject, SurfaceCue, Location);
	}
}

// ---------------------------------------------------------------------------
// World lifetime
// ---------------------------------------------------------------------------

bool UMythAudioSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UMythAudioSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	PreloadAll();
	if (UMythExplorationSubsystem* Exploration = UMythExplorationSubsystem::Get(this))
	{
		RegionHandle = Exploration->OnRegionEntered.AddUObject(this, &UMythAudioSubsystem::HandleRegionEntered);
	}
}

void UMythAudioSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ThunderTimer);
	}
	for (UAudioComponent* Component : { MusicComponent.Get(), AmbienceComponent.Get(), StormComponent.Get(), RainComponent.Get() })
	{
		if (Component)
		{
			Component->Stop();
		}
	}
	Super::Deinitialize();
}

TStatId UMythAudioSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMythAudioSubsystem, STATGROUP_Tickables);
}

void UMythAudioSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !World->HasBegunPlay())
	{
		return;
	}
	UpdateMusic(DeltaTime);
	UpdateAmbience(DeltaTime);
}

UAudioComponent* UMythAudioSubsystem::StartLoop(FName Cue, float FadeIn, float Volume)
{
	USoundBase* Sound = PickSound(Cue);
	if (!Sound)
	{
		return nullptr;
	}
	UAudioComponent* Component = UGameplayStatics::SpawnSound2D(GetWorld(), Sound, Volume, 1.f, 0.f, nullptr, false, false);
	if (Component)
	{
		Component->bIsUISound = true;  // menus pause the world, not the music
		Component->Stop();
		Component->FadeIn(FadeIn, 1.f);
	}
	return Component;
}

// ---------------------------------------------------------------------------
// Music director
// ---------------------------------------------------------------------------

EMythMusicState UMythAudioSubsystem::ChooseMusicState() const
{
	UWorld* World = GetWorld();
	const AMythPlayerController* PC = Cast<AMythPlayerController>(UGameplayStatics::GetPlayerController(World, 0));
	if (PC && PC->GetTopMenu() == EMythMenuScreen::Main)
	{
		return EMythMusicState::Menu;
	}
	const APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (!Player)
	{
		return MusicState;
	}
	for (TActorIterator<AMythBoss> It(World); It; ++It)
	{
		const AMythEnemyAIController* AI = Cast<AMythEnemyAIController>(It->GetController());
		if (!It->IsDead() && AI && AI->GetTargetPawn() == Player)
		{
			return EMythMusicState::Boss;
		}
	}
	return World->GetTimeSeconds() - LastCombatTime < MythAudioLocal::CombatHoldSeconds ? EMythMusicState::Combat : EMythMusicState::Explore;
}

void UMythAudioSubsystem::UpdateMusic(float DeltaTime)
{
	UWorld* World = GetWorld();
	StateCheckTimer -= DeltaTime;
	if (StateCheckTimer > 0.f)
	{
		return;
	}
	StateCheckTimer = 0.5f;

	// Someone is hunting the heroine nearby: that is combat.
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0))
	{
		for (TActorIterator<AMythEnemy> It(World); It; ++It)
		{
			const AMythEnemyAIController* AI = Cast<AMythEnemyAIController>(It->GetController());
			if (!It->IsDead() && AI && AI->GetAIState() == EMythAIState::Chase && AI->GetTargetPawn() == Player
				&& FVector::Dist(It->GetActorLocation(), Player->GetActorLocation()) < MythAudioLocal::CombatRange)
			{
				LastCombatTime = World->GetTimeSeconds();
				break;
			}
		}
	}

	const EMythMusicState Wanted = ChooseMusicState();
	if (Wanted == MusicState)
	{
		PendingTime = 0.f;
		return;
	}
	// Into a fight at once; anything calmer has to hold for a moment (no ping-pong).
	const bool bEscalate = Wanted == EMythMusicState::Combat || Wanted == EMythMusicState::Boss || MusicState == EMythMusicState::Silent;
	PendingTime = Wanted == PendingState ? PendingTime + 0.5f : 0.f;
	PendingState = Wanted;
	if (bEscalate || PendingTime >= 1.f)
	{
		SetMusic(Wanted);
	}
}

void UMythAudioSubsystem::SetMusic(EMythMusicState NewState)
{
	MusicState = NewState;
	PendingTime = 0.f;
	if (MusicComponent)
	{
		MusicComponent->FadeOut(NewState == EMythMusicState::Combat || NewState == EMythMusicState::Boss ? 1.2f : 3.f, 0.f);
		MusicComponent->bAutoDestroy = true;
		MusicComponent = nullptr;
	}
	FName Cue;
	float Volume = 1.f;
	switch (NewState)
	{
	case EMythMusicState::Menu:    Cue = TEXT("Theme");  Volume = 0.8f; break;
	case EMythMusicState::Explore: Cue = TEXT("Theme");  Volume = 0.5f; break;
	case EMythMusicState::Combat:  Cue = TEXT("Combat"); Volume = 0.75f; break;
	case EMythMusicState::Boss:    Cue = TEXT("Boss");   Volume = 0.85f; break;
	default: return;
	}
	MusicComponent = StartLoop(Cue, NewState == EMythMusicState::Combat || NewState == EMythMusicState::Boss ? 0.6f : 3.f, Volume);
}

// ---------------------------------------------------------------------------
// Ambience and weather
// ---------------------------------------------------------------------------

void UMythAudioSubsystem::UpdateAmbience(float DeltaTime)
{
	UWorld* World = GetWorld();
	FName Region;
	if (const UMythExplorationSubsystem* Exploration = UMythExplorationSubsystem::Get(this))
	{
		Region = Exploration->GetCurrentRegionId();
	}
	FName Wanted = TEXT("AmbSanctuary");
	if (Region == FName(TEXT("Necropolis")))
	{
		Wanted = TEXT("AmbNecropolis");
	}
	else if (Region == FName(TEXT("Grove")))
	{
		Wanted = TEXT("AmbGrove");
	}
	if (Wanted != AmbienceCue || !AmbienceComponent)
	{
		if (AmbienceComponent)
		{
			AmbienceComponent->FadeOut(3.f, 0.f);
			AmbienceComponent->bAutoDestroy = true;
		}
		AmbienceCue = Wanted;
		AmbienceComponent = StartLoop(Wanted, 3.f, 0.7f);
	}

	// Storm wind bed (ash storm, thunderstorm) and rain bed follow the weather.
	float Storm = 0.f;
	float RainTarget = 0.f;
	for (TActorIterator<AMythEnvironmentDirector> It(World); It; ++It)
	{
		Storm = It->GetStorminess();
		// Under a roof the rain is still heard, muffled.
		RainTarget = It->GetRainIntensity() * (1.f - 0.55f * It->GetCameraShelter());
		break;
	}
	RainLevel = FMath::FInterpTo(RainLevel, RainTarget, DeltaTime, 0.7f);
	if (RainLevel > 0.03f)
	{
		if (!RainComponent)
		{
			RainComponent = StartLoop(TEXT("AmbRain"), 2.f, 0.01f);
		}
		if (RainComponent)
		{
			RainComponent->SetVolumeMultiplier(FMath::Clamp(RainLevel, 0.01f, 1.f) * 0.8f);
		}
	}
	else if (RainComponent)
	{
		RainComponent->FadeOut(2.f, 0.f);
		RainComponent->bAutoDestroy = true;
		RainComponent = nullptr;
	}
	StormLevel = FMath::FInterpTo(StormLevel, Storm, DeltaTime, 0.5f);
	if (StormLevel > 0.03f)
	{
		if (!StormComponent)
		{
			StormComponent = StartLoop(TEXT("AmbStorm"), 2.f, 0.01f);
		}
		if (StormComponent)
		{
			StormComponent->SetVolumeMultiplier(FMath::Clamp(StormLevel, 0.01f, 1.f) * 0.9f);
		}
	}
	else if (StormComponent)
	{
		StormComponent->FadeOut(2.f, 0.f);
		StormComponent->bAutoDestroy = true;
		StormComponent = nullptr;
	}
}

void UMythAudioSubsystem::NotifyLightning(bool bClose)
{
	if (UWorld* World = GetWorld())
	{
		// Sound travels slower than light: a short wait, longer for far strikes.
		bNextThunderClose = bClose;
		World->GetTimerManager().SetTimer(ThunderTimer, this, &UMythAudioSubsystem::PlayThunder, bClose ? FMath::FRandRange(0.05f, 0.4f) : FMath::FRandRange(0.25f, 2.8f), false);
	}
}

void UMythAudioSubsystem::PlayThunder()
{
	const bool bNear = bNextThunderClose || FMath::FRand() < 0.4f;
	bNextThunderClose = false;
	Play2D(this, bNear ? TEXT("ThunderNear") : TEXT("ThunderFar"), FMath::Clamp(StormLevel + 0.3f, 0.4f, 1.f));
}

void UMythAudioSubsystem::HandleRegionEntered(FName RegionId)
{
	// The first region of a session is where the heroine starts: no fanfare.
	if (!LastRegion.IsNone() && RegionId != LastRegion)
	{
		Play2D(this, TEXT("Discovery"), 0.9f);
	}
	LastRegion = RegionId;
}
