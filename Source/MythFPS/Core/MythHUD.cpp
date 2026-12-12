#include "Core/MythHUD.h"
#include "Core/MythGameMode.h"
#include "Core/MythVisuals.h"
#include "AI/MythEnemy.h"
#include "AI/Bosses/MythBoss.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythSparkPowerComponent.h"
#include "Combat/MythWeapon.h"
#include "Player/MythCharacter.h"
#include "Player/MythInteractionComponent.h"
#include "Progression/MythProgressionSubsystem.h"
#include "World/Exploration/MythExplorationHUD.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

#define LOCTEXT_NAMESPACE "MythHUD"

namespace
{
	const FLinearColor HudText(0.95f, 0.92f, 0.85f);
	const FLinearColor HudDim(0.6f, 0.58f, 0.52f);
	const FLinearColor HealthColor(0.85f, 0.18f, 0.12f);
}

void AMythHUD::BeginPlay()
{
	Super::BeginPlay();
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->OnToast.AddDynamic(this, &AMythHUD::HandleToast);
		Progression->OnCodexEntryAdded.AddDynamic(this, &AMythHUD::HandleCodexEntry);
	}
}

void AMythHUD::HandleToast(const FText& Message, FLinearColor Color)
{
	Toasts.Add({ Message.ToString(), Color, 4.5f });
	if (Toasts.Num() > 5)
	{
		Toasts.RemoveAt(0);
	}
}

void AMythHUD::HandleCodexEntry(const FMythCodexEntry& Entry)
{
	CodexPopup = Entry;
	CodexPopupTimeLeft = 11.f;
}

// ---------------------------------------------------------------------------
// Primitives
// ---------------------------------------------------------------------------

void AMythHUD::DrawBar(float X, float Y, float W, float H, float Fraction, const FLinearColor& Fill, const FLinearColor& Back)
{
	DrawRect(Back, X, Y, W, H);
	DrawRect(Fill, X, Y, W * FMath::Clamp(Fraction, 0.f, 1.f), H);
}

void AMythHUD::DrawLabel(const FString& Text, float X, float Y, const FLinearColor& Color, UFont* Font, float TextScale, bool bCentered, bool bShadow)
{
	const float Scale = TextScale * UIScale;
	if (bCentered)
	{
		float Width = 0.f, Height = 0.f;
		GetTextSize(Text, Width, Height, Font, Scale);
		X -= Width * 0.5f;
	}
	if (bShadow)
	{
		DrawText(Text, FLinearColor(0.f, 0.f, 0.f, Color.A * 0.8f), X + 2.f, Y + 2.f, Font, Scale);
	}
	DrawText(Text, Color, X, Y, Font, Scale);
}

TArray<FString> AMythHUD::WrapText(const FString& Text, UFont* Font, float TextScale, float MaxWidth)
{
	TArray<FString> Words;
	Text.ParseIntoArray(Words, TEXT(" "), true);
	TArray<FString> Lines;
	FString Current;
	for (const FString& Word : Words)
	{
		const FString Candidate = Current.IsEmpty() ? Word : Current + TEXT(" ") + Word;
		float Width = 0.f, Height = 0.f;
		GetTextSize(Candidate, Width, Height, Font, TextScale * UIScale);
		if (Width > MaxWidth && !Current.IsEmpty())
		{
			Lines.Add(Current);
			Current = Word;
		}
		else
		{
			Current = Candidate;
		}
	}
	if (!Current.IsEmpty())
	{
		Lines.Add(Current);
	}
	return Lines;
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------

void AMythHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas)
	{
		return;
	}
	UIScale = Canvas->ClipY / 1080.f;
	const float Now = GetWorld()->GetRealTimeSeconds();
	const float DeltaSeconds = FMath::Clamp(Now - LastDrawTime, 0.f, 0.1f);
	LastDrawTime = Now;

	const AMythCharacter* Hero = Cast<AMythCharacter>(GetOwningPawn());
	if (Hero)
	{
		DrawDamageFeedback(Hero);
		if (!Hero->IsDead())
		{
			DrawEnemyBars();
			DrawBossBar();
			DrawCrosshair(Hero);
			DrawVitals(Hero);
			DrawWeaponInfo(Hero);
			DrawInteractionPrompt(Hero);
		}
	}
	DrawProgression();
	DrawObjective();
	if (Hero && !Hero->IsDead() && !Hero->IsUpgradeMenuOpen())
	{
		MythExplorationHUD::Draw(this, Canvas, UIScale);
	}
	DrawCodexPopup(DeltaSeconds);
	DrawToasts(DeltaSeconds);
	if (Hero && Hero->IsUpgradeMenuOpen())
	{
		DrawUpgradeMenu();
	}
	if (Hero && Hero->IsDead())
	{
		DrawDeathScreen();
	}
}

