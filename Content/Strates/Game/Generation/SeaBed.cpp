#include "SeaBed.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Strates
{
	using glm::ivec3;

	CoralHead::CoralHead(const BlockRegistry& blocks) : m_Kinds{ blocks.Find("corail_rose"), blocks.Find("corail_or"), blocks.Find("corail_bleu") } {}

	void CoralHead::Place(ColumnBuilder& out, const ivec3& ground, Random& dice) const
	{
		const BlockId coral = m_Kinds[dice.Range(0, 2)];
		const int room = kSeaLevel - ground.y - 2;   // stays under the surface
		const int shape = dice.Range(0, 2), tall = std::min(room, dice.Range(2, 6));
		const auto put = [&](int x, int y, int z) { if (y <= room) out.SetWorld(ground + ivec3(x, y, z), coral); };
		if (shape == 0)   // arms that part and rise
		{
			for (int y = 1; y <= tall; ++y) put(0, y, 0);
			for (int arm = 0; arm < 4; ++arm)
			{
				const ivec3 way = arm < 2 ? ivec3(arm * 2 - 1, 0, 0) : ivec3(0, 0, arm * 2 - 5);
				const int from = dice.Range(1, std::max(1, tall - 1)), out1 = dice.Range(1, 3), up = dice.Range(1, 3);
				for (int i = 1; i <= out1; ++i) put(way.x * i, from, way.z * i);
				for (int i = 1; i <= up; ++i) put(way.x * out1, from + i, way.z * out1);
			}
		}
		else if (shape == 1)   // a dome
		{
			const float wide = 1.6f + 1.6f * dice.Unit();
			for (int y = 0; y <= 3; ++y) for (int z = -3; z <= 3; ++z) for (int x = -3; x <= 3; ++x)
				if (float(x * x + z * z) + 1.7f * float(y * y) <= wide * wide) put(x, y, z);
		}
		else   // a table
		{
			const float wide = 2.0f + 1.4f * dice.Unit();
			for (int y = 1; y < tall; ++y) put(0, y, 0);
			for (int z = -3; z <= 3; ++z) for (int x = -3; x <= 3; ++x) if (float(x * x + z * z) <= wide * wide) put(x, tall, z);
		}
	}

	Wreck::Wreck(const BlockRegistry& blocks)
		: m_Hull(blocks.Find("planches")), m_Beam(blocks.Find("lamellier")), m_Cache(blocks.Find("cache")), m_Shell(blocks.Find("coquille")), m_Lamp(blocks.Find("algue_lueur")), m_Water(blocks.Find("eau")) {}

	void Wreck::Place(ColumnBuilder& out, const ivec3& ground, Random& dice) const
	{
		const bool turned = dice.Chance(0.5f);
		const int hole = dice.Range(-3, 2);
		const std::uint32_t worn = dice.Next();
		const auto at = [&](int along, int y, int across) { return ground + (turned ? ivec3(across, y, along) : ivec3(along, y, across)); };
		for (int along = -6; along <= 6; ++along)
		{
			const int far = std::abs(along), half = far >= 6 ? 0 : far >= 4 ? 1 : 2;   // pointed at both ends
			for (int y = 0; y <= 3; ++y)
				for (int across = -half; across <= half; ++across)
				{
					const bool wall = std::abs(across) == half || y == 0;
					const bool gone = (across > 0 && y > 0 && std::abs(along - hole) <= 1) || (y == 3 && HashCell(along, y, across, worn) % 3u == 0);
					out.SetWorld(at(along, y, across), wall && !gone ? (far % 4 == 0 && y > 0 ? m_Beam : m_Hull) : m_Water);
				}
		}
		for (int y = 1; y <= 5 && ground.y + y < kSeaLevel - 1; ++y) out.SetWorld(at(1, y, 0), m_Beam);   // what is left of the mast
		out.SetWorld(at(-4, 1, 0), m_Cache);
		out.SetWorld(at(4, 1, 0), m_Shell);
		out.SetWorld(at(-1, 1, -1), m_Lamp);
	}

	SeaBed::SeaBed(const BlockRegistry& blocks, std::uint32_t seed)
		: m_Seed(seed), m_Patches(seed + 50), m_Kelp(blocks.Find("algue")), m_Grass(blocks.Find("herbe_mer")), m_Lamp(blocks.Find("algue_lueur")), m_Shell(blocks.Find("coquille")), m_Water(blocks.Find("eau"))
	{
		m_Large.push_back({ std::make_shared<CoralHead>(blocks), 0.55f, 8, 4, true });
		m_Large.push_back({ std::make_shared<Wreck>(blocks), 0.80f, 56, 5, false });
	}

	void SeaBed::Sow(ColumnBuilder& out, const ivec3& ground) const
	{
		const ivec3 foot = ground + ivec3(0, 1, 0);
		if (const BlockId under = out.GetWorld(ground); out.GetWorld(foot) != m_Water || under == m_Water || under == kAir || under == m_Lamp || under == m_Shell) return;
		const int deep = kSeaLevel - ground.y, chance = int(HashCell(ground.x, 41, ground.z, m_Seed) % 1000u);
		const float weeds = m_Patches.At(float(ground.x) / 19.0f + 300.0f, float(ground.z) / 19.0f);
		if (chance >= 998 && deep >= 4) { out.SetWorld(foot, m_Shell); return; }
		if (chance >= 985 && deep >= 5) { out.SetWorld(foot, m_Lamp); return; }
		if (weeds > 0.12f && deep >= 4 && chance < 130)
		{
			const int tall = 1 + int(HashCell(ground.x, 42, ground.z, m_Seed) % std::uint32_t(std::min(deep - 2, 9)));
			for (int y = 0; y < tall && out.GetWorld(foot + ivec3(0, y, 0)) == m_Water; ++y) out.SetWorld(foot + ivec3(0, y, 0), m_Kelp);
			return;
		}
		if (weeds > -0.15f && chance < 330) out.SetWorld(foot, m_Grass);
	}
}
