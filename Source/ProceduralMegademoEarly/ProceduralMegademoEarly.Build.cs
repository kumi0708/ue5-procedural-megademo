using UnrealBuildTool;

public class ProceduralMegademoEarly : ModuleRules
{
	public ProceduralMegademoEarly(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.Add("Core");
	}
}