void AMythHUD::DrawCrosshair(const AMythCharacter* Hero)
{
	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;
	const AMythWeapon* Weapon = Hero->GetCurrentWeapon();
	const float Spread = Weapon ? Weapon->GetCurrentSpread() : 0.f;
	const float Gap = (6.f + Spread * 6.f) * UIScale;
	const float Len = 8.f * UIScale;
	const float Thick = FMath::Max(2.f, 2.f * UIScale);
	const FLinearColor Color(1.f, 1.f, 1.f, 0.85f);

	DrawRect(Color, CX - Thick * 0.5f, CY - Gap - Len, Thick, Len);
	DrawRect(Color, CX - Thick * 0.5f, CY + Gap, Thick, Len);
	DrawRect(Color, CX - Gap - Len, CY - Thick * 0.5f, Len, Thick);
	DrawRect(Color, CX + Gap, CY - Thick * 0.5f, Len, Thick);
	DrawRect(Color, CX - 1.f, CY - 1.f, 2.f, 2.f);

	// Hit marker: white, ichor-teal for weak points, red X on kills.
	const float SinceHit = GetWorld()->GetTimeSeconds() - Hero->GetLastHitMarkerTime();
	if (SinceHit < 0.25f)
	{
		const float Alpha = 1.f - SinceHit / 0.25f;
		FLinearColor MarkerColor = Hero->WasLastHitKill() ? FLinearColor(1.f, 0.2f, 0.15f) : (Hero->WasLastHitWeakPoint() ? MythPalette::Ichor : FLinearColor::White);
		MarkerColor.A = Alpha;
		const float Inner = 10.f * UIScale, Outer = (Hero->WasLastHitKill() ? 24.f : 18.f) * UIScale;
		for (const FVector2D Dir : { FVector2D(1.f, 1.f), FVector2D(-1.f, 1.f), FVector2D(1.f, -1.f), FVector2D(-1.f, -1.f) })
		{
			DrawLine(CX + Dir.X * Inner, CY + Dir.Y * Inner, CX + Dir.X * Outer, CY + Dir.Y * Outer, MarkerColor, 2.5f * UIScale);
		}
	}
}

void AMythHUD::DrawVitals(const AMythCharacter* Hero)
{
	UFont* Small = GEngine->GetSmallFont();
	const float X = 40.f * UIScale;
	const float Y = Canvas->ClipY - 120.f * UIScale;
	const float W = 340.f * UIScale;

	const UMythHealthComponent* Health = Hero->GetHealth();
	DrawLabel(FString::Printf(TEXT("%s  %d / %d"), *LOCTEXT("Health", "ЗДОРОВЬЕ").ToString(), FMath::CeilToInt(Health->GetHealth()), FMath::RoundToInt(Health->MaxHealth)), X, Y - 22.f * UIScale, HudText, Small, 1.1f);
	DrawBar(X, Y, W, 16.f * UIScale, Health->GetHealthFraction(), Health->IsBurning() ? MythPalette::Ember : HealthColor);
	// Regeneration cap marker.
	if (Health->bRegenerates)
	{
		DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.35f), X + W * Health->RegenCapFraction, Y, 2.f, 16.f * UIScale);
	}

	const UMythSparkPowerComponent* Spark = Hero->GetSparkPower();
	const float EY = Y + 30.f * UIScale;
	const bool bReady = Spark->CanUseForgeHeat();
	DrawLabel(FString::Printf(TEXT("%s  [Q] %s"), *LOCTEXT("Spark", "ИСКРА").ToString(), *LOCTEXT("ForgeHeat", "Кузнечный жар").ToString()), X, EY + 14.f * UIScale, bReady ? MythPalette::DivineGold : HudDim, Small, 1.f);
	DrawBar(X, EY, W, 10.f * UIScale, Spark->GetEnergyFraction(), MythPalette::DivineGold);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.8f), X + W * (Spark->GetForgeHeatCost() / Spark->MaxEnergy), EY, 2.f, 10.f * UIScale);

	// Dash pips.
	const float Dash = Hero->GetDashReadiness();
	DrawLabel(LOCTEXT("Dash", "[F] Рывок").ToString(), X + W + 20.f * UIScale, EY + 14.f * UIScale, Dash >= 1.f ? HudText : HudDim, Small, 1.f);
	DrawBar(X + W + 20.f * UIScale, EY, 80.f * UIScale, 10.f * UIScale, Dash, FLinearColor(0.7f, 0.85f, 1.f));
}

