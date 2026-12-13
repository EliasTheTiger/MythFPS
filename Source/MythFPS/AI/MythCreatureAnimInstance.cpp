#include "AI/MythCreatureAnimInstance.h"
#include "AI/MythCreatureProfiles.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

// ---------------------------------------------------------------------------
// Proxy (worker thread): samples and blends the snapshot
// ---------------------------------------------------------------------------

void FMythCreatureAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	if (UMythCreatureAnimInstance* Creature = Cast<UMythCreatureAnimInstance>(InAnimInstance))
	{
		Creature->UpdateCreatureState(DeltaSeconds, Snapshot);
	}
}

void FMythCreatureAnimInstanceProxy::SampleLayer(const FMythCreaturePoseLayer& Layer, FPoseContext& Into) const
{
	if (!Layer.Sequence)
	{
		Into.ResetToRefPose();
		return;
	}
	FAnimationPoseData PoseData(Into);
	const FAnimExtractContext Context(static_cast<double>(Layer.Time), false, FDeltaTimeRecord(), Layer.bLooping);
	Layer.Sequence->GetAnimationPose(PoseData, Context);
	if (Layer.bLockRoot)
	{
		LockRootMotion(Into);
	}
}

void FMythCreatureAnimInstanceProxy::LockRootMotion(FPoseContext& Pose) const
{
	const FBoneContainer& Bones = Pose.Pose.GetBoneContainer();
	const FReferenceSkeleton& RefSkeleton = Bones.GetReferenceSkeleton();

	auto LockBone = [&](int32 MeshIndex)
	{
		if (MeshIndex == INDEX_NONE)
		{
			return;
		}
		const FCompactPoseBoneIndex Compact = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
		if (!Compact.IsValid())
		{
			return;
		}
		// "Up" expressed in the parent's reference frame, so any rig orientation works.
		FVector UpInParent = FVector::UpVector;
		const int32 ParentIndex = RefSkeleton.GetParentIndex(MeshIndex);
		if (ParentIndex != INDEX_NONE)
		{
			const FTransform ParentRef = FAnimationRuntime::GetComponentSpaceTransformRefPose(RefSkeleton, ParentIndex);
			UpInParent = ParentRef.GetRotation().UnrotateVector(FVector::UpVector).GetSafeNormal();
			if (UpInParent.IsNearlyZero())
			{
				UpInParent = FVector::UpVector;
			}
		}
		const FVector RefLocation = Bones.GetRefPoseTransform(Compact).GetTranslation();
		FTransform& BoneTransform = Pose.Pose[Compact];
		const FVector Delta = BoneTransform.GetTranslation() - RefLocation;
		const FVector Vertical = UpInParent * FVector::DotProduct(Delta, UpInParent);
		BoneTransform.SetTranslation(RefLocation + Vertical);
	};

	LockBone(0);
	if (!Snapshot.RootLockBone.IsNone())
	{
		const int32 LockIndex = RefSkeleton.FindBoneIndex(Snapshot.RootLockBone);
		if (LockIndex > 0)
		{
			LockBone(LockIndex);
		}
	}
}

bool FMythCreatureAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	if (Snapshot.Layers.Num() == 0)
	{
		Output.ResetToRefPose();
		return true;
	}

	// Layer 0 is the base; every next layer is laid over the result with its weight as alpha.
	SampleLayer(Snapshot.Layers[0], Output);
	for (int32 Index = 1; Index < Snapshot.Layers.Num(); ++Index)
	{
		const FMythCreaturePoseLayer& Layer = Snapshot.Layers[Index];
		const float Alpha = FMath::Clamp(Layer.Weight, 0.f, 1.f);
		if (Alpha <= KINDA_SMALL_NUMBER)
		{
			continue;
		}
		if (Alpha >= 1.f - KINDA_SMALL_NUMBER)
		{
			SampleLayer(Layer, Output);
			continue;
		}

		FPoseContext Over(Output);
		SampleLayer(Layer, Over);
		FPoseContext Blended(Output);
		FAnimationPoseData BlendedData(Blended);
		FAnimationRuntime::BlendTwoPosesTogether(FAnimationPoseData(Output), FAnimationPoseData(Over), 1.f - Alpha, BlendedData);
		Output.Pose.CopyBonesFrom(Blended.Pose);
		Output.Curve.CopyFrom(Blended.Curve);
		Output.CustomAttributes.CopyFrom(Blended.CustomAttributes);
	}
	Output.Pose.NormalizeRotations();
	return true;
}

