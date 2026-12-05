#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "HuntDeer.generated.h"

class UStaticMeshComponent;
class AHuntDeerController;

UENUM(BlueprintType)
enum class EDeerState : uint8
{
	Graze,
	Wander,
	Alert,
	Flee,
	DeathRun,   // hit in the vitals: runs a short way, bleeding, then drops
	Dead
};

/**
 * Red deer. Uses the skinned model (SK_RedDeer, generated with Tripo AI and re-rigged by
 * Tools/blender/rerig_tripo_deer.py) when it is imported, else a stand-in built from engine shapes.
 * The shapes stay as invisible hit geometry either way; the hit zones (heart, lungs) are spheres in
 * the body's space.
 * All decisions live in AHuntDeerController.
 */
UCLASS()
class FORESTHUNT_API AHuntDeer : public ACharacter
{
	GENERATED_BODY()

public:
	AHuntDeer();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Called by the ballistics when a bullet hits this deer. Returns the zone hit: Heart, Lungs or Body. */
	FString TakeBulletHit(const FVector& Point, const FVector& Dir, AActor* Shooter);
	/** A sound reached this deer. Loudness01: 0 at the source, 1 at the edge of its range. */
	void HearNoise(const FVector& Location, float Distance01, AActor* Instigator, bool bGunshot);

	UFUNCTION(BlueprintPure, Category = "Hunt|Deer") EDeerState GetDeerState() const;
	UFUNCTION(BlueprintPure, Category = "Hunt|Deer") FString GetDeerStateName() const;
	UFUNCTION(BlueprintPure, Category = "Hunt|Deer") bool IsDead() const { return GetDeerState() == EDeerState::Dead; }
	UFUNCTION(BlueprintPure, Category = "Hunt|Deer") float GetAwareness() const;
	/** World-space aim points for tests and the HUD. */
	UFUNCTION(BlueprintPure, Category = "Hunt|Deer") FVector GetHeartLocation() const;
	UFUNCTION(BlueprintPure, Category = "Hunt|Deer") FVector GetLungsLocation() const;
	UFUNCTION(BlueprintPure, Category = "Hunt|Deer") FVector GetHeadLocation() const;
	UFUNCTION(BlueprintPure, Category = "Hunt|Deer") FString GetLastHitZone() const { return LastHitZone; }

	/** Which herd this deer belongs to, and where the herd likes to be. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt|Deer") int32 HerdId = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt|Deer") FVector HomeLocation = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt|Deer") float WeightKg = 70.f;

	/** Hit zones in the deer's local space (cm, X forward, origin at the feet). */
	UPROPERTY(EditAnywhere, Category = "Hunt|Deer") FVector HeartOffset = FVector(38, 0, 76);
	UPROPERTY(EditAnywhere, Category = "Hunt|Deer") float HeartRadius = 8.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Deer") FVector LungsOffset = FVector(28, 0, 90);
	UPROPERTY(EditAnywhere, Category = "Hunt|Deer") float LungsRadius = 17.f;

	/** Visual pose, driven by the controller. */
	void SetHeadDown(bool bDown) { bHeadDown = bDown; }
	void SetLookAt(const FVector& Target, bool bLook) { LookTarget = Target; bLooking = bLook; }
	void FallDead();
	bool IsBleeding() const { return Bleed > 0.f; }

	/** Ground point under the feet (the capsule is centred above it). */
	FVector GetFeetLocation() const;

private:
	UStaticMeshComponent* AddPart(const TCHAR* Name, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Loc, const FVector& Size, const FRotator& Rot = FRotator::ZeroRotator, bool bCollide = true);
	FVector LocalToWorld(const FVector& Local) const;
	/** Swaps the stand-in for the skinned red deer (SK_RedDeer + its clips) when it is imported. */
	void UpdateTickRate();
	void UseModelIfAvailable();

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Visual;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> NeckPivot;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> LegPivots;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	FString LastHitZone;
	float Bleed = 0.f;              // blood drops per metre
	FVector LastBloodAt = FVector::ZeroVector;
	float GaitPhase = 0.f;
	float NeckPitch = 0.f;
	bool bHeadDown = false;
	bool bLooking = false;
	FVector LookTarget = FVector::ZeroVector;
	float FallAlpha = -1.f;
	bool bUsingModel = false;
};
