#pragma once

#include <functional>
#include <vector>

#include <Game/Items/Recipe.h>

namespace Strates
{
	class World;

	// All the chests that cables link together, as one. Looked at again from time to time: blocks come and
	// go. The chests stay what they are; this only knows where they are.
	class StorageNetwork
	{
	public:
		static constexpr int kMostCells = 1500, kMostChests = 64;

		// All of one thing, wherever it is. What has wear is told apart by it.
		struct Entry { ItemStack What; };

		StorageNetwork() = default;
		StorageNetwork(const World& world, const glm::ivec3& from, const std::function<Inventory*(const glm::ivec3&)>& chestAt);

		// Without cables: the chests given, as those around a work station.
		explicit StorageNetwork(std::vector<Inventory*> chests) : m_Core(true), m_Chests(std::move(chests)) {}

		bool HasCore() const { return m_Core; }
		std::size_t Chests() const { return m_Chests.size(); }
		// Slots taken, out of all of them. The barrels are not counted.
		int Used() const;
		int Slots() const;
		const std::vector<Station>& Stations() const { return m_Stations; }   // the work stations linked to it

		// What it holds, in the order of the names; only those whose name has `search` in it.
		static bool Matches(const Item& item, const std::string& search);   // whatever the capitals
		std::vector<Entry> List(const std::string& search = {}) const;
		int CountOf(const Item& item) const;

		// Everything below does nothing without a core.
		bool Put(const ItemStack& stack);             // all of it, or nothing
		void Store(Inventory& from, int slot);        // what does not fit stays
		// Up to a stack of an entry, into the bag. How many went.
		int Withdraw(const ItemStack& what, int count, Inventory& to);

		// Making things out of it and of the bag together.
		std::vector<const Recipe*> Recipes(const RecipeBook& book) const;
		int Times(const Recipe& recipe, const Inventory& bag) const;   // in a row (RecipeBook::Times)
		bool CanMake(const Recipe& recipe, const Inventory& bag) const;
		bool Make(const Recipe& recipe, Inventory& bag);

	private:
		int Take(const Item& item, int count);        // how many were missing
		bool m_Core = false;
		std::vector<Inventory*> m_Chests;
		std::vector<Station> m_Stations;
	};
}
