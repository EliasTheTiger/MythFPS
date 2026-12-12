#include "AI/MythTactics.h"
#include "AI/MythCombatDirector.h"
#include "Player/MythCharacter.h"
#include "Camera/CameraComponent.h"
#include "NavigationSystem.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"

namespace
{
	/** Snaps a candidate point to the navmesh, or to the ground below it when there is none. */
	bool ToGround(UWorld* World, const FVector& Point, const AActor* Self, FVector& OutGround)
	{
		if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
		{
			if (Nav->GetDefaultNavDataInstance(FNavigationSystem::DontCreate))
			{
				FNavLocation Projected;
				if (Nav->ProjectPointToNavigation(Point, Projected, FVector(150.f, 150.f, 400.f)))
				{
					OutGround = Projected.Location;
					return true;
				}
				return false;
			}
		}
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(MythCoverGround), false, Self);
		if (World->LineTraceSingleByChannel(Hit, Point + FVector(0.f, 0.f, 250.f), Point - FVector(0.f, 0.f, 600.f), ECC_Visibility, Params))
		{
			OutGround = Hit.ImpactPoint;
			return true;
		}
		return false;
	}

	bool HasClearLine(UWorld* World, const FVector& From, const FVector& To, const AActor* IgnoreA, const AActor* IgnoreB)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(MythCoverLine), false, IgnoreA);
		if (IgnoreB)
		{
			Params.AddIgnoredActor(IgnoreB);
		}
		return !World->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params);
	}
}

FVector MythTactics::GetThreatEye(const APawn* Threat)
{
	if (const AMythCharacter* Hero = Cast<AMythCharacter>(Threat))
	{
		if (const UCameraComponent* Camera = Hero->GetFirstPersonCamera())
		{
			return Camera->GetComponentLocation();
		}
	}
	return Threat ? Threat->GetPawnViewLocation() : FVector::ZeroVector;
}

bool MythTactics::IsHiddenFrom(UWorld* World, const FVector& GroundLocation, const APawn* Threat, const AActor* Self)
{
	if (!World || !Threat)
	{
		return false;
	}
	const FVector Eye = GetThreatEye(Threat);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MythCoverCheck), false, Threat);
	Params.AddIgnoredActor(Self);
	const FVector Crouch = GroundLocation + FVector(0.f, 0.f, 75.f);
	if (!World->LineTraceSingleByChannel(Hit, Eye, Crouch, ECC_Visibility, Params))
	{
		return false;
	}
	// The blocker must be near the spot (real cover), not a distant hill between them.
	return FVector::Dist(Hit.ImpactPoint, Crouch) < 320.f;
}

FMythCoverSpot MythTactics::FindCover(UWorld* World, AActor* Self, const APawn* Threat, float MinThreatDistance, float MaxThreatDistance)
{
	FMythCoverSpot Best;
	if (!World || !Self || !Threat)
	{
		return Best;
	}
	const UMythCombatDirector* Director = UMythCombatDirector::Get(World);
	const FVector Eye = GetThreatEye(Threat);
	const FVector SelfLocation = Self->GetActorLocation();
	const FVector ThreatLocation = Threat->GetActorLocation();
	float BestScore = TNumericLimits<float>::Max();

	const float Radii[] = { 380.f, 720.f };
	for (const float Radius : Radii)
	{
		for (int32 Step = 0; Step < 10; ++Step)
		{
			const float Yaw = Step * 36.f + (Radius > 500.f ? 18.f : 0.f);
			const FVector Candidate = SelfLocation + FRotator(0.f, Yaw, 0.f).Vector() * Radius;

			FVector Ground;
			if (!ToGround(World, Candidate, Self, Ground))
			{
				continue;
			}
			const float ThreatDistance = FVector::Dist2D(Ground, ThreatLocation);
			if (ThreatDistance < MinThreatDistance || ThreatDistance > MaxThreatDistance)
			{
				continue;
			}
			if (Director && Director->IsCoverClaimed(Ground, Self))
			{
				continue;
			}
			if (!IsHiddenFrom(World, Ground, Threat, Self))
			{
				continue;
			}

			// A step to either side that sees her: the peek spot.
			const FVector ToThreat = (ThreatLocation - Ground).GetSafeNormal2D();
			const FVector Side = FVector::CrossProduct(ToThreat, FVector::UpVector);
			FVector PeekGround = FVector::ZeroVector;
			bool bPeek = false;
			for (const float Sign : { 1.f, -1.f })
			{
				FVector PeekCandidate;
				if (!ToGround(World, Ground + Side * Sign * 140.f, Self, PeekCandidate))
				{
					continue;
				}
				const FVector Chest = PeekCandidate + FVector(0.f, 0.f, 120.f);
				if (HasClearLine(World, Ground + FVector(0.f, 0.f, 70.f), PeekCandidate + FVector(0.f, 0.f, 70.f), Self, Threat)
					&& HasClearLine(World, Eye, Chest, Self, Threat))
				{
					PeekGround = PeekCandidate;
					bPeek = true;
					break;
				}
			}
			if (!bPeek)
			{
				continue;
			}

			// Prefer near spots that don't walk toward her.
			const float Travel = FVector::Dist2D(SelfLocation, Ground);
			const float Closer = FMath::Max(0.f, FVector::Dist2D(SelfLocation, ThreatLocation) - ThreatDistance);
			const float Score = Travel + Closer * 1.5f;
			if (Score < BestScore)
			{
				BestScore = Score;
				Best.Cover = Ground;
				Best.Peek = PeekGround;
				Best.bValid = true;
			}
		}
	}
	return Best;
}

bool MythTactics::IsAimedAt(const APawn* Threat, const AActor* Self, float MaxDistance, float Tolerance)
{
	const AMythCharacter* Hero = Cast<AMythCharacter>(Threat);
	const UCameraComponent* Camera = Hero ? Hero->GetFirstPersonCamera() : nullptr;
	if (!Camera || !Self)
	{
		return false;
	}
	const FVector Eye = Camera->GetComponentLocation();
	const FVector Forward = Camera->GetForwardVector();
	const FVector Target = Self->GetActorLocation();
	const float Along = FVector::DotProduct(Target - Eye, Forward);
	if (Along <= 0.f || Along > MaxDistance)
	{
		return false;
	}
	// Distance from the aim ray, a little more forgiving up close.
	const float Off = FVector::Dist(Eye + Forward * Along, Target);
	return Off < Tolerance;
}
