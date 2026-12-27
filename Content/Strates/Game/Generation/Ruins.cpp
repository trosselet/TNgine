#include "Ruins.h"

#include <algorithm>
#include <cstdlib>

#include <Game/Blocks/FluidBlock.h>

namespace Strates
{
	using glm::ivec3;

	BrokenBelfry::BrokenBelfry(const BlockRegistry& blocks)
		: m_Wall(blocks.Find("appareil")), m_Step(blocks.Find("couche_appareil")), m_Inlay(blocks.Find("marqueterie")), m_Lamp(blocks.Find("bulbe")),
		m_Reliquary(blocks.Find("reliquaire")), m_Glass(blocks.Find("vitrail")) {}

	void BrokenBelfry::Place(ColumnBuilder& out, const ivec3& ground, Random& dice) const
	{
		constexpr int kFloor = 10;   // the platform
		// Once around, against the wall: half a block up each time.
		static const glm::ivec2 round[20] = { { 3, -2 }, { 3, -1 }, { 3, 0 }, { 3, 1 }, { 3, 2 }, { 2, 3 }, { 1, 3 }, { 0, 3 }, { -1, 3 }, { -2, 3 },
			{ -3, 2 }, { -3, 1 }, { -3, 0 }, { -3, -1 }, { -3, -2 }, { -2, -3 }, { -1, -3 }, { 0, -3 }, { 1, -3 }, { 2, -3 } };
		for (int z = -4; z <= 4; ++z)
			for (int x = -4; x <= 4; ++x)
			{
				const int far = std::max(std::abs(x), std::abs(z)), sum = std::abs(x) + std::abs(z);
				if (sum > 6) continue;
				const bool wall = far == 4 || sum == 6;
				const int top = wall ? kFloor + dice.Range(1, 6) : 0;   // broken unevenly
				for (int y = -5; y <= kFloor + 7; ++y)
				{
					BlockId block = kAir;
					if (y <= 0) block = y == 0 && !wall && (x + z) % 2 == 0 ? m_Inlay : m_Wall;
					else if (wall && y <= top) block = (y == 5 || y == 6) && (x == 0 || z == 0) ? m_Glass : m_Wall;
					else if (!wall && y == kFloor) block = std::max(std::abs(x), std::abs(z)) <= 1 ? m_Inlay : m_Wall;
					out.SetWorld(ground + ivec3(x, y, z), block);
				}
			}
		for (int i = 0; i < 19; ++i)
		{
			const auto lay = [&](int x, int z)
			{
				if (i >= 13) out.SetWorld(ground + ivec3(x, kFloor, z), kAir);   // room for the head
				const ivec3 at = ground + ivec3(x, 1 + i / 2, z);
				if (i % 2) out.SetWorld(at, m_Wall);
				else out.SetWorld(at, m_Step, 1);
			};
			lay(round[i].x, round[i].y);
			// Where the ring turns, the inner corner too: nobody falls through.
			if (std::abs(round[i].x) == 3 && std::abs(round[i].y) == 2) lay(round[i].x > 0 ? 2 : -2, round[i].y);
		}
		for (int y = 1; y <= 3; ++y)   // the way in
			for (int x = 0; x <= 2; ++x) out.SetWorld(ground + ivec3(x, y, -4), kAir);
		for (int side = -1; side <= 1; side += 2) out.SetWorld(ground + ivec3(side, 1, side), m_Lamp);
		out.SetWorld(ground + ivec3(0, kFloor + 1, 0), m_Reliquary);
	}

	DrownedWell::DrownedWell(const BlockRegistry& blocks)
		: m_Wall(blocks.Find("appareil")), m_Floor(blocks.Find("nuitee")), m_Inlay(blocks.Find("marqueterie")), m_Lamp(blocks.Find("luminelle")),
		m_Reliquary(blocks.Find("reliquaire")), m_Water(blocks.Find("eau")) {}

