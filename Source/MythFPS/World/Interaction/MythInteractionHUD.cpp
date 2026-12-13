#include "World/Interaction/MythInteractionHUD.h"
#include "World/Interaction/MythPhysicsProp.h"
#include "World/Interaction/MythLootChest.h"
#include "World/Interaction/MythTraps.h"
#include "World/Interaction/MythInscription.h"
#include "Narrative/MythLoreDocuments.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Player/MythCharacter.h"
#include "Player/MythInteractionComponent.h"
#include "Player/MythInventorySubsystem.h"
#include "Core/MythTutorialSubsystem.h"
#include "Core/MythVisuals.h"
#include "GameFramework/HUD.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "MythInteractionHUD"

namespace MythInteractionHUDStyle
{
	const FLinearColor Text(0.95f, 0.92f, 0.85f);
	const FLinearColor Dim(0.62f, 0.6f, 0.54f);
	const FLinearColor Accent = MythPalette::DivineGold;
	const FLinearColor Panel(0.02f, 0.018f, 0.015f, 0.72f);

	FLinearColor WithAlpha(FLinearColor Color, float Alpha)
	{
		Color.A *= Alpha;
		return Color;
	}

	void Label(AHUD* Hud, const FString& String, float X, float Y, const FLinearColor& Color, UFont* Font, float Scale)
	{
		Hud->DrawText(String, FLinearColor(0.f, 0.f, 0.f, Color.A * 0.8f), X + 2.f, Y + 2.f, Font, Scale);
		Hud->DrawText(String, Color, X, Y, Font, Scale);
	}

	float TextWidth(AHUD* Hud, const FString& String, UFont* Font, float Scale)
	{
		float W = 0.f, H = 0.f;
		Hud->GetTextSize(String, W, H, Font, Scale);
		return W;
	}

	/** A key cap: bordered box with the key name. Returns its width. */
	float KeyCap(AHUD* Hud, const FString& Key, float X, float Y, float UIScale, UFont* Font, float Alpha, bool bActive)
	{
		const float Scale = 1.1f * UIScale;
		float W = 0.f, H = 0.f;
		Hud->GetTextSize(Key, W, H, Font, Scale);
		const float Pad = 7.f * UIScale;
		const float BoxW = FMath::Max(W + Pad * 2.f, 26.f * UIScale);
		const float BoxH = H + 4.f * UIScale;
		const FLinearColor Border = WithAlpha(bActive ? Accent : Dim, Alpha);
		Hud->DrawRect(WithAlpha(FLinearColor(0.f, 0.f, 0.f, 0.65f), Alpha), X, Y, BoxW, BoxH);
		const float T = FMath::Max(1.f, 1.5f * UIScale);
		Hud->DrawRect(Border, X, Y, BoxW, T);
		Hud->DrawRect(Border, X, Y + BoxH - T, BoxW, T);
		Hud->DrawRect(Border, X, Y, T, BoxH);
		Hud->DrawRect(Border, X + BoxW - T, Y, T, BoxH);
		Hud->DrawText(Key, WithAlpha(bActive ? Text : Dim, Alpha), X + (BoxW - W) * 0.5f, Y + 2.f * UIScale, Font, Scale);
		return BoxW;
	}

	TArray<FString> Wrap(AHUD* Hud, const FString& String, UFont* Font, float Scale, float MaxWidth)
	{
		TArray<FString> Words;
		String.ParseIntoArray(Words, TEXT(" "));
		TArray<FString> Lines;
		FString Line;
		for (const FString& Word : Words)
		{
			const FString Candidate = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
			if (!Line.IsEmpty() && TextWidth(Hud, Candidate, Font, Scale) > MaxWidth)
			{
				Lines.Add(Line);
				Line = Word;
			}
			else
			{
				Line = Candidate;
			}
		}
		if (!Line.IsEmpty())
		{
			Lines.Add(Line);
		}
		return Lines;
	}

