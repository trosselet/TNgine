#pragma once

#include "WorldGenerator.h"

namespace Strates
{
	// The Upper Fold: beds of the ground lifted long ago, that never fell back. Lens-shaped isles on three
	// levels, over nothing.
	class FoldGenerator final : public WorldGenerator
	{
	public:
		FoldGenerator(const BlockRegistry& blocks, std::uint32_t seed);
		ColumnData Generate(ColumnPos at) const override;
		glm::vec3 SpawnPoint() const override;
		int GroundHeight(int x, int z) const override;
		const Biome& BiomeAt(int x, int z) const override;

	private:
		static constexpr int kLevels = 3;
		struct Slice { int Bottom = 0, Top = -1; };   // Top < Bottom: nothing there
		Slice SliceAt(int level, int x, int z) const;

		std::uint32_t m_Seed;
		Noise m_Isles, m_Relief, m_Land;
		std::vector<Biome> m_Biomes;
		const BlockRegistry& m_Blocks;
		BlockId m_Nacre, m_Deep, m_Ore, m_Light, m_Water;
	};
}
