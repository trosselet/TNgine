// TNginePlayer: plays a scene as a game, without the editor. This is what the editor's
// "Build game" ships, next to the content, the script module and a game.json:
//
//   { "title": "My Game", "startScene": "Scenes://Level1.tscene", "scripts": "SandboxScripts",
//     "width": 1280, "height": 720, "showFps": false }
//
//   TNginePlayer [scene] [--scripts <module>] [--fps]     (the command line wins over game.json)

#include <fstream>

#include <nlohmann/json.hpp>

#include <Engine/GameLayer.h>
#include <Engine/TNgine.h>
#include <Platform/OS/PlatformUtils.h>

using namespace TNgine;

namespace
{
	struct PlayerConfig
	{
		std::string Title = "TNgine Game";
		GameSettings Game;
		uint32 Width = 1280, Height = 720;
	};

	PlayerConfig ReadConfig(const std::vector<std::string>& args)
	{
		PlayerConfig config;
		const std::string directory = Platform::GetExecutableDirectory().String();
#if defined(TNGINE_DEFAULT_SCRIPT_MODULE)
		config.Game.Scripts.Name = TNGINE_DEFAULT_SCRIPT_MODULE;
#endif
		std::ifstream file(std::filesystem::path(std::u8string(directory.begin(), directory.end())) / "game.json");
		if (file)
		{
			try
			{
				const nlohmann::json json = nlohmann::json::parse(file);
				config.Title = json.value("title", config.Title);
				config.Game.StartScene = json.value("startScene", config.Game.StartScene);
				config.Game.Scripts.Name = json.value("scripts", config.Game.Scripts.Name);
				config.Game.ShowFps = json.value("showFps", false);
				config.Width = json.value("width", config.Width);
				config.Height = json.value("height", config.Height);
			}
			catch (const std::exception& e)
			{
				CLOG_ERROR("[Player] game.json: {}", e.what());
			}
		}
		for (size_t i = 0; i < args.size(); ++i)
		{
			if (args[i] == "--scripts" && i + 1 < args.size()) config.Game.Scripts.Name = args[++i];
			else if (args[i] == "--fps") config.Game.ShowFps = true;
			else if (args[i].rfind("--", 0) != 0) config.Game.StartScene = args[i];
		}
		config.Game.Scripts.Directory = directory;   // shipped next to the executable, no live coding
		return config;
	}

	class PlayerApp final : public Application
	{
	public:
		PlayerApp(const ApplicationSpecification& spec, GameSettings game) : Application(spec)
		{
			PushLayer<GameLayer>(std::move(game));
		}
	};
}

TNgine::Application* TNgine::CreateApplication(int argc, char** argv)
{
	const std::vector<std::string> args(argv + 1, argv + argc);
	PlayerConfig config = ReadConfig(args);

	ApplicationSpecification spec;
	spec.Name = config.Title;
	spec.Window.Title = config.Title;
	spec.Window.Width = config.Width;
	spec.Window.Height = config.Height;
	spec.EnableImGui = false;
	spec.EnableHotReload = false;
	spec.CommandLineArgs = args;
	return new PlayerApp(spec, std::move(config.Game));
}

#include <Engine/EntryPoint.h>
