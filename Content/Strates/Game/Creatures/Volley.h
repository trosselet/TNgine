#pragma once

#include "Population.h"

namespace Strates
{
	// The shards in the air: they fall a little, hit a creature or break on a block.
	class Volley
	{
	public:
		explicit Volley(TileSet& tiles) : m_Tile(tiles.Index("lueur")) {}

		void Throw(const glm::vec3& from, const glm::vec3& velocity, float harm, const glm::vec3& color);
		void Update(const World& world, Population& creatures, float dt);
		void Build(std::vector<BodyPart>& out) const;
		void Clear() { m_Shards.clear(); }
		std::size_t Count() const { return m_Shards.size(); }

		std::function<void(const glm::vec3& at, bool creature)> OnHit;

	private:
		struct Shard { glm::vec3 At, Velocity, Origin, Color; float Harm, Age; };
		std::uint16_t m_Tile;
		std::vector<Shard> m_Shards;
	};
}
