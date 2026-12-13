#include "AI/Bosses/MythBoss_Ushumgal.h"
#include "AI/Bosses/MythBossHazards.h"
#include "AI/MythEnemyAIController.h"
#include "AI/MythBestiary.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythDamageTypes.h"
#include "Combat/MythProjectile.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Core/MythAudio.h"

#define LOCTEXT_NAMESPACE "MythBoss"

namespace
{
	const FLinearColor CedarBark(0.16f, 0.1f, 0.06f);
	const FLinearColor Lapis(0.05f, 0.1f, 0.5f);
	const FLinearColor TiaraGold(0.9f, 0.65f, 0.2f);
	const FLinearColor SapFire(1.0f, 0.45f, 0.08f);
}

AMythBoss_Ushumgal::AMythBoss_Ushumgal()
{
	// Heavy: knockback barely moves it.
	GetCharacterMovement()->Mass = 2000.f;
	GetCharacterMovement()->MaxAcceleration = 3000.f;
	VoiceSet = TEXT("Ushumgal");
}

FText AMythBoss_Ushumgal::GetDisplayName() const
{
	return LOCTEXT("Ushumgal", "Ушумгаль");
}

FText AMythBoss_Ushumgal::GetBossTitle() const
{
	return LOCTEXT("UshumgalTitle", "Страж кедровых врат");
}

void AMythBoss_Ushumgal::ApplyRoleDefaults()
{
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Sphere = MythVisuals::Sphere();

	GetCapsuleComponent()->SetCapsuleSize(90.f, 220.f);
	Health->MaxHealth = 3600.f;
	Health->DamageReduction = 0.25f;
	MoveSpeed = 430.f; AttackRange = SlamRange; AttackDamage = 34.f; AttackWindup = 1.0f; AttackRecovery = 1.0f; AttackCooldown = 0.5f;
	Knockback = 1200.f; SightRadius = 5000.f; HearingRange = 6000.f; WeakPointBonus = 2.5f; ExperienceReward = 1000; IchorReward = 400;

	BodyMesh->SetStaticMesh(Cube);
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -10.f));
	BodyMesh->SetRelativeScale3D(FVector(1.5f, 1.8f, 3.1f));
	HeadMesh->SetStaticMesh(Sphere);
	HeadMesh->SetRelativeLocation(FVector(35.f, 0.f, 185.f));
	HeadMesh->SetRelativeScale3D(FVector(0.95f));
	WeakPoint->SetStaticMesh(Sphere);
	WeakPointGlow->SetLightColor(MythPalette::DivineGold);
	WeakPointGlow->SetAttenuationRadius(500.f);

	HeadColor = TiaraGold * 0.6f;
	FinishRoleDefaults(CedarBark);
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		MythVisuals::Paint(BodyMesh, EMythSurface::Wood, CedarBark);
		MythVisuals::Tint(WeakPoint, MythPalette::DivineGold * 6.f);
	}
}

UStaticMeshComponent* AMythBoss_Ushumgal::AddPrimitivePart(UStaticMesh* InMesh, const FVector& Location, const FRotator& Rotation, const FVector& SizeCm, EMythSurface Surface, const FLinearColor& Color)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetStaticMesh(InMesh);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetupAttachment(GetCapsuleComponent());
	Part->SetRelativeTransform(FTransform(Rotation, Location, SizeCm / 100.f));
	Part->RegisterComponent();
	AddInstanceComponent(Part);
	if (Surface == EMythSurface::Glow)
	{
		MythVisuals::Tint(Part, Color);
		Part->SetCastShadow(false);
	}
	else
	{
		MythVisuals::Paint(Part, Surface, Color);
	}
	PrimitiveParts.Add(Part);
	return Part;
}