void AMythHUD::DrawWeaponInfo(const AMythCharacter* Hero)
{
	const AMythWeapon* Weapon = Hero->GetCurrentWeapon();
	if (!Weapon)
	{
		return;
	}
	UFont* Large = GEngine->GetLargeFont();
	UFont* Small = GEngine->GetSmallFont();
	const float Right = Canvas->ClipX - 40.f * UIScale;
	const float Y = Canvas->ClipY - 140.f * UIScale;

	const FString Name = FString::Printf(TEXT("%s%s"), *Weapon->GetDisplayName().ToString(), Weapon->GetUpgradeLevel() > 0 ? *FString::Printf(TEXT("  +%d"), Weapon->GetUpgradeLevel()) : TEXT(""));
	float W = 0.f, H = 0.f;
	GetTextSize(Name, W, H, Small, 1.2f * UIScale);
	DrawLabel(Name, Right - W, Y, HudText, Small, 1.2f);

	const FString Ammo = Weapon->IsReloading() ? LOCTEXT("Reloading", "ПЕРЕЗАРЯДКА").ToString() : FString::Printf(TEXT("%d / %d"), Weapon->GetAmmoInMagazine(), Weapon->GetReserveAmmo());
	GetTextSize(Ammo, W, H, Large, 1.6f * UIScale);
	const FLinearColor AmmoColor = Weapon->GetAmmoInMagazine() == 0 && !Weapon->IsReloading() ? FLinearColor(1.f, 0.35f, 0.25f) : HudText;
	DrawLabel(Ammo, Right - W, Y + 26.f * UIScale, AmmoColor, Large, 1.6f);

	const float Alt = Weapon->GetAltFireReadiness();
	const FString AltText = FString::Printf(TEXT("[ПКМ] %s"), *Weapon->GetAltFireName().ToString());
	GetTextSize(AltText, W, H, Small, 1.f * UIScale);
	DrawLabel(AltText, Right - W, Y + 78.f * UIScale, Alt >= 1.f ? MythPalette::Ichor : HudDim, Small, 1.f);
	DrawBar(Right - 160.f * UIScale, Y + 98.f * UIScale, 160.f * UIScale, 5.f * UIScale, Alt, MythPalette::Ichor);

	// Weapon slots.
	const TArray<TObjectPtr<AMythWeapon>>& Weapons = Hero->GetWeapons();
	FString Slots;
	for (int32 Index = 0; Index < Weapons.Num(); ++Index)
	{
		Slots += FString::Printf(TEXT("%s[%d] %s   "), Weapons[Index].Get() == Weapon ? TEXT("> ") : TEXT(""), Index + 1, Weapons[Index] ? *Weapons[Index]->GetDisplayName().ToString() : TEXT("-"));
	}
	GetTextSize(Slots, W, H, Small, 0.9f * UIScale);
	DrawLabel(Slots, Right - W, Y - 24.f * UIScale, HudDim, Small, 0.9f);
}

