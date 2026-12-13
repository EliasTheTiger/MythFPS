#include "Core/MythSettingsSubsystem.h"
#include "Core/MythTypes.h"
#include "Player/MythInputConfig.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "Misc/ConfigCacheIni.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Sound/AudioSettings.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"

#define LOCTEXT_NAMESPACE "MythSettings"

const FString UMythSettingsSubsystem::SlotName = TEXT("MythSettings");

bool FMythGraphicsSettings::operator==(const FMythGraphicsSettings& Other) const
{
	return WindowMode == Other.WindowMode && Resolution == Other.Resolution && Overall == Other.Overall
		&& Shadows == Other.Shadows && GlobalIllumination == Other.GlobalIllumination && Reflections == Other.Reflections
		&& PostProcess == Other.PostProcess && Textures == Other.Textures && Effects == Other.Effects
		&& ViewDistance == Other.ViewDistance && Foliage == Other.Foliage && AntiAliasing == Other.AntiAliasing
		&& FMath::IsNearlyEqual(ResolutionScale, Other.ResolutionScale, 0.005f) && bVSync == Other.bVSync
		&& FMath::IsNearlyEqual(FrameRateLimit, Other.FrameRateLimit);
}

UMythSettingsSubsystem* UMythSettingsSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UMythSettingsSubsystem>() : nullptr;
}

void UMythSettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Load();
	ApplyGlobal();
	// Once per install: render at native resolution (the scalability default upsamples from ~73%,
	// which made the picture soft). Later changes in the settings menu are kept.
	bool bNativeScaleApplied = false;
	GConfig->GetBool(TEXT("MythFPS"), TEXT("bNativeScaleApplied"), bNativeScaleApplied, GGameUserSettingsIni);
	if (!bNativeScaleApplied)
	{
		if (UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr)
		{
			User->SetResolutionScaleNormalized(1.f);
			User->ApplySettings(false);
		}
		GConfig->SetBool(TEXT("MythFPS"), TEXT("bNativeScaleApplied"), true, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	// A render scale near zero (left over from an early build) makes the whole picture blurry:
	// restore native resolution once.
	if (UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		if (User->GetResolutionScaleNormalized() < 0.5f)
		{
			User->SetResolutionScaleNormalized(1.f);
			User->ApplySettings(false);
		}
	}
	BeginGraphicsEdit();
}

void UMythSettingsSubsystem::Load()
{
	if (UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		if (const UMythSettingsSave* SaveObject = Cast<UMythSettingsSave>(UGameplayStatics::LoadGameFromSlot(SlotName, 0)))
		{
			Settings = SaveObject->Settings;
		}
	}
}

void UMythSettingsSubsystem::Save()
{
	if (UMythSettingsSave* SaveObject = Cast<UMythSettingsSave>(UGameplayStatics::CreateSaveGameObject(UMythSettingsSave::StaticClass())))
	{
		SaveObject->Settings = Settings;
		UGameplayStatics::AsyncSaveGameToSlot(SaveObject, SlotName, 0);
	}
}

void UMythSettingsSubsystem::Commit()
{
	Settings.FieldOfView = FMath::Clamp(Settings.FieldOfView, 70.f, 120.f);
	Settings.Brightness = FMath::Clamp(Settings.Brightness, 0.5f, 1.5f);
	Settings.HudScale = FMath::Clamp(Settings.HudScale, 0.7f, 1.3f);
	Settings.MouseSensitivity = FMath::Clamp(Settings.MouseSensitivity, 0.1f, 4.f);
	Settings.GamepadSensitivity = FMath::Clamp(Settings.GamepadSensitivity, 0.1f, 4.f);
	Settings.MasterVolume = FMath::Clamp(Settings.MasterVolume, 0.f, 1.f);
	Settings.MusicVolume = FMath::Clamp(Settings.MusicVolume, 0.f, 1.f);
	Settings.EffectsVolume = FMath::Clamp(Settings.EffectsVolume, 0.f, 1.f);
	Settings.VoiceVolume = FMath::Clamp(Settings.VoiceVolume, 0.f, 1.f);
	Settings.AmbienceVolume = FMath::Clamp(Settings.AmbienceVolume, 0.f, 1.f);

	ApplyGlobal();
	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		ApplyToWorld(GameInstance->GetWorld());
	}
	Save();
	OnSettingsChanged.Broadcast();
}

