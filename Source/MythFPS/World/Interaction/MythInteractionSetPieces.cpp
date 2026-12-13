#include "World/Interaction/MythInteractionSetPieces.h"
#include "World/Interaction/MythPhysicsProp.h"
#include "World/Interaction/MythPickup.h"
#include "World/Interaction/MythLootChest.h"
#include "World/Interaction/MythMechanisms.h"
#include "World/Interaction/MythTraps.h"
#include "World/Interaction/MythInscription.h"
#include "Core/MythVisuals.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "MythInteractionSetPieces"

namespace
{
	template <typename T, typename InitFunc>
	T* Place(UWorld* World, const FVector& Location, float Yaw, InitFunc&& Init)
	{
		const FTransform Transform(FRotator(0.f, Yaw, 0.f), Location);
		T* Actor = World->SpawnActorDeferred<T>(T::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Actor)
		{
			Init(*Actor);
			Actor->FinishSpawning(Transform);
		}
		return Actor;
	}

	template <typename T>
	T* Place(UWorld* World, const FVector& Location, float Yaw)
	{
		return Place<T>(World, Location, Yaw, [](T&) {});
	}

	AMythPhysicsProp* Prop(UWorld* World, EMythPropKind Kind, const FVector& Location, float Yaw = 0.f)
	{
		// Props are dropped from a little above the ground and settle by themselves.
		return Place<AMythPhysicsProp>(World, Location + FVector(0.f, 0.f, 60.f), Yaw, [Kind](AMythPhysicsProp& P) { P.Kind = Kind; });
	}

	AMythLootChest* Chest(UWorld* World, EMythLootTier Tier, const FVector& Location, float Yaw, const TCHAR* PersistentId)
	{
		return Place<AMythLootChest>(World, Location, Yaw, [Tier, PersistentId](AMythLootChest& C)
		{
			C.Tier = Tier;
			C.PersistentId = FName(PersistentId);
		});
	}

	AMythInscription* Document(UWorld* World, const TCHAR* DocumentId, const FVector& Location, float Yaw)
	{
		return Place<AMythInscription>(World, Location, Yaw, [DocumentId](AMythInscription& I) { I.DocumentId = FName(DocumentId); });
	}
}

