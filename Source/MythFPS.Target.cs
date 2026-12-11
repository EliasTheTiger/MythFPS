using UnrealBuildTool;
using System.Collections.Generic;

public class MythFPSTarget : TargetRules
{
	public MythFPSTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("MythFPS");
	}
}
