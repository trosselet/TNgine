#include "Feature.h"

#include <algorithm>
#include <cstdlib>

#include <cmath>

namespace Strates
{
	namespace
	{
		void PutIfEmpty(ColumnBuilder& out, const glm::ivec3& at, BlockId block)
		{
			if (out.Holds(at) && out.GetWorld(at) == kAir) out.SetWorld(at, block);
		}
	}

	LayeredTree::LayeredTree(const BlockRegistry& blocks, int smallest, int tallest)
		: m_Trunk(blocks.Find("lamellier")), m_Leaves(blocks.Find("lamelles")), m_Smallest(smallest), m_Tallest(tallest) {}

	void LayeredTree::Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const
	{
		const int height = dice.Range(m_Smallest, m_Tallest);
		const int discs = height > 9 ? 3 : 2;
		for (int disc = 0; disc < discs; ++disc)
		{
			const int y = height - disc * 3;
			const float radius = 2.3f + float(disc) * 1.2f + dice.Unit() * 0.6f;
			const int span = int(radius) + 1;
			for (int dz = -span; dz <= span; ++dz)
				for (int dx = -span; dx <= span; ++dx)
				{
					const float distance = std::sqrt(float(dx * dx + dz * dz));
					if (distance > radius) continue;
					PutIfEmpty(out, ground + glm::ivec3(dx, y, dz), m_Leaves);
					if (distance < radius - 1.7f) PutIfEmpty(out, ground + glm::ivec3(dx, y + 1, dz), m_Leaves);
				}
		}
		for (int y = 1; y < height; ++y) out.SetWorld(ground + glm::ivec3(0, y, 0), m_Trunk);
	}

	LanternReed::LanternReed(const BlockRegistry& blocks) : m_Stem(blocks.Find("flutier")), m_Bulb(blocks.Find("bulbe")) {}

	void LanternReed::Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const
	{
		const int height = dice.Range(4, 8);
		for (int y = 1; y < height; ++y) out.SetWorld(ground + glm::ivec3(0, y, 0), m_Stem);
		out.SetWorld(ground + glm::ivec3(0, height, 0), m_Bulb);
	}

	Cairn::Cairn(const BlockRegistry& blocks, std::string_view stone) : m_Stone(blocks.Find(stone)) {}

	void Cairn::Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const
	{
		int width = dice.Range(2, 3);
		glm::ivec3 at = ground;
		for (int layer = 0; layer < 4 && width > 0; ++layer)
		{
			for (int dz = 0; dz < width; ++dz)
				for (int dx = 0; dx < width; ++dx) out.SetWorld(at + glm::ivec3(dx, layer, dz), m_Stone);
			if (dice.Chance(0.6f)) --width;
			at += glm::ivec3(dice.Range(0, 1), 0, dice.Range(0, 1));
		}
	}

	StoneColumns::StoneColumns(const BlockRegistry& blocks, std::string_view stone, std::string_view fire) : m_Stone(blocks.Find(stone)), m_Fire(blocks.Find(fire)) {}

	void StoneColumns::Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const
	{
		const float wide = 2.0f + 2.2f * dice.Unit();
		const int tall = dice.Range(4, 11);
		for (int dz = -4; dz <= 4; ++dz)
			for (int dx = -4; dx <= 4; ++dx)
			{
				const float far = std::sqrt(float(dx * dx + dz * dz)), luck = dice.Unit();   // drawn for every cell: the same from every column
				if (far > wide) continue;
				const int high = int(float(tall) * (1.0f - 0.7f * far / wide) + 3.0f * luck);
				const bool burns = luck < 0.14f;
				for (int y = -3; y <= (burns ? 0 : high); ++y) out.SetWorld(ground + glm::ivec3(dx, y, dz), burns ? m_Fire : m_Stone);
			}
	}

	Spire::Spire(const BlockRegistry& blocks, std::string_view matter, int smallest, int tallest) : m_Matter(blocks.Find(matter)), m_Smallest(smallest), m_Tallest(tallest) {}

	void Spire::Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const
	{
		const int tall = dice.Range(m_Smallest, m_Tallest);
		const float wide = 0.8f + float(tall) * 0.14f;
		const glm::vec2 lean = glm::vec2(dice.Unit() - 0.5f, dice.Unit() - 0.5f) * 4.0f;
		for (int y = 0; y <= tall; ++y)
		{
			const float up = float(y) / float(tall), radius = wide * (1.0f - up) + 0.3f;
			const glm::vec2 middle = lean * up * up;
			for (int dz = -5; dz <= 5; ++dz)
				for (int dx = -5; dx <= 5; ++dx)
					if (glm::length(glm::vec2(float(dx), float(dz)) - middle) <= radius) out.SetWorld(ground + glm::ivec3(dx, y, dz), m_Matter);
		}
	}

