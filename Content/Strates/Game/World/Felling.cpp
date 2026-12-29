#include "Felling.h"

#include <algorithm>
#include <map>
#include <string_view>
#include <tuple>

#include <Game/Blocks/BlockRegistry.h>

#include "World.h"

namespace Strates
{
	using glm::ivec3;

	namespace
	{
		constexpr std::size_t kMostTrunk = 160, kMostCrown = 1400;
		constexpr int kWide = 9;     // how far to the side a tree goes
		constexpr int kHolds = 7;    // leaves one after the other that a trunk holds

		struct Kind { std::string_view Trunk, Crown; int Fewest; };
		constexpr Kind kKinds[] = { { "lamellier", "lamelles", 10 }, { "ombelle_pied", "ombelle", 10 }, { "chapeau_pied", "grand_chapeau", 6 }, { "flutier", "bulbe", 1 } };

		struct Lower { bool operator()(const ivec3& a, const ivec3& b) const { return std::tie(a.y, a.z, a.x) < std::tie(b.y, b.z, b.x); } };

		template <typename Fn> void Around(const ivec3& at, const Fn& fn)
		{
			for (int i = 0; i < 27; ++i) if (i != 13) fn(at + ivec3(i % 3 - 1, i / 9 - 1, i / 3 % 3 - 1));
		}
		constexpr ivec3 kSides[] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
	}

	std::optional<Felling> Felling::Of(const World& world, const ivec3& cut, BlockId trunk)
	{
		const auto kind = std::find_if(std::begin(kKinds), std::end(kKinds), [&](const Kind& one) { return world.Blocks().Find(one.Trunk) == trunk; });
		if (kind == std::end(kKinds)) return std::nullopt;
		const BlockId crown = world.Blocks().Find(kind->Crown), light = world.Blocks().Find("bulbe");
		const auto apart = [&](const ivec3& at) { return std::max(std::abs(at.x - cut.x), std::abs(at.z - cut.z)); };

		Felling out;
		std::map<ivec3, int, Lower> trunks;
		std::vector<ivec3> line{ cut };
		for (std::size_t i = 0; i < line.size(); ++i)
		{
			bool built = false;
			if (i > 0)
				for (const ivec3& side : kSides)
				{
					const ivec3 at = line[i] + side;
					const BlockId what = world.GetBlock(at);
					if (at.y > cut.y && world.TraitsAt(at).Solid && what != trunk && what != crown && what != light) built |= world.BlockAt(at).GetMatter() != Matter::Earth;
				}
			if (built) return std::nullopt;
			Around(line[i], [&](const ivec3& at)
			{
				if (at.y >= cut.y && at != cut && apart(at) <= kWide && world.GetBlock(at) == trunk && trunks.emplace(at, 0).second) line.push_back(at);
			});
			if (line.size() > kMostTrunk) return std::nullopt;
		}
		out.Trunk.assign(line.begin() + 1, line.end());

		// The leaves, a step further each time: from this trunk, then from the others around, which keep what is as near to them.
		std::map<ivec3, int, Lower> far;
		std::vector<ivec3> order;
		const auto spread = [&](std::vector<ivec3> from, std::map<ivec3, int, Lower>& reached, const auto& may, std::vector<ivec3>* kept)
		{
			for (int step = 1; step <= kHolds && !from.empty(); ++step)
			{
				std::vector<ivec3> next;
				for (const ivec3& at : from)
					Around(at, [&](const ivec3& there)   // by the corners too: the rim of a cap hangs from them
					{
						const BlockId what = world.GetBlock(there);
						if ((what != crown && what != light) || !may(there) || !reached.emplace(there, step).second) return;
						next.push_back(there);
						if (kept) kept->push_back(there);
					});
				from = std::move(next);
			}
		};
		spread(line, far, [&](const ivec3&) { return far.size() < kMostCrown; }, &order);
		if (order.size() < std::size_t(kind->Fewest)) return std::nullopt;
		std::vector<ivec3> others;
		{
			std::map<ivec3, int, Lower> seen;
			for (const ivec3& leaf : order)
				Around(leaf, [&](const ivec3& at) { if (world.GetBlock(at) == trunk && !trunks.contains(at) && seen.emplace(at, 0).second) others.push_back(at); });
		}
		std::map<ivec3, int, Lower> held;
		spread(others, held, [&](const ivec3& at) { return far.contains(at); }, nullptr);
		for (const ivec3& leaf : order)
			if (const auto other = held.find(leaf); other == held.end() || other->second > far[leaf]) out.Crown.push_back(leaf);
		return out;
	}
}
