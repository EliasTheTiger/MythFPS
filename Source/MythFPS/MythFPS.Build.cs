using UnrealBuildTool;

public class MythFPS : ModuleRules
{
	public MythFPS(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"NavigationSystem",
			"GameplayTasks",
			"PhysicsCore",
			"DeveloperSettings"
		});

		// Menus: input modes, window modes and display settings.
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate",
			"SlateCore",
			"ApplicationCore",
			"AssetRegistry",   // MythVisuals::PropMesh folder lookup
			// Waving cloth of the living-world banners (World/Ambient/MythLifeBanner).
			"ProceduralMeshComponent"
		});
	}
}
