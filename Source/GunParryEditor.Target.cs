// Copyright 2026-2027 Cinqic. All rights reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class GunParryEditorTarget : TargetRules
{
	public GunParryEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("GunParry");
	}
}
