using UnrealBuildTool;

public class Killer3K : ModuleRules
{
	public Killer3K(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"CoreUObject",
				"Engine",
				"Slate",
				"SlateCore",
				"InputCore",
				"UnrealEd",
				"LevelEditor",
				"ToolMenus",
				"Projects",
				"HTTP",
				"Json",
				"JsonUtilities",
				"EditorSubsystem",
				"Landscape",
				"LandscapeEditor",
				"Foliage",
				"HTTPServer",
				"ApplicationCore",
				"PythonScriptPlugin",
			"PCG"
			}
		);
	}
}
