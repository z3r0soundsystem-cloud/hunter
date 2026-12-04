#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HuntHerdSpawner.generated.h"

class AHuntDeer;

/**
 * Keeps a few small herds (2-6 deer) around the hunter: spawns them on meadows and forest edges
 * (from the meadow mask) between MinDistance and MaxDistance, inside the streamed-in area, and
 * removes live ones that end up far away. The game mode adds one if the level has none.
 */
UCLASS()
class FORESTHUNT_API AHuntHerdSpawner : public AActor
{
	GENERATED_BODY()

public:
	AHuntHerdSpawner();
	virtual void Tick(float DeltaSeconds) override;

	/** Spawns one deer standing on the ground at XY. Returns null if there's no ground there yet. */
	UFUNCTION(BlueprintCallable, Category = "Hunt|Deer", meta = (WorldContext = "WorldContext"))
	static AHuntDeer* SpawnDeer(UObject* WorldContext, FVector Location, float Yaw, int32 HerdId);

	/** Removes every deer (for tests). */
	UFUNCTION(BlueprintCallable, Category = "Hunt|Deer", meta = (WorldContext = "WorldContext"))
	static void RemoveAllDeer(UObject* WorldContext);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt|Deer") bool bAutoSpawn = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt|Deer") int32 MaxHerds = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt|Deer") FIntPoint HerdSize = FIntPoint(2, 6);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt|Deer") float MinDistance = 15000.f;   // 150 m
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt|Deer") float MaxDistance = 60000.f;   // 600 m (inside the 768 m streaming range)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt|Deer") float DespawnDistance = 100000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt|Deer") float MinMeadow = 0.45f;

private:
	bool TrySpawnHerd(const FVector& Around);

	float Timer = 2.f;
	int32 NextHerdId = 1;
};