	/** Corner brackets around the focused object, projected from its bounds. */
	void DrawFocusBrackets(AHUD* Hud, UCanvas* Canvas, float UIScale, const AActor* Focused, bool bCanInteract, float Time)
	{
		FVector Origin, Extent;
		Focused->GetActorBounds(true, Origin, Extent);
		Extent = Extent.ComponentMin(FVector(250.f));
		FVector2D Min(TNumericLimits<float>::Max(), TNumericLimits<float>::Max());
		FVector2D Max(-TNumericLimits<float>::Max(), -TNumericLimits<float>::Max());
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			const FVector Point = Origin + Extent * FVector(Corner & 1 ? 1.f : -1.f, Corner & 2 ? 1.f : -1.f, Corner & 4 ? 1.f : -1.f);
			const FVector Screen = Hud->Project(Point, true);
			if (Screen.Z <= 0.f)
			{
				return; // behind the camera
			}
			Min = FVector2D(FMath::Min(Min.X, Screen.X), FMath::Min(Min.Y, Screen.Y));
			Max = FVector2D(FMath::Max(Max.X, Screen.X), FMath::Max(Max.Y, Screen.Y));
		}
		// Keep the frame readable: not tiny, not the whole screen.
		const FVector2D Center = (Min + Max) * 0.5f;
		FVector2D Half = (Max - Min) * 0.5f;
		Half.X = FMath::Clamp(Half.X, 22.f * UIScale, Canvas->ClipX * 0.25f);
		Half.Y = FMath::Clamp(Half.Y, 22.f * UIScale, Canvas->ClipY * 0.3f);
		const float Breath = 1.f + 0.04f * FMath::Sin(Time * 5.f);
		Half *= Breath;
		const float Len = FMath::Min(16.f * UIScale, FMath::Min(Half.X, Half.Y));
		const float T = FMath::Max(2.f, 2.f * UIScale);
		const FLinearColor Color = WithAlpha(bCanInteract ? Accent : Dim, 0.9f);
		for (const FVector2D Dir : { FVector2D(-1.f, -1.f), FVector2D(1.f, -1.f), FVector2D(-1.f, 1.f), FVector2D(1.f, 1.f) })
		{
			const float CX = Center.X + Dir.X * Half.X;
			const float CY = Center.Y + Dir.Y * Half.Y;
			Hud->DrawRect(Color, Dir.X < 0.f ? CX : CX - Len, CY - T * 0.5f, Len, T);
			Hud->DrawRect(Color, CX - T * 0.5f, Dir.Y < 0.f ? CY : CY - Len, T, Len);
		}
	}

	/** Letters not yet deciphered show as glyphs of a dead script. */
	FString Scramble(const FString& Source, float Progress, float Time)
	{
		static const TCHAR Glyphs[] = TEXT("ΔΨΞΣΦΩΘΛΠΓΖΜ") /* only letters the HUD font has: archaic koppa/sampi drew as boxes */;
		const int32 GlyphCount = UE_ARRAY_COUNT(Glyphs) - 1;
		const int32 Revealed = FMath::FloorToInt(Source.Len() * FMath::Clamp(Progress, 0.f, 1.f));
		FString Result = Source;
		const int32 Seed = FMath::FloorToInt(Time * 12.f);
		for (int32 Index = Revealed; Index < Result.Len(); ++Index)
		{
			if (!FChar::IsWhitespace(Result[Index]))
			{
				Result[Index] = Glyphs[(Index * 7 + Seed * 13) % GlyphCount];
			}
		}
		return Result;
	}

	void DrawStudy(AHUD* Hud, UCanvas* Canvas, float UIScale, const AMythInscription* Inscription, float Progress, float Time)
	{
		UFont* Small = GEngine->GetSmallFont();
		const FMythLoreDocument* Document = Inscription->GetDocument();
		const FLinearColor MotifColor = Document ? MythLore::MotifColor(Document->Motif) : Accent;
		const float W = FMath::Min(1100.f * UIScale, Canvas->ClipX - 80.f * UIScale);
		const float H = 520.f * UIScale;
		const float X = (Canvas->ClipX - W) * 0.5f;
		const float Y = Canvas->ClipY * 0.5f - H * 0.5f - 40.f * UIScale;

		// Parchment-dark panel with a coloured spine.
		Hud->DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
		Hud->DrawRect(FLinearColor(0.045f, 0.035f, 0.025f, 0.94f), X, Y, W, H);
		Hud->DrawRect(MotifColor, X, Y, W, 3.f * UIScale);
		Hud->DrawRect(WithAlpha(MotifColor, 0.5f), X, Y + H - 2.f * UIScale, W, 2.f * UIScale);

		// The drawing: a close-up of the figure on the document.
		const float ImageSize = H - 70.f * UIScale;
		const float ImageX = X + 24.f * UIScale;
		const float ImageY = Y + 40.f * UIScale;
		Hud->DrawRect(FLinearColor(0.02f, 0.016f, 0.012f, 1.f), ImageX - 4.f, ImageY - 4.f, ImageSize + 8.f, ImageSize + 8.f);
		if (UTextureRenderTarget2D* Image = Inscription->GetMotifImage())
		{
			Hud->DrawTexture(Image, ImageX, ImageY, ImageSize, ImageSize, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Opaque);
		}
		if (Document)
		{
			const FString Motif = MythLore::MotifName(Document->Motif).ToString();
			Label(Hud, Motif, ImageX + 10.f * UIScale, ImageY + ImageSize - 26.f * UIScale, MotifColor, Small, 1.f * UIScale);
		}

		const float TextX = ImageX + ImageSize + 30.f * UIScale;
		const float TextW = X + W - TextX - 30.f * UIScale;
		float LineY = Y + 22.f * UIScale;
		const FString Kind = Document ? (Document->Kind == EMythLoreKind::Glyph ? LOCTEXT("KGlyph", "ГЛИФ").ToString()
			: Document->Kind == EMythLoreKind::Scroll ? LOCTEXT("KScroll", "СВИТОК").ToString()
			: Document->Kind == EMythLoreKind::Fresco ? LOCTEXT("KFresco", "ФРЕСКА").ToString()
			: LOCTEXT("KTablet", "ТАБЛИЧКА").ToString()) : FString();
		Label(Hud, Kind, TextX, LineY, Dim, Small, 0.9f * UIScale);
		LineY += 22.f * UIScale;
		const FString Title = Document ? Document->Title.ToString() : Inscription->ObjectName.ToString();
		for (const FString& Line : Wrap(Hud, Title, Small, 1.45f * UIScale, TextW))
		{
			Label(Hud, Line, TextX, LineY, Accent, Small, 1.45f * UIScale);
			LineY += 30.f * UIScale;
		}
		LineY += 12.f * UIScale;

		const FString Body = Document ? Document->Body.ToString() : LOCTEXT("NoText", "Текст стёрт временем.").ToString();
		const FString Shown = Scramble(Body, Progress, Time);
		for (const FString& Line : Wrap(Hud, Shown, Small, 1.1f * UIScale, TextW))
		{
			Label(Hud, Line, TextX, LineY, Text, Small, 1.1f * UIScale);
			LineY += 24.f * UIScale;
		}
		LineY += 14.f * UIScale;

		if (Progress < 1.f)
		{
			Label(Hud, LOCTEXT("Deciphering", "Расшифровка…").ToString(), TextX, LineY, Dim, Small, 1.f * UIScale);
			Hud->DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), TextX, LineY + 24.f * UIScale, TextW, 4.f * UIScale);
			Hud->DrawRect(MotifColor, TextX, LineY + 24.f * UIScale, TextW * Progress, 4.f * UIScale);
		}
		else if (Document && !Document->Clue.IsEmpty())
		{
			Hud->DrawRect(WithAlpha(Accent, 0.8f), TextX, LineY, 3.f * UIScale, 24.f * UIScale);
			for (const FString& Line : Wrap(Hud, Document->Clue.ToString(), Small, 1.1f * UIScale, TextW - 14.f * UIScale))
			{
				Label(Hud, Line, TextX + 14.f * UIScale, LineY, Accent, Small, 1.1f * UIScale);
				LineY += 24.f * UIScale;
			}
			if (Document->Solution.Num() > 0)
			{
				FString Order;
				for (const FName& Step : Document->Solution)
				{
					Order += (Order.IsEmpty() ? TEXT("") : TEXT("  →  ")) + MythLore::MotifName(Step).ToString();
				}
				Label(Hud, Order, TextX + 14.f * UIScale, LineY + 6.f * UIScale, MotifColor, Small, 1.05f * UIScale);
			}
		}

		const FString Footer = FText::Format(LOCTEXT("StudyFooter", "[{0}] закрыть  ·  отойдите, чтобы продолжить путь"), UMythTutorialSubsystem::KeyName(Hud, TEXT("Interact"))).ToString();
		Label(Hud, Footer, X + W - TextWidth(Hud, Footer, Small, 0.95f * UIScale) - 24.f * UIScale, Y + H - 30.f * UIScale, Dim, Small, 0.95f * UIScale);
	}

	FText UsageHint(const AActor* Focused)
	{
		if (const AMythPhysicsProp* Prop = Cast<AMythPhysicsProp>(Focused))
		{
			return Prop->GetUsageHint();
		}
		return FText::GetEmpty();
	}
}

