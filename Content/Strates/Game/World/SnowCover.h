#pragma once

#include <functional>

#include <Game/Base/Noise.h>

#include "World.h"

namespace Strates
{
	// The snow that lies on the ground: it gathers under the open sky while it snows and melts away after,
	// a scatter of cells in one column at a time so that few meshes are made again.
	class SnowCover
	{
	public:
		static constexpr int kReach = 3;              // columns around the player
		static constexpr float kPause = 0.1f;         // seconds from one column to the next
		static constexpr int kScatter = 110;          // cells tried in it
		static constexpr int kLampMelts = 11;         // lamp light where none stays

		explicit SnowCover(std::uint64_t seed) : m_Dice(seed) {}

		// `snowing` 0..1. `lies`: whether that place is in a country of snow.
		void Update(World& world, const glm::vec3& center, float snowing, const std::function<bool(int x, int z)>& lies, float dt);

		// One cell: a layer more, or a layer less. False when nothing changed.
		static bool Gather(World& world, int x, int z, int most);
		static bool Melt(World& world, int x, int z);

	private:
		Random m_Dice;
		float m_Wait = 0.0f;
	};
}
