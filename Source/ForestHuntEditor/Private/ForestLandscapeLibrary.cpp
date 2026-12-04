#include "ForestLandscapeLibrary.h"

#include "Editor.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeSubsystem.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "LandscapeLayerInfoObject.h"
#include "LandscapeUtils.h"
#include "EditorAssetLibrary.h"
#include "Engine/World.h"
#include "PCGComponent.h"
#include "PCGSubsystem.h"
#include "AssetCompilingManager.h"
#include "Editor/EditorPerformanceSettings.h"
#include "RHI.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"
#include "WaterBodyActor.h"
#include "WorldPartition/WorldPartition.h"
#include "UObject/UnrealType.h"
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

int32 UForestLandscapeLibrary::ImportLandscapeWeightmaps(ALandscape* Landscape, const TArray<FString>& LayerNames, const TArray<FString>& PngPaths,
	const FString& LayerInfoFolder)
{
	ULandscapeInfo* Info = Landscape ? Landscape->GetLandscapeInfo() : nullptr;
	FIntRect Extent;
	if (!Info || !Info->GetLandscapeExtent(Extent) || LayerNames.Num() != PngPaths.Num())
	{
		UE_LOG(LogForestLandscape, Error, TEXT("ImportLandscapeWeightmaps: bad landscape or argument counts"));
		return 0;
	}
	const int32 SizeX = Extent.Width() + 1;
	const int32 SizeY = Extent.Height() + 1;

	// Load every PNG first so a bad file doesn't leave the landscape half-painted.
	TArray<FImage> Images;
	Images.SetNum(LayerNames.Num());
	for (int32 i = 0; i < LayerNames.Num(); ++i)
	{
		if (!FImageUtils::LoadImage(*PngPaths[i], Images[i]) || Images[i].SizeX != SizeX || Images[i].SizeY != SizeY)
		{
			UE_LOG(LogForestLandscape, Error, TEXT("Weightmap %s missing or not %dx%d"), *PngPaths[i], SizeX, SizeY);
			return 0;
		}
		Images[i].ChangeFormat(ERawImageFormat::G8, EGammaSpace::Linear);
	}

	// Layer info assets and target layers
	TArray<ULandscapeLayerInfoObject*> LayerInfos;
	for (const FString& Name : LayerNames)
	{
		const FString AssetPath = LayerInfoFolder / (TEXT("LI_") + Name);
		ULandscapeLayerInfoObject* LayerInfo = Cast<ULandscapeLayerInfoObject>(UEditorAssetLibrary::LoadAsset(AssetPath));
		if (!LayerInfo)
		{
			LayerInfo = UE::Landscape::CreateTargetLayerInfo(FName(*Name), LayerInfoFolder, TEXT("LI_") + Name);
		}
		if (!Landscape->GetTargetLayers().Contains(FName(*Name)))
		{
			Landscape->AddTargetLayer(FName(*Name), FLandscapeTargetLayerSettings(LayerInfo));
		}
		LayerInfos.Add(LayerInfo);
	}
	Info->UpdateLayerInfoMap(Landscape);
	for (int32 i = 0; i < LayerNames.Num(); ++i)
	{
		const int32 Index = Info->GetLayerInfoIndex(FName(*LayerNames[i]));
		if (Index != INDEX_NONE)
		{
			Info->Layers[Index].LayerInfoObj = LayerInfos[i];
		}
	}

	// Write the weights into the first edit layer
	const ULandscapeEditLayerBase* EditLayer = Landscape->GetEditLayerConst(0);
	const FGuid EditLayerGuid = EditLayer ? EditLayer->GetGuid() : FGuid();
	{
		FScopedSetLandscapeEditingLayer Scope(Landscape, EditLayerGuid, [Landscape] { Landscape->RequestLayersContentUpdateForceAll(); });
		FLandscapeEditDataInterface Edit(Info);
		for (int32 i = 0; i < LayerNames.Num(); ++i)
		{
			Edit.SetAlphaData(LayerInfos[i], Extent.Min.X, Extent.Min.Y, Extent.Max.X, Extent.Max.Y, Images[i].RawData.GetData(), 0);
			UE_LOG(LogForestLandscape, Log, TEXT("Weightmap %s written"), *LayerNames[i]);
		}
		Edit.Flush();
	}
	Landscape->ForceLayersFullUpdate();
	return LayerNames.Num();
}

