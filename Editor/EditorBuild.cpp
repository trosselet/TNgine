#include "EditorLayer.h"

#include <filesystem>
#include <fstream>

#include <nlohmann/json.hpp>

#include <Engine/TNgine.h>
#include <Platform/OS/DynamicLibrary.h>
#include <Platform/OS/PlatformUtils.h>

using namespace TNgine;
namespace fs = std::filesystem;

namespace
{
	fs::path FromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
	std::string ToUtf8(const fs::path& p) { const std::u8string s = p.generic_u8string(); return std::string(s.begin(), s.end()); }

	// Letters, digits, space, - and _: a safe file and folder name.
	std::string SafeName(const std::string& name)
	{
		std::string out;
		for (char c : name)
		{
			const bool ok = std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '-' || c == '_';
			out += ok ? c : '_';
		}
		while (!out.empty() && out.back() == ' ') out.pop_back();
		return out.empty() ? std::string("Game") : out;
	}

	std::string ExecutableName(const std::string& name)
	{
#if defined(_WIN32)
		return name + ".exe";
#else
		return name;
#endif
	}

	bool CopyTree(const fs::path& from, const fs::path& to, std::string& error)
	{
		std::error_code ec;
		fs::create_directories(to, ec);
		fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
		if (ec) error = ToUtf8(from) + ": " + ec.message();
		return !ec;
	}
}

// ------------------------------------------------------------------------------------------------
// Build game: a folder that runs on its own (the player, the content, the scripts, game.json)
// ------------------------------------------------------------------------------------------------

std::string EditorLayer::GetBuildFolder(const std::string& name) const
{
	return ToUtf8(FromUtf8(Platform::GetExecutableDirectory().String()) / "Builds" / SafeName(name));
}

bool EditorLayer::BuildGame(const std::string& gameName, bool run, bool reveal)
{
	const std::string name = SafeName(gameName);
	const fs::path exeDir = FromUtf8(Platform::GetExecutableDirectory().String());
	const fs::path player = exeDir / ExecutableName("TNginePlayer");
	std::error_code ec;
	if (!fs::exists(player, ec))
	{
		m_SceneStatus = "Build: TNginePlayer is not built (build the TNginePlayer target)";
		return false;
	}

	// The game starts on the scene being edited, as saved.
	if (m_Dirty && !SaveScene())
	{
		m_SceneStatus = "Build: the scene could not be saved";
		return false;
	}

	const fs::path out = FromUtf8(GetBuildFolder(name));
	fs::remove_all(out / "Assets", ec);   // nothing stale from an older build
	fs::create_directories(out, ec);
	if (ec)
	{
		m_SceneStatus = "Build: cannot create " + ToUtf8(out);
		return false;
	}

	std::string error;
	// The player, named after the game.
	const fs::path exe = out / ExecutableName(name);
	fs::copy_file(player, exe, fs::copy_options::overwrite_existing, ec);
	if (ec) error = "player: " + ec.message();

	// The script module (when the game has one).
	if (error.empty() && !m_Settings.Scripts.Name.empty())
	{
		const fs::path module = exeDir / Platform::DynamicLibrary::PlatformFileName(m_Settings.Scripts.Name);
		if (fs::exists(module, ec)) fs::copy_file(module, out / module.filename(), fs::copy_options::overwrite_existing, ec);
		if (ec) error = "scripts: " + ec.message();
	}

	// The content: the build's copy (compiled shaders), then the newest files of every content
	// folder (the editor may read them straight from the project).
	if (error.empty()) CopyTree(exeDir / "Assets", out / "Assets", error);
	auto& vfs = FileSystem::VirtualFileSystem::Instance();
	for (const char* root : { "Scenes://", "Prefabs://", "Models://", "Textures://", "Materials://", "Audio://" })
	{
		if (!error.empty()) break;
		const auto source = vfs.ResolveWritePath(FileSystem::Path(root));
		if (!source) continue;
		const fs::path from = FromUtf8(source->String());
		const std::string sub = std::string(root).substr(0, std::string(root).size() - 3);
		if (fs::is_directory(from, ec)) CopyTree(from, out / "Assets" / sub, error);
	}

	// The textures already compressed (they are found by their content): the first start of the game
	// does not spend seconds on it, which small processors feel most.
	if (error.empty() && fs::is_directory(exeDir / "Cache" / "Textures", ec)) CopyTree(exeDir / "Cache" / "Textures", out / "Cache" / "Textures", error);

	// What the player starts with.
	if (error.empty())
	{
		nlohmann::json config;
		config["title"] = gameName.empty() ? name : gameName;
		config["startScene"] = m_Settings.ScenePath;
		config["scripts"] = m_Settings.Scripts.Name;
		config["width"] = 1280;
		config["height"] = 720;
		config["showFps"] = m_BuildShowFps;
		config["quality"] = "auto";
		std::ofstream file(out / "game.json", std::ios::binary | std::ios::trunc);
		file << config.dump(2) << '\n';
		if (!file) error = "cannot write game.json";
	}

	if (!error.empty())
	{
		CLOG_ERROR("[Build] {}", error);
		m_SceneStatus = "Build failed: " + error;
		return false;
	}

	CLOG_INFO("[Build] {} -> {}", m_Settings.ScenePath, ToUtf8(out));
	m_SceneStatus = "Built " + name + " in " + ToUtf8(out);
	if (run) Platform::OpenWithDefaultApp(ToUtf8(exe));
	else if (reveal) Platform::ShowInFileBrowser(ToUtf8(exe));
	return true;
}

void EditorLayer::DrawBuildMenu(UI::Context& ui)
{
	if (!ui.BeginPopup("##build_menu")) return;
	UI::BoxStyle body;
	body.Dir = UI::Direction::Column;
	body.Width = UI::Size::Fixed(340.0f);
	body.Pad = UI::Padding::All(4.0f);
	body.Gap = 6.0f;
	ui.BeginBox({}, body);
	ui.Label("Build game");
	if (m_BuildName.empty()) m_BuildName = m_Settings.SceneName.empty() ? std::string("Game") : m_Settings.SceneName;
	ui.InputText("###build_name", m_BuildName, { .Placeholder = "Game name", .MaxLength = 64 });
	ui.LabelDim("Starts on " + m_Settings.ScenePath + (m_Dirty ? " (saved first)" : ""));
	ui.LabelDim("Into " + GetBuildFolder(m_BuildName));
	ui.Checkbox("Show FPS", m_BuildShowFps);
	ui.BeginRow();
	if (ui.Button("Build###build_go", { .Width = UI::Size::Grow(), .Height = 26.0f }))
	{
		BuildGame(m_BuildName, false);
		ui.CloseCurrentPopup();
	}
	ui.SetTooltip("Write the game folder and show it");
	if (ui.Button("Build and Run###build_run", { .Width = UI::Size::Grow(), .Primary = true, .Height = 26.0f }))
	{
		BuildGame(m_BuildName, true);
		ui.CloseCurrentPopup();
	}
	ui.SetTooltip("Write the game folder and start the game");
	ui.EndRow();
	ui.EndBox();
	ui.EndPopup();
}