void AMythHUD::DrawProgression()
{
	const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	if (!Progression)
	{
		return;
	}
	UFont* Small = GEngine->GetSmallFont();
	const float X = 40.f * UIScale;
	const float Y = 36.f * UIScale;
	const float W = 300.f * UIScale;

	DrawLabel(FString::Printf(TEXT("%s %d"), *LOCTEXT("Level", "Уровень").ToString(), Progression->GetLevel()), X, Y, HudText, Small, 1.2f);
	DrawBar(X, Y + 26.f * UIScale, W, 6.f * UIScale, static_cast<float>(Progression->GetExperience()) / FMath::Max(1, Progression->GetExperienceToNextLevel()), FLinearColor(0.9f, 0.85f, 0.7f));
	DrawLabel(FString::Printf(TEXT("%s: %d    %s: %d"),
		*LOCTEXT("Ichor", "Ихор").ToString(), Progression->GetIchor(),
		*LOCTEXT("SparkPoints", "Очки Искры").ToString(), Progression->GetSparkPoints()),
		X, Y + 38.f * UIScale, MythPalette::Ichor, Small, 1.f);
	DrawLabel(FString::Printf(TEXT("%s: %d%%"), *LOCTEXT("Divinity", "Божественность").ToString(), FMath::RoundToInt(Progression->GetDivinity())),
		X, Y + 60.f * UIScale, MythPalette::DivineGold, Small, 1.f);
	if (Progression->GetSparkPoints() > 0 || Progression->GetIchor() >= 60)
	{
		DrawLabel(LOCTEXT("TabHint", "[Tab] Прокачка").ToString(), X, Y + 82.f * UIScale, HudDim, Small, 0.9f);
	}
}

void AMythHUD::DrawObjective()
{
	const AMythGameMode* GameMode = GetWorld()->GetAuthGameMode<AMythGameMode>();
	if (!GameMode)
	{
		return;
	}
	UFont* Small = GEngine->GetSmallFont();
	DrawLabel(GameMode->GetObjectiveText().ToString(), Canvas->ClipX * 0.5f, 30.f * UIScale, HudText, Small, 1.15f, true);
}

void AMythHUD::DrawInteractionPrompt(const AMythCharacter* Hero)
{
	FText Prompt;
	bool bCanInteract = false;
	if (Hero->GetInteraction() && Hero->GetInteraction()->GetFocusPrompt(Prompt, bCanInteract))
	{
		UFont* Small = GEngine->GetSmallFont();
		DrawLabel(Prompt.ToString(), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f + 60.f * UIScale, bCanInteract ? HudText : HudDim, Small, 1.2f, true);
	}
}

void AMythHUD::DrawDamageFeedback(const AMythCharacter* Hero)
{
	const float Since = GetWorld()->GetTimeSeconds() - Hero->GetLastDamageTakenTime();
	const float LowHealth = 1.f - FMath::Clamp(Hero->GetHealth()->GetHealthFraction() / 0.35f, 0.f, 1.f);
	const float Flash = Since < 0.6f ? (1.f - Since / 0.6f) : 0.f;
	const float Alpha = FMath::Max(Flash * 0.35f, LowHealth * 0.3f);
	if (Alpha > 0.01f)
	{
		// Red frame around the screen.
		const float Border = 70.f * UIScale;
		const FLinearColor Red(0.6f, 0.f, 0.f, Alpha);
		DrawRect(Red, 0.f, 0.f, Canvas->ClipX, Border);
		DrawRect(Red, 0.f, Canvas->ClipY - Border, Canvas->ClipX, Border);
		DrawRect(Red, 0.f, Border, Border, Canvas->ClipY - 2.f * Border);
		DrawRect(Red, Canvas->ClipX - Border, Border, Border, Canvas->ClipY - 2.f * Border);
	}

	// Direction of the last hit.
	if (Since < 1.2f && PlayerOwner)
	{
		const FVector ToSource = (Hero->GetLastDamageSourceLocation() - Hero->GetActorLocation()).GetSafeNormal2D();
		const float SourceYaw = ToSource.Rotation().Yaw;
		const float Relative = FMath::DegreesToRadians(FRotator::NormalizeAxis(SourceYaw - PlayerOwner->GetControlRotation().Yaw));
		const float Radius = 120.f * UIScale;
		const float CX = Canvas->ClipX * 0.5f + FMath::Sin(Relative) * Radius;
		const float CY = Canvas->ClipY * 0.5f - FMath::Cos(Relative) * Radius;
		const float Size = 14.f * UIScale;
		DrawRect(FLinearColor(1.f, 0.15f, 0.1f, 1.f - Since / 1.2f), CX - Size * 0.5f, CY - Size * 0.5f, Size, Size);
	}
}

