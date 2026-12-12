#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "InputCoreTypes.h"
#include "GameFramework/GameUserSettings.h"
#include "MythSettingsSubsystem.generated.h"

class USoundMix;
class USoundClass;

/** Difficulty presets: they scale the damage the heroine takes. */
UENUM(BlueprintType)
enum class EMythDifficulty : uint8
{
	Story,
	Normal,
	Hard
};

/** Player options that are not engine scalability (those live in UGameUserSettings). */
USTRUCT(BlueprintType)
struct FMythUserSettings
{
	GENERATED_BODY()

	// --- Game ---
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Game") EMythDifficulty Difficulty = EMythDifficulty::Normal;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Game") float HudScale = 1.f;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Game") bool bShowEnemyHealthBars = true;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Game") bool bShowFps = false;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Game") bool bSubtitles = true;

	// --- Display (on top of UGameUserSettings) ---
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Display") float FieldOfView = 95.f;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Display") float Brightness = 1.f;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Display") bool bMotionBlur = true;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Display") bool bCameraBob = true;

	// --- Audio (0..1) ---
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Audio") float MasterVolume = 1.f;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Audio") float MusicVolume = 0.8f;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Audio") float EffectsVolume = 1.f;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Audio") float VoiceVolume = 1.f;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Audio") float AmbienceVolume = 1.f;

	// --- Controls ---
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Controls") float MouseSensitivity = 1.f;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Controls") float GamepadSensitivity = 1.f;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Controls") bool bInvertY = false;
	/** Rebound keyboard / mouse keys by action id (see UMythInputConfig::GetBindableActions). */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Controls") TMap<FName, FKey> KeyOverrides;
};

UCLASS()
class MYTHFPS_API UMythSettingsSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(SaveGame) int32 Version = 1;
	UPROPERTY(SaveGame) FMythUserSettings Settings;
};

/** Graphics options being edited in the menu; applied together with "Применить". */
struct FMythGraphicsSettings
{
	EWindowMode::Type WindowMode = EWindowMode::Fullscreen;
	FIntPoint Resolution = FIntPoint(1920, 1080);
	/** 0..4, -1 = custom mix. */
	int32 Overall = 3;
	int32 Shadows = 3;
	int32 GlobalIllumination = 3;
	int32 Reflections = 3;
	int32 PostProcess = 3;
	int32 Textures = 3;
	int32 Effects = 3;
	int32 ViewDistance = 3;
	int32 Foliage = 3;
	int32 AntiAliasing = 3;
	/** 0..1 within the engine's allowed screen percentage range. */
	float ResolutionScale = 1.f;
	bool bVSync = false;
	/** 0 = unlimited. */
	float FrameRateLimit = 0.f;

	bool operator==(const FMythGraphicsSettings& Other) const;
	bool operator!=(const FMythGraphicsSettings& Other) const { return !(*this == Other); }
};

/**
 * Loads, applies and saves player options: gameplay, display, audio volumes and key bindings
 * (one save file), plus a thin editing layer over UGameUserSettings for engine graphics.
 * Gameplay objects read the values and listen to OnSettingsChanged.
 */
UCLASS()
class MYTHFPS_API UMythSettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UMythSettingsSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	const FMythUserSettings& GetSettings() const { return Settings; }
	/** Edit through this, then call Commit (applies, saves and notifies). */
	FMythUserSettings& EditSettings() { return Settings; }
	void Commit();
	void ResetToDefaults();

	/** Engine-side settings that need a world (audio mix) are re-applied on every level start. */
	void ApplyToWorld(UWorld* World);

	/** Incoming damage multiplier for the current difficulty. */
	float GetIncomingDamageScale() const;
	static FText GetDifficultyName(EMythDifficulty Difficulty);

	// --- Key bindings ---
	FKey GetBoundKey(FName ActionId) const;
	/** Binds the key; another action already on that key takes the old key (swap). */
	void RebindKey(FName ActionId, const FKey& NewKey);
	void ResetKeyBindings();

	// --- Graphics (UGameUserSettings) ---
	/** Copies the engine's current graphics settings into the editable set. */
	void BeginGraphicsEdit();
	FMythGraphicsSettings& GetPendingGraphics() { return PendingGraphics; }
	const FMythGraphicsSettings& GetPendingGraphics() const { return PendingGraphics; }
	bool HasPendingGraphicsChanges() const;
	void ApplyPendingGraphics();
	/** Runs the engine hardware benchmark and applies its recommended quality. */
	void AutoDetectGraphics();
	TArray<FIntPoint> GetSupportedResolutions() const;

	FSimpleMulticastDelegate OnSettingsChanged;

private:
	void Load();
	void Save();
	void ApplyGlobal();
	FMythGraphicsSettings ReadEngineGraphics() const;

	FMythUserSettings Settings;
	FMythGraphicsSettings PendingGraphics;
	TArray<FIntPoint> CachedResolutions;

	UPROPERTY(Transient)
	TObjectPtr<USoundMix> VolumeMix;

	static const FString SlotName;
};
