#include "BlockRay.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <Game/World/World.h>

namespace Strates
{
	BlockHit CastBlockRay(const World& world, const glm::vec3& origin, const glm::vec3& direction, float reach, bool stillWater)
	{
		glm::ivec3 cell = BlockAt(origin);
		glm::ivec3 step;
		glm::vec3 next, gap;   // distance to the next wall on each axis, and between two walls
		for (int axis = 0; axis < 3; ++axis)
		{
			const float d = direction[axis];
			step[axis] = d > 0.0f ? 1 : -1;
			gap[axis] = std::abs(d) > 1e-6f ? std::abs(1.0f / d) : std::numeric_limits<float>::infinity();
			const float inside = origin[axis] - float(cell[axis]);
			next[axis] = std::isinf(gap[axis]) ? gap[axis] : (d > 0.0f ? 1.0f - inside : inside) * gap[axis];
		}

		BlockHit hit;
		float distance = 0.0f;
		int through = 1;
		const auto advance = [&]   // into the next cell
		{
			through = next.x < next.y ? (next.x < next.z ? 0 : 2) : (next.y < next.z ? 1 : 2);
			distance = next[through];
			next[through] += gap[through];
			cell[through] += step[through];
		};
		while (distance <= reach)
		{
			const BlockTraits& there = world.TraitsAt(cell);
			if (there.Layered)   // only as high as it is
			{
				const float top = float(cell.y) + world.TopOf(cell);
				if (origin.y + direction.y * distance > top)
				{
					const float onto = direction.y < 0.0f ? (top - origin.y) / direction.y : std::numeric_limits<float>::infinity();
					if (onto < std::min({ next.x, next.y, next.z }))
					{
						hit.Hit = onto <= reach;
						hit.Block = cell;
						hit.Distance = onto;
						hit.Side = Face::Up;
						return hit;
					}
					advance();
					continue;
				}
			}
			if (there.Targetable || (stillWater && there.Fluid && world.GetMeta(cell) == 0))
			{
				hit.Hit = true;
				hit.Block = cell;
				hit.Distance = distance;
				hit.Side = Face(through * 2 + (step[through] > 0 ? 1 : 0));   // against the way it came
				return hit;
			}
			advance();
		}
		return hit;
	}
}
