#include "Combat/MythCombatFeedback.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythSparkPowerComponent.h"
#include "Core/MythVisuals.h"
#include "Player/MythCharacter.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Misc/App.h"

#define LOCTEXT_NAMESPACE "MythCombatFeedback"

namespace
{
	const FLinearColor StyleWhite(0.95f, 0.92f, 0.85f);
	const FLinearColor StyleRed(1.f, 0.32f, 0.22f);
	const FLinearColor StyleBlue(0.55f, 0.8f, 1.f);

	/** Undilated frame time: the camera keeps moving smoothly through hitstop and slow motion. */
	float RealDeltaSeconds()
	{
		return FMath::Clamp(static_cast<float>(FApp::GetDeltaTime()), 0.f, 0.1f);
	}
}

UMythCombatFeedbackComponent::UMythCombatFeedbackComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UMythCombatFeedbackComponent::BeginPlay()
{
	Super::BeginPlay();
	NoiseSeed = FMath::FRandRange(0.f, 1000.f);
}

void UMythCombatFeedbackComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Never leave the world slowed down (death, level restart, quitting to the menu).
	if (bTimeEffectActive && GetWorld())
	{
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
		bTimeEffectActive = false;
		AppliedDilation = 1.f;
	}
	Super::EndPlay(EndPlayReason);
}

AMythCharacter* UMythCombatFeedbackComponent::GetHero() const
{
	return Cast<AMythCharacter>(GetOwner());
}

// ---------------------------------------------------------------------------
// Camera
// ---------------------------------------------------------------------------

void UMythCombatFeedbackComponent::AddTrauma(float Amount)
{
	Trauma = FMath::Clamp(Trauma + Amount, 0.f, 1.f);
}

void UMythCombatFeedbackComponent::AddViewPunch(const FRotator& Punch)
{
	PunchTarget.Pitch = FMath::Clamp(PunchTarget.Pitch + Punch.Pitch, -12.f, 12.f);
	PunchTarget.Yaw = FMath::Clamp(PunchTarget.Yaw + Punch.Yaw, -12.f, 12.f);
	PunchTarget.Roll = FMath::Clamp(PunchTarget.Roll + Punch.Roll, -12.f, 12.f);
}

void UMythCombatFeedbackComponent::AddFovKick(float Degrees)
{
	FovKick = FMath::Clamp(FovKick + Degrees, -15.f, 15.f);
}

void UMythCombatFeedbackComponent::UpdateCamera(float DeltaTime)
{
	AMythCharacter* Hero = GetHero();
	UCameraComponent* Camera = Hero ? Hero->GetFirstPersonCamera() : nullptr;
	if (!Camera)
	{
		return;
	}

	Trauma = FMath::Max(0.f, Trauma - TraumaDecayPerSecond * DeltaTime);
	const float Shake = Trauma * Trauma;
	const float T = GetWorld()->GetRealTimeSeconds() * ShakeFrequency;
	const FRotator ShakeRotation(
		MaxShakeAngle * Shake * FMath::PerlinNoise1D(NoiseSeed + T),
		MaxShakeAngle * Shake * FMath::PerlinNoise1D(NoiseSeed + 117.f + T),
		MaxShakeAngle * 0.7f * Shake * FMath::PerlinNoise1D(NoiseSeed + 263.f + T));

	// Two-stage spring: the view snaps toward the punch, then the punch itself fades.
	PunchTarget = FMath::RInterpTo(PunchTarget, FRotator::ZeroRotator, DeltaTime, 9.f);
	PunchCurrent = FMath::RInterpTo(PunchCurrent, PunchTarget, DeltaTime, 32.f);

	FovKick = FMath::FInterpTo(FovKick, 0.f, DeltaTime, 7.f);
	SustainedFovCurrent = FMath::FInterpTo(SustainedFovCurrent, SustainedFovTarget, DeltaTime, 5.f);

	// Additive offset touches only the rendered view: the aim ray and the weapon stay exact.
	Camera->ClearAdditiveOffset();
	Camera->AddAdditiveOffset(FTransform(ShakeRotation + PunchCurrent), FovKick + SustainedFovCurrent);
}

// ---------------------------------------------------------------------------
// Recoil
// ---------------------------------------------------------------------------

