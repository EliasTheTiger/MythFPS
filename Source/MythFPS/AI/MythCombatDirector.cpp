#include "AI/MythCombatDirector.h"
#include "Combat/MythHealthComponent.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"

namespace
{
	/** Surround slots relative to the heroine's facing: flanks first, then wider, front and back last. */
	const float SurroundAngles[] = { 40.f, -40.f, 80.f, -80.f, 125.f, -125.f, 0.f, 180.f };
	constexpr int32 SurroundSlotCount = UE_ARRAY_COUNT(SurroundAngles);
}

UMythCombatDirector* UMythCombatDirector::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UMythCombatDirector>() : nullptr;
}

void UMythCombatDirector::Cleanup()
{
	for (auto It = TokenHolders.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = SurroundSlots.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = CoverClaims.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

bool UMythCombatDirector::IsPlayerStruggling() const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	const UMythHealthComponent* Health = Player ? Player->FindComponentByClass<UMythHealthComponent>() : nullptr;
	return Health && Health->GetHealthFraction() < LowHealthThreshold;
}

bool UMythCombatDirector::IsPlayerDominating() const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	const UMythHealthComponent* Health = Player ? Player->FindComponentByClass<UMythHealthComponent>() : nullptr;
	return Health && Health->GetHealthFraction() > 0.7f && GetWorld()->GetTimeSeconds() - LastPlayerDamageTime > DominatingTime;
}

bool UMythCombatDirector::IsRelaxing() const
{
	return GetWorld()->GetTimeSeconds() < RelaxUntil;
}

void UMythCombatDirector::NotifyPlayerDamaged(float HealthFraction)
{
	const float Now = GetWorld()->GetTimeSeconds();
	LastPlayerDamageTime = Now;
	RecentPlayerDamage.RemoveAll([Now, this](const TPair<float, float>& Entry) { return Now - Entry.Key > PressureWindow; });
	RecentPlayerDamage.Add(TPair<float, float>(Now, HealthFraction));

	float Total = 0.f;
	for (const TPair<float, float>& Entry : RecentPlayerDamage)
	{
		Total += Entry.Value;
	}
	if (Total >= RelaxDamageThreshold && !IsRelaxing())
	{
		// She just took a beating: a short breather, then the pressure comes back.
		RelaxUntil = Now + RelaxDuration;
		RecentPlayerDamage.Reset();
	}
}

bool UMythCombatDirector::RequestAttackToken(AActor* Requester, EMythEnemyRole Role)
{
	if (!Requester)
	{
		return false;
	}
	Cleanup();
	if (TokenHolders.Contains(TWeakObjectPtr<AActor>(Requester)))
	{
		return true;
	}

	const bool bRanged = MythRoles::IsRanged(Role);
	int32 Count = 0;
	for (const TPair<TWeakObjectPtr<AActor>, EMythEnemyRole>& Pair : TokenHolders)
	{
		if (MythRoles::IsRanged(Pair.Value) == bRanged)
		{
			++Count;
		}
	}

	int32 Limit = bRanged ? MaxRangedAttackers : MaxMeleeAttackers;
	if (IsPlayerStruggling() || IsRelaxing())
	{
		Limit = FMath::Max(1, Limit - 1);
	}
	else if (IsPlayerDominating())
	{
		Limit += 1;
	}
	if (Count >= Limit)
	{
		return false;
	}
	TokenHolders.Add(TWeakObjectPtr<AActor>(Requester), Role);
	// An attacker leaves its waiting spot to someone else.
	SurroundSlots.Remove(TWeakObjectPtr<AActor>(Requester));
	return true;
}

void UMythCombatDirector::ReleaseAttackToken(AActor* Holder)
{
	TokenHolders.Remove(TWeakObjectPtr<AActor>(Holder));
}

bool UMythCombatDirector::HasToken(const AActor* Holder) const
{
	return TokenHolders.Contains(TWeakObjectPtr<AActor>(const_cast<AActor*>(Holder)));
}

float UMythCombatDirector::GetIntensity() const
{
	const int32 Max = FMath::Max(1, MaxMeleeAttackers + MaxRangedAttackers);
	const float Tokens = static_cast<float>(TokenHolders.Num()) / Max;
	const float Waiting = FMath::Min(1.f, SurroundSlots.Num() / 4.f) * 0.3f;
	return FMath::Clamp(Tokens + Waiting, 0.f, 1.f);
}

