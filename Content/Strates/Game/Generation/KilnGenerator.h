#pragma once

#include "WorldGenerator.h"

namespace Strates
{
	// The Kiln: far below everything, a cave without end where the ground was baked. Steps of clay go down to
	// a sea of molten glass, under a roof held up by great pillars.
	class KilnGenerator final : public WorldGenerator
	{
	public:
		static constexpr int kGlass = 30;   // the surface of the sea
		static constexpr int kTop = 95;     // nothing above

		KilnGenerator(const BlockRegistry& blocks, std::uint32_t seed);
		ColumnData Generate(ColumnPos at) const override;
		glm::vec3 SpawnPoint() const override;
		int GroundHeight(int x, int z) const override;   // -1 in a pillar
		const Biome& BiomeAt(int x, int z) const override;

	private:
		struct Room { int Floor = 0, Roof = 0; bool Open() const { return Roof - Floor > 4; } };   // the last cell of the ground, the first of the roof
		Room RoomAt(int x, int z) const;
		BlockId BedAt(int y, float warp) const;
		BlockId RockAt(int x, int y, int z, float warp) const;   // the bed there, or what it holds
		void Hang(ColumnBuilder& out) const;   // what comes down from the roof

		std::uint32_t m_Seed;
		Noise m_Relief, m_Roof, m_Pillars, m_Land;
		std::vector<Biome> m_Biomes;
		const BlockRegistry& m_Blocks;
		BlockId m_Clay, m_Soot, m_Ore, m_Blown, m_Molten, m_Bedrock;
	};
}
