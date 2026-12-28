#include "WorldList.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>

namespace Strates
{
	namespace
	{
		namespace fs = std::filesystem;
		fs::path PathOf(const std::string& utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }
		std::string TextOf(const fs::path& path) { const std::u8string text = path.u8string(); return { text.begin(), text.end() }; }
		constexpr const char* kState = "partie.txt";
	}

	WorldList::WorldList(const std::string& folder) : m_Folder(PathOf(folder)) {}

	std::vector<WorldList::World> WorldList::All() const
	{
		std::vector<World> out;
		std::error_code error;
		for (const fs::directory_entry& entry : fs::directory_iterator(m_Folder, error))
		{
			std::ifstream state(entry.path() / kState);
			if (!state) continue;
			World world;
			world.Name = TextOf(entry.path().filename());
			for (std::string line; std::getline(state, line);)
			{
				if (line.rfind("graine=", 0) == 0) world.Seed = std::uint32_t(std::strtoul(line.c_str() + 7, nullptr, 10));
				if (line.rfind("heure=", 0) == 0) if (const std::size_t at = line.find(' '); at != std::string::npos) world.Day = std::max(1, std::atoi(line.c_str() + at));
			}
			world.Played = fs::last_write_time(entry.path() / kState, error);
			world.DaysAgo = std::max(0, int(std::chrono::duration_cast<std::chrono::hours>(fs::file_time_type::clock::now() - world.Played).count() / 24));
			out.push_back(std::move(world));
		}
		std::sort(out.begin(), out.end(), [](const World& a, const World& b) { return a.Played > b.Played; });
		return out;
	}

	std::string WorldList::Cleaned(const std::string& name)
	{
		std::string out;
		for (const char letter : name)
			if (static_cast<unsigned char>(letter) >= 32 && letter != 127 && std::string("<>:\"/\\|?*").find(letter) == std::string::npos) out += letter;
		while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
		out.erase(0, out.find_first_not_of(' ') == std::string::npos ? out.size() : out.find_first_not_of(' '));
		std::string upper = out.substr(0, out.find('.'));
		for (char& letter : upper) if (letter >= 'a' && letter <= 'z') letter = char(letter - 'a' + 'A');
		static const std::array<const char*, 4> kept = { "CON", "PRN", "AUX", "NUL" };   // names Windows keeps for itself
		const bool port = upper.size() == 4 && (upper.rfind("COM", 0) == 0 || upper.rfind("LPT", 0) == 0) && upper[3] >= '0' && upper[3] <= '9';
		if (port || std::any_of(kept.begin(), kept.end(), [&](const char* one) { return upper == one; })) out += " world";
		return out.empty() ? "New world" : out;
	}

	std::string WorldList::Fresh(const std::string& wanted) const
	{
		const std::string name = Cleaned(wanted);
		std::string out = name;
		std::error_code error;
		for (int i = 2; fs::exists(m_Folder / PathOf(out), error); ++i) out = name + ' ' + std::to_string(i);
		return out;
	}

	bool WorldList::Remove(const std::string& name) const
	{
		std::error_code error;
		if (name.empty() || !fs::exists(m_Folder / PathOf(name) / kState, error)) return false;
		const fs::path away = m_Folder.parent_path() / "Deleted worlds";
		fs::create_directories(away, error);
		std::string free = name;
		for (int i = 2; fs::exists(away / PathOf(free), error); ++i) free = name + ' ' + std::to_string(i);
		fs::rename(m_Folder / PathOf(name), away / PathOf(free), error);
		return !error;
	}

	std::uint32_t WorldList::SeedOf(const std::string& typed)
	{
		const std::string word = typed.find_first_not_of(' ') == std::string::npos ? std::string() : typed.substr(typed.find_first_not_of(' '));
		if (word.empty()) return 0;
		if (word.size() < 10 && word.find_first_not_of("0123456789") == std::string::npos) return std::uint32_t(std::strtoul(word.c_str(), nullptr, 10));
		std::uint32_t hash = 2166136261u;
		for (const char letter : word) hash = (hash ^ std::uint8_t(letter)) * 16777619u;
		return hash | 1u;
	}
}
