#pragma once

#include <functional>
#include <vector>

#include "Feature.h"

namespace Strates
{
	// Large things the ones before built, one at most in each big square of the land. Unlike a Feature,
	// one crosses many columns: it is given the height of the ground anywhere, and must not depend on
	// what the column holds.
	class Landmark
	{
	public:
		static constexpr int kSpacing = 420, kFarthest = 52;   // blocks from the middle, at most

		using Heights = std::function<int(int x, int z)>;

		virtual ~Landmark() = default;
		virtual const char* Name() const = 0;
		virtual glm::ivec2 Reach(std::uint32_t seed) const = 0;                 // half its size along X and Z
		// From a place drawn at random, the one it wants nearby.
		virtual glm::ivec2 Seek(const Heights&, int x, int z) const { return { x, z }; }
		// Where its middle goes, over that place; under 0: not there.
		virtual int Foot(const Heights& ground, int x, int z, std::uint32_t seed) const = 0;
		virtual void Place(ColumnBuilder& out, const glm::ivec3& foot, const Heights& ground, std::uint32_t seed) const = 0;
	};

	// One of them, somewhere.
	struct Site
	{
		const Landmark* What = nullptr;
		glm::ivec3 Foot{ 0 };
		std::uint32_t Seed = 0;
		bool Covers(int x, int z, int margin) const
		{
			const glm::ivec2 reach = What->Reach(Seed) + margin;
			return x >= Foot.x - reach.x && x <= Foot.x + reach.x && z >= Foot.z - reach.y && z <= Foot.z + reach.y;
		}
	};

	std::vector<std::unique_ptr<Landmark>> MakeLandmarks(const BlockRegistry& blocks);
	std::unique_ptr<Landmark> MakeLookout(const BlockRegistry& blocks);   // on the summits, apart from the others
}
