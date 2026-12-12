#include "Narrative/MythLoreDocuments.h"

// Texts of the studied documents: glyphs, tablets, scrolls and frescoes.
// Drafted with the local Qwen model from the world brief (Tools/Qwen), edited by hand.
// Entries with the same Id replace the placeholders in MythLoreDocuments.cpp.

#define LOCTEXT_NAMESPACE "MythLoreTexts"

namespace MythLoreTexts
{
	static FMythLoreDocument MakeDocument(const TCHAR* Id, const TCHAR* Region, EMythLoreKind Kind, const TCHAR* Motif,
		const FText& Title, const FText& Body, const FText& Clue, const TCHAR* Unlocks = nullptr, TArray<FName> Solution = {})
	{
		FMythLoreDocument Doc;
		Doc.Id = FName(Id);
		Doc.Region = FName(Region);
		Doc.Kind = Kind;
		Doc.Motif = FName(Motif);
		Doc.Title = Title;
		Doc.Body = Body;
		Doc.Clue = Clue;
		Doc.Unlocks = Unlocks ? FName(Unlocks) : NAME_None;
		Doc.Solution = MoveTemp(Solution);
		return Doc;
	}

	static void AddTexts(TArray<FMythLoreDocument>& Out)
	{
		// ------------------------------------------------------------------
		// Святилище на скале
		// ------------------------------------------------------------------
		Out.Add(MakeDocument(TEXT("Doc_Sanctuary_Harpy"), TEXT("Sanctuary"), EMythLoreKind::Tablet, TEXT("Harpy"),
			LOCTEXT("SanHarpyT", "Табличка смотрителя: знак крыла"),
			LOCTEXT("SanHarpyB", "Гарпии слетелись на запах ихора в первую же ночь после Сумерек: крылья в пепле, под грудью тлеет уголь. Я запер архив и вырезал на засове крыло, чтобы свои знали, что внутри безопасно. Засов поддаётся тому, кто ведёт рукой по крылу от хвоста к клюву, как гарпия заходит в пике."),
			LOCTEXT("SanHarpyC", "Знак крыла открывает дверь архива смотрителя у северной стены."),
			TEXT("Know_Sanctuary_ArchiveDoor")));

		Out.Add(MakeDocument(TEXT("Doc_Sanctuary_Sentinel"), TEXT("Sanctuary"), EMythLoreKind::Glyph, TEXT("Sentinel"),
			LOCTEXT("SanSentinelT", "Стела Гильдии: порядок стражи"),
			LOCTEXT("SanSentinelB", "Гильдия ставила стражу святилища в три смены и высекла их на камне, чтобы никто не спутал. Первой над стенами летит крыло, второй по двору идёт рабочий, последним у ворот встаёт бронзовый часовой. Жрецы заперли свой сундук тем же кругом: кто назовёт смены по порядку, тот свой."),
			LOCTEXT("SanSentinelC", "Сложите глифы на печати круга: Гарпия, Рабочий, Часовой."),
			TEXT("Know_Sanctuary_GlyphLock"), { TEXT("Harpy"), TEXT("Worker"), TEXT("Sentinel") }));

		Out.Add(MakeDocument(TEXT("Doc_Sanctuary_Warden"), TEXT("Sanctuary"), EMythLoreKind::Fresco, TEXT("BlindWarden"),
			LOCTEXT("SanWardenT", "Фреска: слепой страж у огня"),
			LOCTEXT("SanWardenB", "У хтонийца на фреске нет глаз, только швы на их месте и уши, разросшиеся до кости. Он не видит света, но чует жар, и потому жрецы держали реликварий павшего бога во тьме. Три жаровни зажигали лишь тогда, когда приходили за даром, и гасили, уходя."),
			LOCTEXT("SanWardenC", "Зажгите огнём Искры (Q) три жаровни у реликвария."),
			nullptr));

		Out.Add(MakeDocument(TEXT("Doc_Sanctuary_Draugr"), TEXT("Sanctuary"), EMythLoreKind::Scroll, TEXT("Draugr"),
			LOCTEXT("SanDraugrT", "Свиток кладовщика"),
			LOCTEXT("SanDraugrB", "Решётку кладовой держит плита, и человек для неё слишком лёгок. Драугр, что приходил с севера, был тяжёл, как могильный камень: встал на плиту под щитом, и решётка поднялась сама. С тех пор у входа лежит тёсаный блок. Положи его на плиту и входи, только не забудь потом убрать."),
			LOCTEXT("SanDraugrC", "Положите тёсаный камень на нажимную плиту у кладовой."),
			nullptr));

		// ------------------------------------------------------------------
		// Некрополь Ирсу
		// ------------------------------------------------------------------
		Out.Add(MakeDocument(TEXT("Doc_Irsu_Obelisks"), TEXT("Irsu"), EMythLoreKind::Glyph, TEXT("ScarabPriest"),
			LOCTEXT("IrsuObelT", "Обелиск: три скарабея"),
			LOCTEXT("IrsuObelB", "После Сумерек обелиски перестали указывать путь и только держат небо. Жрецы скарабеев вырезали на трёх из них по золотому жуку и сказали, что камера под зиккуратом откроется, когда все три проснутся разом. Жук просыпается от удара, но засыпает, пока считаешь до десяти."),
			LOCTEXT("IrsuObelC", "Разбудите выстрелами три руны на обелисках за 10 секунд, чтобы открыть погребальную камеру зиккурата."),
			TEXT("Know_Irsu_BurialChamber")));

		Out.Add(MakeDocument(TEXT("Doc_Irsu_Judges"), TEXT("Irsu"), EMythLoreKind::Tablet, TEXT("Sentinel"),
			LOCTEXT("IrsuJudgeT", "Табличка судьи без гирь"),
			LOCTEXT("IrsuJudgeB", "Здесь не выносят приговоров, здесь взвешивают то, что осталось от человека. Гильдия вынесла из зала гири и поставила на их место бронзового часового: его веса хватало, чтобы архив под чашей стоял открытым. Часового давно увели, а чаша так и висит, ожидая груза."),
			LOCTEXT("IrsuJudgeC", "Встаньте на плиту под чашей весов в Зале судей, чтобы открыть архив."),
			TEXT("Know_Irsu_Archive")));

		Out.Add(MakeDocument(TEXT("Doc_Irsu_Reeds"), TEXT("Irsu"), EMythLoreKind::Scroll, TEXT("Worker"),
			LOCTEXT("IrsuReedT", "Свиток из мёртвого тростника"),
			LOCTEXT("IrsuReedB", "Мы спрятали ихор в стене у оазиса и заложили нишу кирпичом, пока мастер не видел. Потом Ахмос начал кашлять тёплым, а на груди у него вздулся светящийся узел. Когда он упал, стена рядом треснула, будто от удара тарана. Сухая кладка не держит взрыва, запомни это."),
			LOCTEXT("IrsuReedC", "Треснувшую кладку у оазиса рушит только взрыв: ихоровый болт или лопнувший рабочий."),
			TEXT("Know_Irsu_ReedCache")));

		Out.Add(MakeDocument(TEXT("Doc_Irsu_Ziggurat"), TEXT("Irsu"), EMythLoreKind::Glyph, TEXT("Ushumgal"),
			LOCTEXT("IrsuZigT", "Кольца на вершине зиккурата"),
			LOCTEXT("IrsuZigB", "Таблица судеб записывала, кто проходит к кедровым вратам, и в каком порядке их встречали стражи. Сначала изъеденный, что роет землю, потом жрец со скарабеем, потом крыло над песком, и только в конце страж с рогатой тиарой. Кольца на вершине повернутся лишь под этот порядок."),
			LOCTEXT("IrsuZigC", "Сложите кольца глифов на вершине зиккурата: Рабочий, Жрец скарабеев, Гарпия, Ушумгаль."),
			TEXT("Know_Irsu_ZigguratSeal"), { TEXT("Worker"), TEXT("ScarabPriest"), TEXT("Harpy"), TEXT("Ushumgal") }));

		// ------------------------------------------------------------------
		// Велесово урочище
		// ------------------------------------------------------------------
		Out.Add(MakeDocument(TEXT("Doc_Veles_Idol"), TEXT("Veles"), EMythLoreKind::Glyph, TEXT("NavkaWitch"),
			LOCTEXT("VelIdolT", "Пояс Четырёхликого идола"),
			LOCTEXT("VelIdolB", "Четыре лица смотрят на четыре стороны, и на каждом свой знак. На восходе ворожея с венцом огней, на полдне щитоносец с севера, на закате безглазый страж, на полночи крыло в пепле. На изнанке пояса, где бронза потемнела от ладоней, выцарапано: «Я держу их за тебя»."),
			LOCTEXT("VelIdolC", "Поверните лица идола по сторонам света: Ворожея, Драугр, Страж, Гарпия."),
			TEXT("Know_Veles_IdolDial"), { TEXT("NavkaWitch"), TEXT("Draugr"), TEXT("BlindWarden"), TEXT("Harpy") }));

		Out.Add(MakeDocument(TEXT("Doc_Veles_Barrow"), TEXT("Veles"), EMythLoreKind::Tablet, TEXT("BlindWarden"),
			LOCTEXT("VelBarrowT", "Табличка рабочего у кургана"),
			LOCTEXT("VelBarrowB", "Под насыпью не кости, а бронзовая оболочка, в которой когда-то сидел князь. Слепой страж ходит вокруг каменного круга и слушает: стоит кому-то встать в середину, и курган открывается, а страж идёт на звук. Я встал и сразу ушёл. Ты, если хватит духу, оставайся."),
			LOCTEXT("VelBarrowC", "Встаньте на плиту в центре каменного круга, чтобы открыть курган. Страж услышит."),
			TEXT("Know_Veles_Barrow")));

		Out.Add(MakeDocument(TEXT("Doc_Veles_Longship"), TEXT("Veles"), EMythLoreKind::Fresco, TEXT("Draugr"),
			LOCTEXT("VelShipT", "Фреска на борту ладьи ярла"),
			LOCTEXT("VelShipB", "Гребцы ярла нарисовали на борту драугра, а под ним наставление: не бей в щит, он держит щитоносца, как обруч бочку. Огонь и взрыв идут в обход, а руна на спине горит холодом, пока он жив. Ниже приписка другой рукой: лёд у кормы треснул, под ним что-то блестит."),
			LOCTEXT("VelShipC", "Драугра обходят к руне на спине или бьют огнём и взрывом. Треснувший лёд у кормы рушится от взрыва."),
			nullptr));

		// ------------------------------------------------------------------
		// Кедровые врата
		// ------------------------------------------------------------------
		Out.Add(MakeDocument(TEXT("Doc_CedarGate_Ushumgal"), TEXT("CedarGate"), EMythLoreKind::Scroll, TEXT("Ushumgal"),
			LOCTEXT("CedarT", "Свиток у Кедровых врат"),
			LOCTEXT("CedarB", "Боги поставили Ушумгаля сторожить врата и забыли снять с поста, когда умерли. Писец, переживший встречу с ним, оставил три строки. Пока цела тиара, бей в камень на ней. Когда он заревёт и разгорятся жаровни, ищи синий свет на спине. Когда треснет грудь, сердце откроется само. И не стой у кедра, когда он опускает рога."),
			LOCTEXT("CedarC", "Камень на тиаре, затем лазуритовое ядро на спине, затем сердце. Таран в кедр оглушает стража."),
			nullptr));
	}
}

static FMythLoreProviderRegistrar GMythLoreTexts(&MythLoreTexts::AddTexts);

#undef LOCTEXT_NAMESPACE
