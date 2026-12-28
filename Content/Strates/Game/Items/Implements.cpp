#include "Implements.h"

#include <Game/Blocks/KilnBlocks.h>

#include <cmath>

#include <Game/Blocks/RailBlock.h>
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
			// Poured on molten glass, it sets it: a slab to stand on.
			if (const BlockHit glass = CastBlockRay(world, context.Eye, context.Forward, kReach, true); glass.Hit && world.TraitsAt(glass.Block).Hot)
			{
				for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) MoltenBlock::Harden(world, glass.Block + glm::ivec3(x, 0, z));
				context.Given = m_Other;
				return true;
			}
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

	std::vector<Pixel> DriftLine::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [](vec2 p)
		{
			// A bent haft, the line falling from its end, and the float.
			const float along = (p.x - p.y) * 0.5f + 0.5f, bend = p.x + p.y + 0.55f * along * along - 0.10f;
			if (along > 0.02f && along < 0.92f && std::abs(bend) < 0.13f - 0.06f * along) return vec3(0.80f, 0.60f, 0.50f) * (glm::fract(along * 4.0f) < 0.2f ? 0.7f : 1.0f);
			if (glm::length((p - vec2(0.62f, 0.50f)) / vec2(0.16f, 0.20f)) < 1.0f) return p.y < 0.48f ? vec3(1.0f, 0.92f, 0.76f) : vec3(1.0f, 0.46f, 0.40f);
			if (std::abs(p.x - 0.62f) < 0.035f && p.y > -0.90f && p.y < 0.40f) return vec3(0.95f, 0.90f, 0.82f);
			return vec3(-1.0f);
		});
	}

	bool Carriage::Use(UseContext& context) const
	{
		const BlockHit hit = CastBlockRay(context.Where, context.Eye, context.Forward, kReach, !m_Rails);
		if (!hit.Hit) return false;
		if (context.Where.TraitsAt(hit.Block).Hot) return false;
		const bool water = context.Where.TraitsAt(hit.Block).Fluid;
		if (m_Rails ? !RailBlock::IsRail(context.Where, hit.Block) : !water && hit.Side != Face::Up) return false;
		context.Launched = Key();
		context.LaunchedAt = vec3(hit.Block) + vec3(0.5f, m_Rails ? 0.1f : water ? 0.75f : 1.02f, 0.5f);
		return true;
	}

	std::vector<Pixel> Carriage::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			if (m_Rails)
			{
				// A tub on two wheels, on its bar.
				for (const float side : { -0.38f, 0.38f }) if (const float r = glm::length(p - vec2(side, 0.50f)); r < 0.22f) return r < 0.09f ? vec3(0.90f, 0.62f, 0.38f) : vec3(0.26f, 0.22f, 0.32f);
				if (p.y > 0.74f && p.y < 0.88f) return vec3(0.62f, 0.56f, 0.70f);
				if (std::abs(p.x) < 0.80f && p.y > -0.48f && p.y < -0.30f) return vec3(0.90f, 0.62f, 0.38f);
				if (std::abs(p.x) < 0.70f - 0.12f * p.y && p.y >= -0.30f && p.y < 0.38f) return vec3(0.55f, 0.48f, 0.62f) * (glm::fract(p.y * 3.0f) < 0.2f ? 0.8f : 1.0f);
				return vec3(-1.0f);
			}
			// A hull of boards, its rim, and an oar.
			if (std::abs(p.x + p.y * 0.6f - 0.10f) < 0.05f && p.y > -0.86f && p.y < 0.10f) return vec3(0.80f, 0.60f, 0.50f);
			const float half = 0.92f - 1.1f * std::max(0.0f, p.y - 0.10f);
			if (std::abs(p.x) < 0.96f && p.y > -0.02f && p.y < 0.14f) return vec3(0.36f, 0.62f, 0.66f);
			if (std::abs(p.x) < half && p.y >= 0.14f && p.y < 0.58f) return vec3(0.80f, 0.60f, 0.50f) * (glm::fract(p.y * 5.0f) < 0.2f ? 0.75f : 1.0f);
			return vec3(-1.0f);
		});
	}

	std::vector<Pixel> Horn::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [](vec2 p)
		{
			// Rings, wider and wider, on a curve.
			for (int i = 8; i >= 0; --i)
			{
				const float t = float(i) / 8.0f;
				const vec2 at(-0.70f + 1.15f * t, 0.45f - 0.95f * t * t + 0.35f * std::sin(t * 3.14f));
				const float r = glm::length(p - at) / (0.12f + 0.32f * t);
				if (r > 1.0f) continue;
				if (i == 8 && r < 0.62f) return vec3(0.16f, 0.13f, 0.24f);
				return (i % 2 ? vec3(0.52f, 0.78f, 0.86f) : vec3(0.36f, 0.42f, 0.66f)) * (1.1f - 0.3f * r);
			}
			return vec3(-1.0f);
		});
	}
}
