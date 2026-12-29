#pragma once

#include <array>
#include <map>
#include <string>

#include <Game/Items/Inventory.h>
#include <Game/Render/ItemModel.h>

namespace Strates
{
	class World;

	// The Display Stands of a world: one thing on each, turning slowly for all to see. It is kept with what is in the
	// chests (Realm::Shelves), but nothing else takes it from there: neither recipes nor conveyors.
	namespace Stands
	{
		inline constexpr float kSeen = 32.0f;        // blocks
		inline constexpr std::size_t kPieces = 330;  // boxes for all that is shown at once; plain plates beyond

		using Stores = std::map<std::array<int, 3>, Inventory>;

		const Item* Shown(const Inventory& stand);   // null: nothing
		std::string Told(const Inventory& stand);

		// By hand: one of what is held goes on it, and what was there comes to the bag. Told: why it did not.
		struct Outcome { bool Moved = false; std::string Told; };
		Outcome Use(Inventory& stand, Inventory& bag);

		void Build(const World& world, const Stores& stores, const glm::vec3& eye, float time, const ItemModels& models, std::vector<BodyPart>& out);
	}
}
