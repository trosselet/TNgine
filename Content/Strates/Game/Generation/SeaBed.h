#pragma once

#include <vector>

#include "Feature.h"

namespace Strates
{
	// Stone that grew under water: a fan of arms, a dome, or a table on a foot.
	class CoralHead final : public Feature
	{
	public:
		explicit CoralHead(const BlockRegistry& blocks);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		BlockId m_Kinds[3];
	};

	// A boat that did not come back, lying on its side, and what it carried.
	class Wreck final : public Feature
	{
	public:
		explicit Wreck(const BlockRegistry& blocks);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		BlockId m_Hull, m_Beam, m_Cache, m_Shell, m_Lamp, m_Water;
	};

	// All that lives on the bottom of the sea.
	class SeaBed
	{
	public:
		SeaBed(const BlockRegistry& blocks, std::uint32_t seed);
		// `heights(x, z)`: the ground, in the column and Feature::kReach around it. `lives(x, z)`: whether there is any there.
		template<typename Heights, typename Lives> void Place(ColumnBuilder& out, const Heights& heights, const Lives& lives) const
		{
			const glm::ivec3 origin = out.Origin();
			for (const Large& large : m_Large)
			{
				const auto cell = [&](int v) { return v >= 0 ? v / large.Spacing : -((-v + large.Spacing - 1) / large.Spacing); };
				constexpr int kReach = Feature::kReach;
				for (int cz = cell(origin.z - kReach); cz <= cell(origin.z + kSectionSize - 1 + kReach); ++cz)
					for (int cx = cell(origin.x - kReach); cx <= cell(origin.x + kSectionSize - 1 + kReach); ++cx)
					{
						Random dice(HashCell(cx, 51, cz, m_Seed + std::uint32_t(large.Spacing)));
						if (!dice.Chance(large.Chance)) continue;
						const int in = large.Spacing > 4 * kReach ? kReach + 2 : 0;   // two wide ones never cross
						const int x = cx * large.Spacing + dice.Range(in, large.Spacing - 1 - in), z = cz * large.Spacing + dice.Range(in, large.Spacing - 1 - in);
						const int lx = x - origin.x, lz = z - origin.z;
						if (lx < -kReach || lz < -kReach || lx >= kSectionSize + kReach || lz >= kSectionSize + kReach || !lives(x, z)) continue;
						const int ground = heights(x, z);
						if (kSeaLevel - ground < large.Deep || (large.InReefs && !Reef(x, z))) continue;
						large.What->Place(out, { x, ground, z }, dice);
					}
			}
			for (int z = 0; z < kSectionSize; ++z)
				for (int x = 0; x < kSectionSize; ++x)
					if (const int wx = origin.x + x, wz = origin.z + z, ground = heights(wx, wz); ground < kSeaLevel - 1 && lives(wx, wz)) Sow(out, { wx, ground, wz });
		}

	private:
		bool Reef(int x, int z) const { return m_Patches.At(float(x) / 57.0f, float(z) / 57.0f) > 0.05f; }
		void Sow(ColumnBuilder& out, const glm::ivec3& ground) const;

		struct Large { std::shared_ptr<const Feature> What; float Chance; int Spacing, Deep; bool InReefs; };
		std::vector<Large> m_Large;
		std::uint32_t m_Seed;
		Noise m_Patches;
		BlockId m_Kelp, m_Grass, m_Lamp, m_Shell, m_Water;
	};
}
