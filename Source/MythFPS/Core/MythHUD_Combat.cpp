// Combat feedback layer of the HUD: damage numbers, style feed and streak, finisher prompt,
// stun markers and full-screen effects (hurt vignette, low health, perfect dodge).

#include "Core/MythHUD.h"
#include "Core/MythVisuals.h"
#include "Core/MythSettingsSubsystem.h"
#include "AI/MythEnemy.h"
#include "Combat/MythCombatFeedback.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythMeleeComponent.h"
#include "Player/MythCharacter.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

#define LOCTEXT_NAMESPACE "MythHUDCombat"

namespace
{
	const FLinearColor KillRed(1.f, 0.25f, 0.18f);
	const FLinearColor DodgeBlue(0.45f, 0.75f, 1.f);

	bool IsInFront(const APlayerController* PC, const FVector& Location, float MaxDistance)
	{
		if (!PC || !PC->PlayerCameraManager)
		{
			return false;
		}
		const FVector CameraLocation = PC->PlayerCameraManager->GetCameraLocation();
		const FVector CameraForward = PC->PlayerCameraManager->GetCameraRotation().Vector();
		return FVector::DotProduct(Location - CameraLocation, CameraForward) > 0.f && FVector::Dist(Location, CameraLocation) < MaxDistance;
	}
}

void AMythHUD::DrawEdgeGlow(const FLinearColor& Color, float Alpha, float Thickness)
{
	if (Alpha <= 0.01f)
	{
		return;
	}
	const int32 Bands = 10;
	const float Band = Thickness / Bands;
	for (int32 Index = 0; Index < Bands; ++Index)
	{
		const float Falloff = 1.f - static_cast<float>(Index) / Bands;
		FLinearColor C = Color;
		C.A = Alpha * Falloff * Falloff * 0.35f;
		const float Inset = Index * Band;
		DrawRect(C, Inset, Inset, Canvas->ClipX - Inset * 2.f, Band);                         // top
		DrawRect(C, Inset, Canvas->ClipY - Inset - Band, Canvas->ClipX - Inset * 2.f, Band); // bottom
		DrawRect(C, Inset, Inset + Band, Band, Canvas->ClipY - (Inset + Band) * 2.f);         // left
		DrawRect(C, Canvas->ClipX - Inset - Band, Inset + Band, Band, Canvas->ClipY - (Inset + Band) * 2.f); // right
	}
}

