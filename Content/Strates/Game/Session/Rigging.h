#pragma once

#include <vector>

#include <Game/Render/IVoxelRenderer.h>

namespace Strates
{
	class Player;
	class World;

	// What the player sees of what carries them: the line of a grapple, the sails of a wing.
	namespace Rigging
	{
		void Build(const World& world, const Player& player, const glm::vec3& hand, std::uint16_t cloth, float time, std::vector<BodyPart>& out);
	}
}
