#include "BuildingWand.h"

#include <algorithm>
#include <array>
#include <map>

#include <Game/Render/Sprites.h>
#include <Game/World/World.h>

#include "Inventory.h"

namespace Strates
{
	using glm::ivec3;
	using glm::vec3;

	namespace
	{
		// What builds that block, in the bag: null without any.
		const Item* Carried(const Inventory& bag, const Block& block)
		{
			for (int slot = 0; slot < bag.Slots(); ++slot)
				if (const auto* item = bag.At(slot).Empty() ? nullptr : dynamic_cast<const BlockItem*>(bag.At(slot).What); item && item->Builds().Id() == block.Id()) return item;
			return nullptr;
		}
	}

	bool BuildingWand::Extends(const Block& block)
	{
		const BlockTraits& traits = block.Traits();
		return traits.FullCube && traits.Solid && block.Hardness() >= 0.0f && !block.Usable() && block.GetStation() == Station::Hand;
	}

	std::vector<ivec3> BuildingWand::Plan(const World& world, const BlockHit& target, const Inventory& bag, const vec3& bodyLow, const vec3& bodyHigh) const
	{
		std::vector<ivec3> out;
		if (!target.Hit || target.Side == Face::None) return out;
		const Block& block = world.BlockAt(target.Block);
		const Item* item = Extends(block) ? Carried(bag, block) : nullptr;
		if (!item) return out;
		const std::size_t most = std::size_t(std::min(m_Most, bag.CountOf(*item)));
		const ivec3 up = FaceNormal(target.Side);
		const auto open = [&](const ivec3& at) { return world.IsLoaded(at) && world.TraitsAt(at).Replaceable && block.CanBePut(world, at, world.GetMeta(at - up)); };
		const auto stands = [&](const ivec3& at) { return glm::all(glm::lessThan(bodyLow, vec3(at + 1))) && glm::all(glm::greaterThan(bodyHigh, vec3(at))); };
		// From one block of the face to those that touch it, as long as they are the same and nothing covers them. It goes
		// on under who stands there, but does not build in them.
		std::vector<ivec3> found;
		const auto look = [&](const ivec3& base)
		{
			if (out.size() >= most || std::find(found.begin(), found.end(), base) != found.end() || world.BlockAt(base).Id() != block.Id() || !open(base + up)) return;
			found.push_back(base);
			if (!stands(base + up)) out.push_back(base + up);
		};
		look(target.Block);
		for (std::size_t i = 0; i < found.size() && out.size() < most; ++i)
			for (int side = 0; side < 9; ++side)   // corners too: it grows as a square
			{
				ivec3 way(0);
				const int normal = up.x != 0 ? 0 : up.y != 0 ? 1 : 2;
				way[(normal + 1) % 3] = side % 3 - 1;
				way[(normal + 2) % 3] = side / 3 - 1;
				look(ivec3(found[i]) + way);
			}
		return out;
	}

	bool BuildingWand::Use(UseContext& context) const
	{
		if (!context.Target.Hit || !context.Bag) return false;
		World& world = context.Where;
		const Block& block = world.BlockAt(context.Target.Block);
		if (!Extends(block)) { context.Told = "The wand only builds with plain blocks"; return false; }
		const Item* item = Carried(*context.Bag, block);
		if (!item) { context.Told = "No " + block.Name() + " in your bag"; return false; }
		const ivec3 up = FaceNormal(context.Target.Side);
		int built = 0;
		for (const ivec3& at : Plan(world, context.Target, *context.Bag, context.BodyLow, context.BodyHigh))
			if (world.SetBlock(at, block.Id(), world.GetMeta(at - up))) { context.Bag->Take(*item, 1); ++built; }
		if (built > 0) { context.Built = true; context.Pause = 0.25f; }
		return false;
	}

	std::vector<Edge> BuildingWand::Frame(const std::vector<ivec3>& cells, const ivec3& origin)
	{
		// Between two cells side by side an edge is met twice: it does not show.
		const auto before = [](const std::array<int, 4>& a, const std::array<int, 4>& b) { return a < b; };
		std::map<std::array<int, 4>, int, decltype(before)> met(before);   // a corner and an axis
		for (const ivec3& cell : cells)
			for (int axis = 0; axis < 3; ++axis)
				for (int corner = 0; corner < 4; ++corner)
				{
					ivec3 at = cell - origin;
					at[(axis + 1) % 3] += corner & 1;
					at[(axis + 2) % 3] += corner >> 1;
					++met[{ at.x, at.y, at.z, axis }];
				}
		std::vector<Edge> out;
		for (const auto& [edge, times] : met)
		{
			if (times % 2 == 0) continue;
			const vec3 from{ float(edge[0]), float(edge[1]), float(edge[2]) };
			vec3 to = from;
			to[edge[3]] += 1.0f;
			out.push_back({ from, to });
		}
		return out;
	}

	void BuildingWand::Tell(const ItemStack& /*stack*/, Lines& out) const
	{
		out.push_back("Adds a layer to a wall or a floor");
		out.push_back("Up to " + std::to_string(m_Most) + " blocks at once, from the bag");
	}

	std::vector<Pixel> BuildingWand::Picture(const TileSet&, int size) const { return Sprites::Draw("wand", m_Color, size); }
}
