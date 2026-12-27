#include "Feature.h"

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

	Tuft::Tuft(const BlockRegistry& blocks, std::string_view plant) : m_Plant(blocks.Find(plant)) {}

	void Tuft::Place(ColumnBuilder& out, const glm::ivec3& ground, Random&) const
	{
		PutIfEmpty(out, ground + glm::ivec3(0, 1, 0), m_Plant);
	}
}