int32 UForestLandscapeLibrary::GetPCGComponentsGenerating(UPCGComponent* Component, int32& OutLocalComponents)
{
	OutLocalComponents = 0;
	if (!Component)
	{
		return 0;
	}
	int32 Generating = Component->IsGenerating() ? 1 : 0;
	if (UPCGSubsystem* Subsystem = UPCGSubsystem::GetInstance(Component->GetWorld()))
	{
		Subsystem->ForAllRegisteredLocalComponents(Component, [&Generating, &OutLocalComponents](UPCGComponent* Local)
		{
			++OutLocalComponents;
			Generating += Local->IsGenerating() ? 1 : 0;
		});
	}
	return Generating;
}

int32 UForestLandscapeLibrary::GetPendingCompileJobs()
{
	int32 Jobs = FAssetCompilingManager::Get().GetNumRemainingAssets();
	if (GShaderCompilingManager)
	{
		Jobs += GShaderCompilingManager->GetNumRemainingJobs();
	}
	return Jobs;
}

void UForestLandscapeLibrary::GetFrameTimes(float& OutGameMs, float& OutRenderMs, float& OutGpuMs)
{
	OutGameMs = FPlatformTime::ToMilliseconds(GGameThreadTime);
	OutRenderMs = FPlatformTime::ToMilliseconds(GRenderThreadTime);
	OutGpuMs = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
}

void UForestLandscapeLibrary::SetThrottleWhenNotForeground(bool bThrottle)
{
	GetMutableDefault<UEditorPerformanceSettings>()->bThrottleCPUWhenNotForeground = bThrottle;
}

UObject* UForestLandscapeLibrary::GetWorldPartitionRuntimeHash()
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	UWorldPartition* WorldPartition = World ? World->GetWorldPartition() : nullptr;
	if (!WorldPartition)
	{
		return nullptr;
	}
	// RuntimeHash has no Blueprint/Python access, so read it through reflection.
	const FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(UWorldPartition::StaticClass(), TEXT("RuntimeHash"));
	return Property ? Property->GetObjectPropertyValue_InContainer(WorldPartition) : nullptr;
}

namespace ForestHuntWP
{
	// The HashSet's runtime partitions are private, so walk them through reflection:
	// RuntimePartitions (TArray<FRuntimePartitionDesc>) -> MainLayer, HLODSetups -> HLODLayers, PartitionLayer.
	static FString ObjectSettings(const UObject* Object)
	{
		if (!Object)
		{
			return TEXT("None");
		}
		FString Out = Object->GetClass()->GetName() + TEXT("(");
		for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It)
		{
			if (It->HasAnyPropertyFlags(CPF_Edit) || It->GetFName() == TEXT("HLODIndex"))
			{
				FString Value;
				It->ExportTextItem_Direct(Value, It->ContainerPtrToValuePtr<void>(Object), nullptr, nullptr, PPF_None);
				Out += It->GetName() + TEXT("=") + Value + TEXT(" ");
			}
		}
		return Out.TrimEnd() + TEXT(")");
	}

	template <typename Fn>
	static bool ForEachPartition(UObject* Hash, Fn&& Callback)
	{
		FArrayProperty* PartitionsProp = Hash ? FindFProperty<FArrayProperty>(Hash->GetClass(), TEXT("RuntimePartitions")) : nullptr;
		FStructProperty* DescProp = PartitionsProp ? CastField<FStructProperty>(PartitionsProp->Inner) : nullptr;
		if (!DescProp)
		{
			return false;
		}
		FScriptArrayHelper Partitions(PartitionsProp, PartitionsProp->ContainerPtrToValuePtr<void>(Hash));
		for (int32 i = 0; i < Partitions.Num(); ++i)
		{
			Callback(DescProp->Struct, Partitions.GetRawPtr(i));
		}
		return true;
	}
}