void AMythHUD::DrawEnemyBars()
{
	if (!PlayerOwner || !PlayerOwner->PlayerCameraManager)
	{
		return;
	}
	const FVector CameraLocation = PlayerOwner->PlayerCameraManager->GetCameraLocation();
	const FVector CameraForward = PlayerOwner->PlayerCameraManager->GetCameraRotation().Vector();
	const float Now = GetWorld()->GetTimeSeconds();
	UFont* Small = GEngine->GetSmallFont();

	for (TActorIterator<AMythEnemy> It(GetWorld()); It; ++It)
	{
		const AMythEnemy* Enemy = *It;
		const UMythHealthComponent* Health = Enemy->GetHealth();
		if (Enemy->IsBoss() || !Health || Health->IsDead() || Now - Health->GetLastDamageTime() > 5.f)
		{
			continue;
		}
		const FVector Head = Enemy->GetActorLocation() + FVector(0.f, 0.f, Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 40.f);
		if (FVector::DotProduct(Head - CameraLocation, CameraForward) <= 0.f || FVector::Dist(Head, CameraLocation) > 5000.f)
		{
			continue;
		}
		const FVector Screen = Project(Head);
		const float W = 90.f * UIScale;
		DrawBar(Screen.X - W * 0.5f, Screen.Y, W, 6.f * UIScale, Health->GetHealthFraction(), Health->IsBurning() ? MythPalette::Ember : HealthColor);
		DrawLabel(Enemy->GetDisplayName().ToString(), Screen.X, Screen.Y - 18.f * UIScale, HudDim, Small, 0.8f, true);
	}
}

void AMythHUD::DrawBossBar()
{
	const APawn* Player = GetOwningPawn();
	if (!Player)
	{
		return;
	}
	// The nearest living boss within sight of the fight gets the wide bar under the objective.
	const AMythBoss* Boss = nullptr;
	float BestDistance = 6000.f;
	for (TActorIterator<AMythBoss> It(GetWorld()); It; ++It)
	{
		const float Distance = FVector::Dist(It->GetActorLocation(), Player->GetActorLocation());
		if (!It->IsDead() && Distance < BestDistance)
		{
			Boss = *It;
			BestDistance = Distance;
		}
	}
	const UMythHealthComponent* Health = Boss ? Boss->GetHealth() : nullptr;
	if (!Health)
	{
		return;
	}
	UFont* Small = GEngine->GetSmallFont();
	const float W = Canvas->ClipX * 0.42f;
	const float H = 14.f * UIScale;
	const float X = (Canvas->ClipX - W) * 0.5f;
	const float Y = 80.f * UIScale;

	const FString Name = Boss->GetBossTitle().IsEmpty()
		? Boss->GetDisplayName().ToString()
		: FString::Printf(TEXT("%s  ·  %s"), *Boss->GetDisplayName().ToString(), *Boss->GetBossTitle().ToString());
	DrawLabel(Name.ToUpper(), Canvas->ClipX * 0.5f, Y - 24.f * UIScale, MythPalette::DivineGold, Small, 1.2f, true);

	// Invulnerable roar between phases: the bar turns gold and pulses.
	const float Pulse = 0.6f + 0.4f * FMath::Sin(GetWorld()->GetTimeSeconds() * 10.f);
	const FLinearColor Fill = Boss->IsTransitioning() ? MythPalette::DivineGold * Pulse : (Health->IsBurning() ? MythPalette::Ember : HealthColor);
	DrawBar(X, Y, W, H, Health->GetHealthFraction(), Fill);
	// Phase thresholds as notches.
	for (const float Threshold : Boss->PhaseThresholds)
	{
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.9f), X + W * Threshold - 1.f, Y, 3.f, H);
	}
	// Poise: fill it with weak point hits to stagger the boss.
	DrawBar(X, Y + H + 3.f * UIScale, W, 3.f * UIScale, Boss->GetPoiseFraction(), FLinearColor(0.9f, 0.85f, 0.6f), FLinearColor(0.f, 0.f, 0.f, 0.35f));
	DrawLabel(FString::Printf(TEXT("%s %d / %d"), *LOCTEXT("BossPhase", "Фаза").ToString(), Boss->GetPhase(), Boss->GetPhaseCount()),
		X + W, Y + H + 8.f * UIScale, HudDim, Small, 0.9f);
}

