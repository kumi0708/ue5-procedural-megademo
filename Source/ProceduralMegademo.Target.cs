using UnrealBuildTool;

public class ProceduralMegademoTarget : TargetRules
{
	public ProceduralMegademoTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "ProceduralMegademoEarly", "ProceduralMegademo" });
	}
}