void UMythCombatFeedbackComponent::AddRecoil(float PitchDegrees, float YawDegrees)
{
	PendingPitch += PitchDegrees;
	PendingYaw += YawDegrees;
	if (PitchDegrees > 0.f)
	{
		RecoilDebt = FMath::Min(RecoilDebt + PitchDegrees * RecoilRecoveryFraction, 15.f);
	}
	LastRecoilTime = GetWorld()->GetRealTimeSeconds();
}

void UMythCombatFeedbackComponent::UpdateRecoil(float DeltaTime)
{
	AMythCharacter* Hero = GetHero();
	AController* Controller = Hero ? Hero->GetController() : nullptr;
	if (!Controller)
	{
		PendingPitch = PendingYaw = RecoilDebt = 0.f;
		return;
	}

	float DeltaPitch = 0.f;
	float DeltaYaw = 0.f;
	if (!FMath::IsNearlyZero(PendingPitch, 0.001f) || !FMath::IsNearlyZero(PendingYaw, 0.001f))
	{
		// The kick lands over ~3 frames instead of a single snap.
		const float Alpha = FMath::Min(1.f, DeltaTime * 28.f);
		DeltaPitch += PendingPitch * Alpha;
		DeltaYaw += PendingYaw * Alpha;
		PendingPitch -= PendingPitch * Alpha;
		PendingYaw -= PendingYaw * Alpha;
	}
	if (RecoilDebt > 0.f && GetWorld()->GetRealTimeSeconds() - LastRecoilTime > RecoilRecoveryDelay && !Hero->IsDead())
	{
		const float Step = FMath::Min(RecoilDebt, FMath::Max(6.f, RecoilDebt * 7.f) * DeltaTime);
		RecoilDebt -= Step;
		DeltaPitch -= Step;
	}
	if (!FMath::IsNearlyZero(DeltaPitch, 0.0001f) || !FMath::IsNearlyZero(DeltaYaw, 0.0001f))
	{
		FRotator Rotation = Controller->GetControlRotation();
		Rotation.Pitch += DeltaPitch;
		Rotation.Yaw += DeltaYaw;
		Controller->SetControlRotation(Rotation);
	}
}

// ---------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------

void UMythCombatFeedbackComponent::RequestHitstop(float RealSeconds, float Dilation)
{
	const float RealNow = GetWorld()->GetRealTimeSeconds();
	HitstopDilation = RealNow < HitstopEndReal ? FMath::Min(HitstopDilation, Dilation) : Dilation;
	HitstopEndReal = FMath::Max(HitstopEndReal, RealNow + RealSeconds);
	LastHitstopReal = RealNow;
	UpdateTimeEffects();
}

void UMythCombatFeedbackComponent::RequestSlowMotion(float RealSeconds, float Dilation)
{
	const float RealNow = GetWorld()->GetRealTimeSeconds();
	SlowDilation = RealNow < SlowEndReal ? FMath::Min(SlowDilation, Dilation) : Dilation;
	SlowEndReal = FMath::Max(SlowEndReal, RealNow + RealSeconds);
	UpdateTimeEffects();
}

void UMythCombatFeedbackComponent::UpdateTimeEffects()
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return;
	}
	const float RealNow = World->GetRealTimeSeconds();
	float Target = 1.f;
	if (RealNow < HitstopEndReal)
	{
		Target = FMath::Min(Target, HitstopDilation);
	}
	if (RealNow < SlowEndReal)
	{
		// Ease back to full speed over the last third of the slow motion.
		const float Remaining = SlowEndReal - RealNow;
		const float Ease = FMath::Clamp(Remaining / 0.2f, 0.f, 1.f);
		Target = FMath::Min(Target, FMath::Lerp(1.f, SlowDilation, Ease));
	}
	Target = FMath::Clamp(Target, 0.02f, 1.f);
	if (!FMath::IsNearlyEqual(Target, AppliedDilation, 0.001f))
	{
		UGameplayStatics::SetGlobalTimeDilation(World, Target);
		AppliedDilation = Target;
	}
	bTimeEffectActive = Target < 0.999f;
}

// ---------------------------------------------------------------------------
// Reports
// ---------------------------------------------------------------------------

