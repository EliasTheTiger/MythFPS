#include "AI/MythEnemyAIController.h"
#include "AI/MythEnemy.h"
#include "AI/MythCombatDirector.h"
#include "Combat/MythHealthComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISense_Hearing.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"

AMythEnemyAIController::AMythEnemyAIController()
{
	PrimaryActorTick.bCanEverTick = true;

	UAIPerceptionComponent* Perception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("Perception"));
	SetPerceptionComponent(*Perception);

	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	SightConfig->SightRadius = 2600.f;
	SightConfig->LoseSightRadius = 3100.f;
	SightConfig->PeripheralVisionAngleDegrees = 75.f;
	SightConfig->SetMaxAge(5.f);
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;

	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));
	HearingConfig->HearingRange = 3000.f;
	HearingConfig->SetMaxAge(4.f);
	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;

	Perception->ConfigureSense(*SightConfig);
	Perception->ConfigureSense(*HearingConfig);
	Perception->SetDominantSense(SightConfig->GetSenseImplementation());
}

void AMythEnemyAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	Enemy = Cast<AMythEnemy>(InPawn);
	HomeLocation = InPawn ? InPawn->GetActorLocation() : FVector::ZeroVector;
	StateEnterTime = GetWorld()->GetTimeSeconds();
	NextWanderTime = StateEnterTime + FMath::FRandRange(1.f, 3.f);

	if (Enemy.IsValid())
	{
		// Per-archetype senses: the blind guardian sees little but hears everything.
		SightConfig->SightRadius = Enemy->SightRadius;
		SightConfig->LoseSightRadius = Enemy->SightRadius + 500.f;
		HearingConfig->HearingRange = Enemy->HearingRange;
		if (UAIPerceptionComponent* Perception = GetPerceptionComponent())
		{
			Perception->ConfigureSense(*SightConfig);
			Perception->ConfigureSense(*HearingConfig);
			Perception->RequestStimuliListenerUpdate();
		}
	}
	if (UAIPerceptionComponent* Perception = GetPerceptionComponent())
	{
		Perception->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &AMythEnemyAIController::HandleTargetPerceptionUpdated);
	}
}

void AMythEnemyAIController::OnUnPossess()
{
	if (UMythCombatDirector* Director = UMythCombatDirector::Get(this))
	{
		Director->ReleaseAttackToken(GetPawn());
	}
	Super::OnUnPossess();
}

bool AMythEnemyAIController::IsValidTarget(const APawn* Candidate) const
{
	if (!Candidate || !Candidate->IsPlayerControlled())
	{
		return false;
	}
	const UMythHealthComponent* Health = Candidate->FindComponentByClass<UMythHealthComponent>();
	return !Health || !Health->IsDead();
}

void AMythEnemyAIController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (AIState == EMythAIState::Dead)
	{
		return;
	}
	APawn* Sensed = Cast<APawn>(Actor);
	if (!IsValidTarget(Sensed))
	{
		return;
	}

	if (Stimulus.WasSuccessfullySensed())
	{
		LastKnownTargetLocation = Stimulus.StimulusLocation;
		const bool bSight = Stimulus.Type == UAISense::GetSenseID<UAISense_Sight>();
		if (bSight)
		{
			LastSeenTime = GetWorld()->GetTimeSeconds();
			SetTarget(Sensed);
		}
		else if (AIState != EMythAIState::Chase)
		{
			// Heard something: go and look.
			Target = Sensed;
			SetAIState(EMythAIState::Search);
		}
	}
}

void AMythEnemyAIController::NotifyDamaged(APawn* Attacker)
{
	if (AIState == EMythAIState::Dead || !IsValidTarget(Attacker))
	{
		return;
	}
	LastKnownTargetLocation = Attacker->GetActorLocation();
	LastSeenTime = GetWorld()->GetTimeSeconds();
	SetTarget(Attacker);
}

void AMythEnemyAIController::HandlePawnDeath()
{
	SetAIState(EMythAIState::Dead);
	StopMoving();
	ClearFocus(EAIFocusPriority::Gameplay);
	if (UAIPerceptionComponent* Perception = GetPerceptionComponent())
	{
		Perception->OnTargetPerceptionUpdated.RemoveAll(this);
	}
}

void AMythEnemyAIController::SetTarget(APawn* NewTarget)
{
	Target = NewTarget;
	if (NewTarget)
	{
		SetAIState(EMythAIState::Chase);
	}
}

