// Copyright Diego Merayo Merayo. All Rights Reserved

using UnrealBuildTool;

// The editor side of the factory's content: the commandlet that makes the base game's assets, and the place for the tools designers author content with.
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
			}
			);
	}
}
