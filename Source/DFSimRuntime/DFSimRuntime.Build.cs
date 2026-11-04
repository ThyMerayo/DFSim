// Copyright Diego Merayo Merayo. All Rights Reserved

using UnrealBuildTool;

// The Unreal side of DFSim: drives the deterministic core from the game's frames and connects it to a transport.
// Floats and engine types are fine here; only DFSimCore must stay deterministic.
public class DFSimRuntime : ModuleRules
{
	public DFSimRuntime(ReadOnlyTargetRules Target) : base(Target)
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
			}
			);

		// The key names the view's mouse and keyboard input look for
		PrivateDependencyModuleNames.Add("InputCore");
	}
}
