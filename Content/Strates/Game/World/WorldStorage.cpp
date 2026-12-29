#include "WorldStorage.h"

#include <Game/Blocks/BlockKinds.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>

namespace Strates
{
	namespace fs = std::filesystem;

	namespace
	{
		constexpr std::uint32_t kFirst = 0x31525453, kMagic = 0x32525453;   // "STR1": the minerals did not say yet in which rock they are; "STR2"

		// Gives each mineral the look of the rock nearest to it at its height: the beds lie flat.
		void SettleOres(ColumnData& column, const BlockRegistry& blocks)
		{
			std::vector<const OreBlock*> ores(blocks.Count());
			for (std::size_t id = 0; id < ores.size(); ++id) ores[id] = dynamic_cast<const OreBlock*>(&blocks.Get(BlockId(id)));
			for (auto& section : column.Blocks)
			{
				if (section == EmptySection()) continue;
				std::shared_ptr<SectionBlocks> settled;
				for (int y = 0; y < kSectionSize; ++y) for (int z = 0; z < kSectionSize; ++z) for (int x = 0; x < kSectionSize; ++x)
				{
					const std::size_t cell = std::size_t(CellIndex(x, y, z));
					const OreBlock* ore = ores[section->Ids[cell]];
					if (!ore) continue;
					std::array<int, 16> near{};
					bool found = false;
					for (int far = 1; far < kSectionSize && !found; ++far)
						for (int dz = -far; dz <= far; dz += far)
							for (int dx = -far; dx <= far; dx += far)
							{
								const int rx = x + dx, rz = z + dz;
								if ((!dx && !dz) || rx < 0 || rz < 0 || rx >= kSectionSize || rz >= kSectionSize) continue;
								const std::string& rock = blocks.Get(section->Ids[std::size_t(CellIndex(rx, y, rz))]).Key();
								const auto it = std::find(ore->Rocks().begin(), ore->Rocks().end(), rock);
								if (it == ore->Rocks().end()) continue;
								++near[std::size_t(it - ore->Rocks().begin())];
								found = true;
							}
					if (!found) continue;
					if (!settled) settled = std::make_shared<SectionBlocks>(*section);
					settled->Meta[cell] = std::uint8_t(std::max_element(near.begin(), near.end()) - near.begin());
				}
				if (settled) section = std::move(settled);
			}
		}

		template<typename T> void Put(std::string& out, T value) { out.append(reinterpret_cast<const char*>(&value), sizeof(T)); }

		class Reader
		{
		public:
			explicit Reader(const std::string& data) : m_Data(data) {}
			template<typename T> T Get()
			{
				T value{};
				if (m_At + sizeof(T) > m_Data.size()) { m_Good = false; return value; }
				std::memcpy(&value, m_Data.data() + m_At, sizeof(T));
				m_At += sizeof(T);
				return value;
			}
			std::string Text(std::size_t length)
			{
				if (m_At + length > m_Data.size()) { m_Good = false; return {}; }
				m_At += length;
				return m_Data.substr(m_At - length, length);
			}
			bool Good() const { return m_Good; }

		private:
			const std::string& m_Data;
			std::size_t m_At = 0;
			bool m_Good = true;
		};

		std::string ReadFile(const fs::path& path)
		{
			std::ifstream file(path, std::ios::binary);
			std::ostringstream text;
			if (file) text << file.rdbuf();
			return text.str();
		}

		// Whole or not at all: a crash while writing leaves the previous file.
		void WriteFile(const fs::path& path, const std::string& data)
		{
			const fs::path part = fs::path(path).concat(".part");
			{
				std::ofstream file(part, std::ios::binary | std::ios::trunc);
				file.write(data.data(), std::streamsize(data.size()));
				if (!file) return;
			}
			std::error_code error;
			fs::rename(part, path, error);
		}
	}

	FileWorldStorage::FileWorldStorage(fs::path folder, const BlockRegistry& blocks) : m_Folder(std::move(folder)), m_Blocks(blocks)
	{
		std::error_code error;
		fs::create_directories(m_Folder, error);
	}

