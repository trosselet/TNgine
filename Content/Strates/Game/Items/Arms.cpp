#include "Arms.h"

#include <cmath>

namespace Strates
{
	using glm::vec2, glm::vec3;

	namespace
	{
		const vec3 kNothing(-1.0f), kShaft(0.66f, 0.47f, 0.42f);

		// Along the picture from its foot (-1) to its tip (1), and beside.
		vec2 Along(vec2 p) { return { (p.x - p.y) * 0.5f, (p.x + p.y) * 0.7071f }; }
	}

	std::vector<Pixel> Spear::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			const vec2 at = Along(p);
			const float half = at.x > 0.50f ? 0.21f * (0.92f - at.x) / 0.42f : at.x > 0.40f ? 0.21f * (at.x - 0.40f) / 0.10f : 0.0f;
			if (std::abs(at.y) < half) return Color() * (at.y > 0.0f ? 0.80f : 1.10f);
			if (at.x > 0.28f && at.x < 0.36f && std::abs(at.y) < 0.13f) return Color() * 0.6f;
			if (at.x > -0.92f && at.x < 0.42f && std::abs(at.y) < 0.075f) return kShaft * (at.y > 0.0f ? 0.78f : 1.1f);
			return kNothing;
		});
	}

	std::vector<Pixel> Dagger::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			const vec2 at = Along(p);
			if (at.x > -0.70f && at.x < -0.28f && std::abs(at.y) < 0.11f) return kShaft * (at.y > 0.0f ? 0.75f : 1.1f);
			if (at.x >= -0.28f && at.x < -0.16f && std::abs(at.y) < 0.30f) return Color() * 0.62f;
			// Broad, and narrowing all the way.
			if (at.x >= -0.16f && at.x < 0.52f && std::abs(at.y) < 0.20f * (0.52f - at.x) / 0.68f + 0.02f) return Color() * (at.y > 0.0f ? 0.80f : 1.10f);
			return kNothing;
		});
	}

	std::vector<Pixel> Maul::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			const vec2 at = Along(p);
			if (at.x > 0.22f && at.x < 0.72f && std::abs(at.y) < 0.52f)
			{
				const float shade = at.x > 0.47f ? 1.10f : 0.86f;
				return Color() * (std::abs(at.y) > 0.36f ? 0.66f : shade);   // two faces banded
			}
			if (at.x > -0.90f && at.x <= 0.22f && std::abs(at.y) < 0.09f) return kShaft * (at.y > 0.0f ? 0.78f : 1.1f);
			return kNothing;
		});
	}
}
