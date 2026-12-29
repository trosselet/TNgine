#pragma once

#include <string>
#include <vector>

#include "Inventory.h"

namespace Strates
{
	// What one reads about a thing one points at: its name, then what it is worth as it is now, a line each.
	// The numbers come from the item itself; what only its kind knows, it tells (Item::Tell).
	namespace Facts
	{
		std::string TitleOf(const ItemStack& stack);
		std::vector<std::string> Of(const ItemStack& stack);
		std::string Sheet(const ItemStack& stack);         // all of it, for a tooltip

		// "7", "7.5": one decimal at most.
		std::string Number(float value);
		std::string Percent(float share);
	}
}
