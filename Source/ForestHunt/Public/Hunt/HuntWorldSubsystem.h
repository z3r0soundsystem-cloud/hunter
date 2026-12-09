#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HuntWorldSubsystem.generated.h"

class AHuntDeer;
class AHuntCharacter;

/** One bullet in flight. Positions in cm, velocity in cm/s. */
USTRUCT(BlueprintType)
struct FHuntBullet
{
	GENERATED_BODY()

	FVector Position = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	FVector Start = FVector::ZeroVector;
	float Age = 0.f;
	TWeakObjectPtr<AActor> Shooter;
	int32 ShotId = 0;
};

/** What a shot did, for the HUD and the scripted tests. */
USTRUCT(BlueprintType)
struct FHuntShotReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) int32 ShotId = 0;
	UPROPERTY(BlueprintReadOnly) bool bResolved = false;
	UPROPERTY(BlueprintReadOnly) bool bHit = false;
	UPROPERTY(BlueprintReadOnly) FVector Eye = FVector::ZeroVector;        // start of the line of sight
	UPROPERTY(BlueprintReadOnly) FVector Muzzle = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly) FVector AimPoint = FVector::ZeroVector;   // where the line of sight was pointed (for tests)
	UPROPERTY(BlueprintReadOnly) FVector ImpactPoint = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly) float FlightTime = 0.f;                   // s
	UPROPERTY(BlueprintReadOnly) float Distance = 0.f;                     // cm from muzzle to impact
	UPROPERTY(BlueprintReadOnly) FString HitActor;
	UPROPERTY(BlueprintReadOnly) FString Zone;                             // Heart, Lungs, Body, Terrain, Tree, None
};

/**
 * Gameplay state that belongs to the level rather than to one actor:
 * the wind, the terrain masks (meadow and forest density, for deer spawning and sight cover),
 * noise events heard by the deer, and the bullets in flight (simulated with gravity and travel time).
 */
UCLASS()
class FORESTHUNT_API UHuntWorldSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UHuntWorldSubsystem, STATGROUP_Tickables); }

	/** The subsystem of WorldContext's world (for Blueprints and Python). */
	UFUNCTION(BlueprintPure, Category = "Hunt", meta = (WorldContext = "WorldContext"))
	static UHuntWorldSubsystem* GetHuntSubsystem(UObject* WorldContext);

	// --- Wind -------------------------------------------------------------
	/** Direction the wind blows TO (unit, horizontal). Scent travels this way from the hunter. */
	UFUNCTION(BlueprintPure, Category = "Hunt|Wind") FVector GetWindDirection() const { return WindDir; }
	UFUNCTION(BlueprintPure, Category = "Hunt|Wind") float GetWindSpeed() const { return WindSpeed; }
	UFUNCTION(BlueprintCallable, Category = "Hunt|Wind") void SetWind(float YawDegrees, float SpeedMS, bool bLock = true);

	// --- Terrain masks ----------------------------------------------------
	/** 0..1 meadow mask at a world location (0 outside the map or when the masks are missing). */
	UFUNCTION(BlueprintPure, Category = "Hunt|Terrain") float SampleMeadow(const FVector& Location) const { return Sample(Meadow, Location); }
	/** 0..1 forest (tree) density at a world location. */
	UFUNCTION(BlueprintPure, Category = "Hunt|Terrain") float SampleForest(const FVector& Location) const { return Sample(Forest, Location); }
	UFUNCTION(BlueprintPure, Category = "Hunt|Terrain") bool HasMasks() const { return MaskSize > 0; }
	FBox2D GetMapBounds() const { return MapBounds; }
	/** Ground height under X/Y (line trace on WorldStatic). */
	bool GroundAt(const FVector2D& XY, FVector& OutGround) const;
	/** Landscape point under Location's X/Y; Found is false where the ground isn't streamed in. */
	UFUNCTION(BlueprintCallable, Category = "Hunt|Terrain") FVector FindGround(FVector Location, bool& bFound) const
	{
		FVector G = Location;
		bFound = GroundAt(FVector2D(Location), G);
		return G;
	}

	// --- Noise ------------------------------------------------------------
	/** A sound the deer can hear: Radius is how far it carries (cm). */
	/** True while a sound is still spreading (sounds travel at 343 m/s). */
	UFUNCTION(BlueprintPure, Category = "Hunt|Noise") bool HasPendingNoises() const { return Noises.Num() > 0; }
	UFUNCTION(BlueprintCallable, Category = "Hunt|Noise") void ReportNoise(const FVector& Location, float Radius, AActor* Instigator, bool bGunshot);

	// --- Deer registry ----------------------------------------------------
	void RegisterDeer(AHuntDeer* Deer);
	void UnregisterDeer(AHuntDeer* Deer);
	const TArray<TWeakObjectPtr<AHuntDeer>>& GetDeer() const { return Deer_; }

	// --- Ballistics -------------------------------------------------------
	/** Launch a bullet. Returns the shot id. AimPoint is only recorded for reports. */
	int32 FireBullet(AActor* Shooter, const FVector& Eye, const FVector& Muzzle, const FVector& Velocity, const FVector& AimPoint);
	UFUNCTION(BlueprintPure, Category = "Hunt|Ballistics") FHuntShotReport GetShotReport(int32 ShotId) const;
	UFUNCTION(BlueprintPure, Category = "Hunt|Ballistics") FHuntShotReport GetLastShotReport() const;

	/** Gravity used by the bullets (cm/s^2, positive number). */
	static constexpr float Gravity = 980.665f;

private:
	void ApplyTreeCull(float DeltaTime);
	float TreeCullTimer = 0.f;
	float AppliedTreeCull = -1.f;
	float Sample(const TArray<uint8>& Mask, const FVector& Location) const;
	void LoadMasks();
	void StepBullet(FHuntBullet& B, float Dt, bool& bDone);
	void ResolveImpact(FHuntBullet& B, const FHitResult& Hit, const FVector& Dir);
	FHuntShotReport* FindReport(int32 ShotId);

	FVector WindDir = FVector(1, 0, 0);
	float WindSpeed = 3.f;
	float WindYaw = 0.f;
	float WindTime = 0.f;
	bool bWindLocked = false;

	TArray<uint8> Meadow;
	TArray<uint8> Forest;
	int32 MaskSize = 0;
	FBox2D MapBounds = FBox2D(ForceInit);

	TArray<TWeakObjectPtr<AHuntDeer>> Deer_;
	TArray<FHuntBullet> Bullets;
	TArray<FHuntShotReport> Reports;

	// A sound travelling outwards: each deer hears it when the wavefront reaches it (343 m/s).
	struct FPendingNoise
	{
		FVector Location;
		float Radius = 0.f;
		float Age = 0.f;
		TWeakObjectPtr<AActor> Instigator;
		bool bGunshot = false;
		TSet<TWeakObjectPtr<AHuntDeer>> Heard;
	};
	TArray<FPendingNoise> Noises;
	void DeliverNoises(float DeltaTime);
	int32 NextShotId = 1;
};
