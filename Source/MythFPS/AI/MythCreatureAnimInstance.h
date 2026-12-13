#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "MythCreatureAnimInstance.generated.h"

class UAnimSequence;
struct FMythCreatureProfile;

/** One sampled clip of the final blend (built on the game thread, read by the proxy). */
struct FMythCreaturePoseLayer
{
	/** nullptr = reference pose. Kept alive by UMythCreatureAnimInstance's UPROPERTYs. */
	const UAnimSequence* Sequence = nullptr;
	float Time = 0.f;
	float Weight = 0.f;
	bool bLooping = false;
	bool bLockRoot = true;
};

/** Everything the worker thread needs to evaluate one frame. */
struct FMythCreaturePoseSnapshot
{
	TArray<FMythCreaturePoseLayer, TInlineAllocator<4>> Layers;
	/** Bone whose horizontal motion is removed (bone 0 is always locked too). */
	FName RootLockBone = NAME_None;
};

/**
 * Proxy without an anim graph: samples the snapshot's clips and blends them.
 * Only touches the sequences referenced by the snapshot (held strongly by the instance).
 */
struct FMythCreatureAnimInstanceProxy : public FAnimInstanceProxy
{
	FMythCreatureAnimInstanceProxy() = default;
	explicit FMythCreatureAnimInstanceProxy(UAnimInstance* InAnimInstance)
		: FAnimInstanceProxy(InAnimInstance)
	{
	}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	void SampleLayer(const FMythCreaturePoseLayer& Layer, FPoseContext& Into) const;
	void LockRootMotion(FPoseContext& Pose) const;

	FMythCreaturePoseSnapshot Snapshot;
};

/**
 * Plays a creature's own animation clips with no Animation Blueprint.
 *  - Locomotion: Idle / Walk / Run (or Fly) picked from the owner's velocity with
 *    hysteresis, cross-faded, Walk/Run play rate scaled by speed.
 *  - Action: one full-body clip over the locomotion (attacks, hits, roars, death),
 *    with blend in/out; a held action (death) freezes on its last frame.
 *  - Root lock: horizontal root motion baked into the clips is removed so the
 *    capsule stays the only thing that moves the creature.
 * Game thread decides everything (times, weights); the proxy only samples and blends.
 */
UCLASS(Transient, NotBlueprintable)
class MYTHFPS_API UMythCreatureAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Gives the instance its clips (clip name -> sequence, see MythCreatures::AllClipNames) and profile settings. */
	void InitCreature(const FMythCreatureProfile& Profile, const TMap<FName, UAnimSequence*>& InClips);

	/** Clip by name (Idle, Walk, Attack1...), or nullptr. */
	UAnimSequence* GetClip(FName ClipName) const;
	bool HasClip(FName ClipName) const { return GetClip(ClipName) != nullptr; }

	/**
	 * Plays a full-body clip over the locomotion. DesiredDuration <= 0 plays it at its natural
	 * length; otherwise the play rate is scaled to fit (clamped 0.6..2.2). With bHoldLastFrame the
	 * clip freezes on its last frame until another action or StopAction (death).
	 * Returns how long the clip will play, seconds (0 if nothing played).
	 */
	float PlayAction(UAnimSequence* Sequence, float DesiredDuration = 0.f, float BlendIn = 0.12f, float BlendOut = 0.2f, bool bHoldLastFrame = false, bool bLockRoot = true);

	/** Fades the current action out. */
	void StopAction(float BlendOut = 0.2f);

	bool IsPlayingAction() const { return CurrentAction.Sequence != nullptr; }

	/** Forces the Fly locomotion (flyers whose movement mode isn't Flying). */
	void SetForceFly(bool bInForceFly) { bForceFly = bInForceFly; }

	/** Game-thread step: advances clips, picks locomotion, fills the snapshot (called by the proxy's PreUpdate). */
	void UpdateCreatureState(float DeltaSeconds, FMythCreaturePoseSnapshot& OutSnapshot);

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	enum class ELocomotion : uint8 { Idle, Walk, Run, Fly };

	struct FLocoTrack
	{
		UAnimSequence* Sequence = nullptr;
		float Time = 0.f;
		float Rate = 1.f;
	};

	struct FActionTrack
	{
		UAnimSequence* Sequence = nullptr;
		float Time = 0.f;
		float Rate = 1.f;
		float Length = 0.f;
		float BlendIn = 0.12f;
		float BlendOut = 0.2f;
		float Elapsed = 0.f;
		/** Current weight, and where a fade-out started from. */
		float Weight = 0.f;
		float FadeFrom = 0.f;
		float FadeElapsed = 0.f;
		float FadeTime = 0.f;
		bool bHold = false;
		bool bLockRoot = true;
		bool bFadingOut = false;
	};

	UAnimSequence* ResolveLocomotionClip(ELocomotion State) const;
	float LocomotionRate(ELocomotion State, float Speed) const;
	void AdvanceAction(FActionTrack& Action, float DeltaSeconds);
	void BeginFadeOut(FActionTrack& Action, float FadeTime);
	void ResolveRootLockBone();

	/** Strong references: the proxy reads these sequences from the worker thread. */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UAnimSequence>> Clips;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> ActiveSequences;

	FLocoTrack CurrentLoco;
	FLocoTrack PreviousLoco;
	float LocoBlendAlpha = 1.f;
	ELocomotion LocoState = ELocomotion::Idle;
	bool bLocoStarted = false;

	FActionTrack CurrentAction;
	FActionTrack OutgoingAction;

	float WalkRefSpeed = 150.f;
	float RunRefSpeed = 450.f;
	bool bAlwaysFly = false;
	bool bForceFly = false;
	FName ProfileRootLockBone = NAME_None;
	FName RootLockBone = NAME_None;
	bool bRootLockResolved = false;
};
