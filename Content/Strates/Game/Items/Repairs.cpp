#include "Repairs.h"

#include <algorithm>
#include <cmath>

#include <Game/Session/StorageNetwork.h>

#include "Tempering.h"

namespace Strates::Repairs
{
	namespace
	{
		float ShareLeft(const ItemStack& stack) { return 1.0f - float(stack.Wear) / float(std::max(stack.Lifetime(), 1)); }
		// The handle and the ties: they do not wear.
		bool Lesser(const Item& item) { return item.Key() == "hampe" || item.Key() == "lamelles"; }
	}

	bool Needs(const ItemStack& stack) { return !stack.Empty() && stack.What->Lifetime() > 0 && stack.Wear > 0; }

	Cost For(const Item& item, const RecipeBook& book, const ItemRegistry& items)
	{
		const Layer* best = nullptr;
		for (const Recipe& recipe : book.All())
		{
			if (recipe.Result != &item || recipe.Where == Station::Trade) continue;
			for (const Layer& layer : recipe.Pile)
			{
				if (layer.What->Lifetime() > 0) continue;   // the thing it was before
				const bool better = !best || (Lesser(*best->What) && !Lesser(*layer.What)) || (Lesser(*best->What) == Lesser(*layer.What) && layer.Count > best->Count);
				if (better) best = &layer;
			}
			if (best) break;
		}
		if (!best) return { items.Find(Tempering::Salt()), 0.34f };
		return { best->What, std::min(1.0f, 1.2f / float(best->Count)) };
	}

	std::vector<int> Worn(const Inventory& bag)
	{
		std::vector<int> slots;
		for (int slot = 0; slot < bag.Slots(); ++slot) if (Needs(bag.At(slot))) slots.push_back(slot);
		std::stable_sort(slots.begin(), slots.end(), [&](int a, int b) { return ShareLeft(bag.At(a)) < ShareLeft(bag.At(b)); });
		return slots;
	}

	int After(const ItemStack& stack, const Cost& cost) { return std::max(0, stack.Wear - std::max(1, int(std::ceil(float(stack.Lifetime()) * cost.Share)))); }

	bool Do(Inventory& bag, int slot, const Cost& cost, StorageNetwork* chests)
	{
		if (slot < 0 || slot >= bag.Slots() || !cost.What || !Needs(bag.At(slot))) return false;
		if (bag.CountOf(*cost.What) > 0) bag.Take(*cost.What, 1);
		else
		{
			Inventory hand;   // not through the bag, that may be full
			if (!chests || chests->Withdraw({ cost.What, 1 }, 1, hand) != 1) return false;
		}
		bag.Mark(slot, After(bag.At(slot), cost));
		return true;
	}
}
