using UnrealBuildTool;

public class ModTestKit : ModuleRules
{
	public ModTestKit(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;

		PublicDependencyModuleNames.AddRange(new[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"UMG",
			"Slate",
			"SlateCore",
			"InputCore",
			"FactoryGame",
			"SML",
			"DummyHeaders",
			"HTTPServer",
			"Json",
			"JsonUtilities"
		});
	}
}
