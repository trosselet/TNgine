#pragma once

#include <Game/Items/Shot.h>

#include "Population.h"

namespace Strates
{
	// What is in the air: it falls a little, hits a creature or stops on a block. Some of it stays there and
	// can be picked up, some of it bursts.
	class Volley
	{
	public:
		explicit Volley(TileSet& tiles) : m_Tile(tiles.Index("lueur")) {}

		void Throw(const glm::vec3& from, const glm::vec3& velocity, const Shot& shot, bool hostile = false);
		void Update(const World& world, Population& creatures, float dt);
		void Build(std::vector<BodyPart>& out) const;
		void Clear() { m_Flying.clear(); m_Stuck.clear(); m_Puffs.clear(); }
		std::size_t Count() const { return m_Flying.size(); }
		std::size_t Stuck() const { return m_Stuck.size(); }
		// The keys of what lies that near, taken away.
		std::vector<std::string> Collect(const glm::vec3& at, float reach);

		std::function<void(const glm::vec3& at, bool creature)> OnHit;
		std::function<void(const glm::vec3& at, const Shot& shot)> OnBurst;
		std::function<void(const glm::ivec3& block, const Shot& shot)> OnStopped;   // what was not hostile, by a block
		// What is hostile only hits this one (null: nobody); `share`, 0..1, is how much of it.
		const Body* Quarry = nullptr;
		std::function<void(const Shot& shot, float share, const glm::vec3& from)> OnWound;
		// Strikes back what comes at someone, that near and in front: it belongs to them from now on.
		bool Return(const glm::vec3& eye, const glm::vec3& forward, float reach, float might);

	private:
		struct Flight { glm::vec3 At, Velocity, Origin; Shot What; float Age = 0.0f; const Creature* Last = nullptr; bool Hostile = false; };
		struct Rest { glm::vec3 At, Way; glm::ivec3 In; Shot What; float Age = 0.0f; };
		struct Puff { glm::vec3 At, Color; float Wide, Age = 0.0f; };

		// True when it stops there.
		bool Land(Population& creatures, Flight& flight, const glm::vec3& at, Creature* who);
		void BuildArrow(std::vector<BodyPart>& out, const glm::vec3& at, const glm::vec3& way, const glm::vec3& color) const;

		static constexpr float kStays = 120.0f, kPuff = 0.45f;
		std::uint16_t m_Tile;
		std::vector<Flight> m_Flying;
		std::vector<Rest> m_Stuck;
		std::vector<Puff> m_Puffs;
	};
}
