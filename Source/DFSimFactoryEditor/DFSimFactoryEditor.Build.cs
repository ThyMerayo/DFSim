// Copyright Diego Merayo Merayo. All Rights Reserved

using UnrealBuildTool;

// The editor side of the factory's content: the factories that give new items and structures their ids, the commandlet that checks the content and the one that
// makes the base game's assets, with the meshes it draws them with.
public class DFSimFactoryEditor : ModuleRules
{
	public DFSimFactoryEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"DFSimCore",
				"DFSimFactory",
				"DFSimFactoryRuntime",
			}
			);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"AssetRegistry",
				"DeveloperSettings",
				"Landscape",
				"Foliage",
				"DFSimRuntime",
				"MeshDescription",
				"PropertyEditor",
				"RHI",
				"Slate",
				"SlateCore",
				"StaticMeshDescription",
				"ToolMenus",
				"UnrealEd",
			}
			);
	}
}
