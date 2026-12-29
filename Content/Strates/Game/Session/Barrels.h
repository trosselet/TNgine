#pragma once

#include <array>
#include <map>
#include <string>

#include <Game/Items/Inventory.h>
#include <Game/Render/ItemModel.h>

namespace Strates
{
	class World;

	// The barrels of a world: a great many of one thing in each, shown on its front. What is in them is kept with
	// what is in the chests (Realm::Shelves), as an Inventory of one kind (Inventory::Dedicate).
	namespace Barrels
	{
		inline constexpr int kBulk = 4;              // each of its places holds that many stacks
		inline constexpr float kSeen = 24.0f;        // blocks
		inline constexpr std::size_t kPieces = 420;  // boxes for all the pictures drawn at once; plain plates beyond

		using Stores = std::map<std::array<int, 3>, Inventory>;

		// By hand. Something of its kind in hand goes in, all that the bag has of it when `much`; else a stack comes
		// out, or a single one when `much`.
		struct Outcome { bool Moved = false; std::string Told; };
		Outcome Use(Inventory& barrel, Inventory& bag, bool much);

		const Item* Kind(const Inventory& barrel);   // null: empty
		std::string Told(const Inventory& barrel);   // "Holds 320 Dirt"

		void Build(const World& world, const Stores& stores, const glm::vec3& eye, const ItemModels& models, std::uint16_t plain, std::vector<BodyPart>& out);
	}
}