	fs::path FileWorldStorage::FileOf(ColumnPos at) const { return m_Folder / ("c" + std::to_string(at.X) + "_" + std::to_string(at.Z) + ".strate"); }

	std::optional<ColumnData> FileWorldStorage::Load(ColumnPos at)
	{
		std::string data;
		{
			std::lock_guard lock(m_Mutex);
			data = ReadFile(FileOf(at));
		}
		if (data.empty()) return std::nullopt;

		Reader in(data);
		const std::uint32_t magic = in.Get<std::uint32_t>();
		if (magic != kMagic && magic != kFirst) return std::nullopt;
		std::vector<BlockId> names(in.Get<std::uint16_t>());
		for (BlockId& id : names) id = m_Blocks.Find(in.Text(in.Get<std::uint8_t>()));

		ColumnData column;
		for (std::size_t s = 0; s < kSectionsHigh; ++s)
		{
			column.Light[s] = UniformLight(true);
			if (!in.Get<std::uint8_t>())   // nothing there, or written when the worlds were less high
			{
				column.Blocks[s] = EmptySection();
				continue;
			}
			auto blocks = std::make_shared<SectionBlocks>();
			for (std::size_t cell = 0; cell < kSectionVolume;)
			{
				const std::size_t run = in.Get<std::uint16_t>();
				const std::uint16_t name = in.Get<std::uint16_t>();
				const std::uint8_t meta = in.Get<std::uint8_t>();
				if (!in.Good() || run == 0 || cell + run > kSectionVolume || name >= names.size()) return std::nullopt;   // damaged: made again
				std::fill_n(blocks->Ids.begin() + std::ptrdiff_t(cell), run, names[name]);
				std::fill_n(blocks->Meta.begin() + std::ptrdiff_t(cell), run, meta);
				cell += run;
			}
			column.Blocks[s] = std::move(blocks);
		}
		if (magic == kFirst) SettleOres(column, m_Blocks);
		return column;
	}

	void FileWorldStorage::Save(ColumnPos at, const ColumnData& column)
	{
		std::vector<BlockId> names;
		std::string body;
		for (const auto& blocks : column.Blocks)
		{
			Put(body, std::uint8_t(blocks != EmptySection()));
			if (blocks == EmptySection()) continue;
			for (std::size_t cell = 0; cell < kSectionVolume;)
			{
				const BlockId id = blocks->Ids[cell];
				const std::uint8_t meta = blocks->Meta[cell];
				std::size_t end = cell + 1;
				while (end < kSectionVolume && blocks->Ids[end] == id && blocks->Meta[end] == meta) ++end;
				std::size_t name = std::size_t(std::find(names.begin(), names.end(), id) - names.begin());
				if (name == names.size()) names.push_back(id);
				Put(body, std::uint16_t(end - cell));
				Put(body, std::uint16_t(name));
				Put(body, meta);
				cell = end;
			}
		}
		std::string data;
		Put(data, kMagic);
		Put(data, std::uint16_t(names.size()));
		for (BlockId id : names)
		{
			const std::string& key = m_Blocks.Get(id).Key();
			Put(data, std::uint8_t(key.size()));
			data += key;
		}
		data += body;

		std::lock_guard lock(m_Mutex);
		WriteFile(FileOf(at), data);
	}

	WorldStorage::Values FileWorldStorage::LoadValues()
	{
		std::lock_guard lock(m_Mutex);
		Values values;
		std::istringstream lines(ReadFile(m_Folder / "partie.txt"));
		for (std::string line; std::getline(lines, line);)
			if (const std::size_t equal = line.find('='); equal != std::string::npos) values[line.substr(0, equal)] = line.substr(equal + 1);
		return values;
	}

	void FileWorldStorage::SaveValues(const Values& values)
	{
		std::string text;
		for (const auto& [key, value] : values) text += key + "=" + value + "\n";
		std::lock_guard lock(m_Mutex);
		WriteFile(m_Folder / "partie.txt", text);
	}
}