void UMythSettingsSubsystem::ResetToDefaults()
{
	const TMap<FName, FKey> Keys = Settings.KeyOverrides;
	Settings = FMythUserSettings();
	Settings.KeyOverrides = Keys;  // bindings have their own reset button
	Commit();
}

void UMythSettingsSubsystem::ApplyGlobal()
{
	if (GEngine)
	{
		GEngine->DisplayGamma = 2.2f * Settings.Brightness;
	}
	if (IConsoleVariable* MotionBlur = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlurQuality")))
	{
		MotionBlur->Set(Settings.bMotionBlur ? 4 : 0, ECVF_SetByGameSetting);
	}
}

void UMythSettingsSubsystem::ApplyToWorld(UWorld* World)
{
	if (!World)
	{
		return;
	}
	// Volumes go through a sound mix that overrides sound classes. The game's classes
	// (Tools/SetupArt.py) are not children of the engine master class, so the master
	// volume is multiplied into each of them; the master class covers engine sounds.
	if (!VolumeMix)
	{
		VolumeMix = NewObject<USoundMix>(this, TEXT("MythVolumeMix"));
	}
	struct FVolumeClass
	{
		FSoftObjectPath Path;
		float Volume;
	};
	const FVolumeClass Classes[] = {
		{ GetDefault<UAudioSettings>()->DefaultSoundClassName, Settings.MasterVolume },
		{ FSoftObjectPath(TEXT("/Game/Myth/Audio/SC_Music.SC_Music")), Settings.MusicVolume * Settings.MasterVolume },
		{ FSoftObjectPath(TEXT("/Game/Myth/Audio/SC_Effects.SC_Effects")), Settings.EffectsVolume * Settings.MasterVolume },
		{ FSoftObjectPath(TEXT("/Game/Myth/Audio/SC_Voice.SC_Voice")), Settings.VoiceVolume * Settings.MasterVolume },
		{ FSoftObjectPath(TEXT("/Game/Myth/Audio/SC_Ambience.SC_Ambience")), Settings.AmbienceVolume * Settings.MasterVolume },
	};
	bool bAnyClass = false;
	for (const FVolumeClass& Entry : Classes)
	{
		if (!Entry.Path.IsValid())
		{
			continue;
		}
		USoundClass* SoundClass = LoadObject<USoundClass>(nullptr, *Entry.Path.ToString(), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (SoundClass)
		{
			UGameplayStatics::SetSoundMixClassOverride(World, VolumeMix, SoundClass, Entry.Volume, 1.f, 0.f, false);
			bAnyClass = true;
		}
	}
	if (bAnyClass)
	{
		UGameplayStatics::PushSoundMixModifier(World, VolumeMix);
	}
}

float UMythSettingsSubsystem::GetIncomingDamageScale() const
{
	switch (Settings.Difficulty)
	{
	case EMythDifficulty::Story: return 0.55f;
	case EMythDifficulty::Hard: return 1.4f;
	default: return 1.f;
	}
}

FText UMythSettingsSubsystem::GetDifficultyName(EMythDifficulty Difficulty)
{
	switch (Difficulty)
	{
	case EMythDifficulty::Story: return LOCTEXT("DiffStory", "Сказание");
	case EMythDifficulty::Hard: return LOCTEXT("DiffHard", "Испытание богов");
	default: return LOCTEXT("DiffNormal", "Странствие");
	}
}

// ---------------------------------------------------------------------------
// Key bindings
// ---------------------------------------------------------------------------

FKey UMythSettingsSubsystem::GetBoundKey(FName ActionId) const
{
	return UMythInputConfig::ResolveKey(ActionId, &Settings.KeyOverrides);
}

void UMythSettingsSubsystem::RebindKey(FName ActionId, const FKey& NewKey)
{
	if (!NewKey.IsValid() || UMythInputConfig::IsReservedKey(NewKey))
	{
		return;
	}
	const FKey OldKey = GetBoundKey(ActionId);
	for (const FMythBindableAction& Action : UMythInputConfig::GetBindableActions())
	{
		if (Action.Id != ActionId && GetBoundKey(Action.Id) == NewKey)
		{
			Settings.KeyOverrides.Add(Action.Id, OldKey);
		}
	}
	Settings.KeyOverrides.Add(ActionId, NewKey);
	Commit();
}

void UMythSettingsSubsystem::ResetKeyBindings()
{
	Settings.KeyOverrides.Reset();
	Commit();
}

// ---------------------------------------------------------------------------
// Graphics
// ---------------------------------------------------------------------------

FMythGraphicsSettings UMythSettingsSubsystem::ReadEngineGraphics() const
{
	FMythGraphicsSettings Graphics;
	const UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!User)
	{
		return Graphics;
	}
	Graphics.WindowMode = User->GetFullscreenMode();
	Graphics.Resolution = User->GetScreenResolution();
	Graphics.Overall = User->GetOverallScalabilityLevel();
	Graphics.Shadows = User->GetShadowQuality();
	Graphics.GlobalIllumination = User->GetGlobalIlluminationQuality();
	Graphics.Reflections = User->GetReflectionQuality();
	Graphics.PostProcess = User->GetPostProcessingQuality();
	Graphics.Textures = User->GetTextureQuality();
	Graphics.Effects = User->GetVisualEffectQuality();
	Graphics.ViewDistance = User->GetViewDistanceQuality();
	Graphics.Foliage = User->GetFoliageQuality();
	Graphics.AntiAliasing = User->GetAntiAliasingQuality();
	Graphics.ResolutionScale = User->GetResolutionScaleNormalized();
	Graphics.bVSync = User->IsVSyncEnabled();
	Graphics.FrameRateLimit = User->GetFrameRateLimit();
	return Graphics;
}

void UMythSettingsSubsystem::BeginGraphicsEdit()
{
	PendingGraphics = ReadEngineGraphics();

	// Display modes are enumerated once per edit, not every frame the menu draws.
	CachedResolutions.Reset();
	UKismetSystemLibrary::GetSupportedFullscreenResolutions(CachedResolutions);
	if (CachedResolutions.Num() == 0)
	{
		CachedResolutions = { FIntPoint(1280, 720), FIntPoint(1600, 900), FIntPoint(1920, 1080), FIntPoint(2560, 1440), FIntPoint(3840, 2160) };
	}
	// Keep the current size selectable even if the list lacks it (windowed sizes).
	CachedResolutions.AddUnique(PendingGraphics.Resolution);
	CachedResolutions.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X * A.Y < B.X * B.Y; });
}

