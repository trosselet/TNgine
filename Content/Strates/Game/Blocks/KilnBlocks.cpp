#include "KilnBlocks.h"

#include <Game/Base/Noise.h>
#include <Game/World/World.h>

namespace Strates
{
	MoltenBlock::MoltenBlock(std::string id, std::string name) : FluidBlock(std::move(id), std::move(name), 3)
	{
		m_Traits.Hot = true;
		m_Traits.Pass = RenderPass::Opaque;
	}

	void MoltenBlock::OnSet(World& world, const glm::ivec3& at) const { world.Wake(at, world.GetMeta(at) == kFalling ? 0.25f : 0.7f); }

	bool MoltenBlock::Harden(World& world, const glm::ivec3& at)
	{
		return world.TraitsAt(at).Hot && world.SetBlock(at, world.Blocks().Find("vitrail"));
	}

	void MoltenBlock::OnWake(World& world, const glm::ivec3& at) const
	{
		for (int face = 0; face < kFaces; ++face)
			if (const BlockTraits& there = world.TraitsAt(at + FaceNormal(face)); there.Fluid && !there.Hot) { Harden(world, at); return; }
		FluidBlock::OnWake(world, at);
	}

	void MoltenBlock::OnTick(World& world, const glm::ivec3& at, Random&) const { if (world.GetMeta(at) != 0) world.Wake(at, 0.7f); }

	JarBlock::JarBlock(std::string id, std::string name) : PropBlock(std::move(id), std::move(name), glm::vec3(0.1875f, 0.0f, 0.1875f), glm::vec3(0.8125f, 0.8125f, 0.8125f)) {}

	std::vector<Drop> JarBlock::Leaves(const BrokenBlock&, Random& dice) const
	{
		static const Drop finds[] = { { "eclat_cobalt", 2 }, { "eclat_aurine", 2 }, { "eclat_braisite", 4 }, { "ecaille_braise", 1 }, { "sel_trempe", 1 }, { "fiole", 2 }, { "feuillete", 2 }, { "fleur_verre", 2 } };
		std::vector<Drop> out;
		for (int i = dice.Range(1, 2); i > 0; --i) out.push_back(finds[dice.Range(0, int(std::size(finds)) - 1)]);
		return out;
	}
}