void AMythBoss_Ushumgal::BeginPlay()
{
	Super::BeginPlay();
	const float Now = GetWorld()->GetTimeSeconds();
	NextChargeTime = Now + 4.f;
	NextVolleyTime = NextGeyserTime = NextSummonTime = NextLeapTime = Now + 1000.f; // unlocked by phases
	PlaceWeakPointForPhase(1);

	if (bSkeletal)
	{
		return; // BuildRoleLook dressed the skeleton
	}
	// Primitive colossus: horned tiara, lion mask, lapis beard, cedar spikes, pillar limbs.
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Sphere = MythVisuals::Sphere();
	UStaticMesh* Cylinder = MythVisuals::Cylinder();
	UStaticMesh* Cone = MythVisuals::Cone();
	for (int32 Tier = 0; Tier < 3; ++Tier)
	{
		const float Z = 240.f + Tier * 26.f;
		const float Width = 95.f - Tier * 12.f;
		AddPrimitivePart(Cylinder, FVector(30.f, 0.f, Z), FRotator::ZeroRotator, FVector(Width, Width, 24.f), EMythSurface::Bronze, TiaraGold);
		AddPrimitivePart(Cone, FVector(30.f, Width * 0.5f, Z + 10.f), FRotator(0.f, 0.f, 50.f), FVector(18.f, 18.f, 60.f), EMythSurface::Basalt, MythPalette::Marble);
		AddPrimitivePart(Cone, FVector(30.f, -Width * 0.5f, Z + 10.f), FRotator(0.f, 0.f, -50.f), FVector(18.f, 18.f, 60.f), EMythSurface::Basalt, MythPalette::Marble);
	}
	AddPrimitivePart(Sphere, FVector(70.f, 0.f, 180.f), FRotator::ZeroRotator, FVector(50.f, 85.f, 70.f), EMythSurface::Bronze, TiaraGold * 0.8f); // lion mask
	AddPrimitivePart(Cube, FVector(98.f, 18.f, 192.f), FRotator::ZeroRotator, FVector(4.f, 14.f, 6.f), EMythSurface::Glow, SapFire * 4.f);
	AddPrimitivePart(Cube, FVector(98.f, -18.f, 192.f), FRotator::ZeroRotator, FVector(4.f, 14.f, 6.f), EMythSurface::Glow, SapFire * 4.f);
	AddPrimitivePart(Cube, FVector(75.f, 0.f, 120.f), FRotator(-8.f, 0.f, 0.f), FVector(30.f, 70.f, 90.f), EMythSurface::Plain, Lapis); // square beard
	for (int32 Index = 0; Index < 7; ++Index)
	{
		const float Y = -75.f + Index * 25.f;
		AddPrimitivePart(Cone, FVector(-80.f, Y, 60.f + (Index % 2) * 50.f), FRotator(-60.f, 0.f, 0.f), FVector(22.f, 22.f, 70.f + (Index % 3) * 20.f), EMythSurface::Wood, CedarBark * 1.4f);
	}
	AddPrimitivePart(Cylinder, FVector(20.f, 115.f, 30.f), FRotator(10.f, 0.f, 0.f), FVector(55.f, 55.f, 230.f), EMythSurface::Wood, CedarBark);
	AddPrimitivePart(Cylinder, FVector(20.f, -115.f, 30.f), FRotator(10.f, 0.f, 0.f), FVector(55.f, 55.f, 230.f), EMythSurface::Wood, CedarBark);
	AddPrimitivePart(Sphere, FVector(45.f, 120.f, -85.f), FRotator::ZeroRotator, FVector(70.f), EMythSurface::Basalt, MythPalette::Basalt); // fists
	AddPrimitivePart(Sphere, FVector(45.f, -120.f, -85.f), FRotator::ZeroRotator, FVector(70.f), EMythSurface::Basalt, MythPalette::Basalt);
	AddPrimitivePart(Cylinder, FVector(0.f, 50.f, -175.f), FRotator::ZeroRotator, FVector(65.f, 65.f, 90.f), EMythSurface::Wood, CedarBark * 0.8f);
	AddPrimitivePart(Cylinder, FVector(0.f, -50.f, -175.f), FRotator::ZeroRotator, FVector(65.f, 65.f, 90.f), EMythSurface::Wood, CedarBark * 0.8f);
	AddPrimitivePart(Cone, FVector(-120.f, 0.f, -120.f), FRotator(120.f, 0.f, 0.f), FVector(35.f, 35.f, 160.f), EMythSurface::Wood, CedarBark); // tail
}

