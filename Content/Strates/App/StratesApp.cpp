// Strates: the executable. Opens the window with TNgine and plays the scene Assets/Scenes/Monde.tscene,
// whose scripts (Scripts/) are the game.
//
//   Strates [--world=Name] [--worlds=Folder] [--seed=123] [--view=5] [--threads=2] [--fps] [--tour=30] [--photo=5] [--parade] [--elites] [--storm] [--omen=1] [--silent] [--measure=30]
//           (and the engine's own: --novsync, --validation...)

#include <cstdlib>
#include <filesystem>

#include <Engine/TNgine.h>
#include <Platform/FileSystem/FileProvider/DiskFileProvider.h>
#include <Platform/FileWatcher/FileWatcher.h>
#include <Platform/OS/PlatformUtils.h>

#include "StratesLayer.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

using namespace TNgine;

namespace
{
	// "--name=value" -> value; empty when it is not there.
	std::string Option(const std::vector<std::string>& args, const std::string& name, const std::string& older = {})
	{
		for (const std::string& arg : args)
			if (arg.rfind("--" + name + "=", 0) == 0) return arg.substr(name.size() + 3);
		return older.empty() ? std::string() : Option(args, older);
	}

	class StratesApp final : public Application
	{
	public:
		explicit StratesApp(const ApplicationSpecification& spec) : Application(spec)
		{
			if (!IsValid()) return;
			ComeFirst();
			MountAssets(spec.EnableHotReload);

			const std::vector<std::string>& args = spec.CommandLineArgs;
			GameSettings settings;
			settings.StartScene = "Strates://Scenes/Monde.tscene";
			settings.Scripts.Name = TNGINE_SCRIPT_MODULE_NAME;
			settings.Scripts.Directory = Platform::GetExecutableDirectory().String();
			settings.ShowFps = std::find(args.begin(), args.end(), "--fps") != args.end();

			Strates::GameOptions options;
			if (const std::string value = Option(args, "world", "monde"); !value.empty()) options.World = value;   // without it: the main menu
			if (const std::string value = Option(args, "worlds"); !value.empty()) options.Worlds = value;
			if (const std::string value = Option(args, "seed", "graine"); !value.empty()) options.Seed = std::uint32_t(std::strtoul(value.c_str(), nullptr, 10));
			if (const std::string value = Option(args, "view", "vue"); !value.empty()) options.ViewDistance = std::clamp(std::atoi(value.c_str()), 2, 12);
			if (const std::string value = Option(args, "threads", "fils"); !value.empty()) options.Threads = std::clamp(std::atoi(value.c_str()), 1, 8);
			const float tour = float(std::atof(Option(args, "tour").c_str()));
			options.Tour = tour > 0.0f;
			if (options.Tour && options.World.empty()) options.World = "Tour";
			const float measure = float(std::atof(Option(args, "measure").c_str()));   // like a tour, but someone plays
			options.Silent = std::find(args.begin(), args.end(), "--silent") != args.end();
			options.Storm = std::find(args.begin(), args.end(), "--storm") != args.end();
			options.Omen = std::clamp(std::atoi(Option(args, "omen").c_str()), 0, 2);
			options.Elites = std::find(args.begin(), args.end(), "--elites") != args.end();
			options.Parade = std::find(args.begin(), args.end(), "--parade") != args.end();
			PushLayer<Strates::StratesLayer>(std::move(settings), std::move(options), std::max(tour, measure), float(std::atof(Option(args, "photo").c_str())));
		}

	private:
		// The thread of the frames goes before the background work of other programs: without this, one of
		// them may hold it for 20 ms, a whole missed frame.
		static void ComeFirst()
		{
#ifdef _WIN32
			SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
#endif
		}

		// "Strates://": the game's own assets, from the sources while developing, else next to the executable.
		static void MountAssets(bool live)
		{
			auto& files = FileSystem::VirtualFileSystem::Instance();
			const std::filesystem::path shipped = std::filesystem::path(Platform::GetExecutableDirectory().String()) / "StratesAssets";
			if (std::filesystem::is_directory(shipped)) files.Mount("Strates://", std::make_shared<FileSystem::DiskFileProvider>(FileSystem::Path(shipped.generic_string() + "/")));
			if (live && std::filesystem::is_directory(STRATES_ASSETS_DIR))
			{
				files.Mount("Strates://", std::make_shared<FileSystem::DiskFileProvider>(FileSystem::Path(std::string(STRATES_ASSETS_DIR) + "/")));
				FileSystem::FileWatcher::Instance().Watch(FileSystem::Path(STRATES_ASSETS_DIR));   // shaders reload when saved
			}
		}
	};
}

TNgine::Application* TNgine::CreateApplication(int argc, char** argv)
{
	ApplicationSpecification spec;
	spec.Name = "Strates";
	spec.Window.Title = "Strates";
	spec.Window.Width = 1280;
	spec.Window.Height = 720;
	spec.CommandLineArgs.assign(argv + 1, argv + argc);
	return new StratesApp(spec);
}

#include <Engine/EntryPoint.h>
