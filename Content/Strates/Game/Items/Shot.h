#pragma once

#include <string>

#include <glm/glm.hpp>

namespace Strates
{
	// What is thrown or shot, and what it does where it lands (Creatures/Volley.h carries it there).
	struct Shot
	{
		enum class Look : unsigned char { Shard, Arrow, Orb, Flask };

		float Harm = 0.0f;         // 0: nothing was thrown
		float Speed = 0.0f;
		glm::vec3 Color{ 1.0f };
		Look As = Look::Shard;
		float Weight = 11.0f;      // how it falls
		int Pierce = 0;            // creatures it goes through
		float Burst = 0.0f;        // blocks around, where it lands
		float Burn = 0.0f, Chill = 0.0f;   // seconds
		int Digs = -1;             // the hardest grade of rock its burst breaks; under 0: none
		std::string Leaves;        // the item found again in what stopped it
		float Size = 1.0f;         // of what one sees
		bool Returned = false;     // struck back at who threw it
		std::string Plants;        // the block its burst leaves there
	};
}
