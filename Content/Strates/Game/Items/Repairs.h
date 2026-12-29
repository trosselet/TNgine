#pragma once

#include "Inventory.h"
#include "Recipe.h"

namespace Strates
{
	class StorageNetwork;

	// Worn things made good again with what they are made of. They keep what was done to them: upgrades and runes.
	namespace Repairs
	{
		// What one repair takes, one of it, and the share of its life it gives back. The fewer a thing is made of, the
		// more each gives; what no recipe makes takes Upgrade Salt.
		struct Cost { const Item* What = nullptr; float Share = 0.0f; };

		bool Needs(const ItemStack& stack);
		Cost For(const Item& item, const RecipeBook& book, const ItemRegistry& items);
		std::vector<int> Worn(const Inventory& bag);        // the slots of all that is worn, the most worn first
		int After(const ItemStack& stack, const Cost& cost);   // its wear once repaired
		// Pays from the bag, or else from the chests around. False, and nothing changes: nothing to pay with.
		bool Do(Inventory& bag, int slot, const Cost& cost, StorageNetwork* chests = nullptr);
	}
}
