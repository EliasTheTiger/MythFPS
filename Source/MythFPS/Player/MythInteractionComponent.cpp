#include "Player/MythInteractionComponent.h"
#include "World/MythInteractable.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"

UMythInteractionComponent::UMythInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.05f;
}

void UMythInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	APawn* PawnOwner = Cast<APawn>(GetOwner());
	if (!PawnOwner || !PawnOwner->IsLocallyControlled())
	{
		FocusedActor = nullptr;
		return;
	}

	FVector EyeLocation;
	FRotator EyeRotation;
	PawnOwner->GetActorEyesViewPoint(EyeLocation, EyeRotation);
	const FVector End = EyeLocation + EyeRotation.Vector() * InteractionRange;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(MythInteraction), false, PawnOwner);
	FHitResult Hit;
	AActor* Found = nullptr;
	if (GetWorld()->SweepSingleByChannel(Hit, EyeLocation, End, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(TraceRadius), Params))
	{
		AActor* HitActor = Hit.GetActor();
		if (HitActor && HitActor->Implements<UMythInteractable>())
		{
			Found = HitActor;
		}
	}
	FocusedActor = Found;
}

bool UMythInteractionComponent::GetFocusPrompt(FText& OutPrompt, bool& bOutCanInteract) const
{
	AActor* Focused = FocusedActor.Get();
	APawn* PawnOwner = Cast<APawn>(GetOwner());
	if (!Focused || !PawnOwner)
	{
		return false;
	}
	OutPrompt = IMythInteractable::Execute_GetInteractionPrompt(Focused, PawnOwner);
	bOutCanInteract = IMythInteractable::Execute_CanInteract(Focused, PawnOwner);
	return !OutPrompt.IsEmpty();
}

bool UMythInteractionComponent::TryInteract()
{
	AActor* Focused = FocusedActor.Get();
	APawn* PawnOwner = Cast<APawn>(GetOwner());
	if (!Focused || !PawnOwner || !IMythInteractable::Execute_CanInteract(Focused, PawnOwner))
	{
		return false;
	}
	IMythInteractable::Execute_Interact(Focused, PawnOwner);
	return true;
}
