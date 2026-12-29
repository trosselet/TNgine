#include "Settings.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace Strates
{
	namespace { std::filesystem::path PathOf(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); } }

	std::string Settings::Write() const
	{
		std::ostringstream out;
		out << "view=" << ViewDistance << "\nfield=" << FieldOfView << "\nmouse=" << MouseSpeed << "\nvolume=" << Volume << "\nturned=" << TurnedMouse
			<< "\nfull=" << FullScreen << "\nwaits=" << WaitsForScreen << "\nfps=" << ShowsFps << "\nnames=" << NamesBlocks << "\ntips=" << GivesTips << "\nmap=" << ShowsMap << "\n";
		return out.str();
	}

	Settings Settings::Read(const std::string& text)
	{
		Settings out;
		std::map<std::string, std::string> values;
		std::istringstream lines(text);
		for (std::string line; std::getline(lines, line);)
			if (const std::size_t at = line.find('='); at != std::string::npos) values[line.substr(0, at)] = line.substr(at + 1);
		const auto read = [&](const char* key, auto& value)
		{
			const auto it = values.find(key);
			if (it == values.end()) return;
			std::istringstream in(it->second);
			if (auto found = value; in >> found) value = found;
		};
		read("view", out.ViewDistance);
		read("field", out.FieldOfView);
		read("mouse", out.MouseSpeed);
		read("volume", out.Volume);
		read("turned", out.TurnedMouse);
		read("full", out.FullScreen);
		read("waits", out.WaitsForScreen);
		read("fps", out.ShowsFps);
		read("names", out.NamesBlocks);
		read("tips", out.GivesTips);
		read("map", out.ShowsMap);
		out.ViewDistance = std::clamp(out.ViewDistance, kNearest, kFarthest);
		out.FieldOfView = std::clamp(out.FieldOfView, 50.0f, 100.0f);
		out.MouseSpeed = std::clamp(out.MouseSpeed, 0.2f, 3.0f);
		out.Volume = std::clamp(out.Volume, 0.0f, 1.0f);
		return out;
	}

	void Settings::Save(const std::string& path) const
	{
		std::ofstream(PathOf(path), std::ios::trunc) << Write();
	}

	Settings Settings::Load(const std::string& path)
	{
		std::ostringstream text;
		if (std::ifstream in(PathOf(path)); in) text << in.rdbuf();
		return Read(text.str());
	}
}