	Parasol::Parasol(const BlockRegistry& blocks) : m_Stem(blocks.Find("ombelle_pied")), m_Cap(blocks.Find("ombelle")), m_Light(blocks.Find("bulbe")) {}

	void Parasol::Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const
	{
		const int tall = dice.Range(6, 13);
		const float wide = 3.0f + 2.2f * dice.Unit();
		for (int dz = -5; dz <= 5; ++dz)
			for (int dx = -5; dx <= 5; ++dx)
			{
				const float far = std::sqrt(float(dx * dx + dz * dz));
				if (far > wide) continue;
				const bool rim = far > wide - 1.0f;
				PutIfEmpty(out, ground + glm::ivec3(dx, rim ? tall - 1 : tall, dz), m_Cap);
				if (rim && (dx + dz) % 2 == 0) PutIfEmpty(out, ground + glm::ivec3(dx, tall - 2, dz), m_Cap);
				if (far < wide - 2.2f) PutIfEmpty(out, ground + glm::ivec3(dx, tall + 1, dz), m_Cap);
			}
		PutIfEmpty(out, ground + glm::ivec3(1, tall - 1, 0), m_Light);
		PutIfEmpty(out, ground + glm::ivec3(-1, tall - 1, 0), m_Light);
		for (int y = 1; y < tall; ++y) out.SetWorld(ground + glm::ivec3(0, y, 0), m_Stem);
	}

	Tuft::Tuft(const BlockRegistry& blocks, std::string_view plant) : m_Plant(blocks.Find(plant)) {}

	void Tuft::Place(ColumnBuilder& out, const glm::ivec3& ground, Random&) const
	{
		PutIfEmpty(out, ground + glm::ivec3(0, 1, 0), m_Plant);
	}

	SunkenVault::SunkenVault(const BlockRegistry& blocks)
		: m_Wall(blocks.Find("appareil")), m_Floor(blocks.Find("nuitee")), m_Lamp(blocks.Find("bulbe")), m_Cache(blocks.Find("cache")), m_Glass(blocks.Find("vitrail")) {}

	void SunkenVault::Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const
	{
		constexpr int kDeep = 13, kWide = 5, kTall = 5;
		const glm::ivec3 floor = ground - glm::ivec3(0, kDeep, 0);
		// The room: walls of coursed shale, a lamp in each corner.
		for (int y = 0; y <= kTall; ++y)
			for (int z = -kWide; z <= kWide; ++z)
				for (int x = -kWide; x <= kWide; ++x)
				{
					const bool wall = std::max(std::abs(x), std::abs(z)) == kWide || y == kTall;
					out.SetWorld(floor + glm::ivec3(x, y, z), y == 0 ? m_Floor : wall ? ((x + z + y) % 5 == 0 && y == 3 ? m_Glass : m_Wall) : kAir);
				}
		for (int corner = 0; corner < 4; ++corner)
			out.SetWorld(floor + glm::ivec3(corner & 1 ? 4 : -4, kTall - 1, corner & 2 ? 4 : -4), m_Lamp);
		// No tree over the way in.
		for (int y = 1; y <= 14; ++y)
			for (int z = -3; z <= 3; ++z)
				for (int x = -3; x <= 3; ++x) out.SetWorld(ground + glm::ivec3(x, y, z), kAir);
		// The stair: eight steps a turn around a post, lined where it goes through the ground.
		static const glm::ivec2 ring[8] = { { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 } };
		for (int y = 1; y <= kDeep + 3; ++y)
		{
			for (int z = -2; z <= 2; ++z)
				for (int x = -2; x <= 2; ++x)
				{
					const bool edge = std::max(std::abs(x), std::abs(z)) == 2;
					if (edge && (y < kTall || y > kDeep)) continue;
					out.SetWorld(floor + glm::ivec3(x, y, z), edge ? m_Wall : kAir);
				}
			if (y > kDeep) continue;
			out.SetWorld(floor + glm::ivec3(0, y, 0), m_Wall);
			out.SetWorld(floor + glm::ivec3(ring[y % 8].x, y, ring[y % 8].y), m_Wall);
		}
		for (int corner = 0; corner < 4; ++corner)
			for (int y = 1, tall = dice.Range(2, 5); y <= tall; ++y) out.SetWorld(ground + glm::ivec3(corner & 1 ? 3 : -3, y, corner & 2 ? 3 : -3), y == tall ? m_Lamp : m_Wall);
		// One to three caches along the walls.
		for (int i = 0, caches = dice.Range(1, 3); i < caches; ++i)
			out.SetWorld(floor + (i == 0 ? glm::ivec3(0, 1, 4) : i == 1 ? glm::ivec3(4, 1, 0) : glm::ivec3(-4, 1, 0)), m_Cache);
	}
}
