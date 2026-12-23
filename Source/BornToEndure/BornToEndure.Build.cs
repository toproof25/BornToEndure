// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class BornToEndure : ModuleRules
{
	public BornToEndure(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicIncludePaths.Add(ModuleDirectory);

        PublicDependencyModuleNames.AddRange(new string[] { 
			"Core", 
			"CoreUObject", 
			"Engine", 
			"InputCore", 
			"EnhancedInput",
            "Niagara",
            "NavigationSystem",
			"AIModule",
			"StateTreeModule",
			"GameplayTags",
            "ImGui" 
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"GameplayStateTreeModule",
			"Slate",
			"SlateCore"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
