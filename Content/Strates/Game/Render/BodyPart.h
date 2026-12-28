#pragma once

#include <Game/Base/Types.h>

namespace Strates
{
	// A box of a creature, turned as it likes, covered with one tile.
	struct BodyPart
	{
		glm::vec3 Center{ 0.0f };              // in the world
		glm::vec3 Half{ 0.5f };
		glm::mat3 Turn{ 1.0f };
		glm::vec3 Color{ 1.0f };
		std::uint16_t Tile = 0;
		float Grain = 0.0f;                    // over 0: tiles across a block of it, as the world shows them (1 / its scale)
		float Glow = 0.0f;                     // 1: shines by itself
		float Sky = 1.0f, Lamp = 0.0f;         // light where it is, 0..1 (filled by the population)
	};
}
