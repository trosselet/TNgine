#pragma once

#include <Game/Render/Edge.h>

#include "Item.h"

namespace Strates
{
	// Builds on every block of a face like the one aimed at that touches it: a wall grows by a layer at once. The blocks
	// come from the bag.
	class BuildingWand final : public Item
	{
	public:
		BuildingWand(std::string key, std::string name, int most, glm::vec3 color) : Item(std::move(key), std::move(name)), m_Most(most), m_Color(color) {}

		int MaxStack() const override { return 1; }
		bool Repeats() const override { return false; }
		bool Use(UseContext& context) const override;
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

		// Where it would build, the closest first: as many as it can and as the bag has.
		std::vector<glm::ivec3> Plan(const World& world, const BlockHit& target, const Inventory& bag, const glm::vec3& bodyLow, const glm::vec3& bodyHigh) const;
		// The edges of all these cells taken as one shape, from `origin`.
		static std::vector<Edge> Frame(const std::vector<glm::ivec3>& cells, const glm::ivec3& origin);
		// Plain blocks only: nothing one opens, nor that has a shape of its own.
		static bool Extends(const Block& block);

	private:
		int m_Most;
		glm::vec3 m_Color;
	};
}
