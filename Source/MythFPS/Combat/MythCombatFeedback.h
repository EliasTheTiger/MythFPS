#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MythCombatFeedback.generated.h"

class AMythCharacter;

/** Combat moments other systems can react to (audio, music, rumble, analytics). */
UENUM(BlueprintType)
enum class EMythCombatEvent : uint8
{
	WeaponFired,
	Hit,
	WeakPointHit,
	Headshot,
	Kill,
	Finisher,
	MeleeHit,
	MeleeWhiff,
	PerfectDodge,
	PoiseBreak,
	PlayerHurt,
	HeavyLanding,
	StreakUp
};

/** Everything the feedback layer needs to know about one hit dealt by the heroine. */
struct FMythHitReport
{
	TWeakObjectPtr<AActor> Victim;
	FVector Location = FVector::ZeroVector;
	float Damage = 0.f;
	bool bWeakPoint = false;
	bool bHeadshot = false;
	bool bKilled = false;
	bool bPoiseBroken = false;
	bool bDamageOverTime = false;
	bool bMelee = false;
	bool bFire = false;
	bool bExplosive = false;
	bool bFinisher = false;
};

/** A floating damage number (hits on the same target within a moment add up). */
struct FMythDamageNumber
{
	TWeakObjectPtr<AActor> Victim;
	FVector Location = FVector::ZeroVector;
	float Amount = 0.f;
	float SpawnTime = 0.f;
	float LastAddTime = 0.f;
	bool bWeakPoint = false;
	bool bHeadshot = false;
	bool bKilled = false;
	bool bFire = false;
};

/** One line of the combat style feed ("+25 Добивание"). */
struct FMythStyleEntry
{
	FText Label;
	int32 Points = 0;
	float Time = 0.f;
	FLinearColor Color = FLinearColor::White;
};

DECLARE_MULTICAST_DELEGATE_ThreeParams(FMythCombatEventSignature, EMythCombatEvent /*Event*/, const FVector& /*Location*/, float /*Magnitude*/);

/**
 * Game feel of the heroine's fights, in one place:
 *  - camera: trauma shake (Perlin), view punch, FOV kicks and sustained FOV (sprint, slide),
 *    applied as an additive camera offset so aim and weapons stay exact;
 *  - recoil that is applied smoothly and partly recovers when the trigger is released;
 *  - hitstop and slow motion (global time dilation measured in real time);
 *  - damage numbers, the style feed and the kill streak multiplier for the HUD;
 *  - OnCombatEvent for audio, music and controller rumble.
 */
