#include "World/Exploration/MythExplorationHUD.h"
#include "World/Exploration/MythExplorationSubsystem.h"
#include "Core/MythVisuals.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "MythExplorationHUD"

namespace MythExplorationHUDStyle
{
	const FLinearColor Text(0.95f, 0.92f, 0.85f);
	const FLinearColor Dim(0.6f, 0.58f, 0.52f);
	const FLinearColor GateColor(0.35f, 1.f, 0.9f);
	const FLinearColor LoreColor(0.75f, 0.6f, 0.4f);
	constexpr float CompassHalfFov = 90.f;
	constexpr float LoreVisibleDistance = 2500.f;

	void Label(AHUD* Hud, const FString& String, float X, float Y, const FLinearColor& Color, UFont* Font, float Scale, bool bCentered)
	{
		if (bCentered)
		{
			float W = 0.f, H = 0.f;
			Hud->GetTextSize(String, W, H, Font, Scale);
			X -= W * 0.5f;
		}
		Hud->DrawText(String, FLinearColor(0.f, 0.f, 0.f, Color.A * 0.8f), X + 2.f, Y + 2.f, Font, Scale);
		Hud->DrawText(String, Color, X, Y, Font, Scale);
	}

	FLinearColor WithAlpha(FLinearColor Color, float Alpha)
	{
		Color.A = Alpha;
		return Color;
	}

