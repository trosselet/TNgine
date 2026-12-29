#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Inventory.h"

namespace Strates
{
	// Things are made as the world is: by laying one layer over another, then pressing or heating the pile.
	struct Layer
	{
		const Item* What = nullptr;
		int Count = 1;
	};

	struct Recipe
	{
		const Item* Result = nullptr;
		int Count = 1;
		Station Where = Station::Hand;
		std::vector<Layer> Pile;   // from the bottom
	};

	class RecipeBook
	{
	public:
		explicit RecipeBook(const ItemRegistry& items) : m_Items(items) {}

		// Items by their keys; throws when one does not exist.
		void Add(Station where, const std::string& result, int count, const std::vector<std::pair<std::string, int>>& pile);

		// What can be made at a station: its own recipes and those made by hand.
		std::vector<const Recipe*> At(Station station) const;
		const std::vector<Recipe>& All() const { return m_Recipes; }

		// How many times it can be made in a row with what there is of each thing, up to a stack of the result.
		static int Times(const Recipe& recipe, const std::function<int(const Item&)>& has);
		static bool CanMake(const Recipe& recipe, const Inventory& bag);
		// Takes the layers and gives the result. False, and nothing changes, when some are missing or
		// the result would not fit.
		static bool Make(const Recipe& recipe, Inventory& bag);
		// The result, with the upgrades and the rune of the gear it is made from; `used` finds what will be taken.
		static ItemStack Result(const Recipe& recipe, const std::function<const ItemStack*(const Item&)>& used);

	private:
		const Item& Known(const std::string& key) const;
		const ItemRegistry& m_Items;
		std::vector<Recipe> m_Recipes;
	};
}
