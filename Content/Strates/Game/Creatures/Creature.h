#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <Game/Base/Noise.h>
#include <Game/Blocks/Block.h>
#include <Game/Items/Shot.h>
#include <Game/Player/Body.h>
#include <Game/Player/Vitals.h>
#include <Game/Render/BodyPart.h>
#include <Game/Render/TileSet.h>
#include <Game/Sound/Sounds.h>

#include "Bond.h"
#include "Elite.h"

namespace Strates
{
	class World;
	class Creature;

	// What a creature knows of the world while it thinks.
	struct Senses
	{
		const World& Where;
		glm::vec3 Player{ 0.0f };     // its feet
		Vitals* Prey = nullptr;       // null: the player cannot be reached (flying)
		float Night = 0.0f;
		Random& Dice;
		std::vector<std::pair<std::string, glm::vec3>>* Calls = nullptr;   // others it wants to appear
		std::function<void(Sound, const glm::vec3&)> Heard;                // the noise it makes
		std::function<void(const glm::vec3& from, const glm::vec3& velocity, const Shot&)> Shoots;   // at the player
		const Creature* Foe = nullptr;    // for a friend: whom to fight now
		bool Bites = false;               // out: it just bit that one
	};

	// A living thing: a body, a will (Think) and a look (Build). Derive from it, or from Walker.
	class Creature
	{
	public:
		Creature(float vigour, float width, float height) : m_Vigour(vigour) { m_Body.Width = width; m_Body.Height = height; }
		virtual ~Creature() = default;

		void Update(Senses& senses, float dt);
		// A blow, pushing it away.
		virtual void Strike(float strength, const glm::vec3& from);
		// A shot just reached it, before it is struck.
		// Its blow was turned back: it reels for a while. A great one hardly does.
		// `always`: else it keeps its feet for a while after the last time.
		void Daze(const glm::vec3& from, float seconds, bool always = true);
		bool Dazed() const { return m_Shoved > 0.25f; }
		virtual void Met(const Shot& /*shot*/) {}
		// Sets it on fire, or numbs it, for that many seconds. The great ones do not feel it.
		void Afflict(float burn, float chill);
		virtual bool Suffers() const { return Greatness() < 0.0f; }
		virtual bool Fireproof() const { return false; }
		// What the fire does to it. True: it just fell.
		bool Smoulder(float dt);
		float Age() const { return m_Age; }
		bool Burning() const { return m_Burn > 0.0f; }
		bool Numb() const { return m_Chill > 0.0f; }
		virtual Drop Leaves(Random& dice) const = 0;
		// Adds its boxes, from its feet.
		virtual void Build(std::vector<BodyPart>& out) const = 0;

