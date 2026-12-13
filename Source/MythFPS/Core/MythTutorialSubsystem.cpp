#include "Core/MythTutorialSubsystem.h"
#include "Core/MythSettingsSubsystem.h"
#include "Player/MythCharacter.h"
#include "Player/MythInteractionComponent.h"
#include "Player/MythInventorySubsystem.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythWeapon_Gastraphetes.h"
#include "AI/MythEnemy.h"
#include "World/MythBreakable.h"
#include "World/MythGrassField.h"
#include "World/MythIchorPool.h"
#include "World/MythMeltableSeal.h"
#include "World/Interaction/MythPhysicsProp.h"
#include "World/Interaction/MythMechanisms.h"
#include "World/Interaction/MythTraps.h"
#include "World/Interaction/MythLootChest.h"
#include "World/Interaction/MythInscription.h"
#include "Progression/MythProgressionSubsystem.h"
#include "EngineUtils.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "MythTutorial"

namespace
{
	constexpr float HintDuration = 10.f;

	FName PersistKey(FName Id)
	{
		return FName(*FString::Printf(TEXT("Tut_%s"), *Id.ToString()));
	}

	template <typename T, typename Pred>
	bool AnyNear(UWorld* World, const FVector& Location, float Radius, Pred&& Filter)
	{
		const float RadiusSq = Radius * Radius;
		for (TActorIterator<T> It(World); It; ++It)
		{
			if (FVector::DistSquared(It->GetActorLocation(), Location) < RadiusSq && Filter(**It))
			{
				return true;
			}
		}
		return false;
	}

	template <typename T>
	bool AnyNear(UWorld* World, const FVector& Location, float Radius)
	{
		return AnyNear<T>(World, Location, Radius, [](const T&) { return true; });
	}
}

UMythTutorialSubsystem* UMythTutorialSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UMythTutorialSubsystem>() : nullptr;
}

FText UMythTutorialSubsystem::KeyName(const UObject* WorldContextObject, FName ActionId)
{
	if (const UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(WorldContextObject))
	{
		const FKey Key = Settings->GetBoundKey(ActionId);
		if (Key.IsValid())
		{
			return Key.GetDisplayName();
		}
	}
	return FText::FromName(ActionId);
}

bool UMythTutorialSubsystem::WasSeen(FName Id) const
{
	if (SessionShown.Contains(Id))
	{
		return true;
	}
	const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	return Progression && Progression->IsInteractableUsed(PersistKey(Id));
}

void UMythTutorialSubsystem::Show(FName Id, const FText& Title, const FText& Body)
{
	if (Id.IsNone() || WasSeen(Id))
	{
		return;
	}
	SessionShown.Add(Id);
	FMythTutorialHint Hint;
	Hint.Id = Id;
	Hint.Title = Title;
	Hint.Body = Body;
	Hint.Duration = HintDuration;
	Hint.TimeLeft = HintDuration;
	Queue.Add(Hint);
}

float UMythTutorialSubsystem::GetActiveAlpha() const
{
	if (Active.Id.IsNone())
	{
		return 0.f;
	}
	const float Elapsed = Active.Duration - Active.TimeLeft;
	return FMath::Clamp(FMath::Min(Elapsed / 0.35f, Active.TimeLeft / 0.6f), 0.f, 1.f);
}

void UMythTutorialSubsystem::BeginStudy(AMythInscription* Inscription, bool bAlreadyRead)
{
	Study = Inscription;
	StudyProgress = bAlreadyRead ? 1.f : 0.f;
	bStudyCompleted = bAlreadyRead;
}

void UMythTutorialSubsystem::EndStudy()
{
	Study = nullptr;
	StudyProgress = 0.f;
	bStudyCompleted = false;
}

AMythInscription* UMythTutorialSubsystem::GetStudy() const
{
	return Study.Get();
}

void UMythTutorialSubsystem::Update(const AMythCharacter* Hero, float DeltaSeconds)
{
	PlayTime += DeltaSeconds;
	if (AMythInscription* Inscription = Study.Get())
	{
		// Deciphering takes a few seconds; walking away closes the close-up.
		if (!Hero || Hero->IsDead() || FVector::Dist(Hero->GetActorLocation(), Inscription->GetActorLocation()) > 420.f)
		{
			EndStudy();
		}
		else
		{
			StudyProgress = FMath::Min(1.f, StudyProgress + DeltaSeconds / 3.f);
			if (StudyProgress >= 1.f && !bStudyCompleted)
			{
				bStudyCompleted = true;
				Inscription->CompleteStudy(const_cast<AMythCharacter*>(Hero));
			}
		}
	}
	else if (StudyProgress > 0.f)
	{
		EndStudy();
	}
	EvaluateAccumulator += DeltaSeconds;
	if (Hero && !Hero->IsDead() && EvaluateAccumulator >= 0.3f)
	{
		EvaluateAccumulator = 0.f;
		Evaluate(Hero);
	}

	if (!Active.Id.IsNone())
	{
		Active.TimeLeft -= DeltaSeconds;
		if (Active.TimeLeft <= 0.f)
		{
			Active = FMythTutorialHint();
		}
	}
	if (Active.Id.IsNone() && Queue.Num() > 0)
	{
		Active = Queue[0];
		Queue.RemoveAt(0);
		// Marked as seen when it actually appears.
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			Progression->MarkInteractableUsed(PersistKey(Active.Id));
		}
	}
}