	void DrawCompass(AHUD* Hud, UCanvas* Canvas, float UIScale, const UMythExplorationSubsystem* Exploration, const FVector& ViewLocation, float ViewYaw)
	{
		UFont* Small = GEngine->GetSmallFont();
		const float CenterX = Canvas->ClipX * 0.5f;
		const float Y = 64.f * UIScale;
		const float HalfWidth = 320.f * UIScale;

		Hud->DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), CenterX - HalfWidth, Y, HalfWidth * 2.f, 2.f * UIScale);
		Hud->DrawRect(WithAlpha(Text, 0.9f), CenterX - 1.f, Y - 6.f * UIScale, 2.f, 10.f * UIScale);

		auto ToScreen = [&](float Bearing, float& OutX) -> bool
		{
			const float Delta = FMath::FindDeltaAngleDegrees(ViewYaw, Bearing);
			if (FMath::Abs(Delta) > CompassHalfFov)
			{
				return false;
			}
			OutX = CenterX + Delta / CompassHalfFov * HalfWidth;
			return true;
		};

		// Ticks every 15 degrees, cardinal letters every 90 (world +X is north).
		const TCHAR* Cardinals[] = { TEXT("С"), TEXT("В"), TEXT("Ю"), TEXT("З") };
		for (int32 Tick = 0; Tick < 24; ++Tick)
		{
			float X = 0.f;
			if (!ToScreen(Tick * 15.f, X))
			{
				continue;
			}
			const float Edge = 1.f - FMath::Abs(X - CenterX) / HalfWidth;
			if (Tick % 6 == 0)
			{
				Label(Hud, Cardinals[Tick / 6], X, Y + 6.f * UIScale, WithAlpha(Text, 0.3f + 0.7f * Edge), Small, 1.05f * UIScale, true);
			}
			else
			{
				Hud->DrawRect(WithAlpha(Dim, 0.6f * Edge), X - 0.5f, Y - 3.f * UIScale, 1.f, 6.f * UIScale);
			}
		}

		const FName Region = Exploration->GetCurrentRegionId();
		const FMythRegionInfo* RegionInfo = Exploration->GetCurrentRegion();
		const FLinearColor Accent = RegionInfo ? RegionInfo->Accent : MythPalette::DivineGold;
		for (const FMythMapMarker& Marker : Exploration->GetMarkers())
		{
			if (Marker.RegionId != Region || Marker.Kind == EMythMarkerKind::Cache || Marker.Kind == EMythMarkerKind::Shard)
			{
				continue; // hidden things are found by resonance, not by the compass
			}
			const bool bDone = Exploration->IsMarkerDone(Marker);
			const FVector Delta = Marker.Location - ViewLocation;
			const float Distance = Delta.Size2D();
			if (Marker.Kind == EMythMarkerKind::Lore && (bDone || Distance > LoreVisibleDistance))
			{
				continue;
			}
			float X = 0.f;
			if (Distance < 50.f || !ToScreen(FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X)), X))
			{
				continue;
			}
			const float Edge = FMath::Clamp(1.f - FMath::Abs(X - CenterX) / HalfWidth, 0.f, 1.f);
			const float Alpha = 0.35f + 0.65f * Edge;
			switch (Marker.Kind)
			{
			case EMythMarkerKind::Gate:
				Hud->DrawRect(WithAlpha(GateColor, Alpha), X - 2.f * UIScale, Y - 9.f * UIScale, 4.f * UIScale, 14.f * UIScale);
				break;
			case EMythMarkerKind::Lore:
				Hud->DrawRect(WithAlpha(LoreColor, Alpha), X - 3.f * UIScale, Y - 3.f * UIScale, 6.f * UIScale, 6.f * UIScale);
				break;
			default:
				if (bDone)
				{
					Hud->DrawRect(WithAlpha(Dim, Alpha * 0.7f), X - 3.f * UIScale, Y - 3.f * UIScale, 6.f * UIScale, 6.f * UIScale);
				}
				else
				{
					Hud->DrawRect(WithAlpha(Accent, Alpha), X - 5.f * UIScale, Y - 5.f * UIScale, 10.f * UIScale, 10.f * UIScale);
					Label(Hud, TEXT("?"), X, Y - 26.f * UIScale, WithAlpha(Accent, Alpha), Small, 1.0f * UIScale, true);
				}
				break;
			}
			// Distance under the markers that still matter.
			if (!bDone && Marker.Kind != EMythMarkerKind::Lore && Edge > 0.6f)
			{
				Label(Hud, FString::Printf(TEXT("%d м"), FMath::RoundToInt(Distance / 100.f)), X, Y + 24.f * UIScale, WithAlpha(Dim, Alpha), Small, 0.85f * UIScale, true);
			}
		}
	}

	void DrawBanner(AHUD* Hud, UCanvas* Canvas, float UIScale, const UMythExplorationSubsystem* Exploration)
	{
		const float Alpha = Exploration->GetBannerAlpha();
		if (Alpha <= 0.f)
		{
			return;
		}
		UFont* Medium = GEngine->GetMediumFont();
		UFont* Small = GEngine->GetSmallFont();
		const float CenterX = Canvas->ClipX * 0.5f;
		const float Y = Canvas->ClipY * 0.17f;
		Label(Hud, Exploration->GetBannerTitle().ToString(), CenterX, Y, WithAlpha(Exploration->GetBannerColor(), Alpha), Medium, 1.7f * UIScale, true);
		const float LineHalf = 220.f * UIScale * Alpha;
		Hud->DrawRect(WithAlpha(Exploration->GetBannerColor(), Alpha * 0.7f), CenterX - LineHalf, Y + 50.f * UIScale, LineHalf * 2.f, 2.f * UIScale);
		Label(Hud, Exploration->GetBannerSubtitle().ToString(), CenterX, Y + 58.f * UIScale, WithAlpha(Text, Alpha * 0.9f), Small, 1.1f * UIScale, true);
	}

	void DrawRegionPanel(AHUD* Hud, UCanvas* Canvas, float UIScale, const UMythExplorationSubsystem* Exploration)
	{
		const FMythRegionInfo* Region = Exploration->GetCurrentRegion();
		if (!Region)
		{
			return;
		}
		const FMythRegionStats Stats = Exploration->GetRegionStats(Region->Id);
		if (Stats.Total() == 0)
		{
			return;
		}
		UFont* Small = GEngine->GetSmallFont();
		const float Right = Canvas->ClipX - 40.f * UIScale;
		float Y = 36.f * UIScale;
		auto RightLabel = [&](const FString& String, const FLinearColor& Color, float Scale)
		{
			float W = 0.f, H = 0.f;
			Hud->GetTextSize(String, W, H, Small, Scale * UIScale);
			Label(Hud, String, Right - W, Y, Color, Small, Scale * UIScale, false);
			Y += H + 4.f * UIScale;
		};
		const bool bComplete = Stats.Done() >= Stats.Total();
		RightLabel(bComplete ? FText::Format(LOCTEXT("RegionComplete", "{0} · исследовано"), Region->DisplayName).ToString() : Region->DisplayName.ToString(), Region->Accent, 1.15f);
		auto Pair = [](const FText& Name, int32 Done, int32 Total)
		{
			return FString::Printf(TEXT("%s %d/%d"), *Name.ToString(), Done, Total);
		};
		FString Line1 = Pair(LOCTEXT("Landmarks", "Места силы"), Stats.LandmarksDone, Stats.Landmarks);
		if (Stats.Lore > 0)
		{
			Line1 += TEXT("   ") + Pair(LOCTEXT("Lore", "Записи"), Stats.LoreDone, Stats.Lore);
		}
		RightLabel(Line1, Text, 0.95f);
		if (Stats.Caches + Stats.Shards > 0)
		{
			RightLabel(Pair(LOCTEXT("Caches", "Тайники"), Stats.CachesDone, Stats.Caches) + TEXT("   ") + Pair(LOCTEXT("Shards", "Осколки"), Stats.ShardsDone, Stats.Shards), Text, 0.95f);
		}
		const int32 TotalShards = Exploration->GetShardsTotal();
		if (TotalShards > 0)
		{
			const int32 Collected = Exploration->GetShardsCollected();
			const int32 ToNext = UMythExplorationSubsystem::ShardsPerSparkPoint - Collected % UMythExplorationSubsystem::ShardsPerSparkPoint;
			FString ShardLine = FString::Printf(TEXT("%s %d/%d"), *LOCTEXT("GodShards", "Осколки бога").ToString(), Collected, TotalShards);
			if (Collected < TotalShards)
			{
				ShardLine += FString::Printf(TEXT("  ·  %s %d"), *LOCTEXT("ToSpark", "до Очка Искры:").ToString(), ToNext);
			}
			RightLabel(ShardLine, MythPalette::DivineGold, 0.9f);
		}
	}

	void DrawResonance(AHUD* Hud, UCanvas* Canvas, float UIScale, const UMythExplorationSubsystem* Exploration, float Time)
	{
		const float Resonance = Exploration->GetResonance();
		if (Resonance <= 0.f)
		{
			return;
		}
		UFont* Small = GEngine->GetSmallFont();
		// The closer the hidden thing, the faster and brighter the Spark pulses.
		const float Pulse = 0.5f + 0.5f * FMath::Sin(Time * (3.f + 9.f * Resonance));
		const float Alpha = FMath::Clamp(0.25f + 0.75f * Resonance, 0.f, 1.f) * (0.55f + 0.45f * Pulse);
		const FText Message = Resonance > 0.75f
			? LOCTEXT("ResonanceStrong", "Искра пылает: тайное совсем рядом")
			: LOCTEXT("ResonanceWeak", "Искра откликается на что-то скрытое");
		const float CenterX = Canvas->ClipX * 0.5f;
		const float Y = Canvas->ClipY * 0.5f + 100.f * UIScale;
		Label(Hud, Message.ToString(), CenterX, Y, WithAlpha(MythPalette::DivineGold, Alpha), Small, 1.0f * UIScale, true);
		const float BarHalf = 90.f * UIScale * Resonance;
		Hud->DrawRect(WithAlpha(MythPalette::DivineGold, Alpha * 0.8f), CenterX - BarHalf, Y + 22.f * UIScale, BarHalf * 2.f, 2.f * UIScale);
	}
}

void MythExplorationHUD::Draw(AHUD* Hud, UCanvas* Canvas, float UIScale)
{
	if (!Hud || !Canvas || !GEngine)
	{
		return;
	}
	const UMythExplorationSubsystem* Exploration = UMythExplorationSubsystem::Get(Hud);
	if (!Exploration)
	{
		return;
	}
	const APlayerController* PC = Hud->GetOwningPlayerController();
	const APawn* Pawn = Hud->GetOwningPawn();
	if (PC && Pawn)
	{
		MythExplorationHUDStyle::DrawCompass(Hud, Canvas, UIScale, Exploration, Pawn->GetActorLocation(), PC->GetControlRotation().Yaw);
		MythExplorationHUDStyle::DrawResonance(Hud, Canvas, UIScale, Exploration, Hud->GetWorld()->GetRealTimeSeconds());
	}
	MythExplorationHUDStyle::DrawRegionPanel(Hud, Canvas, UIScale, Exploration);
	MythExplorationHUDStyle::DrawBanner(Hud, Canvas, UIScale, Exploration);
}

#undef LOCTEXT_NAMESPACE
