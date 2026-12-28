#pragma once

#include <vector>

#include <Game/Base/Noise.h>
#include <Game/Render/BodyPart.h>

namespace Strates
{
	class World;
	class TileSet;

	// Bits that fly off what is struck, dug or landed upon.
	class Debris
	{
	public:
		struct Look { std::uint16_t Tile = 0; glm::vec3 Color{ 1.0f }; float Glow = 0.0f, Size = 0.05f; };

		// Bits of what wears this tile. A tile with holes (leaves, grass, glass) gives plain bits of its mean
		// colour instead: the boxes do not see through.
		static Look Of(const TileSet& tiles, std::uint16_t tile, std::uint16_t plain, float size);

		// `toward`: where they mostly go (not normalised: its length is their speed).
		void Burst(const World& world, const glm::vec3& at, const glm::vec3& toward, float spread, int count, const Look& look);
		void Update(const World& world, float dt);
		void Build(std::vector<BodyPart>& out) const;
		void Clear() { m_Bits.clear(); }
		std::size_t Count() const { return m_Bits.size(); }
		static constexpr std::size_t kMost = 120;

	private:
		struct Bit { glm::vec3 At, Velocity; Look As; float Age, Stays, Turn, Sky, Lamp; };
		std::vector<Bit> m_Bits;
		Random m_Dice{ 77 };
	};
}