void UMythTutorialSubsystem::Evaluate(const AMythCharacter* Hero)
{
	UWorld* World = GetWorld();
	const FVector Location = Hero->GetActorLocation();
	const FText KInteract = KeyName(this, TEXT("Interact"));
	const FText KPower = KeyName(this, TEXT("Power"));
	const FText KFire = KeyName(this, TEXT("Fire"));
	const FText KAlt = KeyName(this, TEXT("AltFire"));
	const FText KFlask = KeyName(this, TEXT("UseFlask"));

	if (PlayTime > 3.f)
	{
		Show(TEXT("Move"), LOCTEXT("MoveT", "Движение"),
			FText::Format(LOCTEXT("MoveB", "{0} — бег, {1} — рывок (уходит из-под удара), {2} на бегу — подкат. Рывков несколько, они перезаряжаются."),
				KeyName(this, TEXT("Sprint")), KeyName(this, TEXT("Dash")), KeyName(this, TEXT("Crouch"))));
	}

	// Things the crosshair rests on.
	if (const UMythInteractionComponent* Interaction = Hero->GetInteraction())
	{
		if (Interaction->IsHolding())
		{
			Show(TEXT("Carry"), LOCTEXT("CarryT", "Предмет в руках"),
				FText::Format(LOCTEXT("CarryB", "{0} — бросить: быстрый предмет ранит и сбивает с ног. {1} или {2} — поставить. Кувшин разливает ихор, горшок взрывается огнём."), KFire, KInteract, KAlt));
		}
		else if (const AActor* Focused = Interaction->GetFocusedActor())
		{
			if (Cast<AMythPhysicsProp>(Focused))
			{
				Show(TEXT("Grab"), LOCTEXT("GrabT", "Физические предметы"),
					FText::Format(LOCTEXT("GrabB", "Ящики, камни, кувшины и горшки можно поднять: {0}. Бросайте их во врагов, ставьте на плиты, складывайте друг на друга."), KInteract));
			}
			else if (Cast<AMythInscription>(Focused))
			{
				Show(TEXT("Study"), LOCTEXT("StudyT", "Письмена"),
					FText::Format(LOCTEXT("StudyB", "Глифы, таблички, свитки и фрески нужно изучать ({0}): постойте рядом, пока текст расшифруется. Фигура на надписи — враг, о котором она говорит. Прочитанное открывает двери и печати и попадает в Кодекс."), KInteract));
			}
			else if (Cast<AMythLootChest>(Focused))
			{
				Show(TEXT("Chest"), LOCTEXT("ChestT", "Сундуки"),
					FText::Format(LOCTEXT("ChestB", "{0} — открыть. Свечение подсказывает ценность: тёплое — ларец, бирюзовое — сундук Гильдии, золотое — реликварий с реликвией. Добыча сама летит в руки."), KInteract));
			}
			else
			{
				Show(TEXT("Interact"), LOCTEXT("InteractT", "Взаимодействие"),
					FText::Format(LOCTEXT("InteractB", "{0} — использовать. Подсказка под прицелом говорит, что можно сделать; серая надпись — объект откликается на выстрел или огонь."), KInteract));
			}
		}
	}

	// The Spark and the burning world.
	const bool bEnemyNear = AnyNear<AMythEnemy>(World, Location, 2000.f, [](const AMythEnemy& Enemy) { return !Enemy.IsDead(); });
	if (bEnemyNear || PlayTime > 40.f || AnyNear<AMythGrassField>(World, Location, 900.f))
	{
		Show(TEXT("Power"), LOCTEXT("PowerT", "Сила Искры: Кузнечный жар"),
			FText::Format(LOCTEXT("PowerB", "{0} — конус огня: обжигает и отбрасывает врагов, поджигает сухую траву (огонь бежит по ветру), зажигает жаровни и плавит бронзовые печати. Тратит энергию Искры."), KPower));
	}
	if (AnyNear<AMythIchorPool>(World, Location, 1100.f))
	{
		Show(TEXT("IchorPool"), LOCTEXT("PoolT", "Лужи ихора"),
			FText::Format(LOCTEXT("PoolB", "Ихор ядовит, а от огня взрывается. Дождитесь врагов и подожгите лужу силой {0} или ихоровым болтом (Гастрафет [2], {1}). Взрыв поджигает траву и соседние лужи."), KPower, KAlt));
	}
	if (AnyNear<AMythBreakable>(World, Location, 1000.f, [](const AMythBreakable& Prop) { return Prop.Kind == EMythBreakableKind::Column && !Prop.IsBroken(); }))
	{
		Show(TEXT("Column"), LOCTEXT("ColumnT", "Хрупкие колонны"),
			FText::Format(LOCTEXT("ColumnB", "Целые мраморные колонны рушит только взрыв: ихоровый болт (Гастрафет [2], {0}) или взорванная рядом лужа ихора. Обломки разлетаются и меняют укрытия."), KAlt));
	}
	if (AnyNear<AMythMeltableSeal>(World, Location, 900.f))
	{
		Show(TEXT("Seal"), LOCTEXT("SealT", "Бронзовые печати"),
			FText::Format(LOCTEXT("SealB", "Бронзу плавит только огонь Искры. Держите {0} у печати, пока она не раскалится и не стечёт."), KPower));
	}
	if (const AMythWeapon* Weapon = Hero->GetCurrentWeapon())
	{
		if (Weapon->IsA<AMythWeapon_Gastraphetes>())
		{
			Show(TEXT("Bolt"), LOCTEXT("BoltT", "Гастрафет: ихоровый болт"),
				FText::Format(LOCTEXT("BoltB", "{0} — болт с зарядом ихора: втыкается и взрывается через 2 секунды. Подрывает лужи ихора, рушит колонны и трещины в кладке. Слабые места врагов от обычных болтов получают ×2,5."), KAlt));
		}
	}

	// Traps and puzzles.
	if (AnyNear<AMythSpikeTrap>(World, Location, 800.f) || AnyNear<AMythHangingBrazier>(World, Location, 900.f, [](const AMythHangingBrazier& Trap) { return !Trap.HasFallen(); }) || AnyNear<AMythBoulderTrap>(World, Location, 900.f))
	{
		Show(TEXT("Traps"), LOCTEXT("TrapsT", "Ловушки против врагов"),
			LOCTEXT("TrapsB", "Ловушки бьют всех, и врагов, и вас. Заманите врагов на шипы (или дёрните рычаг рядом), выстрелите в цепь подвесной жаровни, выбейте клин валуна, когда враги на его пути."));
	}
	if (AnyNear<AMythWeightPlate>(World, Location, 700.f))
	{
		Show(TEXT("Plate"), LOCTEXT("PlateT", "Нажимные плиты"),
			FText::Format(LOCTEXT("PlateB", "Плита держит механизм, пока на ней груз. Героиня слишком лёгкая: поднимите тёсаный камень ({0}) и поставьте на плиту."), KInteract));
	}
	if (AnyNear<AMythFireBowl>(World, Location, 800.f, [](const AMythFireBowl& Bowl) { return !Bowl.IsLit(); }))
	{
		Show(TEXT("Braziers"), LOCTEXT("BowlT", "Жаровни"),
			FText::Format(LOCTEXT("BowlB", "Холодные жаровни зажигает любой огонь: {0}, брошенный горшок греческого огня, взрыв ихора. Зажгите все, чтобы открыть механизм."), KPower));
	}

	// Progression and consumables.
	if (const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		if (Progression->GetSparkPoints() > 0 || Progression->GetIchor() >= 100)
		{
			Show(TEXT("Progression"), LOCTEXT("ProgT", "Прокачка: Tab"),
				LOCTEXT("ProgB", "Tab — экран прокачки. Очки Искры (за уровни и алтари) — навыки пяти ветвей. Ихор — кузня: уровни оружия и модификации. Там же реликвии и Кодекс."));
		}
	}
	if (const UMythInventorySubsystem* Inventory = UMythInventorySubsystem::Get(this))
	{
		if (Inventory->GetFlasks() > 0 && Hero->GetHealth()->GetHealthFraction() < 0.6f)
		{
			Show(TEXT("Flask"), LOCTEXT("FlaskT", "Фляги нектара"),
				FText::Format(LOCTEXT("FlaskB", "{0} — выпить флягу: восстанавливает большую часть здоровья. Носите до трёх, пополняйте в сундуках."), KFlask));
		}
	}
}

#undef LOCTEXT_NAMESPACE
