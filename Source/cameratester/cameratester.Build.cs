// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;

public class cameratester : ModuleRules
{
	public cameratester(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
    
		PublicDependencyModuleNames.AddRange(new string[] { 
			"Core", 
			"CoreUObject", 
			"Engine", 
			"InputCore",
			"MediaIOCore",      // For NDI support
			"MediaAssets"       // For NDI support
		});

		PrivateDependencyModuleNames.AddRange(new string[] { 
			"Slate", 
			"SlateCore" 
		});

		// Editor-only dependencies for asset creation
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"UnrealEd",
				"AssetRegistry",
				"MediaIOEditor"  // Editor support for NDI
			});
		}
	}
}