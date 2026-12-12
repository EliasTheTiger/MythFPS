#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythBreakable.generated.h"

class UStaticMeshComponent;
class UMythHealthComponent;

UENUM(BlueprintType)
enum class EMythBreakableKind : uint8
{
	Column,   // stack of marble drums; only explosions topple it
	Amphora,  // clay jar; shatters from any hit, may hold ichor
	Crate     // Guild crate of planks
};

/**
 * Destructible prop built from physics pieces. Intact it is static cover;
 * when broken, every piece becomes a rigid body thrown away from the blast,
 * so falling drums can crush the arena layout and block or open paths.
 */
UCLASS()
class MYTHFPS_API AMythBreakable : public AActor
{
	GENERATED_BODY()

public:
	AMythBreakable();

	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breakable") EMythBreakableKind Kind = EMythBreakableKind::Column;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breakable") float Height = 500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breakable") float Radius = 55.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breakable") bool bContainsIchor = false;

	bool IsBroken() const { return bBroken; }

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleBroken(UMythHealthComponent* HealthComponent, AController* Killer);

	void BuildPieces();
	UStaticMeshComponent* AddPiece(UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FRotator& Rotation = FRotator::ZeroRotator);
	void Shatter(const FVector& FromLocation, float Strength);

	UPROPERTY(VisibleAnywhere, Category = "Breakable")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Breakable")
	TObjectPtr<UMythHealthComponent> Health;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Pieces;

private:
	bool bBroken = false;
	bool bBuilt = false;
	FVector LastHitLocation = FVector::ZeroVector;
	float LastHitStrength = 1.f;
};
