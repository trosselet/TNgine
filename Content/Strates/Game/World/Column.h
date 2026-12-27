#pragma once

#include <array>
#include <memory>

#include <Game/Base/Types.h>

namespace Strates
{
	struct SectionBlocks
	{
		std::array<BlockId, kSectionVolume> Ids;
		std::array<std::uint8_t, kSectionVolume> Meta;
	};
	// Per cell: sky light in the high half, block light in the low half.
	using SectionLight = std::array<std::uint8_t, kSectionVolume>;
	using ColumnTint = std::array<std::uint16_t, kSectionSize * kSectionSize>;   // colour of the plants, along X then Z

	// The contents of a column. Everything is shared and constant: worker threads keep copies of these
	// pointers while the main thread goes on. To change a section, the world replaces it by a copy when
	// someone else still looks at it (copy on write).
	struct ColumnData
	{
		std::array<std::shared_ptr<const SectionBlocks>, kSectionsHigh> Blocks;
		std::array<std::shared_ptr<const SectionLight>, kSectionsHigh> Light;
		std::shared_ptr<const ColumnTint> Tint;
	};

	// Sections with nothing in them are all the same one.
	const std::shared_ptr<const SectionBlocks>& EmptySection();
	const std::shared_ptr<const SectionLight>& UniformLight(bool sky);

	// A column being made: writable, then turned into ColumnData.
	class ColumnBuilder
	{
	public:
		explicit ColumnBuilder(ColumnPos at);

		ColumnPos Position() const { return m_At; }
		glm::ivec3 Origin() const { return { m_At.X * kSectionSize, 0, m_At.Z * kSectionSize }; }

		// Local coordinates, inside the column.
		BlockId Get(int x, int y, int z) const;
		void Set(int x, int y, int z, BlockId block, std::uint8_t meta = 0);

		// World coordinates; outside the column: ignored (a tree of the next column).
		bool Holds(const glm::ivec3& world) const;
		BlockId GetWorld(const glm::ivec3& world) const;
		void SetWorld(const glm::ivec3& world, BlockId block, std::uint8_t meta = 0);

		ColumnTint& Tint() { return *m_Tint; }
		ColumnData Finish();

	private:
		ColumnPos m_At;
		std::array<std::shared_ptr<SectionBlocks>, kSectionsHigh> m_Sections;   // null: empty so far
		std::shared_ptr<ColumnTint> m_Tint;
	};
}