UCLASS(ClassGroup = (Myth), meta = (BlueprintSpawnableComponent))
class MYTHFPS_API UMythCombatFeedbackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMythCombatFeedbackComponent();

	// --- Camera ---
	/** Adds shake (0..1). Shake strength is trauma squared, so small hits stay subtle. */
	void AddTrauma(float Amount);
	/** Kicks the view by the given angles (degrees); it springs back on its own. */
	void AddViewPunch(const FRotator& Punch);
	/** Short FOV change (degrees, negative zooms in) that fades out. */
	void AddFovKick(float Degrees);
	/** FOV offset held while a state lasts (sprint, slide); 0 to release. */
	void SetSustainedFovOffset(float Degrees) { SustainedFovTarget = Degrees; }

	// --- Recoil ---
	/** Aim kick applied over a few frames; part of the pitch returns after the burst. */
	void AddRecoil(float PitchDegrees, float YawDegrees);

	// --- Time ---
	/** Freezes the world for a moment on heavy hits (real seconds, dilation 0.01..1). */
	void RequestHitstop(float RealSeconds, float Dilation);
	/** Longer slow motion (perfect dodge). */
	void RequestSlowMotion(float RealSeconds, float Dilation);
	bool IsTimeDilated() const { return bTimeEffectActive; }

	// --- Reports from combat systems ---
	void ReportHit(const FMythHitReport& Report);
	void ReportWeaponFired(float Shake, float PunchPitch);
	void ReportPlayerHurt(float Damage, float MaxHealth, const FVector& SourceLocation);
	void ReportPerfectDodge(const FVector& Location);
	void ReportHeavyLanding(float FallSpeed);
	void ReportMeleeSwing(bool bHit);
	/** Adds a line to the style feed and banks style points for the streak bonus. */
	void ReportStyle(const FText& Label, int32 Points, const FLinearColor& Color);
	void Broadcast(EMythCombatEvent Event, const FVector& Location, float Magnitude);

	// --- HUD ---
	const TArray<FMythDamageNumber>& GetDamageNumbers() const { return DamageNumbers; }
	const TArray<FMythStyleEntry>& GetStyleFeed() const { return StyleFeed; }
	int32 GetStreak() const { return Streak; }
	float GetStreakMultiplier() const;
	/** 1 right after a kill, 0 when the streak expires. */
	float GetStreakTimeFraction() const;
	float GetLastHurtTime() const { return LastHurtTime; }
	float GetLastHurtAmount() const { return LastHurtFraction; }
	float GetLastPerfectDodgeTime() const { return LastPerfectDodgeTime; }
	bool WasLastHitHeadshot() const { return bLastHitHeadshot; }

	/** Fired for every combat moment (audio, music intensity, rumble). */
	FMythCombatEventSignature OnCombatEvent;

	// --- Tuning ---
	UPROPERTY(EditAnywhere, Category = "Feel|Shake") float MaxShakeAngle = 3.5f;
	UPROPERTY(EditAnywhere, Category = "Feel|Shake") float ShakeFrequency = 22.f;
	UPROPERTY(EditAnywhere, Category = "Feel|Shake") float TraumaDecayPerSecond = 1.6f;
	UPROPERTY(EditAnywhere, Category = "Feel|Recoil") float RecoilRecoveryFraction = 0.65f;
	UPROPERTY(EditAnywhere, Category = "Feel|Recoil") float RecoilRecoveryDelay = 0.14f;
	UPROPERTY(EditAnywhere, Category = "Feel|Streak") float StreakWindow = 5.f;
	UPROPERTY(EditAnywhere, Category = "Feel|Streak") float MultiKillWindow = 1.6f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	AMythCharacter* GetHero() const;
	void UpdateCamera(float DeltaTime);
	void UpdateRecoil(float DeltaTime);
	void UpdateTimeEffects();
	void AddDamageNumber(const FMythHitReport& Report);
	void RegisterKill(const FMythHitReport& Report);

	// Camera
	float Trauma = 0.f;
	float NoiseSeed = 0.f;
	FRotator PunchTarget = FRotator::ZeroRotator;
	FRotator PunchCurrent = FRotator::ZeroRotator;
	float FovKick = 0.f;
	float SustainedFovTarget = 0.f;
	float SustainedFovCurrent = 0.f;

	// Recoil
	float PendingPitch = 0.f;
	float PendingYaw = 0.f;
	float RecoilDebt = 0.f;
	float LastRecoilTime = -1000.f;

	// Time
	bool bTimeEffectActive = false;
	float HitstopEndReal = -1000.f;
	float HitstopDilation = 1.f;
	float SlowEndReal = -1000.f;
	float SlowDilation = 1.f;
	float AppliedDilation = 1.f;
	float LastHitstopReal = -1000.f;

	// Feedback for the HUD
	TArray<FMythDamageNumber> DamageNumbers;
	TArray<FMythStyleEntry> StyleFeed;
	TArray<float> RecentKillTimes;
	int32 Streak = 0;
	float StreakExpireTime = -1000.f;
	float LastHurtTime = -1000.f;
	float LastHurtFraction = 0.f;
	float LastPerfectDodgeTime = -1000.f;
	bool bLastHitHeadshot = false;
};
