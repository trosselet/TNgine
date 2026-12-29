#pragma once

#include <optional>
#include <vector>

#include <Game/Base/Types.h>

namespace Strates
{
	class World;

	// A tree cut at its foot: what comes down with it.
	struct Felling
	{
		std::vector<glm::ivec3> Trunk;   // from the cut up, without it
		std::vector<glm::ivec3> Crown;   // what no other trunk holds, the nearest first

		// `cut`: where the trunk was just broken, `trunk` what it was. Nothing when it is no tree: too little on top,
		// or something built holds to it.
		static std::optional<Felling> Of(const World& world, const glm::ivec3& cut, BlockId trunk);
	};
}
