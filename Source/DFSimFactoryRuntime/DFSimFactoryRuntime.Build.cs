// Copyright Diego Merayo Merayo. All Rights Reserved

using UnrealBuildTool;

// The Unreal side of the factory game: draws the factory simulation, turns the mouse and keyboard into its commands, plays it with a bot and
// hosts it for the playtest and smoke runs. It builds on DFSimRuntime, which knows nothing about any one game.
// Floats and engine types are fine here; only DFSimCore and DFSimFactory must stay deterministic.
public class DFSimFactoryRuntime : ModuleRules
{
	public DFSimFactoryRuntime(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"AssetRegistry",
				"DFSimCore",
				"DFSimFactory",
				"DFSimRuntime",
			}
			);

		// The key names the view's mouse and keyboard input look for, and the host screen
		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"InputCore",
				"PakFile",
				"Projects",
				"Slate",
				"SlateCore",
			}
			);

		// The reader of a package's header, which the check of an art package uses, is an internal header of the asset registry
		PrivateIncludePaths.Add(System.IO.Path.Combine(GetModuleDirectory("AssetRegistry"), "Internal"));

		// The registry of a pack's ids is read by the editor, which validates the assets with it; a game has the ids in the assets
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(
				new string[]
				{
					"Json",
				}
				);
		}
	}
}