void MythInteractionSetPieces::BuildSanctuary(UWorld* World)
{
	if (!World)
	{
		return;
	}

	// -----------------------------------------------------------------------
	// Start: the watcher's tablet, the reliquary and its three braziers.
	// -----------------------------------------------------------------------
	Document(World, TEXT("Doc_Sanctuary_Harpy"), FVector(-3300.f, 430.f, 0.f), -90.f);
	Document(World, TEXT("Doc_Sanctuary_Warden"), FVector(-4440.f, -950.f, 0.f), 0.f);

	AMythSwitchRelay* BrazierRelay = Place<AMythSwitchRelay>(World, FVector(-4300.f, -380.f, 0.f), 0.f, [](AMythSwitchRelay& R)
	{
		R.RequiredInputs = 3;
		R.SolvedMessage = LOCTEXT("BraziersLit", "Три огня горят: реликварий павшего бога открыт");
	});
	AMythLootChest* Reliquary = Place<AMythLootChest>(World, FVector(-4330.f, -380.f, 0.f), 0.f, [BrazierRelay](AMythLootChest& C)
	{
		C.Tier = EMythLootTier::Divine;
		C.PersistentId = TEXT("Chest_Sanctuary_Reliquary");
		C.bSealed = true;
		C.SealedHint = LOCTEXT("ReliquarySealed", "запечатан. Зажгите три жаровни");
		C.SealRelay = BrazierRelay;
	});
	if (BrazierRelay && Reliquary)
	{
		BrazierRelay->Targets.Add(Reliquary);
		for (const FVector& Location : { FVector(-4150.f, -680.f, 0.f), FVector(-3850.f, -1220.f, 0.f), FVector(-3250.f, -1150.f, 0.f) })
		{
			Place<AMythFireBowl>(World, Location, 0.f, [BrazierRelay](AMythFireBowl& B) { B.Targets.Add(BrazierRelay); });
		}
	}
	Prop(World, EMythPropKind::FirePot, FVector(-3900.f, -520.f, 0.f));
	Prop(World, EMythPropKind::Crate, FVector(-3420.f, 860.f, 0.f), 15.f);

	// -----------------------------------------------------------------------
	// The road: a row of spike plates with a lever, to turn on pursuers.
	// -----------------------------------------------------------------------
	TArray<TObjectPtr<AActor>> Spikes;
	for (const float Y : { -230.f, 0.f, 230.f })
	{
		if (AMythSpikeTrap* Trap = Place<AMythSpikeTrap>(World, FVector(-2000.f, Y, 2.f), 0.f))
		{
			Spikes.Add(Trap);
		}
	}
	Place<AMythLever>(World, FVector(-2300.f, -430.f, 0.f), 90.f, [&Spikes](AMythLever& L)
	{
		L.ObjectName = LOCTEXT("SpikeLever", "Рычаг шипов");
		L.bMomentary = true;
		L.Cooldown = 2.5f;
		L.Targets = Spikes;
	});
	Prop(World, EMythPropKind::FirePot, FVector(-2240.f, -560.f, 0.f));
	Prop(World, EMythPropKind::FirePot, FVector(-2180.f, -610.f, 0.f));
	Prop(World, EMythPropKind::IchorJar, FVector(-1600.f, -300.f, 0.f));

	// -----------------------------------------------------------------------
	// Courtyard and portico: hanging braziers over the enemies' paths.
	// -----------------------------------------------------------------------
	Place<AMythHangingBrazier>(World, FVector(-700.f, 0.f, 0.f), 90.f);
	Place<AMythHangingBrazier>(World, FVector(1450.f, 150.f, 0.f), 0.f);
	Prop(World, EMythPropKind::IchorJar, FVector(1250.f, -650.f, 0.f));
	Prop(World, EMythPropKind::IchorJar, FVector(1900.f, 900.f, 0.f));
	Prop(World, EMythPropKind::Crate, FVector(-100.f, 1200.f, 0.f), 10.f);
	Prop(World, EMythPropKind::Crate, FVector(10.f, 1170.f, 0.f), -20.f);
	Prop(World, EMythPropKind::Crate, FVector(-60.f, 1060.f, 0.f), 35.f);

	// North platform: a Guild boulder pointed at the road below.
	Place<AMythBoulderTrap>(World, FVector(620.f, 1520.f, 240.f), -90.f);

	// South platform: a chest that needs the Guild key from the archive.
	Place<AMythLootChest>(World, FVector(0.f, -1950.f, 240.f), 90.f, [](AMythLootChest& C)
	{
		C.Tier = EMythLootTier::Rare;
		C.PersistentId = TEXT("Chest_Sanctuary_Platform");
		C.RequiredKey = TEXT("Key_Sanctuary_Guild");
		C.KeyName = LOCTEXT("GuildKey", "бронзовый ключ Гильдии");
	});

	// -----------------------------------------------------------------------
	// The watcher's archive: a door that only the studied tablet explains.
	// -----------------------------------------------------------------------
	Place<AMythSmallBuilding>(World, FVector(-4100.f, 2550.f, 0.f), -90.f, [](AMythSmallBuilding& B)
	{
		B.Size = FVector(450.f, 550.f, 320.f);
		B.bPortcullis = false;
		B.DoorName = LOCTEXT("ArchiveDoor", "Дверь архива смотрителя");
		B.DoorPersistentId = TEXT("Door_Sanctuary_Archive");
		B.DoorKnowledge = TEXT("Know_Sanctuary_ArchiveDoor");
		B.DoorKnowledgeHint = LOCTEXT("ArchiveHint", "на засове вырезано крыло. Прочтите табличку смотрителя у начала пути");
	});
	Place<AMythLootChest>(World, FVector(-4100.f, 2660.f, 0.f), -90.f, [](AMythLootChest& C)
	{
		C.Tier = EMythLootTier::Common;
		C.PersistentId = TEXT("Chest_Sanctuary_Archive");
		C.ObjectName = LOCTEXT("ArchiveChest", "Ларец смотрителя");
		C.ContainedKey = TEXT("Key_Sanctuary_Guild");
		C.ContainedKeyName = LOCTEXT("GuildKey2", "бронзовый ключ Гильдии");
	});
	Prop(World, EMythPropKind::FirePot, FVector(-4250.f, 2450.f, 0.f));
	Prop(World, EMythPropKind::FirePot, FVector(-3950.f, 2680.f, 0.f));
	Prop(World, EMythPropKind::IchorJar, FVector(-4260.f, 2660.f, 0.f));
	AMythPickup::Spawn(World, EMythPickupKind::Flask, 1.f, FVector(-3960.f, 2460.f, 20.f));

	// -----------------------------------------------------------------------
	// The Guild storeroom: a portcullis held up by a weighted plate.
	// -----------------------------------------------------------------------
	AMythSmallBuilding* Store = Place<AMythSmallBuilding>(World, FVector(-800.f, -2650.f, 0.f), 90.f, [](AMythSmallBuilding& B)
	{
		B.Size = FVector(450.f, 600.f, 330.f);
		B.bPortcullis = true;
		B.WallColor = MythPalette::Bronze * 0.55f;
	});
	Chest(World, EMythLootTier::Rare, FVector(-800.f, -2790.f, 0.f), 90.f, TEXT("Chest_Sanctuary_Store"));
	Prop(World, EMythPropKind::Crate, FVector(-1000.f, -2780.f, 0.f), 5.f);
	Place<AMythWeightPlate>(World, FVector(-800.f, -2060.f, 2.f), 0.f, [Store](AMythWeightPlate& P)
	{
		if (Store)
		{
			P.Targets.Add(Store);
		}
	});
	Prop(World, EMythPropKind::StoneBlock, FVector(-430.f, -2160.f, 0.f), 20.f);
	Prop(World, EMythPropKind::StoneBlock, FVector(-1180.f, -2120.f, 0.f), -10.f);
	Document(World, TEXT("Doc_Sanctuary_Draugr"), FVector(-1260.f, -2330.f, 0.f), 90.f);

	// -----------------------------------------------------------------------
	// Temple: the guard-order stele and the glyph lock of the priests' chest.
	// -----------------------------------------------------------------------
	Document(World, TEXT("Doc_Sanctuary_Sentinel"), FVector(2450.f, -950.f, 0.f), 0.f);
	AMythLootChest* PriestsChest = Place<AMythLootChest>(World, FVector(3550.f, -1050.f, 0.f), 90.f, [](AMythLootChest& C)
	{
		C.Tier = EMythLootTier::Rare;
		C.PersistentId = TEXT("Chest_Sanctuary_Priests");
		C.ObjectName = LOCTEXT("PriestsChest", "Сундук жрецов");
		C.bSealed = true;
		C.SealedHint = LOCTEXT("PriestsSealed", "печать круга. Сложите глифы в порядке, записанном на стеле");
	});
	AMythGlyphLock* Lock = Place<AMythGlyphLock>(World, FVector(3000.f, -1100.f, 0.f), 0.f, [PriestsChest](AMythGlyphLock& L)
	{
		L.DocumentId = TEXT("Doc_Sanctuary_Sentinel");
		L.PersistentId = TEXT("Glyph_Sanctuary_Priests");
		if (PriestsChest)
		{
			L.Targets.Add(PriestsChest);
		}
	});
	if (Lock)
	{
		int32 Start = 0;
		for (const float X : { 2750.f, 3000.f, 3250.f })
		{
			AMythGlyphDial* Dial = Place<AMythGlyphDial>(World, FVector(X, -1110.f, 0.f), 90.f, [Start, Lock](AMythGlyphDial& D)
			{
				D.StartIndex = Start;
				D.Lock = Lock;
			});
			Lock->Dials.Add(Dial);
			++Start;
		}
	}

	// Clay coffers in quiet corners reward a look around.
	Chest(World, EMythLootTier::Common, FVector(2000.f, 2700.f, 0.f), -90.f, TEXT("Chest_Sanctuary_NorthCorner"));
	Chest(World, EMythLootTier::Common, FVector(-2900.f, -2650.f, 0.f), 90.f, TEXT("Chest_Sanctuary_SouthGrass"));
}

#undef LOCTEXT_NAMESPACE
