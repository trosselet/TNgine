#pragma once

#include "Inventory.h"

namespace Strates
{
	// Tools and slings can be tempered again and again: each time harder, quicker and longer lived.
	struct Tempering
	{
		static constexpr int kMost = 5;
		static const char* Salt() { return "sel_trempe"; }
		static const char* Plate() { return "plaque_ferrane"; }
		// What the next time costs.
		static int Salts(int temper) { return 1 + temper; }
		static int Plates(int temper) { return 1 + temper; }

		static bool Takes(const ItemStack& stack) { return !stack.Empty() && stack.What->Lifetime() > 0 && stack.Temper < kMost; }
		static bool CanTemper(const Inventory& bag, int slot, const ItemRegistry& items)
		{
			const ItemStack& stack = bag.At(slot);
			return Takes(stack) && bag.CountOf(*items.Find(Salt())) >= Salts(stack.Temper) && bag.CountOf(*items.Find(Plate())) >= Plates(stack.Temper);
		}
		// Pays and tempers; its wear is mended too.
		static bool Do(Inventory& bag, int slot, const ItemRegistry& items)
		{
			if (!CanTemper(bag, slot, items)) return false;
			const int temper = bag.At(slot).Temper;
			bag.Take(*items.Find(Salt()), Salts(temper));
			bag.Take(*items.Find(Plate()), Plates(temper));
			bag.Harden(slot);
			return true;
		}
	};
}
