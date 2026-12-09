#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HuntPerfRunner.generated.h"

/**
 * Scripted performance capture that works in a standalone game (and a cooked build), where the
 * editor's Python is not available. Started from the command line:
 *
 *   UnrealEditor ForestHunt.uproject /Game/Maps/L_Forest -game -HuntPerf -HuntPerfTag=baseline
 *     [-HuntPerfSpots=forest,meadow,river,run] [-HuntPerfWait=60] [-HuntPerfFrames=300]
 *     [-HuntPerfCvars="r.ScreenPercentage=50;sg.ShadowQuality=2"] [-HuntPerfNoQuit] [-HuntPerfShots]
 *
 * At each spot it teleports the player, waits for streaming, records frame times (wall clock,
 * game thread, GPU) and a CSV profile (and, with -HuntPerfShots, tries a screenshot). "run" is a 25 s run from the meadow
 * toward the forest edge. Results go to Saved/Perf/<tag>.json, screenshots to Saved/Perf/<tag>/.
 */
UCLASS()
class FORESTHUNT_API UHuntPerfRunner : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UHuntPerfRunner, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return bActive; }

private:
	struct FSpot { FString Name; FVector Location; float Yaw; };
	enum class EPhase : uint8 { Start, Teleport, Ground, Stream, Measure, Shot, ShotWait, Next, Done };

	void Cmd(const FString& Command);
	void Finish();
	FString Summary(const FString& Label);

	bool bActive = false;
	bool bQuit = true;
	bool bShots = false;
	FString Tag;
	float StreamWait = 60.f;
	int32 Frames = 300;
	TArray<FSpot> Spots;
	int32 SpotIndex = 0;
	EPhase Phase = EPhase::Start;
	double PhaseStart = 0.0;
	FVector RunStart = FVector::ZeroVector;
	TArray<float> Wall, Game, Gpu;
	TArray<FString> Results;
	FString ShotPath;
};
