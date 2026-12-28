#include "Buckler.h"

#include <cmath>

namespace Strates
{
	using glm::vec2, glm::vec3;

	std::vector<Pixel> Buckler::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			// Six sides, a rim, three beds across like the ground, and a boss in the middle.
			const vec2 q = glm::abs(p);
			const float edge = std::max(q.x, q.x * 0.5f + q.y * 0.8660f) / 0.84f;
			if (edge > 1.0f) return vec3(-1.0f);
			const float shade = 1.08f - 0.22f * (p.y + 1.0f) * 0.5f;
			if (edge > 0.82f) return m_Rim * shade;
			if (glm::length(p) < 0.24f) return m_Rim * (1.15f - 0.5f * glm::length(p - vec2(-0.08f, -0.08f)));
			const int bed = int(std::floor((p.y + 0.12f * p.x + 1.0f) * 2.2f));
			return m_Color * shade * (bed % 2 ? 0.80f : 1.05f);
		});
	}
}
