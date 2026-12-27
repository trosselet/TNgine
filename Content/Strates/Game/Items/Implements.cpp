#include "Implements.h"

#include <cmath>

#include <Game/Player/Body.h>
#include <Game/Player/Vitals.h>
#include <Game/World/World.h>

namespace Strates
{
	using glm::vec2, glm::vec3;

	namespace { constexpr float kReach = 5.0f; }

	bool Jug::Use(UseContext& context) const
	{
		World& world = context.Where;
		const BlockId water = world.Blocks().Find("eau");
		const auto still = [&](const glm::ivec3& at) { return world.GetBlock(at) == water && world.GetMeta(at) == 0; };
		if (m_Full)
		{
			if (!context.Target.Hit) return false;
			glm::ivec3 at = context.Target.Block;
			if (!world.TraitsAt(at).Replaceable) at += FaceNormal(context.Target.Side);
			if (!world.TraitsAt(at).Replaceable || still(at)) return false;
			if (world.GetBlock(at) != kAir && !world.TraitsAt(at).Fluid) world.Break(at);
			if (!world.SetBlock(at, water)) return false;
		}
		else
		{
			const BlockHit hit = CastBlockRay(world, context.Eye, context.Forward, kReach, true);
			if (!hit.Hit || !still(hit.Block)) return false;
			int around = 0;
			for (const Face side : { Face::East, Face::West, Face::South, Face::North }) around += still(hit.Block + FaceNormal(side));
			if (around < 3) world.SetBlock(hit.Block, kAir);
		}
		context.Given = m_Other;
		return true;
	}

	std::vector<Pixel> Jug::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			// A round belly in bands of marl, a narrow neck and one ear.
			const float belly = glm::length((p - vec2(-0.06f, 0.28f)) / vec2(0.62f, 0.56f));
			const bool neck = std::abs(p.x + 0.06f) < 0.24f && p.y > -0.72f && p.y < 0.0f;
			const bool lip = std::abs(p.x + 0.06f) < 0.36f && p.y > -0.84f && p.y < -0.66f;
			const float ear = glm::length((p - vec2(0.40f, -0.24f)) / vec2(0.30f, 0.32f));
			if (lip && m_Full) return vec3(0.44f, 0.84f, 0.82f);
			if (lip) return vec3(0.70f, 0.86f, 0.92f);
			if (belly < 1.0f || neck)
			{
				const float shade = 1.05f - 0.35f * std::abs(p.x + 0.2f);
				if (m_Full && std::abs(p.y - 0.22f + 0.05f * std::sin(p.x * 9.0f)) < 0.09f) return vec3(0.44f, 0.84f, 0.82f);
				return (glm::fract(p.y * 3.0f) < 0.3f ? vec3(0.42f, 0.60f, 0.72f) : vec3(0.58f, 0.75f, 0.83f)) * shade;
			}
			return ear < 1.0f && ear > 0.55f ? vec3(0.42f, 0.60f, 0.72f) : vec3(-1.0f);
		});
	}

	bool Needle::Use(UseContext& context) const
	{
		if (!context.Moves || !context.Who || context.Who->Warmth() <= kCost) return false;
		Body& body = *context.Moves;
		// The farthest place ahead with room for the body, whatever stands between.
		for (float far = kFarthest; far > 1.0f; far -= 0.25f)
		{
			const vec3 there = body.Position + context.Forward * far;
			if (there.y < 1.0f || !context.Where.IsLoaded(BlockAt(there)) || body.Overlaps(context.Where, there)) continue;
			body.Position = there;
			body.Velocity = vec3(0.0f);
			context.Who->Chill(kCost);
			context.Pause = 0.7f;
			break;
		}
		return false;   // never spent
	}

	std::vector<Pixel> Needle::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [](vec2 p)
		{
			// Slanted, a thread of silk wound through its eye.
			const float along = (p.x - p.y) * 0.7071f, across = (p.x + p.y) * 0.7071f;
			const float wide = 0.13f * glm::clamp((1.05f - along) * 0.9f, 0.0f, 1.0f);
			if (std::abs(across - 0.30f * std::sin(along * 5.0f + 1.2f)) < 0.05f && along > -0.95f && along < 0.35f) return vec3(0.98f, 0.66f, 0.78f);
			if (std::abs(across) < 0.05f && along > -0.80f && along < -0.52f) return vec3(-1.0f);
			if (std::abs(across) < wide && along > -0.98f) return across < 0.0f ? vec3(1.0f, 0.94f, 0.72f) : vec3(0.88f, 0.70f, 0.38f);
			return vec3(-1.0f);
		});
	}
}
