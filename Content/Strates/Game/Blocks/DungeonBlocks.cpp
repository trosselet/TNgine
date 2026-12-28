#include "DungeonBlocks.h"

#include <iterator>

#include <Game/Base/Noise.h>
#include <Game/Meshing/ShapeBuilder.h>
#include <Game/World/World.h>

namespace Strates
{
	namespace { constexpr float kWarning = 0.45f, kStays = 1.1f; }

	SpikeBlock::SpikeBlock(std::string id, std::string name) : GroundedBlock(std::move(id), std::move(name))
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = false;
		m_Traits.LightLoss = 0;
	}

	void SpikeBlock::OnTouched(World& world, const glm::ivec3& at) const
	{
		if (!world.GetMeta(at)) world.SetBlock(at, Id(), 1);
		else world.Wake(at, kStays);   // one that was saved half way
	}

	void SpikeBlock::OnSet(World& world, const glm::ivec3& at) const
	{
		if (const std::uint8_t meta = world.GetMeta(at)) world.Wake(at, meta == kOut ? kStays : kWarning);
	}

	void SpikeBlock::OnWake(World& world, const glm::ivec3& at) const
	{
		if (const std::uint8_t meta = world.GetMeta(at)) world.SetBlock(at, Id(), meta == kOut ? 0 : kOut);
	}

	void SpikeBlock::BuildShape(ShapeBuilder& shape, std::uint8_t meta) const
	{
		shape.Box({ 0.0625f, 0.0f, 0.0625f }, { 0.9375f, meta == 1 ? 0.03125f : 0.0625f, 0.9375f }, m_Traits.Tiles);
		if (meta != kOut) return;
		for (int z = 0; z < 3; ++z)
			for (int x = 0; x < 3; ++x)
			{
				const glm::vec3 foot(0.17f + 0.27f * float(x), 0.0625f, 0.17f + 0.27f * float(z));
				shape.Box(foot, foot + glm::vec3(0.12f, (x + z) % 2 ? 0.50f : 0.68f, 0.12f), m_Traits.Tiles);
			}
	}

	std::vector<Drop> KeyChest::Leaves(const BrokenBlock&, Random&) const { return { { "cle_donjon", 1 } }; }

	std::vector<Drop> HoardBlock::Leaves(const BrokenBlock& broken, Random& dice) const
	{
		static const Drop riches[] = { { "plaque_aurine", 4 }, { "plaque_verdine", 5 }, { "sel_trempe", 4 }, { "coeur_strate", 2 }, { "eclat_creux", 8 }, { "perlune", 8 } };
		static const char* const keepsakes[] = { "lame_gardien", "oeil_donjon", "cape_ombre" };
		std::vector<Drop> out = CacheBlock::Leaves(broken, dice);
		const int first = dice.Range(0, int(std::size(riches)) - 1);
		for (int i = 0; i < 3; ++i) out.push_back(riches[std::size_t(first + i) % std::size(riches)]);
		out.push_back({ keepsakes[dice.Range(0, int(std::size(keepsakes)) - 1)], 1 });
		return out;
	}
}