// ---------------------------------------------------------------------------
// Instance (game thread): decides clips, times and weights
// ---------------------------------------------------------------------------

FAnimInstanceProxy* UMythCreatureAnimInstance::CreateAnimInstanceProxy()
{
	return new FMythCreatureAnimInstanceProxy(this);
}

void UMythCreatureAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}

void UMythCreatureAnimInstance::InitCreature(const FMythCreatureProfile& Profile, const TMap<FName, UAnimSequence*>& InClips)
{
	Clips.Reset();
	for (const TPair<FName, UAnimSequence*>& Pair : InClips)
	{
		if (Pair.Value)
		{
			Clips.Add(Pair.Key, Pair.Value);
		}
	}
	WalkRefSpeed = FMath::Max(Profile.WalkRefSpeed, 1.f);
	RunRefSpeed = FMath::Max(Profile.RunRefSpeed, WalkRefSpeed + 1.f);
	bAlwaysFly = Profile.bAlwaysFly;
	ProfileRootLockBone = Profile.RootLockBone;
	bRootLockResolved = false;
	bLocoStarted = false;
	CurrentAction = FActionTrack();
	OutgoingAction = FActionTrack();
}

UAnimSequence* UMythCreatureAnimInstance::GetClip(FName ClipName) const
{
	const TObjectPtr<UAnimSequence>* Found = Clips.Find(ClipName);
	return Found ? Found->Get() : nullptr;
}

void UMythCreatureAnimInstance::ResolveRootLockBone()
{
	bRootLockResolved = true;
	RootLockBone = NAME_None;
	const USkeletalMeshComponent* MeshComponent = GetSkelMeshComponent();
	const USkeletalMesh* Mesh = MeshComponent ? Cast<USkeletalMesh>(MeshComponent->GetSkinnedAsset()) : nullptr;
	if (!Mesh)
	{
		bRootLockResolved = false; // try again once the mesh is set
		return;
	}
	const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
	RootLockBone = ProfileRootLockBone.IsNone()
		? MythCreatures::FindHipsBone(RefSkeleton)
		: MythCreatures::FindBone(RefSkeleton, ProfileRootLockBone);
}

UAnimSequence* UMythCreatureAnimInstance::ResolveLocomotionClip(ELocomotion State) const
{
	switch (State)
	{
	case ELocomotion::Fly:
		if (UAnimSequence* Fly = GetClip(TEXT("Fly"))) { return Fly; }
		return GetClip(TEXT("Idle"));
	case ELocomotion::Run:
		if (UAnimSequence* Run = GetClip(TEXT("Run"))) { return Run; }
		[[fallthrough]];
	case ELocomotion::Walk:
		if (UAnimSequence* Walk = GetClip(TEXT("Walk"))) { return Walk; }
		if (UAnimSequence* Run = GetClip(TEXT("Run"))) { return Run; }
		return GetClip(TEXT("Idle"));
	default:
		return GetClip(TEXT("Idle"));
	}
}

float UMythCreatureAnimInstance::LocomotionRate(ELocomotion State, float Speed) const
{
	switch (State)
	{
	case ELocomotion::Walk: return FMath::Clamp(Speed / WalkRefSpeed, 0.6f, 1.8f);
	case ELocomotion::Run: return FMath::Clamp(Speed / RunRefSpeed, 0.6f, 1.8f);
	case ELocomotion::Fly: return FMath::Clamp(0.85f + Speed / (RunRefSpeed * 2.f), 0.85f, 1.5f);
	default: return 1.f;
	}
}

