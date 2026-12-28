#pragma once

#include "Item.h"

namespace Strates
{
	// Paints what is Paintable. Used in the air, or on anything else, it takes the next colour; with Ctrl, the one
	// of the block it touches. The colour is kept in the stack, where tools keep their wear.
	class Brush final : public Item
	{
	public:
		using Item::Item;
		int MaxStack() const override { return 1; }
		bool Repeats() const override { return true; }
		std::optional<glm::vec3> Dot(int wear) const override;
		bool Use(UseContext& context) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;
	};
}
