#include "Implements.h"

#include <Game/Blocks/KilnBlocks.h>

#include <Game/Blocks/RailBlock.h>
#include <Game/Player/Body.h>
#include <Game/Player/Vitals.h>
#include <Game/Render/Sprites.h>
#include <Game/World/World.h>

namespace Strates
{
	using glm::vec3;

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

	std::vector<Pixel> Jug::Picture(const TileSet&, int size) const { return Sprites::Draw("jug", glm::vec3(0.52f, 0.70f, 0.80f), m_Full ? glm::vec3(0.44f, 0.90f, 0.88f) : glm::vec3(0.34f, 0.46f, 0.62f), size); }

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

	std::vector<Pixel> Needle::Picture(const TileSet&, int size) const { return Sprites::Draw("needle", glm::vec3(0.96f, 0.80f, 0.46f), glm::vec3(0.98f, 0.62f, 0.76f), size); }

	std::vector<Pixel> DriftLine::Picture(const TileSet&, int size) const { return Sprites::Draw("rod", glm::vec3(1.0f), size); }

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

	std::vector<Pixel> Carriage::Picture(const TileSet&, int size) const { return m_Rails ? Sprites::Draw("cart", glm::vec3(0.56f, 0.50f, 0.66f), size) : Sprites::Draw("boat", glm::vec3(0.36f, 0.62f, 0.66f), size); }

	std::vector<Pixel> Horn::Picture(const TileSet&, int size) const { return Sprites::Draw("horn", glm::vec3(0.42f, 0.58f, 0.78f), glm::vec3(0.56f, 0.88f, 0.90f), size); }
}