float UMythCreatureAnimInstance::PlayAction(UAnimSequence* Sequence, float DesiredDuration, float BlendIn, float BlendOut, bool bHoldLastFrame, bool bLockRoot)
{
	if (!Sequence)
	{
		return 0.f;
	}
	const float Length = Sequence->GetPlayLength();
	if (Length <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	ActiveSequences.AddUnique(Sequence);

	// The running action fades out underneath the new one.
	if (CurrentAction.Sequence)
	{
		OutgoingAction = CurrentAction;
		BeginFadeOut(OutgoingAction, FMath::Max(BlendIn, 0.05f));
	}

	FActionTrack Action;
	Action.Sequence = Sequence;
	Action.Length = Length;
	Action.Rate = DesiredDuration > 0.f ? FMath::Clamp(Length / DesiredDuration, 0.6f, 2.2f) : 1.f;
	Action.BlendIn = FMath::Max(BlendIn, 0.f);
	Action.BlendOut = FMath::Max(BlendOut, 0.f);
	Action.bHold = bHoldLastFrame;
	Action.bLockRoot = bLockRoot;
	Action.Weight = Action.BlendIn <= 0.f ? 1.f : 0.f;
	CurrentAction = Action;
	return Length / Action.Rate;
}

void UMythCreatureAnimInstance::StopAction(float BlendOut)
{
	if (CurrentAction.Sequence)
	{
		OutgoingAction = CurrentAction;
		BeginFadeOut(OutgoingAction, FMath::Max(BlendOut, 0.05f));
		CurrentAction = FActionTrack();
	}
}

void UMythCreatureAnimInstance::BeginFadeOut(FActionTrack& Action, float FadeTime)
{
	Action.bFadingOut = true;
	Action.bHold = false;
	Action.FadeFrom = Action.Weight;
	Action.FadeElapsed = 0.f;
	Action.FadeTime = FMath::Max(FadeTime, 0.01f);
}

void UMythCreatureAnimInstance::AdvanceAction(FActionTrack& Action, float DeltaSeconds)
{
	if (!Action.Sequence)
	{
		return;
	}
	Action.Elapsed += DeltaSeconds;
	Action.Time = FMath::Min(Action.Time + DeltaSeconds * Action.Rate, Action.Length);

	if (Action.bFadingOut)
	{
		Action.FadeElapsed += DeltaSeconds;
		Action.Weight = Action.FadeFrom * FMath::Clamp(1.f - Action.FadeElapsed / Action.FadeTime, 0.f, 1.f);
		if (Action.FadeElapsed >= Action.FadeTime)
		{
			Action = FActionTrack();
		}
		return;
	}

	Action.Weight = Action.BlendIn > 0.f ? FMath::Clamp(Action.Elapsed / Action.BlendIn, 0.f, 1.f) : 1.f;
	if (!Action.bHold)
	{
		// Start fading so the blend-out ends right when the clip does.
		const float Remaining = (Action.Length - Action.Time) / FMath::Max(Action.Rate, 0.01f);
		if (Remaining <= Action.BlendOut)
		{
			BeginFadeOut(Action, FMath::Max(Remaining, 0.05f));
		}
	}
}

void UMythCreatureAnimInstance::UpdateCreatureState(float DeltaSeconds, FMythCreaturePoseSnapshot& OutSnapshot)
{
	if (!bRootLockResolved)
	{
		ResolveRootLockBone();
	}

	// --- Locomotion state from the owner's movement ---
	float Speed = 0.f;
	bool bFlying = bAlwaysFly || bForceFly;
	if (const APawn* Pawn = TryGetPawnOwner())
	{
		const FVector Velocity = Pawn->GetVelocity();
		if (const ACharacter* Character = Cast<ACharacter>(Pawn))
		{
			if (const UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
			{
				bFlying = bFlying || Movement->IsFlying();
			}
		}
		Speed = bFlying ? Velocity.Size() : Velocity.Size2D();
	}

	ELocomotion NewState = LocoState;
	if (bFlying)
	{
		NewState = ELocomotion::Fly;
	}
	else
	{
		const float RunThreshold = (WalkRefSpeed + RunRefSpeed) * 0.5f;
		switch (LocoState)
		{
		case ELocomotion::Idle:
			NewState = Speed > 40.f ? (Speed > RunThreshold * 1.1f ? ELocomotion::Run : ELocomotion::Walk) : ELocomotion::Idle;
			break;
		case ELocomotion::Walk:
			NewState = Speed < 20.f ? ELocomotion::Idle : (Speed > RunThreshold * 1.1f ? ELocomotion::Run : ELocomotion::Walk);
			break;
		case ELocomotion::Run:
			NewState = Speed < 20.f ? ELocomotion::Idle : (Speed < RunThreshold * 0.9f ? ELocomotion::Walk : ELocomotion::Run);
			break;
		default:
			NewState = Speed > 40.f ? ELocomotion::Walk : ELocomotion::Idle;
			break;
		}
	}
	LocoState = NewState;

	UAnimSequence* WantedClip = ResolveLocomotionClip(LocoState);
	if (!bLocoStarted || WantedClip != CurrentLoco.Sequence)
	{
		PreviousLoco = CurrentLoco;
		CurrentLoco = FLocoTrack();
		CurrentLoco.Sequence = WantedClip;
		// Start at a random phase the first time so a crowd doesn't move in lockstep.
		if (!bLocoStarted && WantedClip)
		{
			CurrentLoco.Time = FMath::FRandRange(0.f, WantedClip->GetPlayLength());
		}
		LocoBlendAlpha = bLocoStarted ? 0.f : 1.f;
		bLocoStarted = true;
	}
	CurrentLoco.Rate = LocomotionRate(LocoState, Speed);

	auto AdvanceLoop = [DeltaSeconds](FLocoTrack& Track)
	{
		if (Track.Sequence)
		{
			const float Length = Track.Sequence->GetPlayLength();
			Track.Time = Length > KINDA_SMALL_NUMBER ? FMath::Fmod(Track.Time + DeltaSeconds * Track.Rate, Length) : 0.f;
		}
	};
	AdvanceLoop(CurrentLoco);
	AdvanceLoop(PreviousLoco);
	LocoBlendAlpha = FMath::Min(LocoBlendAlpha + DeltaSeconds / 0.25f, 1.f);

	AdvanceAction(OutgoingAction, DeltaSeconds);
	AdvanceAction(CurrentAction, DeltaSeconds);

	// --- Snapshot for the worker thread ---
	OutSnapshot.Layers.Reset();
	OutSnapshot.RootLockBone = RootLockBone;

	FMythCreaturePoseLayer Base;
	if (LocoBlendAlpha < 1.f && PreviousLoco.Sequence)
	{
		Base.Sequence = PreviousLoco.Sequence;
		Base.Time = PreviousLoco.Time;
		Base.bLooping = true;
		Base.Weight = 1.f;
		OutSnapshot.Layers.Add(Base);

		FMythCreaturePoseLayer Current;
		Current.Sequence = CurrentLoco.Sequence;
		Current.Time = CurrentLoco.Time;
		Current.bLooping = true;
		Current.Weight = LocoBlendAlpha;
		OutSnapshot.Layers.Add(Current);
	}
	else
	{
		Base.Sequence = CurrentLoco.Sequence;
		Base.Time = CurrentLoco.Time;
		Base.bLooping = true;
		Base.Weight = 1.f;
		OutSnapshot.Layers.Add(Base);
	}

	for (const FActionTrack* Action : { &OutgoingAction, &CurrentAction })
	{
		if (Action->Sequence && Action->Weight > KINDA_SMALL_NUMBER)
		{
			FMythCreaturePoseLayer Layer;
			Layer.Sequence = Action->Sequence;
			Layer.Time = Action->Time;
			Layer.bLooping = false;
			Layer.bLockRoot = Action->bLockRoot;
			Layer.Weight = Action->Weight;
			OutSnapshot.Layers.Add(Layer);
		}
	}
}
