#pragma once

#include "Item.h"

namespace Strates
{
	// Worn on the back, in a place of its own: the bag has more room (Inventory::Widen).
	class Backpack final : public Item
	{
	public:
		Backpack(std::string key, std::string name, int more, glm::vec3 color) : Item(std::move(key), std::move(name)), m_More(more), m_Color(color) {}

		int More() const { return m_More; }   // slots, whole rows of them
		const glm::vec3& Color() const { return m_Color; }
		std::string Told() const { return std::to_string(m_More) + " more places in the bag"; }
		int MaxStack() const override { return 1; }
		bool Use(UseContext& context) const override;   // puts it on, in the place of the other
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

		// Puts it on instead of what is there, which goes to the bag. `with`: null to wear none. False, and nothing
		// changes, when what is in the bag would not fit.
		static bool Change(ItemStack& worn, const Backpack* with, Inventory& bag);

	private:
		int m_More;
		glm::vec3 m_Color;
	};
}