void AMythBoss_Ushumgal::BuildRoleLook()
{
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Sphere = MythVisuals::Sphere();
	UStaticMesh* Cylinder = MythVisuals::Cylinder();
	UStaticMesh* Cone = MythVisuals::Cone();

	AttachToBone(BodyMesh, TEXT("spine_02"), FVector(0.f, 0.f, -12.f), FRotator::ZeroRotator, FVector(1.3f, 1.5f, 2.9f));
	AttachToBone(HeadMesh, TEXT("head"), FVector(2.f, 0.f, 6.f), FRotator::ZeroRotator, FVector(0.8f));

	// Horned tiara (three tiers), lion mask, lapis beard, cedar spikes down the back.
	for (int32 Tier = 0; Tier < 3; ++Tier)
	{
		const float Z = 18.f + Tier * 6.f;
		const float Width = 30.f - Tier * 4.f;
		AddDecoration(Cylinder, TEXT("head"), FVector(0.f, 0.f, Z), FRotator::ZeroRotator, FVector(Width, Width, 6.f), EMythSurface::Bronze, TiaraGold);
		AddDecoration(Cone, TEXT("head"), FVector(0.f, Width * 0.5f, Z + 3.f), FRotator(0.f, 0.f, 50.f), FVector(5.f, 5.f, 18.f), EMythSurface::Basalt, MythPalette::Marble);
		AddDecoration(Cone, TEXT("head"), FVector(0.f, -Width * 0.5f, Z + 3.f), FRotator(0.f, 0.f, -50.f), FVector(5.f, 5.f, 18.f), EMythSurface::Basalt, MythPalette::Marble);
	}
	AddDecoration(Sphere, TEXT("head"), FVector(9.f, 0.f, 4.f), FRotator::ZeroRotator, FVector(16.f, 30.f, 26.f), EMythSurface::Bronze, TiaraGold * 0.8f);
	AddDecoration(Cube, TEXT("head"), FVector(17.f, 5.f, 7.f), FRotator::ZeroRotator, FVector(1.5f, 4.f, 2.f), EMythSurface::Glow, SapFire * 4.f);
	AddDecoration(Cube, TEXT("head"), FVector(17.f, -5.f, 7.f), FRotator::ZeroRotator, FVector(1.5f, 4.f, 2.f), EMythSurface::Glow, SapFire * 4.f);
	AddDecoration(Cube, TEXT("head"), FVector(12.f, 0.f, -14.f), FRotator(-8.f, 0.f, 0.f), FVector(9.f, 20.f, 26.f), EMythSurface::Plain, Lapis);
	for (const TCHAR* Bone : { TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05") })
	{
		AddDecoration(Cone, Bone, FVector(-17.f, 8.f, 2.f), FRotator(60.f, 0.f, 15.f), FVector(9.f, 9.f, 30.f), EMythSurface::Wood, CedarBark * 1.4f);
		AddDecoration(Cone, Bone, FVector(-17.f, -8.f, 2.f), FRotator(60.f, 0.f, -15.f), FVector(9.f, 9.f, 30.f), EMythSurface::Wood, CedarBark * 1.4f);
	}
	AddDecoration(Sphere, TEXT("clavicle_l"), FVector(0.f, 0.f, 10.f), FRotator::ZeroRotator, FVector(34.f, 30.f, 24.f), EMythSurface::Wood, CedarBark);
	AddDecoration(Sphere, TEXT("clavicle_r"), FVector(0.f, 0.f, 10.f), FRotator::ZeroRotator, FVector(34.f, 30.f, 24.f), EMythSurface::Wood, CedarBark);
	AddDecoration(Cylinder, TEXT("lowerarm_l"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(18.f, 18.f, 28.f), EMythSurface::Bronze, TiaraGold * 0.7f);
	AddDecoration(Cylinder, TEXT("lowerarm_r"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(18.f, 18.f, 28.f), EMythSurface::Bronze, TiaraGold * 0.7f);
	ApplySkin(EMythSurface::Chthonian, CedarBark, SapFire * 0.3f);
}

void AMythBoss_Ushumgal::PlaceWeakPointForPhase(int32 ForPhase)
{
	// Each phase bares a different weak spot: tiara gem, lapis core on the back, the heart.
	if (bSkeletal)
	{
		switch (ForPhase)
		{
		case 1: AttachToBone(WeakPoint, TEXT("head"), FVector(15.f, 0.f, 20.f), FRotator::ZeroRotator, FVector(0.3f)); break;
		case 2: AttachToBone(WeakPoint, TEXT("spine_04"), FVector(-24.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(0.42f)); break;
		default: AttachToBone(WeakPoint, TEXT("spine_03"), FVector(20.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(0.48f)); break;
		}
	}
	else
	{
		switch (ForPhase)
		{
		case 1: WeakPoint->SetRelativeLocation(FVector(62.f, 0.f, 250.f)); WeakPoint->SetRelativeScale3D(FVector(0.32f)); break;
		case 2: WeakPoint->SetRelativeLocation(FVector(-82.f, 0.f, 95.f)); WeakPoint->SetRelativeScale3D(FVector(0.42f)); break;
		default: WeakPoint->SetRelativeLocation(FVector(80.f, 0.f, 50.f)); WeakPoint->SetRelativeScale3D(FVector(0.5f)); break;
		}
	}
	const FLinearColor Glow = ForPhase == 2 ? Lapis * 8.f : (ForPhase >= 3 ? SapFire * 6.f : MythPalette::DivineGold * 6.f);
	MythVisuals::Tint(WeakPoint, Glow);
	WeakPointGlow->SetLightColor(Glow);
}

int32 AMythBoss_Ushumgal::CountLivingAdds()
{
	Adds.RemoveAll([](const TWeakObjectPtr<AMythEnemy>& Add) { return !Add.IsValid() || Add->IsDead(); });
	return Adds.Num();
}

bool AMythBoss_Ushumgal::TickCombat(AMythEnemyAIController& AI, APawn* Target, bool bTargetVisible, float DeltaSeconds)
{
	if (bTransitioning || bCharging || bLeaping || !Target)
	{
		AI.StopMoving();
		return true;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector TargetLocation = bTargetVisible ? Target->GetActorLocation() : AI.GetLastKnownTargetLocation();
	const float Distance = FVector::Dist2D(GetActorLocation(), TargetLocation);
	const float Rage = Phase >= 3 ? 0.65f : 1.f;

	if (CanStartAttack())
	{
		if (Phase >= 2 && Now >= NextSummonTime && CountLivingAdds() < MaxAdds)
		{
			NextSummonTime = Now + 26.f * Rage;
			StartMove(EUshumgalMove::Summon, Target);
			return true;
		}
		if (Phase >= 2 && Now >= NextGeyserTime)
		{
			NextGeyserTime = Now + 9.f * Rage;
			StartMove(EUshumgalMove::Geysers, Target);
			return true;
		}
		if (Phase >= 3 && bTargetVisible && Distance > 900.f && Now >= NextLeapTime)
		{
			NextLeapTime = Now + 9.f;
			StartMove(EUshumgalMove::Leap, Target);
			return true;
		}
		if (Distance <= SlamRange)
		{
			StartMove(EUshumgalMove::Slam, Target);
			return true;
		}
		if (bTargetVisible && Distance > 700.f && Distance < 2800.f && Now >= NextChargeTime)
		{
			NextChargeTime = Now + 7.f * Rage;
			StartMove(EUshumgalMove::Charge, Target);
			return true;
		}
		if (Phase >= 2 && bTargetVisible && Distance > 600.f && Now >= NextVolleyTime)
		{
			NextVolleyTime = Now + 5.f * Rage;
			StartMove(EUshumgalMove::Volley, Target);
			return true;
		}
	}
	AI.MoveTowardLocation(TargetLocation, SlamRange * 0.7f);
	return true;
}

void AMythBoss_Ushumgal::StartMove(EUshumgalMove Move, APawn* Target)
{
	const float Speed = Phase >= 3 ? 0.8f : 1.f; // enraged: shorter telegraphs
	switch (Move)
	{
	case EUshumgalMove::Slam:    AttackWindup = 1.0f; AttackRecovery = 1.1f; break;
	case EUshumgalMove::Charge:  AttackWindup = 0.8f; AttackRecovery = 1.6f; break;
	case EUshumgalMove::Volley:  AttackWindup = 0.9f; AttackRecovery = 0.7f; break;
	case EUshumgalMove::Geysers: AttackWindup = 0.7f; AttackRecovery = 0.6f; break;
	case EUshumgalMove::Summon:  AttackWindup = 1.2f; AttackRecovery = 0.6f; break;
	case EUshumgalMove::Leap:    AttackWindup = 0.6f; AttackRecovery = 1.2f; break;
	default: return;
	}
	AttackWindup *= Speed;
	CurrentMove = Move;
	BeginAttack(Target);
	if (bCreatureBody && bAttacking)
	{
		// Each move gets the creature's own clip (BeginAttack picked a generic one).
		const float MoveTime = AttackWindup + AttackRecovery;
		switch (Move)
		{
		case EUshumgalMove::Slam:    PlayCreatureClip({ TEXT("Attack2"), TEXT("Attack1") }, MoveTime); break;
		case EUshumgalMove::Charge:  PlayCreatureClip({ TEXT("Roar"), TEXT("Attack3"), TEXT("Attack1") }, AttackWindup); break;
		case EUshumgalMove::Volley:
		case EUshumgalMove::Geysers: PlayCreatureClip({ TEXT("Cast"), TEXT("Attack3"), TEXT("Attack1") }, MoveTime); break;
		case EUshumgalMove::Summon:  PlayCreatureClip({ TEXT("Roar"), TEXT("Cast") }, MoveTime); break;
		case EUshumgalMove::Leap:    PlayCreatureClip({ TEXT("Jump"), TEXT("Attack3"), TEXT("Attack1") }, MoveTime); break;
		default: break;
		}
	}
}

void AMythBoss_Ushumgal::ExecuteAttack()
{
	AActor* Target = AttackTarget.Get();
	if (IsDead() || !Target)
	{
		CurrentMove = EUshumgalMove::None;
		FinishAttack();
		return;
	}
	switch (CurrentMove)
	{
	case EUshumgalMove::Slam:
		DoSlam(1.f);
		EndMoveWithRecovery(AttackRecovery);
		break;
	case EUshumgalMove::Charge:
	{
		const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
		bCharging = true;
		bChargeHit = false;
		ChargeDirection = ToTarget.GetSafeNormal2D();
		ChargeStartTime = GetWorld()->GetTimeSeconds();
		ChargeEndTime = ChargeStartTime + FMath::Min(ToTarget.Size2D() / ChargeSpeed + 0.4f, 1.8f);
		GetCharacterMovement()->MaxWalkSpeed = ChargeSpeed;
		GetCharacterMovement()->MaxAcceleration = 9000.f;
		AMythBurst::Spawn(GetWorld(), GetActorLocation(), SapFire, 140.f, 0.25f, 10000.f);
		break; // Tick drives the charge
	}
	case EUshumgalMove::Volley:
		DoVolley(Target);
		EndMoveWithRecovery(AttackRecovery);
		break;
	case EUshumgalMove::Geysers:
		DoGeysers(Target);
		EndMoveWithRecovery(AttackRecovery);
		break;
	case EUshumgalMove::Summon:
		DoSummon();
		EndMoveWithRecovery(AttackRecovery);
		break;
	case EUshumgalMove::Leap:
		StartLeap(Target);
		break; // Tick lands it
	default:
		FinishAttack();
		break;
	}
}

void AMythBoss_Ushumgal::EndMoveWithRecovery(float Recovery)
{
	CurrentMove = EUshumgalMove::None;
	GetWorldTimerManager().SetTimer(AttackTimer, this, &AMythBoss_Ushumgal::FinishAttack, Recovery, false);
}

void AMythBoss_Ushumgal::DoSlam(float DamageScale)
{
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Feet = GetActorLocation() + GetActorForwardVector() * 120.f - FVector(0.f, 0.f, HalfHeight);
	AMythBurst::Spawn(GetWorld(), Feet, TiaraGold, SlamRange, 0.35f, 50000.f);
	UMythAudioSubsystem::PlayAt(this, TEXT("BossSlam"), Feet);
	UMythAudioSubsystem::PlayAt(this, TEXT("Shockwave"), Feet, 0.8f);

	if (ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		const FVector ToPlayer = Player->GetActorLocation() - Feet;
		if (ToPlayer.Size2D() <= SlamRange + 40.f && ToPlayer.Z < 350.f)
		{
			UGameplayStatics::ApplyDamage(Player, AttackDamage * DamageScale, GetController(), this, UMythDamageType_Physical::StaticClass());
			Player->LaunchCharacter(ToPlayer.GetSafeNormal2D() * Knockback + FVector(0.f, 0.f, 420.f), true, true);
		}
	}
	const float WaveRange = ArenaRadius > 0.f ? ArenaRadius * 1.05f : 2200.f;
	AMythShockwave::Spawn(GetWorld(), Feet + FVector(0.f, 0.f, 5.f), WaveRange, Phase >= 3 ? 1500.f : 1100.f, 20.f, this, TiaraGold);
	if (Phase >= 3)
	{
		// A second ring right behind the first: time the double jump.
		FTimerHandle Second;
		GetWorldTimerManager().SetTimer(Second, this, &AMythBoss_Ushumgal::SecondShockwave, 0.45f, false);
	}
}

void AMythBoss_Ushumgal::SecondShockwave()
{
	if (IsDead())
	{
		return;
	}
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, HalfHeight - 5.f);
	const float WaveRange = ArenaRadius > 0.f ? ArenaRadius * 1.05f : 2200.f;
	AMythShockwave::Spawn(GetWorld(), Feet, WaveRange, 1500.f, 20.f, this, SapFire);
	UMythAudioSubsystem::PlayAt(this, TEXT("Shockwave"), Feet, 0.7f, 1.1f);
}

void AMythBoss_Ushumgal::DoVolley(AActor* Target)
{
	const int32 Count = Phase >= 3 ? 11 : 7;
	const float Spread = Phase >= 3 ? 100.f : 70.f;
	const FVector Muzzle = GetHeadLocation() + GetActorForwardVector() * 80.f;
	const FVector ToTarget = (Target->GetActorLocation() - Muzzle).GetSafeNormal();
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Yaw = -Spread * 0.5f + Spread * Index / FMath::Max(1, Count - 1);
		const FVector Direction = FRotator(0.f, Yaw, 0.f).RotateVector(ToTarget);
		if (AMythProjectile* Bolt = GetWorld()->SpawnActor<AMythProjectile>(AMythProjectile::StaticClass(), FTransform(Direction.Rotation(), Muzzle), Params))
		{
			Bolt->Damage = 12.f;
			Bolt->WeakPointMultiplier = 1.f;
			Bolt->Impulse = 0.f;
			Bolt->DamageType = UMythDamageType_Fire::StaticClass();
			Bolt->SetVisual(SapFire, FVector(0.35f, 0.15f, 0.15f));
			Bolt->Launch(Direction, 1900.f, 0.f);
		}
	}
	AMythBurst::Spawn(GetWorld(), Muzzle, SapFire, 90.f, 0.2f, 12000.f);
}

void AMythBoss_Ushumgal::DoGeysers(AActor* Target)
{
	const float Telegraph = Phase >= 3 ? 1.0f : 1.3f;
	// Always one right under the heroine: keep moving.
	AMythGeyser::Spawn(GetWorld(), ProjectToFloor(Target->GetActorLocation()), 190.f, Telegraph, 26.f, this, SapFire);
	const int32 Extra = Phase >= 3 ? 5 : 2;
	for (int32 Index = 0; Index < Extra; ++Index)
	{
		AMythGeyser::Spawn(GetWorld(), RandomFloorPoint(300.f), 190.f, Telegraph + 0.15f * Index, 26.f, this, SapFire);
	}
}

void AMythBoss_Ushumgal::DoSummon()
{
	// Phase 2: forest guardians claw out of the ground. Phase 3: harpies dive from the sky.
	const EMythEnemyRole SpawnRole = Phase >= 3 ? EMythEnemyRole::Flyer : EMythEnemyRole::Chaser;
	AMythBurst::Spawn(GetWorld(), GetActorLocation(), MythPalette::Ichor, 300.f, 0.5f, 40000.f);
	UMythAudioSubsystem::PlayAt(this, TEXT("Summon"), GetActorLocation());
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const float Edge = ArenaRadius > 0.f ? ArenaRadius * 0.6f : 800.f;
		const FVector Ground = RandomFloorPoint(Edge);
		const FVector Location = Ground + FVector(0.f, 0.f, SpawnRole == EMythEnemyRole::Flyer ? 420.f : 110.f);
		AMythBurst::Spawn(GetWorld(), Ground, MythPalette::Ichor, 140.f, 0.5f, 30000.f);
		if (AMythEnemy* Add = MythBestiary::SpawnEnemy(GetWorld(), SpawnRole, FTransform(Location), true, this))
		{
			// The boss pays out the reward; its summons are worth little.
			Add->ExperienceReward = 5;
			Add->IchorReward = 3;
			Adds.Add(Add);
		}
	}
}

void AMythBoss_Ushumgal::StartLeap(AActor* Target)
{
	const FVector Start = GetActorLocation();
	const FVector Landing = ProjectToFloor(Target->GetActorLocation() + Target->GetVelocity() * 0.3f) + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FVector Velocity;
	if (!UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Velocity, Start, Landing, GetCharacterMovement()->GetGravityZ(), 0.35f))
	{
		Velocity = (Landing - Start).GetSafeNormal2D() * 1200.f + FVector(0.f, 0.f, 1100.f);
	}
	bLeaping = true;
	LeapStartTime = GetWorld()->GetTimeSeconds();
	CurrentMove = EUshumgalMove::Leap;
	LaunchCharacter(Velocity, true, true);
	// Mark the landing spot so it can be read and dodged.
	AMythBurst::Spawn(GetWorld(), Landing - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), SapFire, SlamRange * 0.8f, 0.9f, 15000.f);
}

void AMythBoss_Ushumgal::Land()
{
	bLeaping = false;
	DoSlam(1.2f);
	if (bAttacking)
	{
		EndMoveWithRecovery(AttackRecovery);
	}
}

void AMythBoss_Ushumgal::TickCharge(float DeltaSeconds)
{
	const bool bInterrupted = !bAttacking || IsDead();
	const float Now = GetWorld()->GetTimeSeconds();
	if (!bInterrupted)
	{
		AddMovementInput(ChargeDirection, 1.f);
		if (AActor* Target = AttackTarget.Get())
		{
			const float Reach = GetCapsuleComponent()->GetScaledCapsuleRadius() + 90.f;
			if (!bChargeHit && FVector::Dist2D(GetActorLocation(), Target->GetActorLocation()) < Reach)
			{
				bChargeHit = true;
				UGameplayStatics::ApplyDamage(Target, AttackDamage * 1.3f, GetController(), this, UMythDamageType_Physical::StaticClass());
				if (ACharacter* Victim = Cast<ACharacter>(Target))
				{
					Victim->LaunchCharacter(ChargeDirection * Knockback * 1.3f + FVector(0.f, 0.f, 500.f), true, true);
				}
				AMythBurst::Spawn(GetWorld(), Target->GetActorLocation(), SapFire, 90.f, 0.25f, 10000.f);
			}
		}
	}
	// Stops at the end of the run, on impact, or when it rams a wall (lost its speed).
	const bool bRammedWall = Now - ChargeStartTime > 0.4f && GetVelocity().Size2D() < ChargeSpeed * 0.2f;
	if (bInterrupted || bChargeHit || Now >= ChargeEndTime || bRammedWall)
	{
		bCharging = false;
		GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
		GetCharacterMovement()->MaxAcceleration = 3000.f;
		if (!bInterrupted)
		{
			if (bRammedWall)
			{
				// Dazed after ramming the wall: the best opening of the fight.
				AMythBurst::Spawn(GetWorld(), GetHeadLocation(), MythPalette::DivineGold, 120.f, 0.3f, 15000.f);
				AMythEnemy::Stagger(2.f); // bypasses poise
			}
			else
			{
				EndMoveWithRecovery(AttackRecovery); // winded
			}
		}
	}
}

void AMythBoss_Ushumgal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (IsDead())
	{
		return;
	}
	if (bCharging)
	{
		TickCharge(DeltaSeconds);
	}
	if (bLeaping)
	{
		const float Since = GetWorld()->GetTimeSeconds() - LeapStartTime;
		if ((Since > 0.3f && GetCharacterMovement()->IsMovingOnGround()) || Since > 3.f)
		{
			Land();
		}
	}
}

void AMythBoss_Ushumgal::OnPhaseTransitionBegin(int32 NewPhase)
{
	// The guardian's roar announces every new phase.
	LastVoiceTime = -100.f;
	PlayVoice(TEXT("Alert"));
	PlayCreatureClip({ TEXT("Roar") }, 0.f);
	bCharging = false;
	CurrentMove = EUshumgalMove::None;
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
	GetCharacterMovement()->MaxAcceleration = 3000.f;
}

void AMythBoss_Ushumgal::OnPhaseStarted(int32 NewPhase)
{
	const float Now = GetWorld()->GetTimeSeconds();
	PlaceWeakPointForPhase(NewPhase);
	if (NewPhase == 2)
	{
		Health->DamageReduction = 0.2f;
		NextSummonTime = Now + 0.5f;
		NextGeyserTime = Now + 4.f;
		NextVolleyTime = Now + 6.f;
	}
	else if (NewPhase >= 3)
	{
		// Enraged: faster, harder to read, but softer and with a bigger weak spot.
		Health->DamageReduction = 0.1f;
		MoveSpeed *= 1.3f;
		GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
		AttackCooldown = 0.3f;
		WeakPointBonus = 3.f;
		NextLeapTime = Now + 1.f;
		NextSummonTime = FMath::Min(NextSummonTime, Now + 6.f);
		HeadColor = SapFire;
		if (SkinMaterial)
		{
			SkinMaterial->SetVectorParameterValue(TEXT("RimColor"), SapFire * 1.5f);
		}
		RimColor = SapFire * 1.5f;
	}
}

void AMythBoss_Ushumgal::OnDied(AController* Killer)
{
	bCharging = false;
	bLeaping = false;
	for (const TWeakObjectPtr<AMythEnemy>& Add : Adds)
	{
		if (Add.IsValid() && !Add->IsDead())
		{
			Add->GetHealth()->Kill(nullptr);
		}
	}
	Adds.Reset();
	// The tiara and limbs crash down with the body.
	for (UStaticMeshComponent* Part : PrimitiveParts)
	{
		if (Part)
		{
			Part->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
			Part->SetCollisionProfileName(TEXT("PhysicsActor"));
			Part->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			Part->SetSimulatePhysics(true);
			Part->AddImpulse(FVector(FMath::FRandRange(-200.f, 200.f), FMath::FRandRange(-200.f, 200.f), 250.f), NAME_None, true);
		}
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		AMythBurst::Spawn(GetWorld(), GetActorLocation() + FMath::VRand() * 150.f, Index % 2 ? SapFire : MythPalette::DivineGold, 260.f, 0.7f, 50000.f);
	}
}

#undef LOCTEXT_NAMESPACE
