#pragma once

#include <vector>

#include <Game/Render/BodyPart.h>
#include <Game/Render/TileSet.h>

namespace Strates
{
	class ItemModels;
	class Player;
	class World;
	struct HandMotion;

	// Who plays, as others would see them: seen from behind or from the front (GameSession::View). It wears
	// what is worn and holds what is held.
	class Figure
	{
	public:
		static constexpr glm::vec3 kSkin{ 0.93f, 0.72f, 0.62f }, kCuff{ 0.95f, 0.86f, 0.70f }, kTunic{ 0.25f, 0.52f, 0.56f }, kTrousers{ 0.36f, 0.29f, 0.40f };

		Figure() = default;
		explicit Figure(TileSet& tiles) : m_Skin(tiles.Index("peau")), m_Cloth(tiles.Index("toile")) {}

		void Update(const Player& player, float dt);
		void Build(const World& world, const Player& player, const HandMotion& motion, const ItemModels& models, float time, std::vector<BodyPart>& out) const;

		static glm::vec3 SleeveOf(const Player& player);   // a coat covers the arms

	private:
		std::uint16_t m_Skin = 0, m_Cloth = 0;
		float m_Yaw = 0.0f;        // of the body: it follows the head
		bool m_Known = false;
		float m_Stretched = 0.0f;  // 0 upright .. 1 lying in the air or in the water
	};
}
