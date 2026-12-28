#pragma once

#include <array>
#include <functional>
#include <map>
#include <string>

#include <Game/Base/Noise.h>
#include <Game/Blocks/BlockRegistry.h>
#include <Game/Sound/Sounds.h>

namespace Strates
{
	class World;
	class Player;
	class Population;
	class ItemRegistry;

	// What goes on in a dungeon while someone is there: its spikes, its nests, its locks.
	class Delve
	{
	public:
		Delve(const BlockRegistry& blocks, const ItemRegistry& items);
		void Update(World& world, Population& creatures, Player& player, float dt);
		void Rest() { m_Again.clear(); }   // to another world

		std::function<void(const std::string&)> Tells;
		std::function<void(Sound, const glm::vec3&)> Heard;

	private:
		void Prick(World& world, Player& player, float dt);
		void Unlock(World& world, Player& player);
		void Watch(World& world, Population& creatures, const Player& player);
		void Hatch(World& world, Population& creatures, const glm::ivec3& nest, const glm::vec3& player);

		const ItemRegistry& m_Items;
		BlockId m_Spikes, m_Nest, m_Door;
		float m_Sore = 0.0f, m_Look = 0.0f;
		double m_Now = 0.0;
		int m_Layer = 0;
		std::map<std::array<int, 3>, double> m_Again;   // when a nest may send some again
		Random m_Dice{ 77 };
	};
}
