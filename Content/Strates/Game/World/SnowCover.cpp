#include "SnowCover.h"

#include <algorithm>
#include <cmath>

#include <Game/Blocks/BlockKinds.h>

namespace Strates
{
	namespace
	{
		// The cell above all that stops what falls.
		glm::ivec3 OpenCell(const World& world, int x, int z) { return { x, int(std::ceil(world.RoofOver(x, z))), z }; }
	}

	bool SnowCover::Gather(World& world, int x, int z, int most)
	{
		const glm::ivec3 at = OpenCell(world, x, z);
		if (at.y <= 0 || at.y >= kWorldHeight || (world.GetLight(at) & 15) >= kLampMelts) return false;
		const BlockId snow = world.Blocks().Find(SnowLayer::kKey);
		const BlockId there = world.GetBlock(at);
		if (snow == kAir || most <= 0) return false;
		if (there == snow)
		{
			const int layers = world.GetMeta(at) + 1;
			return layers < std::min(most, SnowLayer::kMost) && world.SetBlock(at, there, std::uint8_t(layers));
		}
		const BlockTraits& ground = world.TraitsAt(at - glm::ivec3(0, 1, 0));
		return there == kAir && ground.Solid && ground.FullCube && world.SetBlock(at, snow, 0);
	}

	bool SnowCover::Melt(World& world, int x, int z)
	{
		const glm::ivec3 at = OpenCell(world, x, z);
		if (at.y <= 0 || at.y >= kWorldHeight || world.GetBlock(at) != world.Blocks().Find(SnowLayer::kKey)) return false;
		const std::uint8_t meta = world.GetMeta(at);
		return meta > 0 ? world.SetBlock(at, world.GetBlock(at), std::uint8_t(meta - 1)) : world.SetBlock(at, kAir);
	}

	void SnowCover::Update(World& world, const glm::vec3& center, float snowing, const std::function<bool(int, int)>& lies, float dt)
	{
		if ((m_Wait -= dt) > 0.0f) return;
		m_Wait = kPause;
		const ColumnPos middle = ColumnPos::Of(BlockAt(center)), place{ middle.X + m_Dice.Range(-kReach, kReach), middle.Z + m_Dice.Range(-kReach, kReach) };
		const Column* column = world.Find(place);
		if (!column || !column->Lit) return;
		const int tries = snowing > 0.0f ? int(float(kScatter) * snowing) : kScatter / 8;
		for (int i = 0; i < tries; ++i)
		{
			const int x = place.X * kSectionSize + m_Dice.Range(0, kSectionSize - 1), z = place.Z * kSectionSize + m_Dice.Range(0, kSectionSize - 1);
			// Drifts: deeper here than there, always at the same places.
			if (snowing > 0.0f) { if (lies(x, z)) Gather(world, x, z, 1 + int(HashCell(x >> 1, 0, z >> 1, 77u) % std::uint32_t(SnowLayer::kMost))); }
			else Melt(world, x, z);
		}
	}
}