		Body& GetBody() { return m_Body; }
		const Body& GetBody() const { return m_Body; }
		// ---- With people ----
		virtual const char* Craves() const { return ""; }       // the item that wins it over; empty: nothing does
		virtual const char* Sheds() const { return ""; }        // what it gives its friend now and then
		virtual float Saddle() const { return 0.0f; }           // how high one rides it; 0: one does not
		virtual bool SureFooted() const { return false; }       // no fall hurts who rides it, and it leaps higher
		virtual bool Swims() const { return false; }            // lives in the water: there it follows, fights and is ridden
		virtual Station Opens() const { return Station::Hand; } // what talking to it opens
		static constexpr int kTrust = 3;
		// Fed what it craves. True: it is a friend from now on.
		bool Feed() { return m_Friend = ++m_Trust >= kTrust; }
		void Befriend() { m_Friend = true; }
		bool IsFriend() const { return m_Friend; }
		Bond Tie;             // when it is one
		// Under its rider.
		virtual void Carry(const glm::vec3& at, float yaw, float dt) { m_Age += dt; m_Body.Position = at; Yaw = yaw; }
		// What is left of a great one, 0..1; under 0 for the others.
		virtual float Greatness() const { return -1.0f; }
		bool Alive() const { return m_Vigour > 0.0f; }
		// Makes it a rare one, before it is met.
		void Crown(const EliteTrait& trait) { m_Elite = &trait; m_Whole = m_Vigour *= trait.Vigour; }
		const EliteTrait* Elite() const { return m_Elite; }
		float Vigour() const { return m_Vigour; }
		float Left() const { return m_Whole > 0.0f ? glm::clamp(m_Vigour / m_Whole, 0.0f, 1.0f) : 1.0f; }   // of a rare one, 0..1
		void Drink(float share) { if (Alive()) m_Vigour = std::min(m_Whole, m_Vigour + share * m_Whole); }
		float Yaw = 0.0f;
		bool Bound = false;   // keeps a reliquary: it stays there, and hunts whoever woke it
		Vitals* Assails = nullptr;   // in a raid: the hearth it is after, when nobody is near, and where that is (Session/Siege.h)
		glm::vec3 Goal{ 0.0f };
		int Kept = 0;         // around a trough: which one it is there (Session/Herds.h)
		float Growth = 1.0f;  // under 1: a young one
		virtual float Guards() const { return 0.0f; }   // over 0: it keeps the place of its home, and strikes that hard
		int House = -1;       // of those who live in a hamlet, and where that is
		glm::vec3 Home{ 0.0f };

	protected:
		virtual void Think(Senses& senses, float dt) = 0;
		virtual float Gravity() const { return 24.0f; }

		// What its friend, or its post, asks of it now.
		struct Duty
		{
			glm::vec3 Toward{ 0.0f };   // where it has to be, or whom it has to fight
			float Far = 0.0f;
			bool Fights = false, Close = false;   // Close: near enough to bite
			bool Goes = false, Stays = false;     // neither: as it likes
		};
		Duty Attends(Senses& senses, float dt);
		virtual bool Floats() const { return Gravity() > 0.0f; }   // water carries it up
		virtual bool Ghostly() const { return false; }   // goes through everything

		// A box placed in the creature's own space: z forward, then turned with it.
		BodyPart Part(std::uint16_t tile, glm::vec3 center, glm::vec3 half, glm::vec3 color, glm::vec3 angles = glm::vec3(0.0f)) const;
		void TurnTo(float yaw, float speed, float dt);

		Body m_Body;
		float m_Vigour;
		float m_Age = 0.0f, m_Flash = 0.0f;   // m_Flash: just struck
		static constexpr float kBraced = 1.3f;   // seconds before a blow can throw it back again
		float m_Shoved = 0.0f, m_Braced = 0.0f, m_Steady = 0.0f;
		float m_Burn = 0.0f, m_Chill = 0.0f;   // seconds left
		int m_Trust = 0;
		bool m_Friend = false;

	private:
		const EliteTrait* m_Elite = nullptr;
		float m_Whole = 0.0f;       // what a rare one started with
		float m_Jaws = 0.0f;        // seconds before it can bite again
		bool m_Following = false;
	};

	// Goes about on the ground: strolls, climbs steps, runs from who struck it.
	class Walker : public Creature
	{
	public:
		using Creature::Creature;
		void Strike(float strength, const glm::vec3& from) override;
		void Carry(const glm::vec3& at, float yaw, float dt) override;

	protected:
		bool Attend(Senses& senses, float dt);   // what a friend does. False: nothing now
		void Think(Senses& senses, float dt) override;
		void Go(const World& world, float yaw, float speed, float dt);
		float Stride() const { return m_Stride; }   // for the legs
		float m_Pace = 1.2f, m_Flight = 3.6f;
		int m_Leaps = 1, m_Drops = 2;   // blocks it can go up, and down, at once

	private:
		float m_Goal = 0.0f, m_Until = 0.0f, m_Afraid = 0.0f, m_Stride = 0.0f;
		bool m_Strolling = false;
		glm::vec3 m_Danger{ 0.0f };
	};
}
