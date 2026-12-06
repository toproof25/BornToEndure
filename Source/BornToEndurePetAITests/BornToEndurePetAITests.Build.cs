// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class BornToEndurePetAITests : ModuleRules
{
	public BornToEndurePetAITests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"AIModule",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"GameplayTags",
			"FunctionalTesting",
			"BornToEndure"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"StateTreeEditorModule",
			"PropertyBindingUtils",
			"NavigationSystem",
			"UnrealEd",
			"AssetTools",
			"AssetRegistry",
			"Kismet",
			"ImGui"
		});
	}
}
