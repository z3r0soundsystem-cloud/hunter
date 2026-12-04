#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ForestLandscapeLibrary.generated.h"

class ALandscape;
class ALandscapeProxy;
class AWaterBody;
class UPCGComponent;

/** Editor helpers for importing the generated terrain (callable from Python as unreal.ForestLandscapeLibrary). */
UCLASS()
class UForestLandscapeLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Create a landscape in the current editor world from a 16-bit grayscale PNG, the same way
	 * Landscape mode > New > Import from File does. Location is the landscape's centre, as in the editor UI.
	 * In a World Partition level the landscape is split into streaming proxies of GridSize components.
	 */
	UFUNCTION(BlueprintCallable, Category = "ForestHunt|Landscape")
	static ALandscape* ImportForestLandscape(const FString& HeightmapPath, FVector Location, FVector Scale,
		int32 SectionQuads = 63, int32 SectionsPerComponent = 2, int32 ComponentsPerSide = 32, int32 GridSize = 2);

	/** Landscape height (world Z, cm) at an XY location, or -1e9 when there is no landscape there. */
	UFUNCTION(BlueprintCallable, Category = "ForestHunt|Landscape")
	static double GetLandscapeHeightAt(ALandscapeProxy* Landscape, FVector Location);

	/** Landscape vertex resolution (e.g. 4033 x 4033). */
	UFUNCTION(BlueprintCallable, Category = "ForestHunt|Landscape")
	static FIntPoint GetLandscapeResolution(ALandscapeProxy* Landscape);

	/**
	 * Create (or reuse) a layer info asset per name in LayerInfoFolder, add them as target layers on the landscape,
	 * and fill each from an 8-bit greyscale PNG of the landscape's resolution (weights should add up to 255 per pixel).
	 * Writes into the landscape's first edit layer. Returns the number of layers imported.
	 */
	UFUNCTION(BlueprintCallable, Category = "ForestHunt|Landscape")
	static int32 ImportLandscapeWeightmaps(ALandscape* Landscape, const TArray<FString>& LayerNames, const TArray<FString>& PngPaths,
		const FString& LayerInfoFolder = TEXT("/Game/Forest/Landscape/LayerInfo"));

	/**
	 * How many PCG components are still generating for this (possibly partitioned) component:
	 * the original plus its local partition components. 0 means generation has finished.
	 */
	UFUNCTION(BlueprintCallable, Category = "ForestHunt|PCG")
	static int32 GetPCGComponentsGenerating(UPCGComponent* Component, int32& OutLocalComponents);

	/** Set the per-spline-point river width (cm) of a water body. Returns false if the counts don't match. */
	/** Shader and asset (texture, mesh) compile jobs still pending. Captures wait for 0. */
	UFUNCTION(BlueprintCallable, Category = "ForestHunt|Profiling")
	static int32 GetPendingCompileJobs();

	/**
	 * The World Partition runtime hash of the editor world (holds the streaming grids: cell size,
	 * loading range). Not reachable from Python otherwise; its Grids property is editable from there.
	 */
	UFUNCTION(BlueprintCallable, Category = "ForestHunt|WorldPartition")
	static UObject* GetWorldPartitionRuntimeHash();

	/**
	 * Text dump of the World Partition runtime partitions (HashSet mode): each partition's main
	 * layer settings and its HLOD setups (which HLOD layers they include, their grid settings).
	 */
	UFUNCTION(BlueprintCallable, Category = "ForestHunt|WorldPartition")
	static FString DescribeRuntimePartitions();

	/**
	 * HashSet mode only builds HLODs for the HLOD layers an HLOD setup lists. Add HLODLayer to
	 * every HLOD setup of every runtime partition (no-op where it's already listed).
	 * MainLoadingRange > 0 also sets the main partitions' loading range (cm). Returns setups changed.
	 */
	UFUNCTION(BlueprintCallable, Category = "ForestHunt|WorldPartition")
	static int32 AddHLODLayerToRuntimePartitions(UObject* HLODLayer, int32 MainLoadingRange = 0);

	/** Keep the editor running at full speed when it isn't the foreground app (this session only, not saved). */
	UFUNCTION(BlueprintCallable, Category = "ForestHunt|Profiling")
	static void SetThrottleWhenNotForeground(bool bThrottle);

	/** Last frame's game thread, render thread and GPU times in milliseconds (as shown by "stat unit"). */
	UFUNCTION(BlueprintCallable, Category = "ForestHunt|Profiling")
	static void GetFrameTimes(float& OutGameMs, float& OutRenderMs, float& OutGpuMs);

	UFUNCTION(BlueprintCallable, Category = "ForestHunt|Water")
	static bool SetRiverWidths(AWaterBody* River, const TArray<float>& Widths);
};
