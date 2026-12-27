#pragma once

#include <functional>
#include <map>
#include <set>

#include <Game/Blocks/MachineBlocks.h>
#include <Game/Items/Inventory.h>
#include <Game/Player/Body.h>
#include <Game/Render/BodyPart.h>

namespace Strates
{
	// What the machines of a world do: the things on the conveyors, one on each, and what pulls them out of
	// the chests.
	class Freight
	{
	public:
		static constexpr float kSpeed = 3.0f, kPullEvery = 0.5f;   // cells a second; seconds
		static constexpr std::size_t kMost = 600;                  // things on the way

		std::function<Inventory*(const glm::ivec3&)> ChestAt;      // null: no chest there
		std::function<bool(const glm::ivec3&)> IsStore;            // something else that takes things in
		std::function<bool(const glm::ivec3&, const ItemStack&)> Store;
		std::function<void(const ItemStack&)> OnFreed;             // its conveyor is gone

		// A block was put there.
		void Notice(const glm::ivec3& at, const Block& block);
		void Update(const World& world, float dt);
		// Puts a thing on a conveyor. False: no conveyor there, or something is on it.
		bool Load(const World& world, const glm::ivec3& at, const ItemStack& stack);
		// Takes what is on it.
		ItemStack TakeAt(const glm::ivec3& at);

		// Moves a body with the conveyor under it, or up a lift (down when it sinks). True on a lift.
		static bool Carry(const World& world, Body& body, bool sinks, float dt);

		void Build(const World& world, const glm::vec3& eye, const TileSet& tiles, std::uint16_t plain, float time, std::vector<BodyPart>& out) const;

		std::size_t Count() const { return m_Goods.size(); }
		std::size_t Machines() const { return m_Machines.size(); }
		std::string Save() const;
		void Load(const std::string& text, const ItemRegistry& items);

	private:
		struct Order { bool operator()(const glm::ivec3& a, const glm::ivec3& b) const { return a.x != b.x ? a.x < b.x : a.y != b.y ? a.y < b.y : a.z < b.z; } };
		struct Good { ItemStack What; float Way = 0.0f; glm::vec3 From{ 0.0f }; };   // 0..1 across its cell
		struct Look { std::uint16_t Tile = 0; glm::vec3 Color{ 1.0f }; };

		static const ConveyorBlock* ConveyorAt(const World& world, const glm::ivec3& at);
		static glm::vec3 Exit(const glm::ivec3& at, std::uint8_t meta) { return glm::vec3(at) + glm::vec3(0.5f, 1.0f, 0.5f) + 0.5f * glm::vec3(DirectedMachine::Way(meta)); }
		// Into what stands there. True when it went.
		bool HandTo(const World& world, const glm::ivec3& to, const glm::ivec3& way, const Good& good, const glm::vec3& from);
		bool Takes(const World& world, const glm::ivec3& at) const { return ConveyorAt(world, at) || (ChestAt && ChestAt(at)) || (IsStore && IsStore(at)); }
		bool Advance(const World& world, const glm::ivec3& at, const ConveyorBlock& belt, const Good& good);
		void Pull(const World& world);
		const Look& LookOf(const Item& item, const TileSet& tiles, std::uint16_t plain) const;

		std::map<glm::ivec3, Good, Order> m_Goods;
		std::set<glm::ivec3, Order> m_Machines;                    // pullers and lifts
		float m_NextPull = 0.0f;
		mutable std::map<const Item*, Look> m_Looks;
	};
}
