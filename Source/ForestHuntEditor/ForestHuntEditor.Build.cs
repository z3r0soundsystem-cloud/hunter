using UnrealBuildTool;

public class ForestHuntEditor : ModuleRules
{
	public ForestHuntEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "Landscape"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd", "ImageCore", "Water", "EditorScriptingUtilities", "AssetRegistry", "Foliage", "PCG", "RHI", "RenderCore"
		});
	}
}
