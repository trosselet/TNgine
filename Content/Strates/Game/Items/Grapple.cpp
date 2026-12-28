#include "Grapple.h"

#include <algorithm>
#include <cmath>

#include <Game/World/World.h>

#include "Inventory.h"

namespace Strates
{
	using glm::vec2, glm::vec3;

	bool Grapple::Use(UseContext& context) const
	{
		// Through grass and the like, to what is solid.
		vec3 from = context.Eye;
		for (float left = m_Reach; left > 0.0f;)
		{
			const BlockHit hit = CastBlockRay(context.Where, from, context.Forward, left);
			if (!hit.Hit) break;
			if (context.Where.TraitsAt(hit.Block).Solid)
			{
				context.Hook = { true, from + context.Forward * hit.Distance, hit.Block, m_Pull };
				if (context.Bag) context.Bag->WearOut(context.Bag->Selected());
				return false;
			}
			from += context.Forward * (hit.Distance + 0.5f);
			left -= hit.Distance + 0.5f;
		}
		context.Told = "Nothing to hook within reach";
		context.Pause = 0.4f;
		return false;
	}

	std::vector<Pixel> Grapple::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			// Three claws over a shaft, and the coil of its line.
			const vec2 claw = p - vec2(0.0f, -0.30f);
			const float r = glm::length(claw);
			if (claw.y > -0.05f && r > 0.40f && r < 0.60f) return m_Color * (1.15f - 0.5f * claw.y);
			if (std::abs(p.x) < 0.09f && p.y > -0.85f && p.y < 0.36f) return m_Color * 0.85f;
			if (std::abs(std::abs(claw.x) - 0.50f) < 0.16f - (0.05f - claw.y) * 0.5f && claw.y <= -0.05f && claw.y > -0.32f) return m_Color * 1.2f;
			const float coil = glm::length((p - vec2(0.0f, 0.62f)) / vec2(0.42f, 0.28f));
			if (coil < 1.0f && coil > 0.45f) return vec3(0.96f, 0.86f, 0.70f) * (glm::fract(coil * 4.0f) < 0.3f ? 0.7f : 1.0f);
			return vec3(-1.0f);
		});
	}
}
