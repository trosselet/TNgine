#include "Hamlet.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Strates
{
	using glm::ivec2, glm::ivec3;

	ivec2 Hamlet::Spot(int house)
	{
		const float angle = (float(house) + 0.25f) * 6.2831853f / float(kHouses);
		return { int(std::lround(std::sin(angle) * float(kRing))), int(std::lround(std::cos(angle) * float(kRing))) };
	}

	TierHouse::TierHouse(const BlockRegistry& blocks, ivec2 door)
		: m_Door(door), m_Base(blocks.Find("appareil")), m_Boards(blocks.Find("planches")), m_Post(blocks.Find("lamellier")), m_Glass(blocks.Find("vitrail")),
		m_Lamp(blocks.Find("lampion")), m_Press(blocks.Find("presse")), m_Shelf(blocks.Find("rangement")),
		m_Roofs{ blocks.Find("couche_ocrelle"), blocks.Find("couche_rosepierre"), blocks.Find("couche_schiste") } {}

	void TierHouse::Place(ColumnBuilder& out, const ivec3& ground, Random& dice) const
	{
		const BlockId roof = m_Roofs[dice.Range(0, 2)];
		const int low = 4, high = low + 4;   // where each roof lies
		for (int z = -5; z <= 5; ++z)
			for (int x = -5; x <= 5; ++x)
			{
				const int ax = std::abs(x), az = std::abs(z), far = std::max(ax, az);
				const auto put = [&](int y, BlockId block, std::uint8_t meta = 0) { out.SetWorld(ground + ivec3(x, y, z), block, meta); };
				for (int y = 1; y <= high + 3; ++y) put(y, kAir);
				if (far <= 3) for (int y = -5; y <= 0; ++y) put(y, y == 0 && far < 3 ? m_Boards : m_Base);
				if (far == 3)
					for (int y = 1; y < low; ++y) put(y, ax == az ? m_Post : y == 1 ? m_Base : y == 2 && std::min(ax, az) == 1 ? m_Glass : m_Boards);
				if (far == 2)
					for (int y = low + 1; y < high; ++y) put(y, ax == az ? m_Post : y == low + 2 && std::min(ax, az) == 0 ? m_Glass : m_Boards);
				// Roofs thicker towards the middle; the floor of the upper tier is the lower roof.
				if (far <= 4 && ax + az < 8) { if (far <= 2) put(low, m_Boards); else put(low, roof, far == 3 ? 2 : 0); }
				if (far <= 3 && ax + az < 6) put(high, roof, far <= 1 ? 3 : far == 2 ? 2 : 0);
			}
		// The way in, on the side of the hearth, and a hole up to the second tier with its steps.
		const ivec2 aside(m_Door.y, m_Door.x);
		for (int y = 1; y <= 2; ++y) out.SetWorld(ground + ivec3(m_Door.x * 3, y, m_Door.y * 3), kAir);
		const auto inside = [&](int along, int across, int y) { return ground + ivec3(-m_Door.x * along + aside.x * across, y, -m_Door.y * along + aside.y * across); };
		out.SetWorld(inside(2, 0, 1), m_Press);
		out.SetWorld(inside(2, 1, 1), m_Shelf);
		out.SetWorld(inside(2, -1, 1), m_Lamp);
		out.SetWorld(inside(0, 0, low + 1), m_Lamp);
		for (int step = 0; step < 3; ++step)
		{
			out.SetWorld(inside(1 - step, 2, 1 + step), m_Boards);
			out.SetWorld(inside(0 - step, 2, low), kAir);
		}
		out.SetWorld(inside(-1, 1, low), kAir);
		out.SetWorld(inside(-2, 1, low), kAir);
	}

	Commons::Commons(const BlockRegistry& blocks)
		: m_Floor(blocks.Find("appareil")), m_Inlay(blocks.Find("marqueterie")), m_Post(blocks.Find("lamellier")), m_Lamp(blocks.Find("bulbe")), m_Hearth(blocks.Find("foyer")), m_Temper(blocks.Find("trempoir")), m_Way(blocks.Find("borne")) {}

	void Commons::Place(ColumnBuilder& out, const ivec3& ground, Random&) const
	{
		for (int z = -4; z <= 4; ++z)
			for (int x = -4; x <= 4; ++x)
			{
				const int far = std::max(std::abs(x), std::abs(z));
				if (std::abs(x) + std::abs(z) > 6) continue;
				for (int y = -4; y <= 0; ++y) out.SetWorld(ground + ivec3(x, y, z), y == 0 && (far < 2 || far == 3) ? m_Inlay : m_Floor);
				for (int y = 1; y <= 9; ++y) out.SetWorld(ground + ivec3(x, y, z), kAir);
			}
		for (int corner = 0; corner < 4; ++corner)
			for (int y = 1; y <= 4; ++y) out.SetWorld(ground + ivec3(corner & 1 ? 3 : -3, y, corner & 2 ? 3 : -3), y == 4 ? m_Lamp : m_Post);
		out.SetWorld(ground + ivec3(0, 1, 0), m_Hearth);
		out.SetWorld(ground + ivec3(2, 1, 0), m_Temper);
		out.SetWorld(ground + ivec3(-2, 1, 0), m_Way);
	}
}
