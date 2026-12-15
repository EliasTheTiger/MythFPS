#include "AI/MythCreatureProfiles.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"
#include "Misc/PackageName.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/SoftObjectPtr.h"

namespace
{
	TArray<FName> Names(std::initializer_list<const TCHAR*> List)
	{
		TArray<FName> Result;
		for (const TCHAR* Name : List)
		{
			Result.Add(FName(Name));
		}
		return Result;
	}

	/** Mixamo defaults first, then the UE mannequin names as a last resort. */
	FMythCreatureProfile MakeProfile(const TCHAR* Id, float TargetHeight)
	{
		FMythCreatureProfile Profile;
		Profile.Id = FName(Id);
		Profile.TargetHeight = TargetHeight;
		Profile.HeadBones = Names({ TEXT("Head"), TEXT("Neck"), TEXT("neck_01"), TEXT("Spine3"), TEXT("Spine2") });
		Profile.ChestBones = Names({ TEXT("Spine2"), TEXT("Chest"), TEXT("Spine1"), TEXT("Spine"), TEXT("spine_03"), TEXT("spine_02") });
		Profile.BackBones = Names({ TEXT("Spine1"), TEXT("Spine2"), TEXT("Spine"), TEXT("spine_03"), TEXT("spine_02") });
		Profile.RightHandBones = Names({ TEXT("RightHand"), TEXT("RightForeArm"), TEXT("hand_r"), TEXT("lowerarm_r") });
		Profile.LeftHandBones = Names({ TEXT("LeftHand"), TEXT("LeftForeArm"), TEXT("hand_l"), TEXT("lowerarm_l") });
		Profile.WeakPointBones = Profile.ChestBones;
		return Profile;
	}

	TArray<FMythCreatureProfile> BuildTable()
	{
		TArray<FMythCreatureProfile> Table;

		// "Изъеденный рабочий": hunched, quick; ichor node in the chest.
		{
			FMythCreatureProfile P = MakeProfile(TEXT("Worker"), 180.f);
			P.WalkRefSpeed = 170.f; P.RunRefSpeed = 520.f;
			P.WeakPointOffset = FVector(16.f, 0.f, 0.f);
			P.OverlayColor = FLinearColor(0.1f, 0.95f, 0.8f);
			Table.Add(P);
		}
		// "Часовой Гильдии": the glowing lens in the head.
		{
			FMythCreatureProfile P = MakeProfile(TEXT("Sentinel"), 220.f);
			P.WalkRefSpeed = 150.f; P.RunRefSpeed = 400.f;
			P.WeakPointBones = P.HeadBones;
			P.WeakPointOffset = FVector(14.f, 0.f, 6.f);
			P.WeakPointScale = 0.7f;
			P.OverlayColor = FLinearColor(1.0f, 0.35f, 0.05f);
			Table.Add(P);
		}
		// "Слепой страж": huge and slow, the core on its back.
		{
			FMythCreatureProfile P = MakeProfile(TEXT("Chthonian"), 260.f);
			P.WalkRefSpeed = 140.f; P.RunRefSpeed = 340.f;
			P.MeshOffset = FVector(0.f, 0.f, -6.f); // feet hovered slightly in build4
			P.WeakPointBones = P.BackBones;
			P.WeakPointOffset = FVector(-30.f, 0.f, 0.f);
			P.OverlayColor = FLinearColor(0.1f, 0.95f, 0.8f);
			Table.Add(P);
		}
		// "Пепельная гарпия": always in the air, ember heart in the chest.
		{
			FMythCreatureProfile P = MakeProfile(TEXT("Harpy"), 170.f);
			P.bAlwaysFly = true;
			P.WalkRefSpeed = 300.f; P.RunRefSpeed = 700.f;
			P.WeakPointOffset = FVector(16.f, 0.f, 0.f);
			P.WeakPointScale = 0.9f;
			P.OverlayColor = FLinearColor(1.0f, 0.35f, 0.05f);
			Table.Add(P);
		}
		// "Жрец скарабеев": the golden scarab on the brow.
		{
			FMythCreatureProfile P = MakeProfile(TEXT("ScarabPriest"), 185.f);
			P.WalkRefSpeed = 150.f; P.RunRefSpeed = 420.f;
			P.WeakPointBones = P.HeadBones;
			P.WeakPointOffset = FVector(12.f, 0.f, 9.f);
			P.WeakPointScale = 0.9f;
			P.OverlayColor = FLinearColor(1.0f, 0.62f, 0.12f);
			Table.Add(P);
		}
		// "Навья ворожея": the wreath of corpse-lights above the head.
		{
			FMythCreatureProfile P = MakeProfile(TEXT("Navka"), 175.f);
			P.WalkRefSpeed = 140.f; P.RunRefSpeed = 400.f;
			P.WeakPointBones = P.HeadBones;
			P.WeakPointOffset = FVector(0.f, 0.f, 22.f);
			P.WeakPointScale = 0.8f;
			P.OverlayColor = FLinearColor(0.25f, 0.85f, 0.45f);
			Table.Add(P);
		}
		// "Драугр-щитоносец": the frost rune between the shoulder blades.
		{
			FMythCreatureProfile P = MakeProfile(TEXT("Draugr"), 190.f);
			P.WalkRefSpeed = 140.f; P.RunRefSpeed = 420.f;
			P.WeakPointBones = P.BackBones;
			P.WeakPointOffset = FVector(-22.f, 0.f, 4.f);
			P.OverlayColor = FLinearColor(0.35f, 0.7f, 1.0f);
			Table.Add(P);
		}
		// "Ушумгаль": the boss moves its weak point between phases itself.
		{
			FMythCreatureProfile P = MakeProfile(TEXT("Ushumgal"), 760.f); // looked ~3 m at 520 in build4
			P.WalkRefSpeed = 220.f; P.RunRefSpeed = 650.f;
			P.WeakPointBones = P.HeadBones;
			P.WeakPointOffset = FVector(30.f, 0.f, 30.f);
			P.WeakPointScale = 1.f;
			P.OverlayColor = FLinearColor(1.0f, 0.78f, 0.3f);
			Table.Add(P);
		}
		return Table;
	}

