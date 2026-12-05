using UnrealBuildTool;

public class ForestHunt : ModuleRules
{
	public ForestHunt(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "AIModule", "ApplicationCore", "RenderCore", "RHI"
		});
	}
}
