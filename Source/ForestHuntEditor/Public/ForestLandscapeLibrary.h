#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ForestLandscapeLibrary.generated.h"

class ALandscape;
class ALandscapeProxy;
class AWaterBody;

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

	/** Set the per-spline-point river width (cm) of a water body. Returns false if the counts don't match. */
	UFUNCTION(BlueprintCallable, Category = "ForestHunt|Water")
	static bool SetRiverWidths(AWaterBody* River, const TArray<float>& Widths);
};