	FString CreatureFolder(FName Id)
	{
		return FString::Printf(TEXT("/Game/Myth/Creatures/%s"), *Id.ToString());
	}

	/** Loads PackagePath.AssetName if the package exists; caches hits (weakly) and misses (outside the editor). */
	template <typename T>
	T* LoadCreatureAsset(const FString& PackagePath, const FString& AssetName)
	{
		static TMap<FName, TWeakObjectPtr<UObject>> Loaded;
		static TSet<FName> Missing;

		const FString ObjectPath = PackagePath + TEXT(".") + AssetName;
		const FName Key(*ObjectPath);
		if (Missing.Contains(Key))
		{
			return nullptr;
		}
		if (const TWeakObjectPtr<UObject>* Found = Loaded.Find(Key))
		{
			if (T* Cached = Cast<T>(Found->Get()))
			{
				return Cached;
			}
		}

		T* Asset = nullptr;
		if (FPackageName::DoesPackageExist(PackagePath))
		{
			Asset = TSoftObjectPtr<T>(FSoftObjectPath(ObjectPath)).LoadSynchronous();
		}
		if (Asset)
		{
			Loaded.Add(Key, Asset);
		}
		else if (!GIsEditor)
		{
			// In the editor the import script may add the asset later in the same session.
			Missing.Add(Key);
		}
		return Asset;
	}

	/** "mixamorig:Head", "mixamorig_Head", "mixamorig1_Head", "Head" -> "head". */
	FString NormalizeBoneName(const FString& In)
	{
		FString Name = In;
		int32 Colon = INDEX_NONE;
		if (Name.FindLastChar(TEXT(':'), Colon))
		{
			Name = Name.RightChop(Colon + 1);
		}
		if (Name.StartsWith(TEXT("mixamorig"), ESearchCase::IgnoreCase))
		{
			Name = Name.RightChop(9);
			while (Name.Len() > 0 && (FChar::IsDigit(Name[0]) || Name[0] == TEXT('_') || Name[0] == TEXT(':')))
			{
				Name = Name.RightChop(1);
			}
		}
		// Exporters append node indices ("Head_039", "Spine2_028_0") and spaces: drop them.
		for (;;)
		{
			int32 Underscore = INDEX_NONE;
			if (!Name.FindLastChar(TEXT('_'), Underscore) || Underscore <= 0 || Underscore == Name.Len() - 1)
			{
				break;
			}
			const FString Tail = Name.RightChop(Underscore + 1);
			bool bDigits = true;
			for (const TCHAR Char : Tail)
			{
				bDigits = bDigits && FChar::IsDigit(Char);
			}
			if (!bDigits)
			{
				break;
			}
			Name.LeftInline(Underscore);
		}
		Name.ReplaceInline(TEXT(" "), TEXT(""));
		return Name.ToLower();
	}
}