bool UMythSettingsSubsystem::HasPendingGraphicsChanges() const
{
	return PendingGraphics != ReadEngineGraphics();
}

void UMythSettingsSubsystem::ApplyPendingGraphics()
{
	UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!User)
	{
		return;
	}
	const FMythGraphicsSettings& G = PendingGraphics;
	User->SetFullscreenMode(G.WindowMode);
	User->SetScreenResolution(G.Resolution);
	if (G.Overall >= 0)
	{
		User->SetOverallScalabilityLevel(G.Overall);
	}
	User->SetShadowQuality(G.Shadows);
	User->SetGlobalIlluminationQuality(G.GlobalIllumination);
	User->SetReflectionQuality(G.Reflections);
	User->SetPostProcessingQuality(G.PostProcess);
	User->SetTextureQuality(G.Textures);
	User->SetVisualEffectQuality(G.Effects);
	User->SetViewDistanceQuality(G.ViewDistance);
	User->SetFoliageQuality(G.Foliage);
	User->SetAntiAliasingQuality(G.AntiAliasing);
	User->SetResolutionScaleNormalized(G.ResolutionScale);
	User->SetVSyncEnabled(G.bVSync);
	User->SetFrameRateLimit(G.FrameRateLimit);
	User->ApplySettings(false);
	BeginGraphicsEdit();
}

void UMythSettingsSubsystem::AutoDetectGraphics()
{
	UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!User)
	{
		return;
	}
	User->RunHardwareBenchmark();
	User->ApplyHardwareBenchmarkResults();
	BeginGraphicsEdit();
}

TArray<FIntPoint> UMythSettingsSubsystem::GetSupportedResolutions() const
{
	return CachedResolutions;
}

#undef LOCTEXT_NAMESPACE
