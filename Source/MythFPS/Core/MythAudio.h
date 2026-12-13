#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/EngineTypes.h"
#include "MythAudio.generated.h"

class USoundBase;
class USoundAttenuation;
class UAudioComponent;
class USceneComponent;

/** Variants of one cue (S_<Cue>_01, _02, ...), picked at random without immediate repeats. */
USTRUCT()
struct FMythSoundVariants
{
	GENERATED_BODY()

	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> Sounds;
	int32 LastIndex = INDEX_NONE;
};

/** Which piece of music the director wants right now. */
enum class EMythMusicState : uint8
{
	Silent,
	Explore,
	Combat,
	Boss,
	Menu
};

/**
 * The game's sound: one place that knows every cue (Tools/gen/audio.py renders them,
 * Tools/SetupArt.py imports them into /Game/Myth/Audio/<Folder>), plays one-shots in the
 * world or in 2D with variation, keeps the region ambience and storm bed running and
 * moves the music between exploration, combat and the boss fight.
 * Missing assets are silent, never an error: code and content can evolve separately.
 */
UCLASS()
class MYTHFPS_API UMythAudioSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMythAudioSubsystem* Get(const UObject* WorldContextObject);

	/** One-shot at a world location (3D, attenuated). */
	static void PlayAt(const UObject* WorldContextObject, FName Cue, const FVector& Location, float VolumeScale = 1.f, float PitchScale = 1.f);
	/** One-shot without position: the heroine's own weapon, voice, UI, stingers. */
	static void Play2D(const UObject* WorldContextObject, FName Cue, float VolumeScale = 1.f, float PitchScale = 1.f);
	/** Looping or long sound that follows a component (fires). Returns null when the budget is spent. */
	static UAudioComponent* PlayAttached(const UObject* WorldContextObject, FName Cue, USceneComponent* AttachTo, float VolumeScale = 1.f, float FadeIn = 0.4f);
	/** A shot landed: flesh for creatures, a bright ring for weak points, SurfaceCue for the world. */
	static void PlayImpact(const UObject* WorldContextObject, const FHitResult& Hit, bool bWeakPoint, FName SurfaceCue = TEXT("ImpactStone"));

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

	/** Lightning just flashed: thunder follows after the light (almost at once and loud when close). */
	void NotifyLightning(bool bClose = false);
	/** Fire loops currently playing (shared budget). */
	void ReleaseFireLoop() { ActiveFireLoops = FMath::Max(0, ActiveFireLoops - 1); }

	EMythMusicState GetMusicState() const { return MusicState; }

private:
	struct FCueDef
	{
		const TCHAR* Folder;
		float Volume;
		float PitchJitter;
		/** Distance (cm) at which a 3D sound has faded out. */
		float Radius;
		/** Same cue is not restarted within this many seconds. */
		float MinInterval;
	};

	static const FCueDef* FindCue(FName Cue);
	USoundBase* PickSound(FName Cue);
	FMythSoundVariants& LoadVariants(FName Cue);
	USoundAttenuation* GetAttenuation(float Radius);
	bool PassesInterval(FName Cue, float MinInterval);
	void PreloadAll();

	void UpdateMusic(float DeltaTime);
	void UpdateAmbience(float DeltaTime);
	EMythMusicState ChooseMusicState() const;
	void SetMusic(EMythMusicState NewState);
	UAudioComponent* StartLoop(FName Cue, float FadeIn, float Volume);
	void HandleRegionEntered(FName RegionId);
	void PlayThunder();

	UPROPERTY(Transient) TMap<FName, FMythSoundVariants> Variants;
	UPROPERTY(Transient) TMap<int32, TObjectPtr<USoundAttenuation>> Attenuations;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> MusicComponent;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> AmbienceComponent;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> StormComponent;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> RainComponent;

	TMap<FName, double> LastPlayTime;
	EMythMusicState MusicState = EMythMusicState::Silent;
	EMythMusicState PendingState = EMythMusicState::Silent;
	float PendingTime = 0.f;
	float LastCombatTime = -100.f;
	float StateCheckTimer = 0.f;
	float StormLevel = 0.f;
	float RainLevel = 0.f;
	bool bNextThunderClose = false;
	FName AmbienceCue;
	FName LastRegion;
	int32 ActiveFireLoops = 0;
	FTimerHandle ThunderTimer;
	FDelegateHandle RegionHandle;
};