FVector UMythCombatDirector::GetSurroundLocation(AActor* Requester, const AActor* Target, float Radius)
{
	if (!Requester || !Target)
	{
		return Requester ? Requester->GetActorLocation() : FVector::ZeroVector;
	}
	Cleanup();
	const float Now = GetWorld()->GetTimeSeconds();

	// The ring turns with the heroine, but slowly, so enemies don't run laps when she looks around.
	const APawn* TargetPawn = Cast<APawn>(Target);
	const float DesiredYaw = TargetPawn ? TargetPawn->GetControlRotation().Yaw : Target->GetActorRotation().Yaw;
	const float Elapsed = LastSurroundUpdateTime < 0.f ? 10.f : FMath::Clamp(Now - LastSurroundUpdateTime, 0.f, 1.f);
	if (Elapsed > 0.f)
	{
		const float Delta = FMath::FindDeltaAngleDegrees(SurroundBaseYaw, DesiredYaw);
		SurroundBaseYaw += FMath::Clamp(Delta, -60.f * Elapsed, 60.f * Elapsed);
		LastSurroundUpdateTime = Now;
	}

	const TWeakObjectPtr<AActor> Key(Requester);
	const FVector Center = Target->GetActorLocation();
	auto SlotLocation = [this, &Center, Radius](int32 Slot)
	{
		return Center + FRotator(0.f, SurroundBaseYaw + SurroundAngles[Slot], 0.f).Vector() * Radius;
	};

	int32* Existing = SurroundSlots.Find(Key);
	if (!Existing)
	{
		// Take the free slot nearest to where the enemy already is (no crossing paths).
		TSet<int32> Used;
		for (const TPair<TWeakObjectPtr<AActor>, int32>& Pair : SurroundSlots)
		{
			Used.Add(Pair.Value);
		}
		int32 BestSlot = INDEX_NONE;
		float BestDistance = TNumericLimits<float>::Max();
		for (int32 Slot = 0; Slot < SurroundSlotCount; ++Slot)
		{
			if (Used.Contains(Slot))
			{
				continue;
			}
			const float Distance = FVector::DistSquared2D(SlotLocation(Slot), Requester->GetActorLocation());
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				BestSlot = Slot;
			}
		}
		if (BestSlot == INDEX_NONE)
		{
			BestSlot = FMath::RandRange(0, SurroundSlotCount - 1); // more waiters than slots: share
		}
		Existing = &SurroundSlots.Add(Key, BestSlot);
	}
	return SlotLocation(*Existing);
}

void UMythCombatDirector::ReleaseSurroundSlot(AActor* Holder)
{
	SurroundSlots.Remove(TWeakObjectPtr<AActor>(Holder));
}

bool UMythCombatDirector::IsCoverClaimed(const FVector& Location, const AActor* Asker, float Radius) const
{
	for (const TPair<TWeakObjectPtr<AActor>, FVector>& Pair : CoverClaims)
	{
		if (Pair.Key.Get() != Asker && Pair.Key.IsValid() && FVector::DistSquared2D(Pair.Value, Location) < Radius * Radius)
		{
			return true;
		}
	}
	return false;
}

void UMythCombatDirector::ClaimCover(AActor* Holder, const FVector& Location)
{
	if (Holder)
	{
		CoverClaims.Add(TWeakObjectPtr<AActor>(Holder), Location);
	}
}

void UMythCombatDirector::ReleaseCover(AActor* Holder)
{
	CoverClaims.Remove(TWeakObjectPtr<AActor>(Holder));
}

bool UMythCombatDirector::TryAlert(AActor* Caller)
{
	if (!Caller)
	{
		return false;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const TWeakObjectPtr<AActor> Key(Caller);
	if (const float* Last = LastAlertTimes.Find(Key))
	{
		if (Now - *Last < 6.f)
		{
			return false;
		}
	}
	LastAlertTimes.Add(Key, Now);
	return true;
}

void UMythCombatDirector::ReleaseAll(AActor* Holder)
{
	ReleaseAttackToken(Holder);
	ReleaseSurroundSlot(Holder);
	ReleaseCover(Holder);
}
