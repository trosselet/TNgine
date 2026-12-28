#include "Company.h"

#include <cmath>

namespace Strates
{
	using glm::vec2, glm::vec3;

	std::vector<Pixel> Collar::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			// A band seen from the front, its buckle, and a point on each side.
			const float r = glm::length(p / vec2(0.82f, 0.52f));
			if (glm::length((p - vec2(0.0f, 0.50f)) / vec2(0.18f, 0.22f)) < 1.0f) return vec3(1.0f, 0.86f, 0.50f);
			if (r > 1.0f || r < 0.62f) return vec3(-1.0f);
			return glm::fract(std::atan2(p.y, p.x) * 1.6f) < 0.18f ? vec3(0.96f, 0.94f, 0.90f) : m_Tint * (p.y > 0.0f ? 1.0f : 0.66f);
		});
	}

	std::vector<Pixel> Whistle::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [](vec2 p)
		{
			// Three reeds side by side, each shorter than the one before, and the band that holds them.
			for (int i = 0; i < 3; ++i)
			{
				const float x = p.x + 0.46f - 0.46f * float(i), low = 0.80f - 0.38f * float(i);
				if (std::abs(x) > 0.18f || p.y < -0.72f || p.y > low) continue;
				if (p.y < -0.56f) return vec3(0.24f, 0.20f, 0.32f);
				return std::abs(p.y + 0.20f) < 0.10f ? vec3(0.96f, 0.46f, 0.42f) : vec3(0.72f, 0.70f, 0.94f) * (1.0f - 0.9f * std::abs(x));
			}
			return vec3(-1.0f);
		});
	}
}
