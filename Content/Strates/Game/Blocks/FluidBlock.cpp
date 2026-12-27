#include "FluidBlock.h"

#include <algorithm>

#include <Game/Base/Noise.h>
#include <Game/Meshing/ShapeBuilder.h>
#include <Game/World/World.h>

namespace Strates
{
	namespace
	{
		constexpr Face kSides[] = { Face::East, Face::West, Face::South, Face::North };
		int Strength(std::uint8_t meta) { return meta == FluidBlock::kFalling ? 0 : meta; }
	}

	FluidBlock::FluidBlock(std::string id, std::string name, int lightLoss) : Block(std::move(id), std::move(name))
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = m_Traits.Targetable = false;
		m_Traits.HidesItself = m_Traits.Replaceable = m_Traits.Fluid = m_Traits.Ticks = true;
		m_Traits.LightLoss = std::uint8_t(lightLoss);
		m_Traits.Pass = RenderPass::Translucent;
	}

	void FluidBlock::BuildShape(ShapeBuilder& shape, std::uint8_t) const { shape.Fluid(m_Traits.Tiles[0]); }

	bool FluidBlock::Open(const World& world, const glm::ivec3& at)
	{
		const BlockTraits& there = world.TraitsAt(at);
		return at.y >= 0 && there.Replaceable && !there.Fluid && world.IsLoaded(at);
	}

	bool FluidBlock::Spreads(const World& world, const glm::ivec3& at)
	{
		const glm::ivec3 below = at - glm::ivec3(0, 1, 0);
		return world.GetMeta(at) == 0 ? !Open(world, below) : world.TraitsAt(below).Solid;
	}

	int FluidBlock::Fed(const World& world, const glm::ivec3& at) const
	{
		if (world.GetBlock(at + glm::ivec3(0, 1, 0)) == Id()) return kFalling;
		int best = kReach + 1;
		for (const Face side : kSides)
		{
			const glm::ivec3 next = at + FaceNormal(side);
			if (world.GetBlock(next) == Id() && Spreads(world, next)) best = std::min(best, Strength(world.GetMeta(next)) + 1);
		}
		return best <= kReach ? best : -1;
	}

	void FluidBlock::Enter(World& world, const glm::ivec3& at, std::uint8_t meta) const
	{
		if (world.GetBlock(at) != kAir) world.Break(at);   // a tuft is washed away
		world.SetBlock(at, Id(), meta);
	}

	void FluidBlock::OnSet(World& world, const glm::ivec3& at) const
	{
		world.Wake(at, world.GetMeta(at) == kFalling ? 0.08f : 0.2f);
	}

	void FluidBlock::OnWake(World& world, const glm::ivec3& at) const
	{
		const std::uint8_t meta = world.GetMeta(at);
		if (meta != 0)
			if (const int fed = Fed(world, at); fed != meta)
			{
				if (fed < 0) world.SetBlock(at, kAir);
				else world.SetBlock(at, Id(), std::uint8_t(fed));   // wakes again, and then goes on
				return;
			}
		if (const glm::ivec3 below = at - glm::ivec3(0, 1, 0); Open(world, below)) Enter(world, below, kFalling);
		if (Strength(meta) >= kReach || !Spreads(world, at)) return;
		for (const Face side : kSides)
			if (const glm::ivec3 next = at + FaceNormal(side); Open(world, next)) Enter(world, next, std::uint8_t(Strength(meta) + 1));
	}

	void FluidBlock::OnTick(World& world, const glm::ivec3& at, Random& dice) const
	{
		if (world.GetMeta(at) == 0) return;
		world.Wake(at, 0.1f);
		const glm::ivec3 bed = at - glm::ivec3(0, 1, 0);
		if (world.BlockAt(bed).Key() == "poudrelle" && dice.Chance(0.3f)) world.SetBlock(bed, world.Blocks().Find("bleuargile"));
	}

	glm::vec3 FluidBlock::Current(const World& world, const glm::ivec3& at)
	{
		const BlockId water = world.GetBlock(at);
		const std::uint8_t meta = world.GetMeta(at);
		if (!world.Blocks().Traits(water).Fluid || meta == 0) return glm::vec3(0.0f);
		if (meta == kFalling && !world.TraitsAt(at - glm::ivec3(0, 1, 0)).Solid) return { 0.0f, -1.0f, 0.0f };
		glm::vec3 way(0.0f);
		for (const Face side : kSides)
			if (const glm::ivec3 next = at + FaceNormal(side); world.GetBlock(next) == water) way += glm::vec3(FaceNormal(side)) * float(Strength(world.GetMeta(next)) - Strength(meta));
		const float length = glm::length(way);
		return length > 0.01f ? way / length : way;
	}
}