void UMythCombatFeedbackComponent::Broadcast(EMythCombatEvent Event, const FVector& Location, float Magnitude)
{
	OnCombatEvent.Broadcast(Event, Location, Magnitude);
}

void UMythCombatFeedbackComponent::ReportWeaponFired(float Shake, float PunchPitch)
{
	AddTrauma(Shake);
	AddViewPunch(FRotator(PunchPitch, FMath::FRandRange(-0.25f, 0.25f) * PunchPitch, FMath::FRandRange(-0.6f, 0.6f) * PunchPitch));
	const AActor* Owner = GetOwner();
	Broadcast(EMythCombatEvent::WeaponFired, Owner ? Owner->GetActorLocation() : FVector::ZeroVector, Shake);
}

void UMythCombatFeedbackComponent::ReportHit(const FMythHitReport& Report)
{
	AMythCharacter* Hero = GetHero();
	if (!Hero)
	{
		return;
	}
	AddDamageNumber(Report);

	// Burning ticks only add to the number; a burning kill still counts as a kill.
	if (Report.bDamageOverTime && !Report.bKilled)
	{
		return;
	}
	bLastHitHeadshot = Report.bHeadshot;
	Hero->NotifyDamageDealt(Report.bWeakPoint || Report.bHeadshot, Report.bKilled);
	Broadcast(Report.bHeadshot ? EMythCombatEvent::Headshot : (Report.bWeakPoint ? EMythCombatEvent::WeakPointHit : EMythCombatEvent::Hit), Report.Location, Report.Damage);

	if (Report.bKilled)
	{
		RegisterKill(Report);
		return;
	}

	const float RealNow = GetWorld()->GetRealTimeSeconds();
	if (Report.bPoiseBroken)
	{
		RequestHitstop(0.07f, 0.06f);
		AddTrauma(0.22f);
		AddFovKick(-2.f);
		ReportStyle(LOCTEXT("PoiseBreak", "Стойка пробита"), 5, MythPalette::DivineGold);
		Broadcast(EMythCombatEvent::PoiseBreak, Report.Location, Report.Damage);
	}
	else if ((Report.Damage >= 30.f || Report.bMelee) && RealNow - LastHitstopReal > 0.15f)
	{
		// Heavy single hits (crossbow, buckshot at point blank, bracer) freeze a beat.
		RequestHitstop(Report.bMelee ? 0.045f : 0.03f, 0.12f);
		AddTrauma(Report.bMelee ? 0.2f : 0.07f);
	}
}

void UMythCombatFeedbackComponent::AddDamageNumber(const FMythHitReport& Report)
{
	if (Report.Damage <= 0.f)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	for (FMythDamageNumber& Number : DamageNumbers)
	{
		if (Number.Victim == Report.Victim && Report.Victim.IsValid() && !Number.bKilled && Now - Number.LastAddTime < 0.45f)
		{
			// Rapid hits on one target build one rising number (the sling, burning, buckshot).
			Number.Amount += Report.Damage;
			Number.Location = FMath::Lerp(Number.Location, Report.Location, 0.5f);
			Number.LastAddTime = Now;
			Number.bWeakPoint |= Report.bWeakPoint;
			Number.bHeadshot |= Report.bHeadshot;
			Number.bKilled |= Report.bKilled;
			Number.bFire = Number.bFire && Report.bFire;
			return;
		}
	}
	FMythDamageNumber Number;
	Number.Victim = Report.Victim;
	Number.Location = Report.Location;
	Number.Amount = Report.Damage;
	Number.SpawnTime = Now;
	Number.LastAddTime = Now;
	Number.bWeakPoint = Report.bWeakPoint;
	Number.bHeadshot = Report.bHeadshot;
	Number.bKilled = Report.bKilled;
	Number.bFire = Report.bFire;
	DamageNumbers.Add(Number);
	if (DamageNumbers.Num() > 24)
	{
		DamageNumbers.RemoveAt(0);
	}
}

float UMythCombatFeedbackComponent::GetStreakMultiplier() const
{
	if (Streak <= 1 || GetWorld()->GetTimeSeconds() > StreakExpireTime)
	{
		return 1.f;
	}
	return 1.f + 0.25f * FMath::Min(Streak - 1, 8);
}