void AMythHUD::DrawToasts(float DeltaSeconds)
{
	UFont* Small = GEngine->GetSmallFont();
	float Y = Canvas->ClipY * 0.28f;
	for (int32 Index = Toasts.Num() - 1; Index >= 0; --Index)
	{
		FToast& Toast = Toasts[Index];
		Toast.TimeLeft -= DeltaSeconds;
		if (Toast.TimeLeft <= 0.f)
		{
			Toasts.RemoveAt(Index);
		}
	}
	for (const FToast& Toast : Toasts)
	{
		FLinearColor Color = Toast.Color;
		Color.A = FMath::Clamp(Toast.TimeLeft / 0.6f, 0.f, 1.f);
		DrawLabel(Toast.Text, Canvas->ClipX * 0.5f, Y, Color, Small, 1.2f, true);
		Y += 28.f * UIScale;
	}
}

void AMythHUD::DrawCodexPopup(float DeltaSeconds)
{
	if (CodexPopupTimeLeft <= 0.f)
	{
		return;
	}
	CodexPopupTimeLeft -= DeltaSeconds;
	UFont* Small = GEngine->GetSmallFont();
	const float W = 520.f * UIScale;
	const float X = Canvas->ClipX - W - 40.f * UIScale;
	const float Y = 120.f * UIScale;
	const float Alpha = FMath::Clamp(CodexPopupTimeLeft / 0.8f, 0.f, 1.f);

	const TArray<FString> Lines = WrapText(CodexPopup.Body.ToString(), Small, 1.f, W - 40.f * UIScale);
	const float Height = (70.f + Lines.Num() * 22.f) * UIScale;
	DrawRect(FLinearColor(0.08f, 0.06f, 0.04f, 0.82f * Alpha), X, Y, W, Height);
	DrawRect(FLinearColor(MythPalette::Ichor.R, MythPalette::Ichor.G, MythPalette::Ichor.B, Alpha), X, Y, 4.f * UIScale, Height);
	DrawLabel(LOCTEXT("Codex", "КОДЕКС").ToString(), X + 20.f * UIScale, Y + 10.f * UIScale, FLinearColor(MythPalette::Ichor.R, MythPalette::Ichor.G, MythPalette::Ichor.B, Alpha), Small, 0.9f);
	DrawLabel(CodexPopup.Title.ToString(), X + 20.f * UIScale, Y + 30.f * UIScale, FLinearColor(1.f, 0.9f, 0.7f, Alpha), Small, 1.2f);
	float LineY = Y + 58.f * UIScale;
	for (const FString& Line : Lines)
	{
		DrawLabel(Line, X + 20.f * UIScale, LineY, FLinearColor(HudText.R, HudText.G, HudText.B, Alpha), Small, 1.f);
		LineY += 22.f * UIScale;
	}
}

