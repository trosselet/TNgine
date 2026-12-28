#pragma once

#include <array>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <Game/Creatures/Population.h>
#include <Game/Items/Inventory.h>
#include <Game/Items/Recipe.h>
#include <Game/World/World.h>

namespace Strates
{
	// What someone who moves in does for a living. It depends on what stands in the room.
	struct Trade
	{
		const char* Key;        // in the saves
		const char* Name;
		Station Works;          // what the room must hold (Hand: nothing)
		const char* Block;      // the same, for what is no station
		const char* Gift;       // left each day in a chest of the room
		int Gifts;
		struct Deal { const char* Gives; int Count; const char* For; int Price; const char* And = nullptr; int More = 0; };
		std::array<Deal, 6> Deals;   // the first three at once, the others as it gets to know the player
		const char* Kind = "locataire";       // the creature
		bool Outside = false;                 // stands before its door
	};

	// A room, looked at from the House Sign that stands in it.
	struct Room
	{
		enum class Lack { Nothing, Walls, Space, Door, Bed, Light, Shared };
		Lack Lacks = Lack::Walls;
		int Cells = 0;
		std::size_t Does = 0;                 // the trade it suits
		std::optional<glm::ivec3> Chest;
		glm::vec3 Floor{ 0.0f };              // where one stands in it
		std::optional<glm::vec3> Porch;       // and before its door
		glm::ivec3 Entrance{ 0 };             // that door
	};

	// The houses the player built in a world, and who came to live there. A House Sign in a closed room with a
	// door, a bed and a light brings someone after a while; they leave when the room no longer is one.
	class Lodgings
	{
	public:
		static constexpr int kMost = 12;                 // in one world
		static constexpr int kCells = 600, kSmallest = 12;
		static constexpr float kComes = 40.0f, kLeaves = 25.0f, kNear = 56.0f;
		static constexpr int kTrust = 4;                 // trades for one more deal

		static const std::vector<Trade>& Trades();
		static Room Survey(const World& world, const glm::ivec3& sign);

		std::function<Inventory*(const glm::ivec3&)> ChestAt;
		std::function<void(const std::string& what)> Tells;
		std::function<void()> OnMovedIn;

		void Notice(const glm::ivec3& sign) { m_Homes[KeyOf(sign)]; }
		void Update(const World& world, Population& creatures, const ItemRegistry& items, const glm::vec3& player, int day, float dt);
		int Lodgers() const;
		// The door to defend: that of the nearest house, when enough of them live around there to make a village.
		static constexpr int kVillage = 3;
		std::optional<glm::ivec3> Village(const World& world, const glm::vec3& near, float reach) const;
		// What the sign says of its room.
		std::string Say(const World& world, const glm::ivec3& sign) const;

		// ---- With one of them, known by the sign of its house ----
		std::optional<glm::ivec3> SignOf(const Creature& who) const;
		std::string TitleOf(const glm::ivec3& sign) const;
		std::vector<const Recipe*> Offers(const glm::ivec3& sign, const ItemRegistry& items) const;
		int UntilMore(const glm::ivec3& sign) const;     // trades before it shows another deal; 0: that is all
		void Traded(const glm::ivec3& sign);

		std::string Save() const;
		void Load(const std::string& text);

	private:
		using Key = std::array<int, 3>;
		struct Home
		{
			int Does = -1;           // the trade of who lives there; -1: nobody yet
			int Traded = 0, Day = 0;
			float Since = 0.0f;      // seconds it has been fit for someone, or no longer is
			glm::vec3 At{ 0.0f };    // where its lodger stands
			bool Placed = false;
		};
		static Key KeyOf(const glm::ivec3& at) { return { at.x, at.y, at.z }; }
		static int Shown(const Home& home) { return std::min(6, 3 + home.Traded / kTrust); }
		void Tend(const World& world, Population& creatures, const ItemRegistry& items, const glm::ivec3& sign, Home& home, int day);

		std::map<Key, Home> m_Homes;
		mutable std::vector<RecipeBook> m_Books;         // one for each trade
		float m_Wait = 0.0f;
	};
}
