#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HuntEffects.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;

/** Short-lived puff of dust or bark at a bullet impact: a sphere that grows and fades. */
UCLASS()
class FORESTHUNT_API AHuntImpactPuff : public AActor
{
	GENERATED_BODY()

public:
	AHuntImpactPuff();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	FLinearColor Color = FLinearColor(0.35f, 0.3f, 0.22f);

private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Mid;
	float Age = 0.f;
};

/**
 * Impact and blood effects. Materials come from /Game/ForestHunt/Materials (made by
 * Tools/unreal/setup_hunt_assets.py); without them the effects are skipped.
 */
UCLASS()
class FORESTHUNT_API UHuntEffects : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Hunt|Effects", meta = (WorldContext = "WorldContext"))
	static void SpawnImpact(UObject* WorldContext, FVector Location, FVector Normal, bool bWood);

	/** A blood drop on the ground under Location (traced down). Size in cm. */
	UFUNCTION(BlueprintCallable, Category = "Hunt|Effects", meta = (WorldContext = "WorldContext"))
	static void SpawnBloodDrop(UObject* WorldContext, FVector Location, float Size = 6.f);

	/** Blood on a surface at an exact point (hit location). */
	UFUNCTION(BlueprintCallable, Category = "Hunt|Effects", meta = (WorldContext = "WorldContext"))
	static void SpawnBloodSplat(UObject* WorldContext, FVector Location, FVector Normal, float Size = 10.f);
};
