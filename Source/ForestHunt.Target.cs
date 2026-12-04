using UnrealBuildTool;

public class ForestHuntTarget : TargetRules
{
	public ForestHuntTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("ForestHunt");
	}
}
