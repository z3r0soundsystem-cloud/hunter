#include "ForestLandscapeLibrary.h"

#include "Editor.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeSubsystem.h"
#include "Engine/World.h"
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"
#include "WaterSplineMetadata.h"

DEFINE_LOG_CATEGORY_STATIC(LogForestLandscape, Log, All);

ALandscape* UForestLandscapeLibrary::ImportForestLandscape(const FString& HeightmapPath, FVector Location, FVector Scale,
	int32 SectionQuads, int32 SectionsPerComponent, int32 ComponentsPerSide, int32 GridSize)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World)
	{
		UE_LOG(LogForestLandscape, Error, TEXT("No editor world"));
		return nullptr;
	}

	const int32 QuadsPerComponent = SectionQuads * SectionsPerComponent;
	const int32 Size = ComponentsPerSide * QuadsPerComponent + 1;

	FImage Image;
	if (!FImageUtils::LoadImage(*HeightmapPath, Image))
	{
		UE_LOG(LogForestLandscape, Error, TEXT("Could not read heightmap %s"), *HeightmapPath);
		return nullptr;
	}
	if (Image.SizeX != Size || Image.SizeY != Size)
	{
		UE_LOG(LogForestLandscape, Error, TEXT("Heightmap is %dx%d, expected %dx%d"), Image.SizeX, Image.SizeY, Size, Size);
		return nullptr;
	}
	if (Image.Format != ERawImageFormat::G16)
	{
		Image.ChangeFormat(ERawImageFormat::G16, EGammaSpace::Linear);
	}

	TArray<uint16> HeightData;
	HeightData.Append(reinterpret_cast<const uint16*>(Image.RawData.GetData()), Size * Size);

	TMap<FGuid, TArray<uint16>> HeightDataPerLayers;
	HeightDataPerLayers.Add(FGuid(), MoveTemp(HeightData));
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayerDataPerLayers;
	MaterialLayerDataPerLayers.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());

	// Same centring as the New Landscape tool: Location is the middle of the landscape.
	const FVector Offset = FTransform(FRotator::ZeroRotator, FVector::ZeroVector, Scale)
		.TransformVector(FVector(-ComponentsPerSide * QuadsPerComponent / 2.0, -ComponentsPerSide * QuadsPerComponent / 2.0, 0.0));

	ALandscape* Landscape = World->SpawnActor<ALandscape>(Location + Offset, FRotator::ZeroRotator);
	Landscape->SetActorRelativeScale3D(Scale);
	Landscape->StaticLightingLOD = FMath::DivideAndRoundUp(FMath::CeilLogTwo((Size * Size) / (2048 * 2048) + 1), (uint32)2);

	Landscape->Import(FGuid::NewGuid(), 0, 0, Size - 1, Size - 1, SectionsPerComponent, SectionQuads, HeightDataPerLayers,
		*HeightmapPath, MaterialLayerDataPerLayers, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());

	ULandscapeInfo* LandscapeInfo = Landscape->GetLandscapeInfo();
	check(LandscapeInfo);
	Landscape->SetActorLabel(TEXT("Landscape"));
	LandscapeInfo->UpdateLayerInfoMap(Landscape);

	if (ULandscapeSubsystem* LandscapeSubsystem = World->GetSubsystem<ULandscapeSubsystem>())
	{
		if (LandscapeSubsystem->IsGridBased())
		{
			LandscapeSubsystem->ChangeGridSize(LandscapeInfo, GridSize);
		}
	}

	UE_LOG(LogForestLandscape, Log, TEXT("Imported %dx%d landscape at %s"), Size, Size, *Landscape->GetActorLocation().ToString());
	return Landscape;
}

double UForestLandscapeLibrary::GetLandscapeHeightAt(ALandscapeProxy* Landscape, FVector Location)
{
	if (!Landscape)
	{
		return -1e9;
	}
	if (ULandscapeInfo* Info = Landscape->GetLandscapeInfo())
	{
		TOptional<float> Height;
		Info->ForEachLandscapeProxy([&Height, &Location](ALandscapeProxy* Proxy)
		{
			Height = Proxy->GetHeightAtLocation(Location);
			return !Height.IsSet();
		});
		if (Height.IsSet())
		{
			return Height.GetValue();
		}
	}
	return -1e9;
}

FIntPoint UForestLandscapeLibrary::GetLandscapeResolution(ALandscapeProxy* Landscape)
{
	FIntRect Extent;
	if (Landscape && Landscape->GetLandscapeInfo() && Landscape->GetLandscapeInfo()->GetLandscapeExtent(Extent))
	{
		return FIntPoint(Extent.Width() + 1, Extent.Height() + 1);
	}
	return FIntPoint::ZeroValue;
}

bool UForestLandscapeLibrary::SetRiverWidths(AWaterBody* River, const TArray<float>& Widths)
{
	UWaterBodyComponent* Component = River ? River->GetWaterBodyComponent() : nullptr;
	UWaterSplineMetadata* Metadata = Component ? Component->GetWaterSplineMetadata() : nullptr;
	if (!Metadata || Metadata->RiverWidth.Points.Num() != Widths.Num())
	{
		UE_LOG(LogForestLandscape, Error, TEXT("SetRiverWidths: %d widths for %d spline points"), Widths.Num(),
			Metadata ? Metadata->RiverWidth.Points.Num() : -1);
		return false;
	}

	Metadata->Modify();
	for (int32 i = 0; i < Widths.Num(); ++i)
	{
		Metadata->RiverWidth.Points[i].OutVal = Widths[i];
	}

	Component->UpdateAll(FOnWaterBodyChangedParams());
	return true;
}
