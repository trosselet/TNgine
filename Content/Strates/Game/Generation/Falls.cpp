#include "Falls.h"

#include <algorithm>
#include <cstdlib>

#include <Game/Base/Noise.h>
#include <Game/Blocks/FluidBlock.h>

namespace Strates
{
	using glm::ivec2, glm::ivec3;

	Falls::Falls(const BlockRegistry& blocks, std::uint32_t seed) : m_Seed(seed), m_Water(blocks.Find("eau")), m_Rock(blocks.Find("schiste")), m_Bed(blocks.Find("bleuargile")) {}

	std::optional<Waterfall> Falls::In(int squareX, int squareZ, const Heights& ground) const
	{
		{
			const std::lock_guard lock(m_Lock);
			if (const auto known = m_Known.find({ squareX, squareZ }); known != m_Known.end()) return known->second;
		}
		static const ivec2 ways[4] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
		std::optional<Waterfall> best;
		int deepest = kLeast - 1;
		Random dice(HashCell(squareX, 41, squareZ, m_Seed));
		for (int i = 0; i < 40; ++i)
		{
			const int x = squareX * kSpacing + dice.Range(0, kSpacing - 1), z = squareZ * kSpacing + dice.Range(0, kSpacing - 1);
			const int top = ground(x, z);
			if (top < kSeaLevel + kLeast) continue;
			for (const ivec2& way : ways)
			{
				const auto along = [&](int k) { return ground(x + way.x * k, z + way.y * k); };
				const int foot = along(kOut);
				if (top - foot <= deepest || along(-2) < top) continue;
				const bool river = foot < kSeaLevel;
				if (!river && (std::abs(along(kOut + 2) - foot) > 3 || along(kOut + 4) < foot - 5)) continue;   // nowhere to gather
				deepest = top - foot;
				best = Waterfall{ { x, top, z }, way, 0, river ? kSeaLevel : foot, river };
			}
		}
		if (best)
		{
			const ivec2 side(best->Way.y, best->Way.x);
			const auto beside = [&](int aside) { return ground(best->Lip.x + best->Way.x * kOut + side.x * aside, best->Lip.z + best->Way.y * kOut + side.y * aside); };
			// The higher, the wider; in a river, no wider than the river.
			best->Half = deepest > 24 ? 2 : 1;
			while (best->River && best->Half > 0 && (beside(best->Half) >= kSeaLevel || beside(-best->Half) >= kSeaLevel)) --best->Half;
		}
		const std::lock_guard lock(m_Lock);
		return m_Known.emplace(std::pair{ squareX, squareZ }, best).first->second;
	}

	void Falls::Place(ColumnBuilder& out, const Waterfall& fall, const Heights& ground) const
	{
		const ivec2 side(fall.Way.y, fall.Way.x);
		// `along`: from the lip to where it falls; `aside`: across it.
		const auto put = [&](int along, int aside, int y, BlockId block, int meta = 0)
		{
			const ivec2 at = fall.Way * along + side * aside;
			const ivec3 cell(fall.Lip.x + at.x, y, fall.Lip.z + at.y);
			if (out.Holds(cell)) out.SetWorld(cell, block, std::uint8_t(meta));
		};
		const auto height = [&](int along, int aside) { const ivec2 at = fall.Way * along + side * aside; return ground(fall.Lip.x + at.x, fall.Lip.z + at.y); };
		const int top = fall.Lip.y, wide = fall.Half + 1;

		// The basin, before the water that falls in it. What is lower than its edge is walled up to it.
		if (!fall.River)
			for (int along = -kBasin - 1; along <= kBasin + 1; ++along)
				for (int aside = -kBasin - 2; aside <= kBasin + 2; ++aside)
				{
					const int far = along * along + aside * aside * 3 / 4;
					if (far > (kBasin + 1) * (kBasin + 1)) continue;
					const int k = kOut + along, here = height(k, aside);
					if (along < 0 && here > fall.Foot + 4)   // the cliff itself, where a cave can open
					{
						for (int y = fall.Foot - 3; y <= fall.Foot + 1; ++y) put(k, aside, y, m_Rock);
						continue;
					}
					const bool water = far <= kBasin * kBasin;
					for (int y = std::max(std::min(here, fall.Foot - 3), fall.Foot - 10); y <= fall.Foot; ++y) put(k, aside, y, !water || y < fall.Foot - 2 ? m_Rock : y == fall.Foot - 2 ? m_Bed : m_Water);
					if (water) for (int y = fall.Foot + 1; y <= std::max(here, fall.Foot + 3); ++y) put(k, aside, y, kAir);
				}

		// The spring, and the spout of rock that carries the water past the cliff.
		for (int along = -kBack; along < kOut; ++along)
			for (int aside = -wide; aside <= wide; ++aside)
			{
				const bool bank = std::abs(aside) == wide || along == -kBack;
				const int thick = along > 0 ? 3 - along : 1;   // thinner and thinner in the open
				for (int y = top - 1 - thick; y < top; ++y) put(along, aside, y, m_Rock);
				put(along, aside, top, bank ? m_Rock : m_Water);
				if (!bank) for (int y = top + 1; y <= top + 2; ++y) put(along, aside, y, kAir);
			}

		// The fall.
		for (int aside = -fall.Half; aside <= fall.Half; ++aside)
		{
			put(kOut, aside, top, m_Water, 1);
			for (int y = top - 1; y > fall.Foot; --y) put(kOut, aside, y, m_Water, FluidBlock::kFalling);
		}
	}
}
