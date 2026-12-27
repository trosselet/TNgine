#pragma once

#include <compare>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <Game/Items/Inventory.h>

namespace Strates
{
	// Someone who lives in a hamlet: the square of the hamlet, and its house.
	struct Giver
	{
		int X = 0, Z = 0, Who = 0;
		auto operator<=>(const Giver&) const = default;
		glm::ivec2 Square() const { return { X, Z }; }
	};

	// What the Tierfolk ask for.
	struct Errand
	{
		enum class Kind { Bring, Cull, Open, Carry };   // items, creatures brought down, reliquaries, a parcel to another hamlet
		Kind What = Kind::Bring;
		std::string Of;                    // the item, or the creature
		int Count = 1;
		glm::ivec2 To{ 0 };                // Carry: the square of the other hamlet
		std::vector<Drop> Thanks;
	};

	// The errands under way. What someone asks depends only on who it is and on how many they were
	// already helped with: nothing to keep for those one has not talked to.
	class Errands
	{
	public:
		static constexpr int kMost = 3;

		struct Taken { Giver From; Errand What; int Done = 0; };

		explicit Errands(std::uint32_t seed = 1) : m_Seed(seed) {}
		// Whether a square has a hamlet.
		std::function<bool(glm::ivec2)> IsHamlet;

		static std::string NameOf(const Giver& who);
		Errand AskedBy(const Giver& who) const;
		const Taken* Find(const Giver& who) const;
		bool Take(const Giver& who);       // false: already three
		void Drop(const Giver& who);
		bool IsDone(const Taken& taken, const Inventory& bag, const ItemRegistry& items) const;
		int Progress(const Taken& taken, const Inventory& bag, const ItemRegistry& items) const;
		// Ends it: takes what was asked for from the bag. The thanks, or nothing when it is not done.
		std::optional<std::vector<Strates::Drop>> Finish(const Giver& who, Inventory& bag, const ItemRegistry& items);

		void Fell(const std::string& creature);
		void Opened();                     // a reliquary
		// Someone of this hamlet is talked to: the parcels for it. Who sent the first one, if any.
		std::optional<Giver> Reach(glm::ivec2 square);

		const std::vector<Taken>& All() const { return m_Taken; }
		int Helped() const { return m_Helped; }   // errands done, ever

		std::string Save() const;
		void Load(const std::string& text);

	private:
		int TurnOf(const Giver& who) const;
		std::uint32_t m_Seed;
		std::vector<Taken> m_Taken;
		std::vector<std::pair<Giver, int>> m_Turns;   // how many times each was helped
		int m_Helped = 0;
	};
}
