#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Hunt/HuntDeer.h"
#include "HuntDeerController.generated.h"

/**
 * Deer brain: a small state machine (graze, wander, alert, flee, death run, dead) with three senses.
 *
 * - Sight: a wide cone (narrower with the head down), range scaled by the hunter's stance and
 *   movement, reduced by forest density along the line and by grass when crouched, blocked by trees.
 * - Hearing: noise events from UHuntWorldSubsystem (gunshots, footsteps; crouching is quiet).
 * - Smell: the hunter's scent drifts downwind in a narrow cone (global wind from the subsystem).
 *
 * Awareness builds from all three; past 0.35 the deer stops and watches, past 1 it flees and
 * the rest of its herd flees with it.
 */
UCLASS()
class FORESTHUNT_API AHuntDeerController : public AAIController
{
	GENERATED_BODY()

public:
	AHuntDeerController();

	virtual void OnPossess(APawn* InPawn) override;
	virtual void Tick(float DeltaSeconds) override;

	EDeerState GetState() const { return State; }
	float GetAwareness() const { return Awareness; }

	void OnHeard(const FVector& Location, float Distance01, bool bGunshot);
	void OnShot(const FString& Zone, const FVector& From);
	/** A herd mate bolted: flee too, away from the same threat. */
	void OnHerdFlee(const FVector& ThreatLocation);

	/** Debug: last reason awareness rose (sight, sound, scent, shot, herd). */
	UPROPERTY(BlueprintReadOnly, Category = "Hunt|Deer") FString LastStimulus;

	// Tuning (cm, s).
	UPROPERTY(EditAnywhere, Category = "Hunt|Deer") float SightRange = 15000.f;   // a still, standing hunter in the open
	UPROPERTY(EditAnywhere, Category = "Hunt|Deer") float SightHalfAngle = 140.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Deer") float GrazeHalfAngle = 100.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Deer") float ScentRange = 15000.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Deer") float ScentHalfAngle = 20.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Deer") float WalkSpeed = 110.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Deer") float FleeSpeed = 1100.f;

private:
	void SetState(EDeerState NewState);
	void Sense(float Dt);
	void Think(float Dt);
	void Steer(const FVector& Target, float Speed);
	bool PickWanderTarget(FVector& Out) const;
	void StartFlee(const FVector& Threat, bool bTellHerd);
	AHuntDeer* Deer() const { return Cast<AHuntDeer>(GetPawn()); }

	EDeerState State = EDeerState::Graze;
	float StateTime = 0.f;
	float StateDuration = 5.f;
	float Awareness = 0.f;
	float SenseTimer = 0.f;
	FVector Threat = FVector::ZeroVector;
	FVector MoveTarget = FVector::ZeroVector;
	float DeathRunLeft = 0.f;      // cm to run before dropping
	FVector LastPos = FVector::ZeroVector;
};