void MythInteractionHUD::Draw(AHUD* Hud, UCanvas* Canvas, float UIScale, const AMythCharacter* Hero, float DeltaSeconds)
{
	using namespace MythInteractionHUDStyle;
	if (!Hud || !Canvas || !Hero)
	{
		return;
	}
	UFont* Small = GEngine->GetSmallFont();
	const UWorld* World = Hud->GetWorld();
	const float Time = World ? World->GetRealTimeSeconds() : 0.f;
	const float CX = Canvas->ClipX * 0.5f;
	const float PromptY = Canvas->ClipY * 0.5f + 56.f * UIScale;
	const UMythInteractionComponent* Interaction = Hero->GetInteraction();

	// --- Studying a document ---
	UMythTutorialSubsystem* TutorialForStudy = UMythTutorialSubsystem::Get(Hud);
	if (const AMythInscription* Studied = TutorialForStudy ? TutorialForStudy->GetStudy() : nullptr)
	{
		DrawStudy(Hud, Canvas, UIScale, Studied, TutorialForStudy->GetStudyProgress(), Time);
		return;
	}

	// --- Carrying ---
	if (Interaction && Interaction->IsHolding())
	{
		const AMythPhysicsProp* Held = Interaction->GetHeldProp();
		const FString Name = Held ? Held->GetDisplayName().ToString() : FString();
		const FString Throw = LOCTEXT("Throw", "Бросить").ToString();
		const FString Put = LOCTEXT("Put", "Поставить").ToString();
		const FString KFire = UMythTutorialSubsystem::KeyName(Hud, TEXT("Fire")).ToString();
		const FString KInteract = UMythTutorialSubsystem::KeyName(Hud, TEXT("Interact")).ToString();
		const float Scale = 1.15f * UIScale;
		const float Gap = 8.f * UIScale;
		// Measure the row so it is centred.
		const float Width = 2.f * 40.f * UIScale + TextWidth(Hud, Throw, Small, Scale) + TextWidth(Hud, Put, Small, Scale) + Gap * 6.f;
		float X = CX - Width * 0.5f;
		X += KeyCap(Hud, KFire, X, PromptY, UIScale, Small, 1.f, true) + Gap;
		Label(Hud, Throw, X, PromptY + 2.f * UIScale, Text, Small, Scale);
		X += TextWidth(Hud, Throw, Small, Scale) + Gap * 3.f;
		X += KeyCap(Hud, KInteract, X, PromptY, UIScale, Small, 1.f, true) + Gap;
		Label(Hud, Put, X, PromptY + 2.f * UIScale, Text, Small, Scale);
		const float NameW = TextWidth(Hud, Name, Small, 1.f * UIScale);
		Label(Hud, Name, CX - NameW * 0.5f, PromptY + 30.f * UIScale, Accent, Small, 1.f * UIScale);
	}
	// --- Focused object ---
	else if (Interaction)
	{
		FText Prompt;
		bool bCanInteract = false;
		const AActor* Focused = Interaction->GetFocusedActor();
		if (Focused && Interaction->GetFocusPrompt(Prompt, bCanInteract))
		{
			DrawFocusBrackets(Hud, Canvas, UIScale, Focused, bCanInteract, Time);

			FString PromptString = Prompt.ToString();
			const bool bHasKey = PromptString.StartsWith(TEXT("[E]"));
			if (bHasKey)
			{
				PromptString = PromptString.RightChop(3).TrimStart();
			}
			const float Scale = 1.2f * UIScale;
			const float Gap = 10.f * UIScale;
			const FString Key = UMythTutorialSubsystem::KeyName(Hud, TEXT("Interact")).ToString();
			const float KeyW = bHasKey ? TextWidth(Hud, Key, Small, 1.1f * UIScale) + 14.f * UIScale + Gap : 0.f;
			const float TextW = TextWidth(Hud, PromptString, Small, Scale);
			float X = CX - (KeyW + TextW) * 0.5f;
			if (bHasKey)
			{
				X += KeyCap(Hud, Key, X, PromptY, UIScale, Small, 1.f, bCanInteract) + Gap;
			}
			Label(Hud, PromptString, X, PromptY + 2.f * UIScale, bCanInteract ? Text : Dim, Small, Scale);

			const FText Hint = UsageHint(Focused);
			if (!Hint.IsEmpty())
			{
				const float HintScale = 0.95f * UIScale;
				float Y = PromptY + 32.f * UIScale;
				for (const FString& Line : Wrap(Hud, Hint.ToString(), Small, HintScale, 560.f * UIScale))
				{
					Label(Hud, Line, CX - TextWidth(Hud, Line, Small, HintScale) * 0.5f, Y, WithAlpha(Dim, 0.95f), Small, HintScale);
					Y += 20.f * UIScale;
				}
			}
		}
	}

	// --- Nectar flasks, next to the health bar ---
	if (const UMythInventorySubsystem* Inventory = UMythInventorySubsystem::Get(Hud))
	{
		const float X = 40.f * UIScale + 360.f * UIScale;
		const float Y = Canvas->ClipY - 146.f * UIScale;
		const bool bAny = Inventory->GetFlasks() > 0;
		float CursorX = X;
		CursorX += KeyCap(Hud, UMythTutorialSubsystem::KeyName(Hud, TEXT("UseFlask")).ToString(), CursorX, Y, UIScale, Small, 1.f, bAny) + 8.f * UIScale;
		for (int32 Index = 0; Index < Inventory->GetMaxFlasks(); ++Index)
		{
			const bool bFull = Index < Inventory->GetFlasks();
			const float S = 12.f * UIScale;
			Hud->DrawRect(bFull ? MythPalette::DivineGold : FLinearColor(0.f, 0.f, 0.f, 0.5f), CursorX + Index * (S + 5.f * UIScale), Y + 4.f * UIScale, S, S + 4.f * UIScale);
		}
		const float SinceDrink = World ? World->GetTimeSeconds() - Inventory->GetLastFlaskTime() : 100.f;
		if (SinceDrink < 0.6f)
		{
			Hud->DrawRect(FLinearColor(1.f, 0.85f, 0.4f, 0.25f * (1.f - SinceDrink / 0.6f)), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
		}
		if (Inventory->GetKeyCount() > 0)
		{
			Label(Hud, FString::Printf(TEXT("%s: %d"), *LOCTEXT("Keys", "Ключи").ToString(), Inventory->GetKeyCount()), CursorX + 3.f * 17.f * UIScale + 12.f * UIScale, Y + 2.f * UIScale, Accent, Small, 1.f * UIScale);
		}
	}

	// --- Tutorial card ---
	if (UMythTutorialSubsystem* Tutorial = UMythTutorialSubsystem::Get(Hud))
	{
		if (const FMythTutorialHint* Hint = Tutorial->GetActiveHint())
		{
			const float Alpha = Tutorial->GetActiveAlpha();
			const float W = 430.f * UIScale;
			const float X = 40.f * UIScale - (1.f - Alpha) * 30.f * UIScale;
			const float Y = Canvas->ClipY * 0.36f;
			const float BodyScale = 1.0f * UIScale;
			const TArray<FString> Lines = Wrap(Hud, Hint->Body.ToString(), Small, BodyScale, W - 36.f * UIScale);
			const float H = (48.f + Lines.Num() * 20.f + 16.f) * UIScale;
			Hud->DrawRect(WithAlpha(Panel, Alpha), X, Y, W, H);
			Hud->DrawRect(WithAlpha(Accent, Alpha), X, Y, 4.f * UIScale, H);
			Label(Hud, LOCTEXT("Lesson", "ПОДСКАЗКА").ToString(), X + 18.f * UIScale, Y + 8.f * UIScale, WithAlpha(Dim, Alpha), Small, 0.85f * UIScale);
			Label(Hud, Hint->Title.ToString(), X + 18.f * UIScale, Y + 24.f * UIScale, WithAlpha(Accent, Alpha), Small, 1.2f * UIScale);
			float LineY = Y + 52.f * UIScale;
			for (const FString& Line : Lines)
			{
				Label(Hud, Line, X + 18.f * UIScale, LineY, WithAlpha(Text, Alpha), Small, BodyScale);
				LineY += 20.f * UIScale;
			}
			// Time left.
			Hud->DrawRect(WithAlpha(Accent, Alpha * 0.6f), X + 4.f * UIScale, Y + H - 2.f * UIScale, (W - 4.f * UIScale) * FMath::Clamp(Hint->TimeLeft / FMath::Max(0.01f, Hint->Duration), 0.f, 1.f), 2.f * UIScale);
		}
	}
}

#undef LOCTEXT_NAMESPACE
