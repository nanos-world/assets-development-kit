using UnrealBuildTool;

public class NanosWorldADKEditor : ModuleRules
{
	public NanosWorldADKEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Needed by the Public headers, which other editor plugins (e.g. Forge) include
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"Slate",
			"SlateCore",
			"UnrealEd",
			"ToolMenus",
			"DeveloperSettings",
			"AssetRegistry",
			"AssetTools",
			"AssetDefinition",
			"ContentBrowser",
			"ImageWrapper",
			"InputCore",
			"Projects",
			"RenderCore",
			"Settings",
			"Sockets"
		});
	}
}
