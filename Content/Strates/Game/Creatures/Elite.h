#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace Strates
{
	// What sets a rare one of a kind apart (Creature::Crown). To add one: a line in Elite.cpp and its relic in GameItems.cpp.
	struct EliteTrait
	{
		std::string Key, Name;         // before the name of its kind
		glm::vec3 Color{ 1.0f };
		float Vigour = 2.5f;           // times that of its kind
		float Haste = 1.0f;            // everything it does is that much quicker
		float Harm = 1.0f;             // times that of its blows and shots
		float Size = 1.15f;            // of what one sees
		float Chills = 0.0f;           // warmth taken by each blow
		float Drinks = 0.0f;           // share of its whole vigour that each blow gives it back
		int Splits = 0;                // how many plain ones come out of it when it falls
		std::string Relic;             // the item it may leave
	};

	const std::vector<EliteTrait>& EliteTraits();
}
