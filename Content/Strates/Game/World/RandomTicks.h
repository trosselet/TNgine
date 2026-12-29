#pragma once

#include <Game/Base/Noise.h>

#include "World.h"

namespace Strates
{
	// Lets the blocks that change by themselves do so: cells picked at random around the player, so that
	// it costs the same however many of them there are.
	class RandomTicks
	{
	public:
		static constexpr int kReach = 2;             // columns around the player
		static constexpr float kPicks = 300.0f * float(kSectionsHigh);     // a second, in each column: a cell about every 110 s

		explicit RandomTicks(std::uint64_t seed) : m_Dice(seed) {}
		void Update(World& world, const glm::vec3& center, float rate, float dt);

	private:
		Random m_Dice;
		float m_Owed = 0.0f;
	};
}
