#include "RandomTicks.h"

#include <algorithm>

namespace Strates
{
	void RandomTicks::Update(World& world, const glm::vec3& center, float rate, float dt)
	{
		m_Owed += std::min(dt, 0.1f) * rate * kPicks;
		const int picks = int(m_Owed);
		m_Owed -= float(picks);
		const ColumnPos middle = ColumnPos::Of(BlockAt(center));
		for (int z = -kReach; z <= kReach; ++z)
			for (int x = -kReach; x <= kReach; ++x)
			{
				const ColumnPos place{ middle.X + x, middle.Z + z };
				const Column* column = world.Find(place);
				if (!column || !column->Lit) continue;
				for (int i = 0; i < picks; ++i)
				{
					const std::uint32_t bits = m_Dice.Next();
					const std::size_t section = (bits >> 15) % kSectionsHigh, cell = bits & (kSectionVolume - 1);
					const BlockId id = column->Data.Blocks[section]->Ids[cell];
					if (!world.Blocks().Traits(id).Ticks) continue;
					const glm::ivec3 at(place.X * kSectionSize + int(cell & kSectionMask), int(section) * kSectionSize + int(cell >> (2 * kSectionBits)), place.Z * kSectionSize + int((cell >> kSectionBits) & kSectionMask));
					world.Blocks().Get(id).OnTick(world, at, m_Dice);
				}
			}
	}
}
