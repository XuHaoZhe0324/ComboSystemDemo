// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;

public class GameAnimationSampleEditor : ModuleRules
{
	public GameAnimationSampleEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// 动画蓝图在编辑器中引用图节点，烘焙后仅保留运行时 FAnimNode。
		OverridePackageType = PackageOverrideType.GameUncookedOnly;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameAnimationSample"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"ApplicationCore",
			"AdvancedPreviewScene",
			"AnimGraph",
			"BlueprintGraph",
			"ContentBrowser",
			"ClassViewer",
			"AssetTools",
			"EditorFramework",
			"GraphEditor",
			"GameplayAbilities",
			"GameplayTags",
			"ImGui",
			"InputCore",
			"LevelEditor",
			"PropertyEditor",
			"Slate",
			"SlateCore",
			"ToolMenus",
			"UnrealEd"
		});
	}
}