void AMythHUD::DrawScreenEffects(const AMythCharacter* Hero)
{
	const UMythCombatFeedbackComponent* Feedback = Hero->GetCombatFeedback();
	const UMythHealthComponent* Health = Hero->GetHealth();
	if (!Feedback || !Health)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const float Thickness = 150.f * UIScale;

	// A red flash at the edges on every hit, stronger for bigger hits.
	const float SinceHurt = Now - Feedback->GetLastHurtTime();
	if (SinceHurt < 0.6f)
	{
		const float Strength = FMath::Clamp(Feedback->GetLastHurtAmount() * 4.f, 0.35f, 1.f);
		DrawEdgeGlow(FLinearColor(0.75f, 0.03f, 0.02f), Strength * (1.f - SinceHurt / 0.6f), Thickness);
	}

	// Low health: a slow heartbeat pulse that never quite fades.
	const float Fraction = Health->GetHealthFraction();
	if (!Hero->IsDead() && Fraction < 0.3f)
	{
		const float Beat = 0.5f + 0.5f * FMath::Sin(Now * 5.f);
		const float Danger = 1.f - Fraction / 0.3f;
		DrawEdgeGlow(FLinearColor(0.55f, 0.f, 0.f), (0.35f + 0.4f * Beat) * (0.4f + 0.6f * Danger), Thickness * 1.3f);
	}

	// Perfect dodge: a cold flash and blue edges while time is slowed.
	const float SinceDodge = Now - Feedback->GetLastPerfectDodgeTime();
	if (SinceDodge < 0.7f)
	{
		const float Alpha = 1.f - SinceDodge / 0.7f;
		DrawRect(FLinearColor(DodgeBlue.R, DodgeBlue.G, DodgeBlue.B, 0.12f * Alpha), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
		DrawEdgeGlow(DodgeBlue, Alpha, Thickness);
	}
}

void AMythHUD::DrawDamageNumbers(const AMythCharacter* Hero)
{
	const UMythCombatFeedbackComponent* Feedback = Hero->GetCombatFeedback();
	if (!Feedback)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	UFont* Small = GEngine->GetSmallFont();
	UFont* Large = GEngine->GetLargeFont();

	for (const FMythDamageNumber& Number : Feedback->GetDamageNumbers())
	{
		const float Age = Now - Number.SpawnTime;
		const float Idle = Now - Number.LastAddTime;
		const FVector WorldPos = Number.Location + FVector(0.f, 0.f, 30.f + Age * 70.f);
		if (!IsInFront(PlayerOwner, WorldPos, 6000.f))
		{
			continue;
		}
		const FVector Screen = Project(WorldPos);

		FLinearColor Color = FLinearColor(0.95f, 0.93f, 0.88f);
		if (Number.bKilled)
		{
			Color = KillRed;
		}
		else if (Number.bHeadshot)
		{
			Color = MythPalette::DivineGold;
		}
		else if (Number.bWeakPoint)
		{
			Color = MythPalette::Ichor;
		}
		else if (Number.bFire)
		{
			Color = MythPalette::Ember;
		}
		Color.A = FMath::Clamp(1.f - (Idle - 0.7f) / 0.4f, 0.f, 1.f);

		// Pop: a big number that settles, punched again whenever it grows.
		const bool bCritical = Number.bKilled || Number.bHeadshot || Number.bWeakPoint;
		const float Pop = 1.f + 0.5f * FMath::Clamp(1.f - Idle / 0.15f, 0.f, 1.f);
		const float Scale = (bCritical ? 1.f : 1.15f) * Pop;
		const FString Text = FString::FromInt(FMath::Max(1, FMath::RoundToInt(Number.Amount)));
		DrawLabel(Text, Screen.X, Screen.Y, Color, bCritical ? Large : Small, bCritical ? Scale * 0.8f : Scale, true);
	}
}

void AMythHUD::DrawStyleFeed(const AMythCharacter* Hero)
{
	const UMythCombatFeedbackComponent* Feedback = Hero->GetCombatFeedback();
	if (!Feedback)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	UFont* Small = GEngine->GetSmallFont();
	const float X = Canvas->ClipX * 0.5f + 230.f * UIScale;
	float Y = Canvas->ClipY * 0.5f - 60.f * UIScale;

	// Streak header: multiplier and a draining bar.
	const int32 Streak = Feedback->GetStreak();
	if (Streak >= 2)
	{
		const float Multiplier = Feedback->GetStreakMultiplier();
		const FString Header = FText::Format(LOCTEXT("Streak", "СЕРИЯ {0}  ×{1}"), Streak, FText::AsNumber(Multiplier, &FNumberFormattingOptions::DefaultNoGrouping())).ToString();
		DrawLabel(Header, X, Y, MythPalette::DivineGold, Small, 1.25f);
		DrawBar(X, Y + 24.f * UIScale, 150.f * UIScale, 4.f * UIScale, Feedback->GetStreakTimeFraction(), MythPalette::DivineGold, FLinearColor(0.f, 0.f, 0.f, 0.4f));
		Y += 36.f * UIScale;
	}

	// Newest at the top, sliding in from the right and fading out.
	const TArray<FMythStyleEntry>& Feed = Feedback->GetStyleFeed();
	for (int32 Index = Feed.Num() - 1; Index >= 0; --Index)
	{
		const FMythStyleEntry& Entry = Feed[Index];
		const float Age = Now - Entry.Time;
		const float SlideIn = FMath::Clamp(1.f - Age / 0.12f, 0.f, 1.f);
		FLinearColor Color = Entry.Color;
		Color.A = FMath::Clamp(1.f - (Age - 2.2f) / 0.6f, 0.f, 1.f);
		const FString Text = Entry.Points > 0
			? FString::Printf(TEXT("+%d  %s"), Entry.Points, *Entry.Label.ToString().ToUpper())
			: Entry.Label.ToString().ToUpper();
		DrawLabel(Text, X + SlideIn * 40.f * UIScale, Y, Color, Small, 1.05f);
		Y += 22.f * UIScale;
	}
}

void AMythHUD::DrawFinisherPrompt(const AMythCharacter* Hero)
{
	const UMythMeleeComponent* Melee = Hero->GetMelee();
	const AMythEnemy* Target = Melee ? Melee->FindFinisherTarget() : nullptr;
	if (!Target || Melee->IsExecuting())
	{
		return;
	}
	const FVector Above = Target->GetActorLocation() + FVector(0.f, 0.f, Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 70.f);
	if (!IsInFront(PlayerOwner, Above, 2000.f))
	{
		return;
	}
	const FVector Screen = Project(Above);
	const float Now = GetWorld()->GetTimeSeconds();
	const float Pulse = 0.75f + 0.25f * FMath::Sin(Now * 10.f);

	// Golden diamond over the victim and the button to press.
	const float Size = 12.f * UIScale * (1.f + 0.15f * Pulse);
	FLinearColor Gold = MythPalette::DivineGold;
	Gold.A = Pulse;
	DrawLine(Screen.X, Screen.Y - Size, Screen.X + Size, Screen.Y, Gold, 3.f * UIScale);
	DrawLine(Screen.X + Size, Screen.Y, Screen.X, Screen.Y + Size, Gold, 3.f * UIScale);
	DrawLine(Screen.X, Screen.Y + Size, Screen.X - Size, Screen.Y, Gold, 3.f * UIScale);
	DrawLine(Screen.X - Size, Screen.Y, Screen.X, Screen.Y - Size, Gold, 3.f * UIScale);

	FString KeyName = TEXT("V");
	if (const UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(this))
	{
		KeyName = Settings->GetBoundKey(TEXT("Melee")).GetDisplayName().ToString();
	}
	const FString Prompt = FText::Format(LOCTEXT("Finisher", "[{0}] ДОБИВАНИЕ"), FText::FromString(KeyName)).ToString();
	DrawLabel(Prompt, Screen.X, Screen.Y - Size - 26.f * UIScale, MythPalette::DivineGold, GEngine->GetSmallFont(), 1.15f, true);
}

void AMythHUD::DrawStunMarkers()
{
	const float Now = GetWorld()->GetTimeSeconds();
	for (TActorIterator<AMythEnemy> It(GetWorld()); It; ++It)
	{
		const AMythEnemy* Enemy = *It;
		if (Enemy->IsDead() || !Enemy->IsStunned() || Enemy->IsBoss())
		{
			continue;
		}
		const FVector Head = Enemy->GetActorLocation() + FVector(0.f, 0.f, Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 25.f);
		if (!IsInFront(PlayerOwner, Head, 4000.f))
		{
			continue;
		}
		const FVector Center = Project(Head);
		// Three golden sparks circling the head of a stunned enemy.
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const float Angle = Now * 5.f + Index * (2.f * PI / 3.f);
			const float X = Center.X + FMath::Cos(Angle) * 18.f * UIScale;
			const float Y = Center.Y + FMath::Sin(Angle) * 6.f * UIScale;
			const float Dot = 5.f * UIScale;
			DrawRect(MythPalette::DivineGold, X - Dot * 0.5f, Y - Dot * 0.5f, Dot, Dot);
		}
	}
}

#undef LOCTEXT_NAMESPACE