	void DrownedWell::Place(ColumnBuilder& out, const ivec3& ground, Random& dice) const
	{
		constexpr int kWide = 6, kTall = 6;
		// No deeper than one breath goes.
		const ivec3 floor(ground.x, std::max(ground.y - 34, 9 + dice.Range(0, 5)), ground.z);
		for (int y = -2; y <= kTall; ++y)
			for (int z = -kWide; z <= kWide; ++z)
				for (int x = -kWide; x <= kWide; ++x)
				{
					const int ax = std::abs(x), az = std::abs(z), far = std::max(ax, az);
					BlockId block = kAir;
					if (y <= 0) block = far == 5 || (ax + az) % 4 == 0 ? m_Inlay : m_Floor;
					else if (y == kTall) block = m_Wall;
					else if (far == kWide) block = std::min(ax, az) <= 1 && y <= 3 ? kAir : m_Wall;     // four doors, onto the rock or a cave
					else if (ax == 4 && az == 4) block = y == 3 ? m_Lamp : m_Wall;                      // pillars
					out.SetWorld(floor + ivec3(x, y, z), block);
				}
		// The shaft, then the fall into its basin.
		for (int y = -1; y <= ground.y - floor.y + 1; ++y)
			for (int z = -2; z <= 2; ++z)
				for (int x = -2; x <= 2; ++x)
				{
					const bool edge = std::max(std::abs(x), std::abs(z)) == 2;
					const ivec3 at = floor + ivec3(x, y, z);
					if (y > 1 && y < kTall && edge) continue;                // the hall
					if (y == 1 && edge) out.SetWorld(at, m_Wall);            // the rim
					else if (edge) out.SetWorld(at, m_Wall);
					else if (at.y > ground.y) out.SetWorld(at, kAir);
					else out.SetWorld(at, m_Water, y <= 1 || at.y == ground.y ? std::uint8_t(0) : FluidBlock::kFalling);
				}
		for (int y = 2; y <= 12; ++y)
			for (int z = -2; z <= 2; ++z)
				for (int x = -2; x <= 2; ++x)
				{
					const bool post = std::abs(x) == 2 && std::abs(z) == 2;
					out.SetWorld(ground + ivec3(x, y, z), post && y <= 3 ? (y == 3 ? m_Lamp : m_Wall) : kAir);
				}
		out.SetWorld(floor + ivec3(0, 1, dice.Chance(0.5f) ? 4 : -4), m_Reliquary);
	}

	FoldShrine::FoldShrine(const BlockRegistry& blocks)
		: m_Stone(blocks.Find("nacre")), m_Inlay(blocks.Find("marqueterie")), m_Lamp(blocks.Find("bulbe")), m_Reliquary(blocks.Find("reliquaire")) {}

	void FoldShrine::Place(ColumnBuilder& out, const ivec3& ground, Random& dice) const
	{
		for (int z = -6; z <= 6; ++z)
			for (int x = -6; x <= 6; ++x)
			{
				const int away = x * x + z * z;
				if (away > 38) continue;
				out.SetWorld(ground + ivec3(x, 0, z), away < 5 || (away > 16 && away <= 26) ? m_Inlay : m_Stone);
				out.SetWorld(ground + ivec3(x, -1, z), m_Stone);
				for (int y = 1; y <= 9; ++y) out.SetWorld(ground + ivec3(x, y, z), kAir);
			}
		// Eight pillars, joined at the top, but for those that fell.
		static const glm::ivec2 posts[8] = { { 5, 2 }, { 2, 5 }, { -2, 5 }, { -5, 2 }, { -5, -2 }, { -2, -5 }, { 2, -5 }, { 5, -2 } };
		for (int i = 0; i < 8; ++i)
		{
			const bool whole = dice.Chance(0.7f);
			const int tall = whole ? 5 : dice.Range(1, 3);
			for (int y = 1; y <= tall; ++y) out.SetWorld(ground + ivec3(posts[i].x, y, posts[i].y), m_Stone);
			out.SetWorld(ground + ivec3(posts[i].x, tall + 1, posts[i].y), whole ? m_Lamp : kAir);
			if (whole && i % 2 == 1)   // a lintel towards the next one, across the axis
				for (int step = 1; step < 4; ++step)
				{
					const glm::ivec2 next = posts[(i + 1) % 8], way = glm::sign(next - posts[i]);
					if (const glm::ivec2 at = posts[i] + way * step; way.x == 0 || way.y == 0) out.SetWorld(ground + ivec3(at.x, 5, at.y), m_Stone);
				}
		}
		out.SetWorld(ground + ivec3(0, 1, 0), m_Reliquary);
	}
}
