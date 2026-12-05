#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HuntRifleComponent.generated.h"

/**
 * Bolt-action hunting rifle: 5-round magazine, bolt cycle, reload, and a bullet with travel time
 * and gravity drop (no drag), zeroed so it crosses the line of sight at ZeroRange.
 */
UCLASS(ClassGroup = Hunt, meta = (BlueprintSpawnableComponent))
class FORESTHUNT_API UHuntRifleComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHuntRifleComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Fires along the line of sight from Eye in AimRotation. Returns the shot id, or 0 if it can't fire. */
	int32 Fire(const FVector& Eye, const FRotator& AimRotation, bool bScope);
	bool StartReload();
	bool CanFire() const { return Rounds > 0 && BoltTimer <= 0.f && ReloadTimer <= 0.f; }

	UFUNCTION(BlueprintPure, Category = "Hunt|Rifle") int32 GetRounds() const { return Rounds; }
	UFUNCTION(BlueprintPure, Category = "Hunt|Rifle") int32 GetReserve() const { return Reserve; }
	UFUNCTION(BlueprintPure, Category = "Hunt|Rifle") bool IsCyclingBolt() const { return BoltTimer > 0.f; }
	UFUNCTION(BlueprintPure, Category = "Hunt|Rifle") bool IsReloading() const { return ReloadTimer > 0.f; }
	UFUNCTION(BlueprintPure, Category = "Hunt|Rifle") float GetSightHeight(bool bScope) const { return bScope ? ScopeHeight : IronSightHeight; }

	/** Launch angle above the line of sight (radians) that zeroes the rifle at ZeroRange. */
	UFUNCTION(BlueprintPure, Category = "Hunt|Rifle") float ZeroAngle(bool bScope) const;
	/**
	 * Where the bullet passes relative to the line of sight at Range (cm, + above, - below),
	 * for a level shot. The flight model in UHuntWorldSubsystem uses the same physics.
	 */
	UFUNCTION(BlueprintPure, Category = "Hunt|Rifle") float PredictOffsetAtRange(float Range, bool bScope) const;

	UFUNCTION(BlueprintCallable, Category = "Hunt|Rifle") void Refill() { Rounds = MagazineSize; Reserve = 20; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hunt|Rifle") float MuzzleVelocity = 80000.f;   // cm/s (800 m/s)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hunt|Rifle") float ZeroRange = 10000.f;        // cm (100 m)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hunt|Rifle") float ScopeHeight = 4.5f;         // cm above the bore
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hunt|Rifle") float IronSightHeight = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hunt|Rifle") int32 MagazineSize = 5;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hunt|Rifle") float BoltTime = 1.1f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hunt|Rifle") float ReloadBaseTime = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hunt|Rifle") float ReloadPerRound = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hunt|Rifle") float ShotNoiseRadius = 150000.f; // 1.5 km

private:
	int32 Rounds = 5;
	int32 Reserve = 20;
	float BoltTimer = 0.f;
	float ReloadTimer = 0.f;
	int32 PendingReload = 0;
};
