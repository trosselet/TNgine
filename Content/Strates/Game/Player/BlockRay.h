#pragma once

#include <Game/Base/Types.h>

namespace Strates
{
	class World;

	struct BlockHit
	{
		bool Hit = false;
		glm::ivec3 Block{ 0 };
		Face Side = Face::Up;      // the face that was reached
		float Distance = 0.0f;
	};

	// The first targetable block along a ray, cell after cell.
	BlockHit CastBlockRay(const World& world, const glm::vec3& origin, const glm::vec3& direction, float reach, bool stillWater = false);   // stillWater: stops there too
}
