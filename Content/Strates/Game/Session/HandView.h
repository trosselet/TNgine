#pragma once

#include <unordered_map>
#include <vector>

#include <Game/Render/BodyPart.h>
#include <Game/Render/TileSet.h>

namespace Strates
{
	class Item;
	class Player;
	class World;

	// The arm of who plays and what it holds, at the edge of the view: it swings with the blows, pushes with
	// the uses, follows the steps, and comes back up with another thing.
	class HandView
	{
	public:
		explicit HandView(TileSet& tiles);
		HandView() = default;

		// `strikes`: the break button does something; `uses`: the use button was just pressed.
		void Update(const Player& player, bool strikes, bool uses, float dt);
		void Build(const World& world, const Player& player, const TileSet& tiles, std::vector<BodyPart>& out);
		bool Swinging() const { return m_Swing < 1.0f; }

		static constexpr std::size_t kMostPieces = 110;
		// What an item looks like in the hand: its picture, cut in a few boxes. In -0.5..0.5, y up.
		struct Piece { glm::vec2 Low, High; glm::vec3 Color; };
		static std::vector<Piece> Cut(const std::vector<Pixel>& picture, int size);
		static std::vector<Piece> Shape(const Item& item, const TileSet& tiles);

	private:
		std::uint16_t m_Plain = 0, m_Skin = 0;
		std::unordered_map<const Item*, std::vector<Piece>> m_Cut;
		const Item* m_Held = nullptr;    // what is shown: the other one goes down first
		const Item* m_Shield = nullptr;   // held up in front, on the left
		float m_Slow = 0.30f, m_Thrust = 0.0f;   // seconds of a swing; 1: it goes straight ahead
		float m_Raised = 0.0f;           // 0 out of the view .. 1
		float m_Up = 0.0f;               // 0 out of the view .. 1
		float m_Swing = 1.0f, m_Push = 1.0f, m_Walk = 0.0f, m_Sway = 0.0f, m_Fall = 0.0f;
	};
}
