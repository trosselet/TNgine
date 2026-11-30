// TNgine Editor: the editor on its own, for any scene of the project.
//
//   TNgineEditor [scene] [--scripts <module>] [--no-scripts]
//
//   scene         "Scenes://Level.tscene", a name ("Level") or a disk path (default: Scenes://Untitled.tscene)
//   --scripts     load another built script module from the executable's folder
//   --no-scripts  load none
//
// By default the project's script module (SandboxScripts) is loaded and live coded: saving a
// script rebuilds and reloads it, in edit mode (new fields show in the inspector) and in play mode.
//
// The Assets window opens scenes, creates new ones, places models and applies textures.

#include <Engine/TNgine.h>
#include <Editor/EditorLayer.h>
#include <Platform/OS/PlatformUtils.h>

using namespace TNgine;

namespace
{
	// The module wired by tngine_use_script_module() (EditorApp/CMakeLists.txt), live coded.
	ScriptModuleDesc DefaultScriptModule()
	{
		ScriptModuleDesc desc;
#if defined(TNGINE_SCRIPT_MODULE_NAME)
		desc.Name = TNGINE_SCRIPT_MODULE_NAME;
		desc.Directory = Platform::GetExecutableDirectory().String();
	#if defined(TNGINE_ENABLE_HOT_RELOAD)
		desc.SourceDirectory = TNGINE_SCRIPT_SOURCE_DIR;
		desc.BuildCommand = std::string("\"") + TNGINE_CMAKE_COMMAND + "\" --build \"" + TNGINE_BUILD_DIR + "\" --target " +
			TNGINE_SCRIPT_MODULE_NAME + " --config " + TNGINE_BUILD_CONFIG;
		desc.BuildEnvironmentFile = TNGINE_SCRIPT_BUILD_ENV;
	#endif
#endif
		return desc;
	}

	std::string ScenePathFromArgument(std::string argument)
	{
		if (argument.find("://") == std::string::npos && argument.find_first_of("/\\") == std::string::npos) argument = "Scenes://" + argument;
		if (argument.size() < 7 || argument.compare(argument.size() - 7, 7, ".tscene") != 0) argument += ".tscene";
		return argument;
	}
}

class EditorApp final : public Application
{
public:
	explicit EditorApp(const ApplicationSpecification& spec) : Application(spec)
	{
		EditorSettings settings;
		settings.ScenePath = "Scenes://Untitled.tscene";
		settings.ShowAssets = true;
		settings.PlayOnStart = false;

		settings.Scripts = DefaultScriptModule();

		const std::vector<std::string>& args = spec.CommandLineArgs;
		for (size_t i = 0; i < args.size(); ++i)
		{
			if (args[i] == "--scripts" && i + 1 < args.size())
			{
				const std::string name = args[++i];
				if (name != settings.Scripts.Name)
				{
					settings.Scripts = {};   // another module: loaded as built, no live coding
					settings.Scripts.Name = name;
					settings.Scripts.Directory = Platform::GetExecutableDirectory().String();
				}
			}
			else if (args[i] == "--no-scripts")
			{
				settings.Scripts = {};
			}
			else if (args[i].rfind("--", 0) != 0)
			{
				settings.ScenePath = ScenePathFromArgument(args[i]);
			}
		}

		const size_t slash = settings.ScenePath.find_last_of("/\\");
		settings.SceneName = slash == std::string::npos ? settings.ScenePath : settings.ScenePath.substr(slash + 1);
		settings.SceneName = settings.SceneName.substr(0, settings.SceneName.rfind('.'));

		CLOG_INFO("[Editor] {} | RMB orbit | W/E/R gizmo | Ctrl+S save | Ctrl+P play", settings.ScenePath);
		PushLayer<EditorLayer>(std::move(settings));
	}
};

TNgine::Application* TNgine::CreateApplication(int argc, char** argv)
{
	ApplicationSpecification spec;
	spec.Name = "TNgine Editor";
	spec.Window.Width = 1600;
	spec.Window.Height = 900;
	spec.CommandLineArgs.assign(argv + 1, argv + argc);

	return new EditorApp(spec);
}

#include <Engine/EntryPoint.h>
