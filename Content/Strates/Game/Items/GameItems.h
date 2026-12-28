#pragma once

#include "Recipe.h"

namespace Strates
{
	// Everything that can be carried and is not a block.
	void RegisterGameItems(ItemRegistry& items);
	void RegisterGameRecipes(RecipeBook& book);
	// The keys of every rune: chests hold one or another.
	const std::vector<const char*>& GameRunes();
}
