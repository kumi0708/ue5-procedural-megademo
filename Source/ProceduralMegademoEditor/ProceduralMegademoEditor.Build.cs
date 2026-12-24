using UnrealBuildTool;

public class ProceduralMegademoEditor : ModuleRules
{
	public ProceduralMegademoEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
		PrivateDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "UnrealEd", "MaterialEditor", "AssetRegistry",
			"MeshDescription", "StaticMeshDescription", "ProceduralMegademo", "Chaos", "ChaosCore", "PhysicsCore"
		});
	}
}
