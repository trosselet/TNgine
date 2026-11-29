// TNgine Editor: the editor on its own, for any scene of the project.
//
//   TNgineEditor [scene] [--scripts <module>]
//
//   scene      "Scenes://Level.tscene", a name ("Level") or a disk path (default: Scenes://Untitled.tscene)
//   --scripts  load a built script module from the executable's folder (e.g. SandboxScripts)
//              so scripted entities run in play mode (no live coding here)
//
// The Assets window opens scenes, creates new ones, places models and applies textures.

#include <Engine/TNgine.h>
#include <Editor/EditorLayer.h>
#include <Platform/OS/PlatformUtils.h>

using namespace TNgine;

namespace
{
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

		const std::vector<std::string>& args = spec.CommandLineArgs;
		for (size_t i = 0; i < args.size(); ++i)
		{
			if (args[i] == "--scripts" && i + 1 < args.size())
			{
				settings.Scripts.Name = args[++i];
				settings.Scripts.Directory = Platform::GetExecutableDirectory().String();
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
