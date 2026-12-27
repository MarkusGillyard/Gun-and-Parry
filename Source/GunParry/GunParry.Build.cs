// Copyright 2026-2027 Cinqic. All rights reserved.

using UnrealBuildTool;

public class GunParry : ModuleRules
{
	public GunParry(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Subfolders are included by path from the module root, e.g. "GPCore/GPRules.h".
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput" });

		// RHI: GPU frame time for the debug overlay and frame statistics. AudioMixer: the output limiter. AnimationCore: bending a leg to its foot.
		PrivateDependencyModuleNames.AddRange(new string[] { "RHI", "AnimationCore", "AudioMixer", "ImageWrapper", "AIModule", "NavigationSystem", "Json", "ApplicationCore", "Slate", "SlateCore" });

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("UnrealEd");
		}
	}
}
