#include "WorldStorage.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>

namespace Strates
{
	namespace fs = std::filesystem;

	namespace
	{
		constexpr std::uint32_t kMagic = 0x31525453;   // "STR1"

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
		if (in.Get<std::uint32_t>() != kMagic) return std::nullopt;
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
