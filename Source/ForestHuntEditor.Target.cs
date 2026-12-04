using UnrealBuildTool;

public class ForestHuntEditorTarget : TargetRules
{
	public ForestHuntEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "ForestHunt", "ForestHuntEditor" });
	}
}
