#pragma once

#include <algorithm>

#include "Bestiary.h"

namespace Strates
{
	// The creatures around the player: they appear out of sight where they like to be, and are forgotten
	// far away.
	class Population
	{
	public:
		Population(std::vector<CreatureKind> kinds, std::uint32_t seed) : m_Kinds(std::move(kinds)), m_Dice(seed) {}

		std::function<const std::string&(int x, int z)> CountryAt;
		std::function<void(const Drop&)> OnFell;              // what one that fell leaves
		std::function<void(const CreatureKind&)> OnDown;      // which kind it was
		std::function<void(Sound, const glm::vec3&)> Heard;
		std::function<void(const glm::vec3& from, const glm::vec3& velocity, const Shot&)> Shoots;
		std::function<void(const EliteTrait&, const CreatureKind&)> OnElite;   // a rare one fell
		float Rare = 0.035f;                                  // chance that a hostile one is (Elite.h)
		bool Restless = false;                                // a night when they come in numbers
		bool Gentle = false;     // the first nights: one hostile creature of each kind at most
		std::function<bool(const glm::ivec3&)> Guarded;       // no hostile one comes there by itself (Session/Scarecrows.h)
		bool Appearing = true;                                // new ones come by themselves
		int Realm = 0;                                        // only the kinds of this world appear

		void Update(const World& world, const glm::vec3& player, Vitals* prey, float night, float dt);
		// Whether a hostile one could come there by itself: standing on the ground, with the light there is.
		enum class Danger { None, Night, Now };               // Night: once it is dark only
		Danger DangerAt(const World& world, const glm::ivec3& at, float night) const;
		// The nearest creature along a ray, or null. `foes`: neither the friends nor those already down.
		// Whoever just struck from there; null when it is not close.
		Creature* Striker(const glm::vec3& from);
		// Whoever just struck from there reels: its blow was parried by someone at `by`.
		Creature* Daze(const glm::vec3& from, const glm::vec3& by, float seconds);
		Creature* Aimed(const glm::vec3& origin, const glm::vec3& direction, float reach, const Creature* but = nullptr, bool foes = false) const;
		// A blow; gives what it leaves when it falls. True when it did.
		bool Strike(Creature& who, float strength, const glm::vec3& from);
		// A blow to each one that near, but for friends.
		void StrikeAround(const glm::vec3& center, float wide, float strength, float burn = 0.0f, float chill = 0.0f, const Creature* but = nullptr);
		Creature& Add(const CreatureKind& kind, const glm::vec3& at);
		void Build(const World& world, const glm::vec3& eye, float reach, std::vector<BodyPart>& out) const;

		const std::vector<CreatureKind>& Kinds() const { return m_Kinds; }
		const CreatureKind* Find(std::string_view key) const;
		// The nearest rare one that near, if any, and its kind.
		const Creature* Elite(const glm::vec3& from, float reach, const CreatureKind** kind = nullptr) const;
		// The great one that is there, if any, and its kind.
		const Creature* Great(const CreatureKind** kind = nullptr) const;
		// All but the friends of the player, who go where it goes.
		void Clear() { std::erase_if(m_Living, [](const Living& living) { return !living.Who->IsFriend(); }); }
		static constexpr int kMostFriends = 3;
		int Friends() const { return int(std::count_if(m_Living.begin(), m_Living.end(), [](const Living& living) { return living.Who->IsFriend(); })); }
		// Those left behind come back beside the player; `all`: every one of them does.
		void Gather(const World& world, const glm::vec3& player, bool all);
		// Whom the player or a friend fights: all its friends do.
		void Mark(const Creature& who) { m_Marked = &who; }
		std::function<void(const Creature&, const CreatureKind&)> OnRank;   // a friend learnt from its fights
		std::uint16_t Sign = 0;                               // the tile of what floats over a friend
		Creature* Ridden = nullptr;                           // it goes under the player, and does not think
		template<typename Visit> void EachFriend(Visit visit) const { for (const Living& living : m_Living) if (living.Who->IsFriend()) visit(*living.Who, *living.Kind); }
		const CreatureKind* KindOf(const Creature& who) const { for (const Living& living : m_Living) if (living.Who.get() == &who) return living.Kind; return nullptr; }
		// Calls it for each one: the blocks they walk on, those they are in.
		template<typename Visit> void Each(Visit visit) const { for (const Living& living : m_Living) if (living.Who.get() != Ridden && !Elsewhere(living)) visit(living.Who->GetBody()); }
		template<typename Visit> void EachOne(Visit visit) { for (Living& living : m_Living) visit(*living.Who, *living.Kind); }
		void PutAway(const Creature& who) { std::erase_if(m_Living, [&](const Living& living) { return living.Who.get() == &who; }); }
		void Dismiss(const CreatureKind& kind);
		void Disperse();                                      // the raiders leave
		// Whether this one of a hamlet is about.
		bool IsAbout(const glm::vec3& home) const { return std::any_of(m_Living.begin(), m_Living.end(), [&](const Living& living) { return living.Who->House >= 0 && living.Who->Home == home; }); }
		// Those bound to a reliquary.
		int Keepers() const { return int(std::count_if(m_Living.begin(), m_Living.end(), [](const Living& living) { return living.Who->Bound; })); }
		void Leave(const glm::vec3& home) { std::erase_if(m_Living, [&](const Living& living) { return living.Who->House >= 0 && living.Who->Home == home; }); }
		void DismissKeepers() { std::erase_if(m_Living, [](const Living& living) { return living.Who->Bound; }); }
		int CountOf(const CreatureKind& kind) const;          // but for those kept around a trough
		std::size_t Count() const { return m_Living.size(); }

	private:
		struct Living { std::unique_ptr<Creature> Who; const CreatureKind* Kind; };
		void Fell(Creature& who);
		void Raid(Living& living, Senses& senses, float dt);  // after the hearth, or who is near
		void Act(Living& living, Senses& senses, float dt);   // it thinks and moves, a rare one with what it has of its own
		Place PlaceAt(const World& world, const glm::ivec3& at, float night) const;
		void TryToAppear(const World& world, const glm::vec3& player, float night);

		// A friend left at its post in the other world.
		bool Elsewhere(const Living& living) const { return living.Who->IsFriend() && living.Who->Tie.Posted() && living.Who->Tie.Realm != Realm; }
		Creature* FoeOf(const Creature& friendly, const glm::vec3& player) const;
		void Bite(Creature& friendly, const CreatureKind& kind, Creature& foe);
		const Creature* m_Marked = nullptr;
		std::vector<CreatureKind> m_Kinds;
		std::vector<Living> m_Living;
		std::vector<std::pair<const CreatureKind*, glm::vec3>> m_Born;   // come out of a rare one, there at the next update
		Random m_Dice;
		float m_Wait = 0.0f;
	};
}
