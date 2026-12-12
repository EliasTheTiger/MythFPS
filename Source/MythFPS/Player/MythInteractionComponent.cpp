#include "Player/MythInteractionComponent.h"
#include "World/MythInteractable.h"
#include "World/Interaction/MythPhysicsProp.h"
#include "Components/StaticMeshComponent.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"
#include "Perception/AISense_Hearing.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"

UMythInteractionComponent::UMythInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.05f;
}

void UMythInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsHolding())
	{
		ReleaseHeld(false);
	}
	Super::EndPlay(EndPlayReason);
}

bool UMythInteractionComponent::GetView(FVector& OutLocation, FRotator& OutRotation) const
{
	const APawn* PawnOwner = Cast<APawn>(GetOwner());
	if (!PawnOwner)
	{
		return false;
	}
	PawnOwner->GetActorEyesViewPoint(OutLocation, OutRotation);
	return true;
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

	if (Handle && Handle->GetGrabbedComponent())
	{
		UpdateHold();
		FocusedActor = nullptr;
		return;
	}
	if (HeldProp.IsValid() || PrimaryComponentTick.TickInterval < 0.04f)
	{
		ReleaseHeld(false); // the prop broke or vanished in our hands
	}

	FVector EyeLocation;
	FRotator EyeRotation;
	GetView(EyeLocation, EyeRotation);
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
	if (IsHolding())
	{
		Drop();
		return true;
	}
	AActor* Focused = FocusedActor.Get();
	APawn* PawnOwner = Cast<APawn>(GetOwner());
	if (!Focused || !PawnOwner || !IMythInteractable::Execute_CanInteract(Focused, PawnOwner))
	{
		return false;
	}
	IMythInteractable::Execute_Interact(Focused, PawnOwner);
	return true;
}

// ---------------------------------------------------------------------------
// Carrying
// ---------------------------------------------------------------------------

bool UMythInteractionComponent::IsHolding() const
{
	return HeldProp.IsValid();
}

AMythPhysicsProp* UMythInteractionComponent::GetHeldProp() const
{
	return HeldProp.Get();
}

bool UMythInteractionComponent::BeginHold(AMythPhysicsProp* Prop)
{
	APawn* PawnOwner = Cast<APawn>(GetOwner());
	if (!Prop || !PawnOwner || IsHolding() || !Prop->CanBeGrabbed())
	{
		return false;
	}
	UStaticMeshComponent* Body = Prop->GetBody();
	if (!Body || !Body->IsSimulatingPhysics())
	{
		return false;
	}
	if (!Handle)
	{
		Handle = NewObject<UPhysicsHandleComponent>(PawnOwner, TEXT("MythCarryHandle"));
		Handle->RegisterComponent();
		Handle->SetInterpolationSpeed(30.f);
	}

	FVector Eye;
	FRotator View;
	GetView(Eye, View);
	HeldYawOffset = FRotator::NormalizeAxis(Body->GetComponentRotation().Yaw - View.Yaw);
	HoldStartTime = GetWorld()->GetTimeSeconds();

	Body->WakeAllRigidBodies();
	Handle->GrabComponentAtLocationWithRotation(Body, NAME_None, Body->GetComponentLocation(), Body->GetComponentRotation());
	HeldProp = Prop;
	Prop->NotifyGrabbed(PawnOwner);
	SetComponentTickInterval(0.f); // follow the camera every frame while carrying
	FocusedActor = nullptr;
	return true;
}

void UMythInteractionComponent::UpdateHold()
{
	AMythPhysicsProp* Prop = HeldProp.Get();
	UPrimitiveComponent* Grabbed = Handle ? Handle->GetGrabbedComponent() : nullptr;
	if (!Prop || !Grabbed || Prop->IsBroken())
	{
		ReleaseHeld(false);
		return;
	}
	FVector Eye;
	FRotator View;
	GetView(Eye, View);
	// Keep the object in front of the chest; looking straight down must not push it into the floor.
	FRotator HoldView = View;
	HoldView.Pitch = FMath::Clamp(FRotator::NormalizeAxis(HoldView.Pitch), -45.f, 60.f);
	const FVector Target = Eye + HoldView.Vector() * HoldDistance + FVector(0.f, 0.f, -15.f);
	Handle->SetTargetLocationAndRotation(Target, FRotator(0.f, View.Yaw + HeldYawOffset, 0.f));

	// Snagged on a wall or dragged too far: let go.
	if (GetWorld()->GetTimeSeconds() - HoldStartTime > 0.4f && FVector::Dist(Grabbed->GetComponentLocation(), Target) > BreakDistance)
	{
		ReleaseHeld(false);
	}
}

void UMythInteractionComponent::ReleaseHeld(bool bThrown)
{
	AMythPhysicsProp* Prop = HeldProp.Get();
	if (Handle && Handle->GetGrabbedComponent())
	{
		Handle->ReleaseComponent();
	}
	HeldProp = nullptr;
	SetComponentTickInterval(0.05f);
	if (Prop)
	{
		Prop->NotifyReleased(Cast<APawn>(GetOwner()), bThrown);
	}
}

void UMythInteractionComponent::Drop()
{
	if (AMythPhysicsProp* Prop = HeldProp.Get())
	{
		ReleaseHeld(false);
		if (UStaticMeshComponent* Body = Prop->GetBody())
		{
			// Set it down gently instead of letting it keep the swing of the camera.
			Body->SetPhysicsLinearVelocity(Body->GetPhysicsLinearVelocity() * 0.2f);
			Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		}
	}
}

void UMythInteractionComponent::Throw()
{
	AMythPhysicsProp* Prop = HeldProp.Get();
	APawn* PawnOwner = Cast<APawn>(GetOwner());
	if (!Prop || !PawnOwner)
	{
		return;
	}
	FVector Eye;
	FRotator View;
	GetView(Eye, View);
	ReleaseHeld(true);
	if (UStaticMeshComponent* Body = Prop->GetBody())
	{
		const FVector Direction = (View.Vector() + FVector(0.f, 0.f, 0.08f)).GetSafeNormal();
		Body->SetPhysicsLinearVelocity(Direction * ThrowSpeed * Prop->GetThrowSpeedScale() + PawnOwner->GetVelocity() * 0.5f);
		Body->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 240.f);
	}
	UAISense_Hearing::ReportNoiseEvent(GetWorld(), PawnOwner->GetActorLocation(), 0.3f, PawnOwner, 800.f);
}
