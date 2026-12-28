#pragma once

namespace Strates
{
	// What someone is helped with, by what it wears (Trinket), drank (Brew) or chose (Talents). Those of several add up.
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
		float Swims = 0.0f;        // share added in the water
		bool Fireproof = false;    // molten glass does nothing to it
		bool Clear = false;        // sees far under water
		float Ballast = 0.0f;      // share of a fall it takes
		float Warding = 0.0f;      // share of a blow it takes
		float Mends = 0.0f;        // vigour given back each second
		float Finds = 0.0f;        // chance added to find twice as much
		bool Veins = false;        // breaks the rest of a vein too
		float Blows = 0.0f, Aim = 0.0f;   // shares added by hand, and from afar
		float Spoils = 0.0f;       // vigour given back by each creature that falls
		float Fury = 0.0f;         // share added when badly hurt
		int Pierce = 0;            // creatures a shot goes through

		Boons& operator+=(const Boons& other);
	};
}
