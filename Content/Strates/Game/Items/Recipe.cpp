#include "Recipe.h"

#include <algorithm>
#include <stdexcept>

#include "Rune.h"

namespace Strates
{
	const Item& RecipeBook::Known(const std::string& key) const
	{
		const Item* item = m_Items.Find(key);
		if (!item) throw std::runtime_error("a recipe uses an unknown item: " + key);
		return *item;
	}

	void RecipeBook::Add(Station where, const std::string& result, int count, const std::vector<std::pair<std::string, int>>& pile)
	{
		Recipe recipe{ &Known(result), count, where, {} };
		for (const auto& [key, layers] : pile) recipe.Pile.push_back({ &Known(key), layers });
		m_Recipes.push_back(std::move(recipe));
	}

	std::vector<const Recipe*> RecipeBook::At(Station station) const
	{
		std::vector<const Recipe*> out;
		for (const Recipe& recipe : m_Recipes) if (recipe.Where == station) out.push_back(&recipe);
		if (station != Station::Hand && station != Station::Trade) for (const Recipe& recipe : m_Recipes) if (recipe.Where == Station::Hand) out.push_back(&recipe);
		return out;
	}

	bool RecipeBook::CanMake(const Recipe& recipe, const Inventory& bag)
	{
		return Times(recipe, [&](const Item& item) { return bag.CountOf(item); }) > 0;
	}

	int RecipeBook::Times(const Recipe& recipe, const std::function<int(const Item&)>& has)
	{
		int times = std::max(1, recipe.Result->MaxStack() / std::max(1, recipe.Count));
		for (const Layer& layer : recipe.Pile)
		{
			int needed = 0;   // the same thing may be in several layers
			for (const Layer& other : recipe.Pile) if (other.What == layer.What) needed += other.Count;
			if (needed > 0) times = std::min(times, has(*layer.What) / needed);
		}
		return times;
	}

	bool RecipeBook::Make(const Recipe& recipe, Inventory& bag)
	{
		if (!CanMake(recipe, bag)) return false;
		const ItemStack result = Result(recipe, [&](const Item& item) { return bag.Last(item); });
		Inventory after = bag;
		for (const Layer& layer : recipe.Pile) after.Take(*layer.What, layer.Count);
		if (!after.Put(result)) return false;
		bag = after;
		return true;
	}

	ItemStack RecipeBook::Result(const Recipe& recipe, const std::function<const ItemStack*(const Item&)>& used)
	{
		ItemStack result{ recipe.Result, recipe.Count };
		if (recipe.Count != 1 || recipe.Result->Lifetime() == 0) return result;
		for (const Layer& layer : recipe.Pile)
			if (const ItemStack* from = layer.What->Lifetime() > 0 ? used(*layer.What) : nullptr; from)
			{
				result.Temper = std::max(result.Temper, from->Temper);
				if (from->Set && from->Set->Fits(*recipe.Result)) result.Set = from->Set;
			}
		return result;
	}
}