const TArray<FName>& MythCreatures::AllClipNames()
{
	static const TArray<FName> Clips = Names({
		TEXT("Idle"), TEXT("Walk"), TEXT("Run"), TEXT("Fly"),
		TEXT("Attack1"), TEXT("Attack2"), TEXT("Attack3"), TEXT("Ranged"), TEXT("Cast"),
		TEXT("Hit1"), TEXT("Hit2"), TEXT("Death1"), TEXT("Death2"),
		TEXT("Roar"), TEXT("Stunned"), TEXT("Jump") });
	return Clips;
}

const FMythCreatureProfile* MythCreatures::Find(FName Id)
{
	static const TArray<FMythCreatureProfile> Table = BuildTable();
	if (Id.IsNone())
	{
		return nullptr;
	}
	for (const FMythCreatureProfile& Profile : Table)
	{
		if (Profile.Id == Id)
		{
			return &Profile;
		}
	}
	return nullptr;
}

USkeletalMesh* MythCreatures::LoadMesh(FName Id)
{
	if (Id.IsNone())
	{
		return nullptr;
	}
	const FString Name = FString::Printf(TEXT("SK_%s"), *Id.ToString());
	return LoadCreatureAsset<USkeletalMesh>(CreatureFolder(Id) / Name, Name);
}

UAnimSequence* MythCreatures::LoadClip(FName Id, FName Clip)
{
	if (Id.IsNone() || Clip.IsNone())
	{
		return nullptr;
	}
	const FString Name = FString::Printf(TEXT("A_%s_%s"), *Id.ToString(), *Clip.ToString());
	return LoadCreatureAsset<UAnimSequence>(CreatureFolder(Id) / Name, Name);
}

bool MythCreatures::LoadAssets(FName Id, FMythCreatureAssets& OutAssets)
{
	OutAssets.Mesh = LoadMesh(Id);
	OutAssets.Clips.Reset();
	if (!OutAssets.Mesh)
	{
		return false;
	}
	for (const FName& Clip : AllClipNames())
	{
		if (UAnimSequence* Sequence = LoadClip(Id, Clip))
		{
			OutAssets.Clips.Add(Clip, Sequence);
		}
	}
	return true;
}

FName MythCreatures::FindBone(const FReferenceSkeleton& RefSkeleton, FName Wanted)
{
	if (Wanted.IsNone())
	{
		return NAME_None;
	}
	if (RefSkeleton.FindBoneIndex(Wanted) != INDEX_NONE)
	{
		return Wanted;
	}
	const FString WantedKey = NormalizeBoneName(Wanted.ToString());
	if (WantedKey.IsEmpty())
	{
		return NAME_None;
	}
	// Exact key, then a name that ends with it ("basehumanhead"), then one that starts with it
	// ("spine.004"); the shortest wins so "Head" beats "HeadJaw".
	const int32 NumBones = RefSkeleton.GetNum();
	FName Best = NAME_None;
	int32 BestRank = MAX_int32;
	int32 BestLength = MAX_int32;
	for (int32 BoneIndex = 0; BoneIndex < NumBones; ++BoneIndex)
	{
		const FName BoneName = RefSkeleton.GetBoneName(BoneIndex);
		const FString Key = NormalizeBoneName(BoneName.ToString());
		int32 Rank = MAX_int32;
		if (Key == WantedKey)
		{
			Rank = 0;
		}
		else if (Key.EndsWith(WantedKey))
		{
			Rank = 1;
		}
		else if (Key.StartsWith(WantedKey))
		{
			Rank = 2;
		}
		if (Rank < BestRank || (Rank == BestRank && Rank != MAX_int32 && Key.Len() < BestLength))
		{
			Best = BoneName;
			BestRank = Rank;
			BestLength = Key.Len();
		}
	}
	return Best;
}

FName MythCreatures::FindFirstBone(const FReferenceSkeleton& RefSkeleton, const TArray<FName>& Candidates)
{
	for (const FName& Candidate : Candidates)
	{
		const FName Found = FindBone(RefSkeleton, Candidate);
		if (!Found.IsNone())
		{
			return Found;
		}
	}
	return NAME_None;
}

FName MythCreatures::FindHipsBone(const FReferenceSkeleton& RefSkeleton)
{
	const int32 NumBones = RefSkeleton.GetNum();
	for (int32 BoneIndex = 0; BoneIndex < NumBones; ++BoneIndex)
	{
		const FName BoneName = RefSkeleton.GetBoneName(BoneIndex);
		const FString Name = BoneName.ToString();
		if (Name.Contains(TEXT("hips"), ESearchCase::IgnoreCase) || Name.Contains(TEXT("pelvis"), ESearchCase::IgnoreCase))
		{
			return BoneName;
		}
	}
	return NAME_None;
}