float UMythCombatFeedbackComponent::GetStreakTimeFraction() const
{
	const float Left = StreakExpireTime - GetWorld()->GetTimeSeconds();
	return FMath::Clamp(Left / FMath::Max(StreakWindow, 0.1f), 0.f, 1.f);
}

void UMythCombatFeedbackComponent::ReportStyle(const FText& Label, int32 Points, const FLinearColor& Color)
{
	FMythStyleEntry Entry;
	Entry.Label = Label;
	Entry.Points = Points;
	Entry.Time = GetWorld()->GetTimeSeconds();
	Entry.Color = Color;
	StyleFeed.Add(Entry);
	if (StyleFeed.Num() > 6)
	{
		StyleFeed.RemoveAt(0);
	}
}

void UMythCombatFeedbackComponent::RegisterKill(const FMythHitReport& Report)
{
	AMythCharacter* Hero = GetHero();
	const float Now = GetWorld()->GetTimeSeconds();

	Streak = Now <= StreakExpireTime ? Streak + 1 : 1;
	StreakExpireTime = Now + StreakWindow;
	RecentKillTimes.RemoveAll([Now, this](float Time) { return Now - Time > MultiKillWindow; });
	RecentKillTimes.Add(Now);
	const int32 MultiKill = RecentKillTimes.Num();

	// Feel: every kill lands with a beat of hitstop; finishers get the full freeze-frame.
	if (Report.bFinisher)
	{
		RequestHitstop(0.13f, 0.03f);
		AddTrauma(0.5f);
		AddFovKick(-8.f);
		Broadcast(EMythCombatEvent::Finisher, Report.Location, Report.Damage);
	}
	else
	{
		RequestHitstop((Report.bWeakPoint || Report.bHeadshot || Report.bMelee) ? 0.075f : 0.05f, 0.05f);
		AddTrauma(0.16f);
		AddFovKick(-1.5f);
	}
	Broadcast(EMythCombatEvent::Kill, Report.Location, static_cast<float>(Streak));

	int32 Points = 10;
	auto Style = [this, &Points](const FText& Label, int32 Bonus, const FLinearColor& Color)
	{
		Points += Bonus;
		ReportStyle(Label, Bonus, Color);
	};
	if (Report.bFinisher)
	{
		Style(LOCTEXT("Finisher", "Добивание"), 25, MythPalette::DivineGold);
	}
	else if (Report.bMelee)
	{
		Style(LOCTEXT("MeleeKill", "Удар наручем"), 15, MythPalette::DivineGold);
	}
	if (Report.bHeadshot)
	{
		Style(LOCTEXT("Headshot", "В голову"), 10, StyleWhite);
	}
	else if (Report.bWeakPoint)
	{
		Style(LOCTEXT("WeakKill", "Слабое место"), 10, MythPalette::Ichor);
	}
	if (Report.bFire)
	{
		Style(LOCTEXT("FireKill", "Испепеление"), 10, MythPalette::Ember);
	}
	if (Report.bExplosive)
	{
		Style(LOCTEXT("BlastKill", "Взрыв"), 10, MythPalette::Ember);
	}
	if (Hero && Hero->GetCharacterMovement() && Hero->GetCharacterMovement()->IsFalling())
	{
		Style(LOCTEXT("AirKill", "В полёте"), 10, StyleBlue);
	}
	if (MultiKill == 2)
	{
		Style(LOCTEXT("Double", "Двойное убийство"), 20, StyleRed);
	}
	else if (MultiKill == 3)
	{
		Style(LOCTEXT("Triple", "Тройное убийство"), 35, StyleRed);
	}
	else if (MultiKill >= 4)
	{
		Style(LOCTEXT("Massacre", "Бойня!"), 50, StyleRed);
	}

	// Every fifth kill in a streak stokes the Spark.
	if (Streak >= 5 && Streak % 5 == 0 && Hero)
	{
		Style(FText::Format(LOCTEXT("Fury", "Ярость Искры ×{0}"), Streak), 30, MythPalette::DivineGold);
		Hero->GetSparkPower()->AddEnergy(35.f);
		Hero->GetHealth()->Heal(10.f);
		AddFovKick(4.f);
		Broadcast(EMythCombatEvent::StreakUp, Report.Location, static_cast<float>(Streak));
	}

	// Style pays: bonus experience scaled by the streak multiplier.
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		const int32 Bonus = FMath::RoundToInt(Points * 0.4f * GetStreakMultiplier());
		Progression->AddExperience(Bonus);
	}
}

