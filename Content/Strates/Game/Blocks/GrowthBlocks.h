#pragma once

#include <memory>

#include "BlockKinds.h"
#include "MachineBlocks.h"

namespace Strates
{
	class Feature;

	// A young tree: in the light it grows, then becomes what stands in the land (Generation/Feature.h), when there is room.
	class SaplingBlock final : public PlantBlock
	{
	public:
		using Tree = std::function<std::unique_ptr<Feature>(const BlockRegistry& blocks)>;
		static constexpr int kGrown = 2;

		SaplingBlock(std::string id, std::string name, Tree tree);
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
		bool CanStay(const World& world, const glm::ivec3& at) const override;
		const char* Needs() const override { return "Saplings grow on Moss, Dirt or Snow"; }
		void OnTick(World& world, const glm::ivec3& at, Random& dice) const override;
		bool Grows() const override { return true; }
		bool Feed(World& world, const glm::ivec3& at, Random& dice) const override;

	private:
		// Its whole tree, at once. False: something is in the way of its trunk, and nothing changed.
		bool Rise(World& world, const glm::ivec3& at, Random& dice) const;

		Tree m_Tree;
	};

	// Waters what grows around it, which then grows twice as fast.
	class SprinklerBlock final : public MachineBlock
	{
	public:
		static constexpr int kReach = 4;

		SprinklerBlock(std::string id, std::string name) : MachineBlock(std::move(id), std::move(name)) { m_Traits.Ticks = true; }
		void OnTick(World& world, const glm::ivec3& at, Random& dice) const override;
	};
}
