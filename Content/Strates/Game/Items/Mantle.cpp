#include "Mantle.h"

#include <cmath>

#include "Inventory.h"

namespace Strates
{
	using glm::vec2, glm::vec3;

	bool Mantle::Use(UseContext& context) const
	{
		if (!context.Worn || !context.Bag || context.Worn->What == this) return false;
		const ItemStack before = *context.Worn;
		if (!before.Empty() && context.Bag->Add(*before.What, 1) > 0) return false;   // no room for the old one
		*context.Worn = { this, 1, 0 };
		return true;
	}

	std::vector<Pixel> Mantle::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			// Three overlapping tiers of scales, wider and wider, around the neck.
			if (glm::length((p - vec2(0.0f, -0.80f)) / vec2(0.30f, 0.24f)) < 1.0f) return vec3(-1.0f);
			for (int tier = 0; tier < 3; ++tier)
			{
				const float top = -0.86f, bottom = -0.20f + 0.50f * float(tier), wide = 0.46f + 0.22f * float(tier);
				const float scallop = 0.09f * std::abs(std::sin(p.x * 9.0f + float(tier) * 1.57f));
				if (p.y < top || p.y > bottom - scallop) continue;
				if (std::abs(p.x) > wide * (0.55f + 0.45f * (p.y - top) / (bottom - top))) continue;
				if (p.y > bottom - scallop - 0.11f) return m_Hem * (1.0f - 0.12f * float(tier));
				return m_Color * (1.1f - 0.16f * float(tier) - 0.12f * std::abs(p.x));
			}
			return vec3(-1.0f);
		});
	}

	std::vector<Pixel> Bell::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [](vec2 p)
		{
			// A slab hung by a cord: it is struck, not swung.
			if (std::abs(p.x) < 0.05f && p.y < -0.30f && p.y > -0.92f) return vec3(0.75f, 0.55f, 0.45f);
			const vec2 q = p - vec2(0.0f, 0.24f);
			const float r = glm::length(q / vec2(0.74f, 0.56f));
			if (r > 1.0f) return vec3(-1.0f);
			if (r < 0.30f) return vec3(0.62f, 0.92f, 1.0f);
			return glm::fract(r * 3.2f) < 0.22f ? vec3(0.30f, 0.27f, 0.42f) : vec3(0.52f, 0.48f, 0.66f) * (1.15f - 0.3f * r);
		});
	}
}