FString UForestLandscapeLibrary::DescribeRuntimePartitions()
{
	using namespace ForestHuntWP;
	UObject* Hash = GetWorldPartitionRuntimeHash();
	FString Out = FString::Printf(TEXT("Runtime hash: %s\n"), Hash ? *Hash->GetClass()->GetName() : TEXT("None"));
	const bool bOk = ForEachPartition(Hash, [&Out](UScriptStruct* DescStruct, void* Desc)
	{
		FNameProperty* NameProp = FindFProperty<FNameProperty>(DescStruct, TEXT("Name"));
		FObjectPropertyBase* MainProp = FindFProperty<FObjectPropertyBase>(DescStruct, TEXT("MainLayer"));
		FArrayProperty* SetupsProp = FindFProperty<FArrayProperty>(DescStruct, TEXT("HLODSetups"));
		Out += FString::Printf(TEXT("Partition %s main %s\n"), NameProp ? *NameProp->GetPropertyValue_InContainer(Desc).ToString() : TEXT("?"),
			MainProp ? *ObjectSettings(MainProp->GetObjectPropertyValue_InContainer(Desc)) : TEXT("?"));
		FStructProperty* SetupProp = SetupsProp ? CastField<FStructProperty>(SetupsProp->Inner) : nullptr;
		if (!SetupProp)
		{
			return;
		}
		FScriptArrayHelper Setups(SetupsProp, SetupsProp->ContainerPtrToValuePtr<void>(Desc));
		for (int32 i = 0; i < Setups.Num(); ++i)
		{
			void* Setup = Setups.GetRawPtr(i);
			FString Layers;
			if (FArrayProperty* LayersProp = FindFProperty<FArrayProperty>(SetupProp->Struct, TEXT("HLODLayers")))
			{
				LayersProp->ExportTextItem_Direct(Layers, LayersProp->ContainerPtrToValuePtr<void>(Setup), nullptr, nullptr, PPF_None);
			}
			FNameProperty* SetupName = FindFProperty<FNameProperty>(SetupProp->Struct, TEXT("Name"));
			FObjectPropertyBase* PartProp = FindFProperty<FObjectPropertyBase>(SetupProp->Struct, TEXT("PartitionLayer"));
			Out += FString::Printf(TEXT("  HLOD setup %s layers %s partition %s\n"),
				SetupName ? *SetupName->GetPropertyValue_InContainer(Setup).ToString() : TEXT("?"), *Layers,
				PartProp ? *ObjectSettings(PartProp->GetObjectPropertyValue_InContainer(Setup)) : TEXT("?"));
		}
	});
	return bOk ? Out : Out + TEXT("(not a HashSet: no RuntimePartitions)");
}

int32 UForestLandscapeLibrary::AddHLODLayerToRuntimePartitions(UObject* HLODLayer, int32 MainLoadingRange)
{
	using namespace ForestHuntWP;
	UObject* Hash = GetWorldPartitionRuntimeHash();
	if (!Hash || !HLODLayer)
	{
		return 0;
	}
	Hash->Modify();
	int32 Changed = 0;
	ForEachPartition(Hash, [&](UScriptStruct* DescStruct, void* Desc)
	{
		if (MainLoadingRange > 0)
		{
			FObjectPropertyBase* MainProp = FindFProperty<FObjectPropertyBase>(DescStruct, TEXT("MainLayer"));
			UObject* Main = MainProp ? MainProp->GetObjectPropertyValue_InContainer(Desc) : nullptr;
			if (FIntProperty* Range = Main ? FindFProperty<FIntProperty>(Main->GetClass(), TEXT("LoadingRange")) : nullptr)
			{
				Main->Modify();
				Range->SetPropertyValue_InContainer(Main, MainLoadingRange);
			}
		}
		FArrayProperty* SetupsProp = FindFProperty<FArrayProperty>(DescStruct, TEXT("HLODSetups"));
		FStructProperty* SetupProp = SetupsProp ? CastField<FStructProperty>(SetupsProp->Inner) : nullptr;
		FArrayProperty* LayersProp = SetupProp ? FindFProperty<FArrayProperty>(SetupProp->Struct, TEXT("HLODLayers")) : nullptr;
		FObjectPropertyBase* LayerProp = LayersProp ? CastField<FObjectPropertyBase>(LayersProp->Inner) : nullptr;
		if (!LayerProp)
		{
			return;
		}
		FScriptArrayHelper Setups(SetupsProp, SetupsProp->ContainerPtrToValuePtr<void>(Desc));
		for (int32 i = 0; i < Setups.Num(); ++i)
		{
			FScriptArrayHelper Layers(LayersProp, LayersProp->ContainerPtrToValuePtr<void>(Setups.GetRawPtr(i)));
			bool bListed = false;
			for (int32 j = 0; j < Layers.Num() && !bListed; ++j)
			{
				bListed = LayerProp->GetObjectPropertyValue(Layers.GetRawPtr(j)) == HLODLayer;
			}
			if (!bListed)
			{
				LayerProp->SetObjectPropertyValue(Layers.GetRawPtr(Layers.AddValue()), HLODLayer);
				++Changed;
			}
		}
	});
	Hash->MarkPackageDirty();
	return Changed;
}
