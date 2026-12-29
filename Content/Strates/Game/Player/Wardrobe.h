#pragma once

#include <array>
#include <string>
#include <string_view>

namespace Strates
{
	class Item;
	class Player;
	struct ItemStack;

	// What someone wears, a place for each thing: what goes there, how it is put on from the bag, and taken off.
	namespace Wardrobe
	{
		enum class Place { Shoulders, Wing, Back, CharmA, CharmB, CharmC, Head, Legs, Feet };
		inline constexpr int kPlaces = 9;

		const ItemStack& At(const Player& player, Place place);
		bool Fits(Place place, const Item& item);

		std::string_view Shadow(Place place);           // the drawing (Render/Sprites.h) of what goes there
		std::string Told(const Player& player, Place place);   // what is worn there, or what the place is for

		enum class Outcome { Done, Nothing, Twice, Full };   // Twice: it already wears one; Full: the bag has no room for what comes off
		// Puts on what is in that slot of the bag; what was there goes to the bag.
		Outcome PutOn(Player& player, Place place, int slot);
		// Where it goes by itself: an empty place first, else the first one that fits.
		Outcome PutOn(Player& player, int slot);
		Outcome TakeOff(Player& player, Place place);
	}
}