void UMythCombatFeedbackComponent::ReportPlayerHurt(float Damage, float MaxHealth, const FVector& SourceLocation)
{
	AMythCharacter* Hero = GetHero();
	if (!Hero || Damage <= 0.f)
	{
		return;
	}
	const float Fraction = Damage / FMath::Max(MaxHealth, 1.f);
	LastHurtTime = GetWorld()->GetTimeSeconds();
	LastHurtFraction = Fraction;
	AddTrauma(FMath::Clamp(Fraction * 2.2f, 0.08f, 0.6f));

	// Kick the head away from the blow: hits from the front tip it back, side hits roll it.
	const FRotator View = Hero->GetControlRotation();
	const FVector ToSource = (SourceLocation - Hero->GetActorLocation()).GetSafeNormal2D();
	const FVector Local = FRotator(0.f, View.Yaw, 0.f).UnrotateVector(ToSource);
	const float Strength = FMath::Clamp(Fraction * 5.f, 0.4f, 1.6f);
	AddViewPunch(FRotator(Local.X * 3.f * Strength, -Local.Y * 1.5f * Strength, -Local.Y * 5.f * Strength));
	Broadcast(EMythCombatEvent::PlayerHurt, SourceLocation, Damage);
}

void UMythCombatFeedbackComponent::ReportPerfectDodge(const FVector& Location)
{
	LastPerfectDodgeTime = GetWorld()->GetTimeSeconds();
	RequestSlowMotion(0.55f, 0.3f);
	AddFovKick(6.f);
	ReportStyle(LOCTEXT("PerfectDodge", "Идеальное уклонение"), 15, StyleBlue);
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->AddExperience(FMath::RoundToInt(6.f * GetStreakMultiplier()));
	}
	Broadcast(EMythCombatEvent::PerfectDodge, Location, 1.f);
}

void UMythCombatFeedbackComponent::ReportHeavyLanding(float FallSpeed)
{
	const float Alpha = FMath::Clamp((FallSpeed - 900.f) / 900.f, 0.f, 1.f);
	AddTrauma(0.1f + 0.3f * Alpha);
	AddViewPunch(FRotator(-(2.f + 4.f * Alpha), 0.f, FMath::FRandRange(-1.f, 1.f)));
	const AActor* Owner = GetOwner();
	Broadcast(EMythCombatEvent::HeavyLanding, Owner ? Owner->GetActorLocation() : FVector::ZeroVector, FallSpeed);
}

void UMythCombatFeedbackComponent::ReportMeleeSwing(bool bHit)
{
	if (bHit)
	{
		AddTrauma(0.25f);
		AddViewPunch(FRotator(-2.f, 3.f, -4.f));
	}
	else
	{
		AddViewPunch(FRotator(-0.8f, 2.f, -2.f));
	}
	const AActor* Owner = GetOwner();
	Broadcast(bHit ? EMythCombatEvent::MeleeHit : EMythCombatEvent::MeleeWhiff, Owner ? Owner->GetActorLocation() : FVector::ZeroVector, bHit ? 1.f : 0.f);
}

// ---------------------------------------------------------------------------
// Tick
// ---------------------------------------------------------------------------

void UMythCombatFeedbackComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const float RealDelta = RealDeltaSeconds();
	UpdateTimeEffects();
	UpdateCamera(RealDelta);
	UpdateRecoil(RealDelta);

	const float Now = GetWorld()->GetTimeSeconds();
	DamageNumbers.RemoveAll([Now](const FMythDamageNumber& Number) { return Now - Number.LastAddTime > 1.1f; });
	StyleFeed.RemoveAll([Now](const FMythStyleEntry& Entry) { return Now - Entry.Time > 2.8f; });
	if (Streak > 0 && Now > StreakExpireTime)
	{
		Streak = 0;
	}
}

#undef LOCTEXT_NAMESPACE
