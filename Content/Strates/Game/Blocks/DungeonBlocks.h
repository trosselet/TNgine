#pragma once

#include "BlockKinds.h"

namespace Strates
{
	// Steps on it: a moment later, spikes; then they go back. Meta: 0 at rest, 1 about to, 2 out.
	class SpikeBlock final : public GroundedBlock
	{
	public:
		static constexpr std::uint8_t kOut = 2;
		SpikeBlock(std::string id, std::string name);
		void OnTouched(World& world, const glm::ivec3& at) const override;
		void OnSet(World& world, const glm::ivec3& at) const override;
		void OnWake(World& world, const glm::ivec3& at) const override;
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
	};

	// Creatures come out of it as long as it stands (Session/Delve). Meta: which ones.
	class NestBlock final : public SolidBlock
	{
	public:
		using SolidBlock::SolidBlock;
	};

	// Holds the key of a dungeon.
	class KeyChest final : public CacheBlock
	{
	public:
		using CacheBlock::CacheBlock;
		std::vector<Drop> Leaves(const BrokenBlock& broken, Random& dice) const override;
	};

	// What a dungeon keeps.
	class HoardBlock final : public CacheBlock
	{
	public:
		using CacheBlock::CacheBlock;
		std::vector<Drop> Leaves(const BrokenBlock& broken, Random& dice) const override;
	};
}
