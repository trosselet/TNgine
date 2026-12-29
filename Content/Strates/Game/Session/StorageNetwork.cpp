#include "StorageNetwork.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <tuple>

#include <Game/Blocks/NetworkBlocks.h>
#include <Game/World/World.h>

namespace Strates
{
	StorageNetwork::StorageNetwork(const World& world, const glm::ivec3& from, const std::function<Inventory*(const glm::ivec3&)>& chestAt)
	{
		const auto order = [](const glm::ivec3& a, const glm::ivec3& b) { return std::tie(a.x, a.y, a.z) < std::tie(b.x, b.y, b.z); };
		std::set<glm::ivec3, decltype(order)> seen(order);
		std::vector<glm::ivec3> cells;
		if (world.BlockAt(from).Conducts()) { cells.push_back(from); seen.insert(from); }
		for (std::size_t i = 0; i < cells.size(); ++i)
		{
			m_Core |= dynamic_cast<const StorageCore*>(&world.BlockAt(cells[i])) != nullptr;
			for (int face = 0; face < kFaces; ++face)
			{
				const glm::ivec3 next = cells[i] + FaceNormal(face);
				const Block& block = world.BlockAt(next);
				if (!block.Links() || int(seen.size()) >= kMostCells || !seen.insert(next).second) continue;
				if (block.Conducts()) { cells.push_back(next); continue; }
				if (KeepsThings(block.GetStation()))
				{
					if (Inventory* chest = int(m_Chests.size()) < kMostChests ? chestAt(next) : nullptr) m_Chests.push_back(chest);
				}
				else if (std::find(m_Stations.begin(), m_Stations.end(), block.GetStation()) == m_Stations.end()) m_Stations.push_back(block.GetStation());
			}
		}
	}

	int StorageNetwork::Used() const
	{
		int used = 0;
		for (const Inventory* chest : m_Chests) if (!chest->OneKind()) for (int slot = 0; slot < Inventory::kSlots; ++slot) used += !chest->At(slot).Empty();
		return used;
	}

	bool StorageNetwork::Matches(const Item& item, const std::string& search)
	{
		const auto same = [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); };
		const std::string name = item.Name();
		return search.empty() || std::search(name.begin(), name.end(), search.begin(), search.end(), same) != name.end();
	}

	std::vector<StorageNetwork::Entry> StorageNetwork::List(const std::string& search) const
	{
		std::map<std::tuple<std::string, ItemId, int, int, const Rune*>, ItemStack> all;
		for (const Inventory* chest : m_Chests)
			for (int slot = 0; slot < Inventory::kSlots; ++slot)
			{
				const ItemStack& stack = chest->At(slot);
				if (stack.Empty()) continue;
				if (!Matches(*stack.What, search)) continue;
				ItemStack& sum = all[{ stack.What->Name(), stack.What->Id(), stack.Temper, stack.Wear, stack.Set }];
				const int count = sum.Count + stack.Count;
				sum = stack;
				sum.Count = count;
			}
		std::vector<Entry> out;
		for (const auto& [key, stack] : all) out.push_back({ stack });
		return out;
	}

	int StorageNetwork::CountOf(const Item& item) const
	{
		int count = 0;
		if (m_Core) for (const Inventory* chest : m_Chests) count += chest->CountOf(item);
		return count;
	}

	int StorageNetwork::Slots() const
	{
		int slots = 0;
		for (const Inventory* chest : m_Chests) if (!chest->OneKind()) slots += Inventory::kSlots;
		return slots;
	}

	namespace
	{
		// What an empty barrel is for is chosen by hand, not by the first thing that comes along.
		bool Welcomes(const Inventory& chest, bool alike) { return alike || !chest.OneKind(); }
	}

	bool StorageNetwork::Put(const ItemStack& stack)
	{
		if (!m_Core) return false;
		// With its like first, so that chests stay sorted if they were.
		for (const bool alike : { true, false })
			for (Inventory* chest : m_Chests)
				if ((chest->CountOf(*stack.What) > 0) == alike && Welcomes(*chest, alike) && chest->Put(stack)) return true;
		return false;
	}

	void StorageNetwork::Store(Inventory& from, int slot)
	{
		if (!m_Core) return;
		const Item* item = from.At(slot).What;
		for (const bool alike : { true, false })
			for (Inventory* chest : m_Chests)
			{
				if (from.At(slot).Empty()) return;
				if ((chest->CountOf(*item) > 0) == alike && Welcomes(*chest, alike)) from.Hand(slot, *chest);
			}
	}

	int StorageNetwork::Withdraw(const ItemStack& what, int count, Inventory& to)
	{
		if (!m_Core || what.Empty()) return 0;
		int moved = 0;
		for (Inventory* chest : m_Chests)
			for (int slot = Inventory::kSlots - 1; slot >= 0; --slot)
				while (moved < count && !chest->At(slot).Empty() && chest->At(slot).What == what.What && chest->At(slot).Wear == what.Wear && chest->At(slot).Temper == what.Temper && chest->At(slot).Set == what.Set)
				{
					ItemStack one = chest->At(slot);
					one.Count = 1;
					if (!to.Put(one)) return moved;
					chest->TakeOne(slot);
					++moved;
				}
		return moved;
	}

	int StorageNetwork::Take(const Item& item, int count)
	{
		for (Inventory* chest : m_Chests) if (count > 0) count = chest->Take(item, count);
		return count;
	}

	std::vector<const Recipe*> StorageNetwork::Recipes(const RecipeBook& book) const
	{
		std::vector<const Recipe*> out;
		for (const Recipe& recipe : book.All())
			if (recipe.Where == Station::Hand || std::find(m_Stations.begin(), m_Stations.end(), recipe.Where) != m_Stations.end()) out.push_back(&recipe);
		return out;
	}

	bool StorageNetwork::CanMake(const Recipe& recipe, const Inventory& bag) const
	{
		for (const Layer& layer : recipe.Pile)
		{
			int needed = 0;
			for (const Layer& other : recipe.Pile) if (other.What == layer.What) needed += other.Count;
			if (CountOf(*layer.What) + bag.CountOf(*layer.What) < needed) return false;
		}
		return true;
	}

	bool StorageNetwork::Make(const Recipe& recipe, Inventory& bag)
	{
		if (!m_Core || !CanMake(recipe, bag)) return false;
		const ItemStack result = RecipeBook::Result(recipe, [&](const Item& item)
		{
			for (const Inventory* chest : m_Chests) if (const ItemStack* found = chest->Last(item)) return found;
			return bag.Last(item);
		});
		Inventory after = bag;
		// The chests first; the bag gives what they do not have.
		for (const Layer& layer : recipe.Pile)
		{
			int own = 0;
			for (const Layer& other : recipe.Pile) if (other.What == layer.What) own += other.Count;
			own = std::max(0, own - CountOf(*layer.What));
			after.Take(*layer.What, std::max(0, own - (bag.CountOf(*layer.What) - after.CountOf(*layer.What))));
		}
		if (!after.Put(result)) return false;
		for (const Layer& layer : recipe.Pile) Take(*layer.What, layer.Count);
		bag = after;
		return true;
	}
}
