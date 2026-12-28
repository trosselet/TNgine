#pragma once

#include "BlockKinds.h"
#include "FluidBlock.h"

namespace Strates
{
	// Molten glass: a slow fluid that lights up, burns who bathes in it, and sets as soon as water touches it.
	class MoltenBlock final : public FluidBlock
	{
	public:
		MoltenBlock(std::string id, std::string name);
		void OnSet(World& world, const glm::ivec3& at) const override;
		void OnWake(World& world, const glm::ivec3& at) const override;
		void OnTick(World& world, const glm::ivec3& at, Random& dice) const override;
		// Makes glass of it. False when there is none there.
		static bool Harden(World& world, const glm::ivec3& at);
	};

	// An old jar: broken, it gives what was in it.
	class JarBlock final : public PropBlock
	{
	public:
		JarBlock(std::string id, std::string name);
		std::vector<Drop> Leaves(const BrokenBlock& broken, Random& dice) const override;
	};
}