void AMythEnemyAIController::SetAIState(EMythAIState NewState)
{
	if (AIState == NewState || AIState == EMythAIState::Dead)
	{
		return;
	}
	const EMythAIState OldState = AIState;
	AIState = NewState;
	StateEnterTime = GetWorld()->GetTimeSeconds();
	if (NewState == EMythAIState::Chase && OldState != EMythAIState::Chase && Enemy.IsValid())
	{
		// The war cry when it spots the heroine.
		Enemy->PlayVoice(TEXT("Alert"));
	}
	bHasMoveGoal = false;

	UCharacterMovementComponent* Move = Enemy.IsValid() ? Enemy->GetCharacterMovement() : nullptr;
	const bool bCombat = NewState == EMythAIState::Chase;
	if (Move)
	{
		// In combat the enemy faces its target (focus); otherwise it faces where it walks.
		Move->bOrientRotationToMovement = !bCombat;
		Move->bUseControllerDesiredRotation = bCombat;
	}
	if (!bCombat)
	{
		ClearFocus(EAIFocusPriority::Gameplay);
		if (UMythCombatDirector* Director = UMythCombatDirector::Get(this))
		{
			Director->ReleaseAttackToken(GetPawn());
		}
	}
}

bool AMythEnemyAIController::HasNavigation() const
{
	UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	return NavSystem && NavSystem->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) != nullptr;
}

bool AMythEnemyAIController::UsesNavigation() const
{
	return HasNavigation() && !(Enemy.IsValid() && Enemy->UsesDirectSteering());
}

bool AMythEnemyAIController::TryBeginAttack(APawn* Victim)
{
	AMythEnemy* Self = Enemy.Get();
	UMythCombatDirector* Director = UMythCombatDirector::Get(this);
	if (!Self || !Victim || !Self->CanStartAttack() || !Director || !Director->RequestAttackToken(Self, Self->EnemyRole))
	{
		return false;
	}
	StopMoving();
	Self->BeginAttack(Victim);
	return true;
}

bool AMythEnemyAIController::HasLineOfSightTo(const AActor* Other) const
{
	if (!Other || !Enemy.IsValid())
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MythEnemyLos), false, Enemy.Get());
	Params.AddIgnoredActor(Other);
	FHitResult Hit;
	return !GetWorld()->LineTraceSingleByChannel(Hit, Enemy->GetHeadLocation(), Other->GetActorLocation(), ECC_Visibility, Params);
}

void AMythEnemyAIController::MoveTowardLocation(const FVector& Destination, float AcceptanceRadius)
{
	MoveGoal = Destination;
	MoveAcceptance = AcceptanceRadius;
	bHasMoveGoal = true;

	const float Now = GetWorld()->GetTimeSeconds();
	if (UsesNavigation() && Now >= NextRepathTime)
	{
		NextRepathTime = Now + 0.3f;
		MoveToLocation(Destination, AcceptanceRadius, true, true, true, true);
	}
}

void AMythEnemyAIController::StopMoving()
{
	bHasMoveGoal = false;
	StopMovement();
}

void AMythEnemyAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	AMythEnemy* Self = Enemy.Get();
	if (!Self || AIState == EMythAIState::Dead || Self->IsDead())
	{
		return;
	}
	if (Self->IsStaggered() || Self->IsAttacking())
	{
		StopMoving();
		return;
	}

	switch (AIState)
	{
	case EMythAIState::Idle: TickIdle(DeltaSeconds); break;
	case EMythAIState::Chase: TickChase(DeltaSeconds); break;
	case EMythAIState::Search: TickSearch(DeltaSeconds); break;
	default: break;
	}

	// Direct steering fallback for levels without a navmesh (e.g. the generated test arena),
	// and for flyers and bosses. Flyers also steer vertically.
	if (bHasMoveGoal && !UsesNavigation())
	{
		FVector ToGoal = MoveGoal - Self->GetActorLocation();
		if (Self->GetCharacterMovement()->MovementMode != MOVE_Flying)
		{
			ToGoal.Z = 0.f;
		}
		if (ToGoal.Size() > MoveAcceptance)
		{
			Self->AddMovementInput(ToGoal.GetSafeNormal());
		}
		else
		{
			bHasMoveGoal = false;
		}
	}
}

