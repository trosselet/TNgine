#pragma once

#include <array>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <Game/Creatures/Population.h>
#include <Game/Items/Inventory.h>
#include <Game/World/World.h>

namespace Strates
{
	// Those kept around the troughs of a world. A trough that holds what a creature craves draws it: it stays
	// near, eats, gives what it sheds, and two of a kind have young. Kept here while the player is away: time
	// only passes for them when they are about.
	class Herds
	{
	public:
		static constexpr int kMost = 8;              // around one trough
		static constexpr float kNear = 48.0f;        // from the player, for them to be about
		static constexpr float kDraws = 10.0f;       // how far a trough is smelt
		static constexpr float kMeal = 150.0f;       // seconds fed by one thing it craves
		static constexpr float kGift = 90.0f, kGrown = 300.0f, kYoung = 240.0f;   // seconds fed: for a gift, to grow up, to have young

		// What it needs of the session: the inside of a trough or of a chest, null when there is none there.
		std::function<Inventory*(const glm::ivec3&)> TroughAt, ChestAt;
		std::function<void(const std::string& kind)> OnBorn;

		void Update(const World& world, Population& creatures, const ItemRegistry& items, const glm::vec3& player, float dt);
		// The creatures are about to be put away: another world, or the end.
		void Rest(Population& creatures);
		void Notice(const glm::ivec3& at) { m_Pens[{ at.x, at.y, at.z }]; }   // a trough was put there
		int Heads(const glm::ivec3& at) const;
		int Young(const glm::ivec3& at) const;
		std::string Save(Population& creatures);
		void Load(const std::string& text);

	private:
		struct Head
		{
			std::string Kind;
			float Growth = 1.0f, Fed = 0.0f, Gift = 0.0f, Young = 0.0f;
			glm::vec3 At{ 0.0f };
			int Tag = 0;   // of its body, when it is about
		};
		struct Pen { std::vector<Head> Heads; };

		void Tend(const World& world, Population& creatures, const ItemRegistry& items, const glm::ivec3& at, Pen& pen, float dt);
		void Give(const World& world, const ItemRegistry& items, const glm::ivec3& at, const char* what) const;
		static bool Eats(Inventory& trough, const ItemRegistry& items, const char* what);
		static Creature* BodyOf(Population& creatures, const Head& head);
		Creature* Bring(const World& world, Population& creatures, const glm::ivec3& at, Head& head);

		std::map<std::array<int, 3>, Pen> m_Pens;
		float m_Wait = 0.0f;
		int m_NextTag = 1;
	};
}
