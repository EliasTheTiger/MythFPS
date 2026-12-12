#include "Narrative/MythLoreDocuments.h"

#define LOCTEXT_NAMESPACE "MythLoreDocuments"

namespace
{
	TArray<FMythLoreProvider>& Providers()
	{
		static TArray<FMythLoreProvider> List;
		return List;
	}

	FMythLoreDocument Make(const TCHAR* Id, EMythLoreKind Kind, const TCHAR* Motif, const FText& Title, const FText& Body, const FText& Clue, const TCHAR* Unlocks = nullptr, TArray<FName> Solution = {})
	{
		FMythLoreDocument Doc;
		Doc.Id = FName(Id);
		Doc.Kind = Kind;
		Doc.Region = TEXT("Sanctuary");
		Doc.Motif = FName(Motif);
		Doc.Title = Title;
		Doc.Body = Body;
		Doc.Clue = Clue;
		Doc.Unlocks = Unlocks ? FName(Unlocks) : NAME_None;
		Doc.Solution = MoveTemp(Solution);
		return Doc;
	}

	/** Placeholder texts for the sanctuary; the narrative pass replaces them by Id. */
	void AddPlaceholders(TArray<FMythLoreDocument>& Out)
	{
		Out.Add(Make(TEXT("Doc_Sanctuary_Harpy"), EMythLoreKind::Tablet, TEXT("Harpy"),
			LOCTEXT("HarpyT", "Табличка смотрителя: пепельные крылья"),
			LOCTEXT("HarpyB", "Гарпии слетелись на запах ихора в первую же ночь после Сумерек. Смотритель запер архив и вырезал на двери знак крыла, чтобы свои знали: внутри безопасно. Кто прочтёт знак, тот поймёт, как открыть засов."),
			LOCTEXT("HarpyC", "Знак крыла открывает дверь архива у северной стены."),
			TEXT("Know_Sanctuary_ArchiveDoor")));
		Out.Add(Make(TEXT("Doc_Sanctuary_Sentinel"), EMythLoreKind::Glyph, TEXT("Sentinel"),
			LOCTEXT("SentinelT", "Стела Гильдии: порядок стражи"),
			LOCTEXT("SentinelB", "Гильдия ставила стражу в три смены. Первой летит крыло, второй идёт рабочий, последним встаёт бронзовый часовой. Тот, кто назовёт смены по порядку, откроет печать круга."),
			LOCTEXT("SentinelC", "Поверните глифы круга: Гарпия, Рабочий, Часовой."),
			TEXT("Know_Sanctuary_GlyphLock"), { TEXT("Harpy"), TEXT("Worker"), TEXT("Sentinel") }));
		Out.Add(Make(TEXT("Doc_Sanctuary_Warden"), EMythLoreKind::Fresco, TEXT("BlindWarden"),
			LOCTEXT("WardenT", "Фреска: слепой страж у огня"),
			LOCTEXT("WardenB", "Хтонийцы не видят, но чуют жар. Жрецы держали реликварий во тьме и зажигали три жаровни лишь тогда, когда приходили за даром павшего бога."),
			LOCTEXT("WardenC", "Зажгите три жаровни у реликвария огнём Искры (Q)."),
			nullptr));
		Out.Add(Make(TEXT("Doc_Sanctuary_Draugr"), EMythLoreKind::Scroll, TEXT("Draugr"),
			LOCTEXT("DraugrT", "Свиток кладовщика"),
			LOCTEXT("DraugrB", "Решётку кладовой держит плита. Человек слишком лёгок для неё, а драугр, что приходил с севера, был тяжёл, как могильный камень. Мы оставили у входа тёсаный блок: положи его на плиту и входи."),
			LOCTEXT("DraugrC", "Положите тёсаный камень на нажимную плиту у кладовой."),
			nullptr));
	}

	TArray<FMythLoreDocument>& Table()
	{
		static TArray<FMythLoreDocument> Documents;
		static bool bBuilt = false;
		if (!bBuilt)
		{
			bBuilt = true;
			TArray<FMythLoreDocument> Raw;
			AddPlaceholders(Raw);
			for (FMythLoreProvider Provider : Providers())
			{
				if (Provider)
				{
					Provider(Raw);
				}
			}
			for (FMythLoreDocument& Doc : Raw)
			{
				const int32 Existing = Documents.IndexOfByPredicate([&Doc](const FMythLoreDocument& Other) { return Other.Id == Doc.Id; });
				if (Existing != INDEX_NONE)
				{
					Documents[Existing] = MoveTemp(Doc);
				}
				else
				{
					Documents.Add(MoveTemp(Doc));
				}
			}
		}
		return Documents;
	}
}

FMythLoreProviderRegistrar::FMythLoreProviderRegistrar(FMythLoreProvider Provider)
{
	Providers().Add(Provider);
}

const FMythLoreDocument* MythLore::Find(FName Id)
{
	return Table().FindByPredicate([Id](const FMythLoreDocument& Doc) { return Doc.Id == Id; });
}

const TArray<FMythLoreDocument>& MythLore::All()
{
	return Table();
}

const TArray<FName>& MythLore::Motifs()
{
	static const TArray<FName> List = {
		TEXT("Worker"), TEXT("Sentinel"), TEXT("BlindWarden"), TEXT("Harpy"),
		TEXT("ScarabPriest"), TEXT("NavkaWitch"), TEXT("Draugr"), TEXT("Ushumgal")
	};
	return List;
}

FText MythLore::MotifName(FName Motif)
{
	static const TMap<FName, FText> Names = {
		{ TEXT("Worker"), LOCTEXT("MWorker", "Изъеденный рабочий") },
		{ TEXT("Sentinel"), LOCTEXT("MSentinel", "Часовой Гильдии") },
		{ TEXT("BlindWarden"), LOCTEXT("MWarden", "Слепой страж") },
		{ TEXT("Harpy"), LOCTEXT("MHarpy", "Пепельная гарпия") },
		{ TEXT("ScarabPriest"), LOCTEXT("MScarab", "Жрец скарабеев") },
		{ TEXT("NavkaWitch"), LOCTEXT("MNavka", "Навья ворожея") },
		{ TEXT("Draugr"), LOCTEXT("MDraugr", "Драугр-щитоносец") },
		{ TEXT("Ushumgal"), LOCTEXT("MUshumgal", "Ушумгаль") },
	};
	if (const FText* Name = Names.Find(Motif))
	{
		return *Name;
	}
	return FText::FromName(Motif);
}

FLinearColor MythLore::MotifColor(FName Motif)
{
	static const TMap<FName, FLinearColor> Colors = {
		{ TEXT("Worker"), FLinearColor(0.1f, 0.95f, 0.8f) },
		{ TEXT("Sentinel"), FLinearColor(1.f, 0.6f, 0.2f) },
		{ TEXT("BlindWarden"), FLinearColor(0.9f, 0.25f, 0.15f) },
		{ TEXT("Harpy"), FLinearColor(0.75f, 0.75f, 0.8f) },
		{ TEXT("ScarabPriest"), FLinearColor(0.2f, 0.6f, 1.f) },
		{ TEXT("NavkaWitch"), FLinearColor(0.5f, 1.f, 0.4f) },
		{ TEXT("Draugr"), FLinearColor(0.55f, 0.8f, 1.f) },
		{ TEXT("Ushumgal"), FLinearColor(1.f, 0.85f, 0.3f) },
	};
	if (const FLinearColor* Color = Colors.Find(Motif))
	{
		return *Color;
	}
	return FLinearColor::White;
}

#undef LOCTEXT_NAMESPACE