void AMythEnemyAIController::TickIdle(float DeltaSeconds)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextWanderTime)
	{
		NextWanderTime = Now + FMath::FRandRange(3.f, 6.f);
		const FVector2D Offset = FVector2D(FMath::VRand()).GetSafeNormal() * FMath::FRandRange(150.f, WanderRadius);
		MoveTowardLocation(HomeLocation + FVector(Offset, 0.f), 60.f);
		if (Enemy.IsValid())
		{
			Enemy->GetCharacterMovement()->MaxWalkSpeed = Enemy->MoveSpeed * 0.4f;
		}
	}
}

void AMythEnemyAIController::TickSearch(float DeltaSeconds)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Enemy.IsValid())
	{
		Enemy->GetCharacterMovement()->MaxWalkSpeed = Enemy->MoveSpeed * 0.7f;
	}
	MoveTowardLocation(LastKnownTargetLocation, 120.f);

	const bool bArrived = FVector::Dist2D(Enemy->GetActorLocation(), LastKnownTargetLocation) < 160.f;
	if ((bArrived && Now - StateEnterTime > 2.f) || Now - StateEnterTime > SearchDuration)
	{
		Target = nullptr;
		HomeLocation = Enemy->GetActorLocation();
		SetAIState(EMythAIState::Idle);
	}
}

void AMythEnemyAIController::TickChase(float DeltaSeconds)
{
	AMythEnemy* Self = Enemy.Get();
	APawn* Victim = Target.Get();
	const float Now = GetWorld()->GetTimeSeconds();

	if (!IsValidTarget(Victim))
	{
		SetAIState(EMythAIState::Search);
		return;
	}

	Self->GetCharacterMovement()->MaxWalkSpeed = Self->MoveSpeed;
	SetFocus(Victim, EAIFocusPriority::Gameplay);

	const bool bVisible = HasLineOfSightTo(Victim);
	if (bVisible)
	{
		LastSeenTime = Now;
		LastKnownTargetLocation = Victim->GetActorLocation();
	}
	else if (Now - LastSeenTime > LoseTargetTime)
	{
		SetAIState(EMythAIState::Search);
		return;
	}

	if (Now >= NextStrafeFlipTime)
	{
		NextStrafeFlipTime = Now + FMath::FRandRange(1.2f, 2.8f);
		StrafeSign = FMath::RandBool() ? 1.f : -1.f;
	}

	// Flyers, casters, summoners, shieldbearers and bosses run their own tactics.
	if (Self->TickCombat(*this, Victim, bVisible, DeltaSeconds))
	{
		return;
	}

	const FVector SelfLocation = Self->GetActorLocation();
	const FVector TargetLocation = bVisible ? Victim->GetActorLocation() : LastKnownTargetLocation;
	const float Distance = FVector::Dist2D(SelfLocation, TargetLocation);
	const FVector ToTarget = (TargetLocation - SelfLocation).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(ToTarget, FVector::UpVector);

	UMythCombatDirector* Director = UMythCombatDirector::Get(this);
	const bool bInRange = bVisible && Distance <= Self->AttackRange;

	if (bInRange && Self->CanStartAttack() && Director && Director->RequestAttackToken(Self, Self->EnemyRole))
	{
		StopMoving();
		Self->BeginAttack(Victim);
		return;
	}

	if (Self->EnemyRole == EMythEnemyRole::Shooter)
	{
		// Keep preferred distance, strafe, and close in only without line of sight.
		if (!bVisible)
		{
			MoveTowardLocation(TargetLocation, 200.f);
		}
		else if (Distance < Self->PreferredDistance * 0.7f)
		{
			MoveTowardLocation(SelfLocation - ToTarget * 400.f + Side * StrafeSign * 200.f, 50.f);
		}
		else if (Distance > Self->AttackRange * 0.9f)
		{
			MoveTowardLocation(TargetLocation, Self->PreferredDistance);
		}
		else
		{
			MoveTowardLocation(SelfLocation + Side * StrafeSign * 300.f, 40.f);
		}
		return;
	}

	// Melee roles: rush in when allowed to attack, otherwise circle at a menacing distance.
	const bool bHasToken = Director && Director->HasToken(Self);
	const bool bWaitingForToken = Director && !bHasToken && bVisible && Distance < Self->AttackRange * 2.5f && !Director->RequestAttackToken(Self, Self->EnemyRole);
	if (bWaitingForToken)
	{
		const FVector Circle = TargetLocation - ToTarget * Self->AttackRange * 2.f + Side * StrafeSign * 250.f;
		MoveTowardLocation(Circle, 60.f);
	}
	else
	{
		MoveTowardLocation(TargetLocation, Self->AttackRange * 0.6f);
	}
}
