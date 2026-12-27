#pragma once

#include "Recipe.h"

namespace Strates
{
	// Everything that can be carried and is not a block.
	void RegisterGameItems(ItemRegistry& items);
	void RegisterGameRecipes(RecipeBook& book);
}
