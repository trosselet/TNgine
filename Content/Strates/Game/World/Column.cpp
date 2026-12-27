#include "Column.h"

namespace Strates
{
	const std::shared_ptr<const SectionBlocks>& EmptySection()
	{
		static const std::shared_ptr<const SectionBlocks> empty = std::make_shared<SectionBlocks>(SectionBlocks{});
		return empty;
	}

	const std::shared_ptr<const SectionLight>& UniformLight(bool sky)
	{
		static const auto make = [](std::uint8_t value) { auto light = std::make_shared<SectionLight>(); light->fill(value); return std::shared_ptr<const SectionLight>(light); };
		static const std::shared_ptr<const SectionLight> bright = make(std::uint8_t(kMaxLight << 4)), dark = make(0);
		return sky ? bright : dark;
	}

	ColumnBuilder::ColumnBuilder(ColumnPos at) : m_At(at), m_Tint(std::make_shared<ColumnTint>())
	{
		m_Tint->fill(0xFFFF);
	}

	BlockId ColumnBuilder::Get(int x, int y, int z) const
	{
		const auto& section = m_Sections[std::size_t(y >> kSectionBits)];
		return section ? section->Ids[std::size_t(CellIndex(x, y & kSectionMask, z))] : kAir;
	}

	void ColumnBuilder::Set(int x, int y, int z, BlockId block, std::uint8_t meta)
	{
		auto& section = m_Sections[std::size_t(y >> kSectionBits)];
		if (!section)
		{
			if (block == kAir) return;
			section = std::make_shared<SectionBlocks>(SectionBlocks{});
		}
		const std::size_t cell = std::size_t(CellIndex(x, y & kSectionMask, z));
		section->Ids[cell] = block;
		section->Meta[cell] = meta;
	}

	bool ColumnBuilder::Holds(const glm::ivec3& world) const
	{
		return world.y >= 0 && world.y < kWorldHeight && ColumnPos::Of(world) == m_At;
	}

	BlockId ColumnBuilder::GetWorld(const glm::ivec3& world) const
	{
		return Holds(world) ? Get(world.x & kSectionMask, world.y, world.z & kSectionMask) : kAir;
	}

	void ColumnBuilder::SetWorld(const glm::ivec3& world, BlockId block, std::uint8_t meta)
	{
		if (Holds(world)) Set(world.x & kSectionMask, world.y, world.z & kSectionMask, block, meta);
	}

	ColumnData ColumnBuilder::Finish()
	{
		ColumnData data;
		for (std::size_t i = 0; i < kSectionsHigh; ++i)
		{
			data.Blocks[i] = m_Sections[i] ? std::shared_ptr<const SectionBlocks>(std::move(m_Sections[i])) : EmptySection();
			data.Light[i] = UniformLight(true);
		}
		data.Tint = std::move(m_Tint);
		return data;
	}
}
