#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

namespace Strates
{
	// The land seen from above, for a corner of the view: a square of cells, north at the top.
	struct MapPicture
	{
		static constexpr int kShown = 64;             // blocks from one side to the other
		static constexpr int kSide = kShown + 2;      // cells kept: it slides under the middle, block by block

		// The square root of the linear colour, 8 bits each: red lowest.
		static std::uint32_t Pack(const glm::vec3& linear)
		{
			const glm::uvec3 c(glm::sqrt(glm::clamp(linear, 0.0f, 1.0f)) * 255.0f + 0.5f);
			return c.x | (c.y << 8) | (c.z << 16);
		}

		glm::vec4 Where{ 0.0f };                      // left, top, right, bottom, in parts of the view (0..1)
		glm::vec2 Middle{ 0.0f };                     // what is at the centre, in cells
		float Yaw = 0.0f;                             // where the arrow points
		std::vector<std::uint32_t> Cells;             // kSide x kSide, along X then Z
	};
}
