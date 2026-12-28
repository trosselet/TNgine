#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Strates
{
	// The worlds that were made, each in its folder.
	class WorldList
	{
	public:
		struct World
		{
			std::string Name;
			int Day = 1;
			std::uint32_t Seed = 0;
			std::filesystem::file_time_type Played;   // the last time it was saved
			int DaysAgo = 0;
		};

		explicit WorldList(const std::string& folder);

		std::vector<World> All() const;               // the last played first
		// A name that can be a folder and that no world has: "Home" becomes "Home 2".
		std::string Fresh(const std::string& wanted) const;
		static std::string Cleaned(const std::string& name);
		// Put away in the folder "Deleted worlds", beside this one: nothing is lost.
		bool Remove(const std::string& name) const;

		// What was typed: a number, or any word. 0 for nothing: any world.
		static std::uint32_t SeedOf(const std::string& typed);

	private:
		std::filesystem::path m_Folder;
	};
}
