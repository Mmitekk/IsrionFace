// Copyright (c) 2026 Isrion Team. All Rights Reserved.

using UnrealBuildTool;

public class IsrionFaceEditor : ModuleRules
{
	public IsrionFaceEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"InputCore",
				"IsrionFace"
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Slate",
				"SlateCore",
				"ApplicationCore",
				"AppFramework",
				"Json",
				"JsonUtilities",
				"RenderCore",
				"ImageWrapper",
				"UnrealEd",
				"EditorFramework",
				"LevelEditor",
				"ToolWidgets",
				"PropertyEditor",
				"WorkspaceMenuStructure",
				"AssetTools",
				"AssetRegistry",
				"ContentBrowser",
				"EditorStyle",
				"Projects",
				"SkeletalMeshEditor",
				"Persona",
				"ToolMenus",
				"MaterialEditor",
				"Settings"
			}
		);
	}
}
