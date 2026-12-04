using System.IO;
using UnrealBuildTool;

public class JoyConInput : ModuleRules
{
	public JoyConInput(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new[] { "ApplicationCore", "InputCore", "InputDevice", "Slate", "SlateCore" });

		// The controller library shared with Joy Con HUB. unreal/build_plugin.ps1 puts it here.
		string Library = Path.Combine(PluginDirectory, "Source", "ThirdParty", "JoyConCore");
		PrivateIncludePaths.Add(Path.Combine(Library, "include"));
		PublicAdditionalLibraries.Add(Path.Combine(Library, "Win64", "JoyConCore.lib"));
		PublicSystemLibraries.Add("runtimeobject.lib"); // Windows Bluetooth
	}
}