void AMythHUD::DrawUpgradeMenu()
{
	const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	if (!Progression)
	{
		return;
	}
	UFont* Small = GEngine->GetSmallFont();
	UFont* Large = GEngine->GetLargeFont();

	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	const float W = 820.f * UIScale, H = 520.f * UIScale;
	const float X = (Canvas->ClipX - W) * 0.5f, Y = (Canvas->ClipY - H) * 0.5f;
	DrawRect(FLinearColor(0.1f, 0.075f, 0.05f, 0.95f), X, Y, W, H);
	DrawRect(MythPalette::Bronze, X, Y, W, 4.f * UIScale);

	DrawLabel(LOCTEXT("MenuTitle", "КУЗНЯ И АЛТАРЬ ИСКРЫ").ToString(), X + 30.f * UIScale, Y + 20.f * UIScale, MythPalette::DivineGold, Large, 1.1f);
	DrawLabel(FString::Printf(TEXT("%s: %d      %s: %d"), *LOCTEXT("MenuIchor", "Ихор").ToString(), Progression->GetIchor(), *LOCTEXT("MenuSpark", "Очки Искры").ToString(), Progression->GetSparkPoints()),
		X + 30.f * UIScale, Y + 70.f * UIScale, MythPalette::Ichor, Small, 1.15f);

	float RowY = Y + 115.f * UIScale;
	for (int32 Index = 0; Index < static_cast<int32>(EMythUpgrade::Count); ++Index)
	{
		const EMythUpgrade Upgrade = static_cast<EMythUpgrade>(Index);
		const FMythUpgradeInfo Info = UMythProgressionSubsystem::GetUpgradeInfo(Upgrade);
		const int32 Level = Progression->GetUpgradeLevel(Upgrade);
		FText Reason;
		const bool bCan = Progression->CanPurchase(Upgrade, &Reason);
		const bool bMaxed = Level >= Info.MaxLevel;

		DrawRect(FLinearColor(1.f, 1.f, 1.f, bCan ? 0.06f : 0.02f), X + 20.f * UIScale, RowY - 6.f * UIScale, W - 40.f * UIScale, 74.f * UIScale);
		DrawLabel(FString::Printf(TEXT("[%d]  %s"), Index + 1, *Info.Name.ToString()), X + 36.f * UIScale, RowY, bCan ? HudText : HudDim, Small, 1.2f);
		DrawLabel(Info.Description.ToString(), X + 80.f * UIScale, RowY + 26.f * UIScale, HudDim, Small, 0.95f);

		// Level pips.
		for (int32 Pip = 0; Pip < Info.MaxLevel; ++Pip)
		{
			DrawRect(Pip < Level ? MythPalette::DivineGold : FLinearColor(1.f, 1.f, 1.f, 0.15f), X + W - (230.f - Pip * 22.f) * UIScale, RowY + 6.f * UIScale, 16.f * UIScale, 16.f * UIScale);
		}
		const FString CostText = bMaxed ? LOCTEXT("Max", "МАКС.").ToString()
			: FString::Printf(TEXT("%d %s"), Progression->GetUpgradeCost(Upgrade), Info.Currency == EMythCurrency::Ichor ? *LOCTEXT("CostIchor", "ихора").ToString() : *LOCTEXT("CostSpark", "Очк. Искры").ToString());
		DrawLabel(CostText, X + W - 230.f * UIScale, RowY + 30.f * UIScale, bCan ? MythPalette::Ichor : HudDim, Small, 1.f);
		RowY += 88.f * UIScale;
	}

	DrawLabel(LOCTEXT("MenuDivinity", "Силы Искры повышают Божественность: героиня сильнее, но теряет человечность.").ToString(), X + 30.f * UIScale, Y + H - 62.f * UIScale, MythPalette::DivineGold, Small, 0.95f);
	DrawBar(X + 30.f * UIScale, Y + H - 36.f * UIScale, W - 60.f * UIScale, 8.f * UIScale, Progression->GetDivinity() / 100.f, MythPalette::DivineGold);
	DrawLabel(LOCTEXT("MenuClose", "1–4 купить   ·   Tab закрыть").ToString(), X + W - 30.f * UIScale, Y + H - 62.f * UIScale, HudDim, Small, 0.95f, false);
}

void AMythHUD::DrawDeathScreen()
{
	DrawRect(FLinearColor(0.05f, 0.f, 0.f, 0.6f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	DrawLabel(LOCTEXT("Dead", "КСАНТА ПАЛА").ToString(), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.42f, FLinearColor(0.9f, 0.2f, 0.15f), GEngine->GetLargeFont(), 2.f, true);
	DrawLabel(LOCTEXT("DeadHint", "Искра возвращает её к жизни… Прогресс и открытые записи сохранены.").ToString(), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.42f + 70.f * UIScale, HudText, GEngine->GetSmallFont(), 1.1f, true);
}

#undef LOCTEXT_NAMESPACE
