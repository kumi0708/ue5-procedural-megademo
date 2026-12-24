using UnrealBuildTool;

public class ProceduralMegademo : ModuleRules
{
	public ProceduralMegademo(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "RenderCore", "RHI", "ProceduralMeshComponent", "Slate", "SlateCore"
		});
	}
}
