#pragma once

#include <vector>

#include <Game/Render/ItemModel.h>

namespace Strates
{
	class Player;
	class World;

	// What the hands are doing, whoever looks: the eye they belong to (HandView) or one behind (Figure).
	struct HandMotion
	{
		const Item* Held = nullptr;      // what is shown: the other one goes down first
		const Item* Shield = nullptr;
		const Item* Load = nullptr;      // carried in both arms: nothing else shows then (Session/Burden.h)
		float Raised = 0.0f;             // the shield: 0 down .. 1
		float Up = 0.0f;                 // what is held: 0 out of the view .. 1
		float Swing = 1.0f, Push = 1.0f; // 0..1 along a blow, a use; 1: done
		float Thrust = 0.0f;             // 1: blows go straight ahead
		float Walk = 0.0f, Sway = 0.0f;  // the steps: where, and how much
		float Fall = 0.0f;

		// `strikes`: the break button does something; `uses`: the use button was just pressed.
		void Update(const Player& player, bool strikes, bool uses, float dt);
	};

	// The arm of who plays and what it holds, at the edge of the view: it swings with the blows, pushes with
	// the uses, follows the steps, and comes back up with another thing.
	class HandView
	{
	public:
		HandView() = default;
		explicit HandView(TileSet& tiles);

		void Build(const World& world, const Player& player, const HandMotion& motion, const ItemModels& models, std::vector<BodyPart>& out) const;

	private:
		std::uint16_t m_Skin = 0;
	};
}
