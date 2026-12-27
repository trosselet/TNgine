#pragma once

namespace Strates
{
	// What someone is helped with, by what it wears (Trinket) or drank (Brew). Those of several add up.
	struct Boons
	{
		int Leaps = 0;             // jumps in the air
		bool Climbs = false;       // goes up walls, the jump held
		bool Slips = false;        // darts forward from the air (sinking key)
		bool Glides = false;       // falls slowly, the jump held
		float Reach = 0.0f;        // blocks
		float Dig = 0.0f, Force = 0.0f, Pace = 0.0f;   // shares added
		float Insulation = 0.0f;   // share of the lost warmth it saves
		float Lungs = 0.0f;        // share of the breath it saves
		float Ballast = 0.0f;      // share of a fall it takes
		float Warding = 0.0f;      // share of a blow it takes
		float Mends = 0.0f;        // vigour given back each second

		Boons& operator+=(const Boons& other);
	};
}
