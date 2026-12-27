#pragma once

#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

#include <Game/Blocks/BlockRegistry.h>

#include "Column.h"

namespace Strates
{
	// Where the changed columns and the state of a game are kept. Thread safe.
	class WorldStorage
	{
	public:
		virtual ~WorldStorage() = default;
		// The saved blocks of a column (not its light nor colours); nothing when it was never changed.
		virtual std::optional<ColumnData> Load(ColumnPos at) = 0;
		virtual void Save(ColumnPos at, const ColumnData& data) = 0;

		using Values = std::map<std::string, std::string>;   // player, time, inventory...
		virtual Values LoadValues() = 0;
		virtual void SaveValues(const Values& values) = 0;
	};

	// One small file per column. Blocks are written by key: adding kinds of blocks never breaks a save.
	class FileWorldStorage final : public WorldStorage
	{
	public:
		FileWorldStorage(std::filesystem::path folder, const BlockRegistry& blocks);
		std::optional<ColumnData> Load(ColumnPos at) override;
		void Save(ColumnPos at, const ColumnData& data) override;
		Values LoadValues() override;
		void SaveValues(const Values& values) override;

	private:
		std::filesystem::path FileOf(ColumnPos at) const;

		std::filesystem::path m_Folder;
		const BlockRegistry& m_Blocks;
		std::mutex m_Mutex;
	};
}
