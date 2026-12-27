#pragma once

#include "Block.h"

namespace Strates
{
	// Water. Meta 0: still, it stays there for ever. 1..kReach: flowing, thinner and thinner. kFalling: a
	// fall, that starts again at full strength on the ground it reaches.
	class FluidBlock final : public Block
	{
	public:
		static constexpr int kReach = 5;
		static constexpr std::uint8_t kFalling = 8;

		FluidBlock(std::string id, std::string name, int lightLoss);
		Drop GetDrop() const override { return {}; }
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
		void OnSet(World& world, const glm::ivec3& at) const override;
		void OnNeighbourChanged(World& world, const glm::ivec3& at) const override { OnSet(world, at); }
		void OnWake(World& world, const glm::ivec3& at) const override;
		// Flowing over coral dust, it lays marl down. Also wakes what was cut short by a save.
		void OnTick(World& world, const glm::ivec3& at, Random& dice) const override;

		// How high it stands in its cell, 0..1.
		static float Level(std::uint8_t meta) { return meta == kFalling ? 1.0f : 0.875f - 0.14f * float(meta); }
		// Where the water of a cell goes, each axis -1..1; nothing where it is still.
		static glm::vec3 Current(const World& world, const glm::ivec3& at);

	private:
		static bool Open(const World& world, const glm::ivec3& at);          // it can go in there
		static bool Spreads(const World& world, const glm::ivec3& at);       // it goes sideways from there
		int Fed(const World& world, const glm::ivec3& at) const;             // the meta its neighbours give it; -1: dry
		void Enter(World& world, const glm::ivec3& at, std::uint8_t meta) const;
	};
}
