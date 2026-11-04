// Copyright Diego Merayo Merayo. All Rights Reserved

using UnrealBuildTool;

// The Unreal side of DFSim that any game on it needs: drives a deterministic simulation from the game's frames and connects it to a transport.
// It knows no game; DFSimFactoryRuntime is the factory's. Floats and engine types are fine here; only DFSimCore must stay deterministic.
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
			}
			);
	}
}
