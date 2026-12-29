#pragma once

#include "Inventory.h"

namespace Strates
{
	class Block;

	// Which slot of a bag holds the best thing for what one is about to do; what is in hand, then on the belt, wins
	// when several are as good.
	namespace RightTool
	{
		// How well it breaks that block: 0 when nothing would come out of it.
		float Worth(const ItemStack& stack, const Block& block);
		// What it strikes with in a second.
		float Worth(const ItemStack& stack);

		int For(const Inventory& bag, const Block& block);   // -1: nothing there is better than the hand
		int ForFoe(const Inventory& bag);                    // the same
	}
}
