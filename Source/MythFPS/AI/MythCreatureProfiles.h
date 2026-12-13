#pragma once

#include "CoreMinimal.h"

class USkeletalMesh;
class UAnimSequence;
struct FReferenceSkeleton;

/**
 * How a rigged creature model (Content/Myth/Creatures/<Id>) is fitted onto an enemy.
 * The models come with their own skeletons (mostly Mixamo rigs), their own textured
 * materials and their own animation clips; no Animation Blueprints are involved
 * (UMythCreatureAnimInstance plays the clips from code).
 *
 * Content convention (made by the editor import script):
 *   /Game/Myth/Creatures/<Id>/SK_<Id>         skeletal mesh
 *   /Game/Myth/Creatures/<Id>/A_<Id>_<Clip>   animation sequences (any may be missing)
 */
struct MYTHFPS_API FMythCreatureProfile
{
	FName Id;
	/** Standing height the model is scaled to, cm. 0 = derive from the capsule (2 * half height * 0.98). */
	float TargetHeight = 0.f;
	/** Yaw that turns the model to face +X (Mixamo imports face +Y: -90). */
	float MeshYaw = -90.f;
	/** Extra offset of the mesh in character space, cm. */
	FVector MeshOffset = FVector::ZeroVector;
	/** Speeds at which the Walk / Run clips play at rate 1. */
	float WalkRefSpeed = 150.f;
	float RunRefSpeed = 450.f;
	/** Flyers use the Fly clip for every locomotion state. */
	bool bAlwaysFly = false;
	/** Bone whose horizontal motion is removed from the clips. None = auto (first "hips"/"pelvis" bone). */
	FName RootLockBone = NAME_None;
	/** Death clips keep their baked root motion (otherwise they are locked like the rest). */
	bool bDeathKeepsRootMotion = false;

	/** Bone candidates, tried in order with a forgiving name match (see MythCreatures::FindBone). */
	TArray<FName> HeadBones;
	TArray<FName> ChestBones;
	TArray<FName> BackBones;
	TArray<FName> RightHandBones;
	TArray<FName> LeftHandBones;

	/** Where the glowing weak point sits: a bone candidate list and an offset in character space (cm, at TargetHeight). */
	TArray<FName> WeakPointBones;
	FVector WeakPointOffset = FVector::ZeroVector;
	/** Multiplies the archetype's weak point size. */
	float WeakPointScale = 0.8f;

	/** Hit flash / telegraph tint shown as an overlay (rim of ichor, frost, sun...). */
	FLinearColor OverlayColor = FLinearColor(0.1f, 0.95f, 0.8f);
};

/** Mesh and clips of one creature, loaded once and cached. */
struct MYTHFPS_API FMythCreatureAssets
{
	USkeletalMesh* Mesh = nullptr;
	/** Clip name (Idle, Walk, Attack1...) to sequence; only the clips that exist. */
	TMap<FName, UAnimSequence*> Clips;
};

namespace MythCreatures
{
	/** Every clip name the import script may produce. */
	MYTHFPS_API const TArray<FName>& AllClipNames();

	/** Profile for a creature id (Worker, Sentinel, Chthonian, Harpy, ScarabPriest, Navka, Draugr, Ushumgal), or nullptr. */
	MYTHFPS_API const FMythCreatureProfile* Find(FName Id);

	/** /Game/Myth/Creatures/<Id>/SK_<Id>, or nullptr if the model isn't installed. */
	MYTHFPS_API USkeletalMesh* LoadMesh(FName Id);

	/** /Game/Myth/Creatures/<Id>/A_<Id>_<Clip>, or nullptr. */
	MYTHFPS_API UAnimSequence* LoadClip(FName Id, FName Clip);

	/** Mesh plus every existing clip. Returns false if the mesh isn't installed. */
	MYTHFPS_API bool LoadAssets(FName Id, FMythCreatureAssets& OutAssets);

	/**
	 * Forgiving bone lookup: exact name, then a case-insensitive match of the part after the
	 * last ':' with any "mixamorig" prefix removed ("mixamorig:Head", "mixamorig_Head", "Head"
	 * and "head" all match "Head"). Returns the bone's real name or NAME_None.
	 */
	MYTHFPS_API FName FindBone(const FReferenceSkeleton& RefSkeleton, FName Wanted);

	/** First candidate that exists (FindBone on each), or NAME_None. */
	MYTHFPS_API FName FindFirstBone(const FReferenceSkeleton& RefSkeleton, const TArray<FName>& Candidates);

	/** First bone whose name contains "hips" or "pelvis" (case-insensitive), or NAME_None. */
	MYTHFPS_API FName FindHipsBone(const FReferenceSkeleton& RefSkeleton);
}
