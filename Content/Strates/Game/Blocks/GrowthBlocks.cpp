#include "GrowthBlocks.h"

#include <vector>

#include <Game/Generation/Feature.h>
#include <Game/Meshing/ShapeBuilder.h>
#include <Game/World/World.h>

namespace Strates
{
	using glm::ivec3;

	SaplingBlock::SaplingBlock(std::string id, std::string name, Tree tree) : PlantBlock(std::move(id), std::move(name)), m_Tree(std::move(tree))
	{
		m_Traits.Replaceable = false;
		m_Traits.Ticks = true;
	}

	void SaplingBlock::BuildShape(ShapeBuilder& shape, std::uint8_t meta) const
	{
		shape.Cross(m_Traits.Tiles[std::size_t(Face::East)], 0.62f + 0.18f * float(std::min<int>(meta, kGrown)));
	}

	bool SaplingBlock::CanStay(const World& world, const ivec3& at) const
	{
		const std::string& ground = world.BlockAt(at - ivec3(0, 1, 0)).Key();
		return ground == "tapis" || ground == "terreau" || ground == "givrine";
	}

	void SaplingBlock::OnTick(World& world, const ivec3& at, Random& dice) const
	{
		const int light = world.GetLight(at);
		if ((light >> 4) >= 10 || (light & 15) >= 8) Feed(world, at, dice);
	}

	bool SaplingBlock::Feed(World& world, const ivec3& at, Random& dice) const
	{
		const int meta = world.GetMeta(at);
		return meta < kGrown ? world.SetBlock(at, Id(), std::uint8_t(meta + 1)) : Rise(world, at, dice);
	}

	bool SaplingBlock::Rise(World& world, const ivec3& at, Random& dice) const
	{
		// Made as in the land, column by column, on columns with nothing in them; then moved into the world.
		const std::unique_ptr<Feature> tree = m_Tree(world.Blocks());
		const Random luck(dice.Next());
		const ivec3 ground = at - ivec3(0, 1, 0);
		const ColumnPos low = ColumnPos::Of(at - ivec3(Feature::kReach, 0, Feature::kReach)), high = ColumnPos::Of(at + ivec3(Feature::kReach, 0, Feature::kReach));
		struct Cell { ivec3 At; BlockId What; };
		std::vector<Cell> cells;
		for (int cz = low.Z; cz <= high.Z; ++cz) for (int cx = low.X; cx <= high.X; ++cx)
		{
			ColumnBuilder out({ cx, cz });
			if (!world.IsLoaded(out.Origin() + ivec3(0, at.y, 0))) return false;
			Random same = luck;
			tree->Place(out, ground, same);
			for (int y = at.y; y < kWorldHeight; ++y) for (int z = -Feature::kReach; z <= Feature::kReach; ++z) for (int x = -Feature::kReach; x <= Feature::kReach; ++x)
			{
				const ivec3 there(at.x + x, y, at.z + z);
				if (const BlockId what = out.GetWorld(there); what != kAir) cells.push_back({ there, what });
			}
		}
		const auto open = [&](const ivec3& there) { const BlockTraits& traits = world.TraitsAt(there); return there == at || (traits.Replaceable && !traits.Fluid); };
		for (const Cell& cell : cells)
		{
			if (cell.At.x == at.x && cell.At.z == at.z && !open(cell.At)) return false;
			if (world.Occupied && world.Occupied(cell.At)) return false;   // it waits for whoever stands there
		}
		world.SetBlock(at, kAir);
		for (const Cell& cell : cells) if (open(cell.At)) world.SetBlock(cell.At, cell.What);
		return !cells.empty();
	}

	void SprinklerBlock::OnTick(World& world, const ivec3& at, Random& dice) const
	{
		if (Stopped(world, at)) return;
		for (int y = -1; y <= 1; ++y) for (int z = -kReach; z <= kReach; ++z) for (int x = -kReach; x <= kReach; ++x)
		{
			const ivec3 there = at + ivec3(x, y, z);
			if (const Block& block = world.BlockAt(there); block.Grows()) block.OnTick(world, there, dice);
		}
	}
}
