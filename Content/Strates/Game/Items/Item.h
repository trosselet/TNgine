#pragma once

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <Game/Blocks/BlockRegistry.h>
#include <Game/Player/BlockRay.h>
#include <Game/Render/TileSet.h>
#include <Game/Sound/Sounds.h>

#include "Shot.h"

namespace Strates
{
	class World;
	class Vitals;
	class Body;
	class Inventory;
	class Draughts;
	struct ItemStack;

	// What an item can act on when it is used.
	struct UseContext
	{
		World& Where;
		BlockHit Target;                    // Hit false: used in the air
		glm::vec3 BodyLow, BodyHigh;        // of who uses it: blocks are not built inside
		Vitals* Who = nullptr;              // who uses it
		Inventory* Bag = nullptr;
		ItemStack* Worn = nullptr;          // the mantle on its shoulders
		ItemStack* Sail = nullptr;          // the wing on its back
		ItemStack* Pack = nullptr;          // the backpack
		std::array<ItemStack, 3>* Trinkets = nullptr;   // what else it wears (Trinket.h)
		std::array<ItemStack, 3>* Suit = nullptr;       // its armour, by part (Armour.h)
		std::string Told;                   // out: something to say about it
		Draughts* Drunk = nullptr;          // the brews at work in it
		bool Line = false;                  // out: throws its line, or takes it back
		struct Ring { float Harm = 0.0f, Wide = 0.0f; } Wave;   // out: strikes all around, that far
		std::string Called;                 // out: the creature it calls
		Shot Thrown;                        // out: what it throws (Harm > 0)
		float Drawn = 1.0f;                 // how far it was drawn, 0..1 (Item::DrawTime)
		glm::vec3 Eye{ 0.0f }, Forward{ 0.0f, 0.0f, -1.0f };
		Body* Moves = nullptr;              // the body of who uses it
		std::string Given;                  // out: what comes in its place, an item
		struct Bite { bool On = false; glm::vec3 At{ 0.0f }; glm::ivec3 Block{ 0 }; float Pull = 0.0f; } Hook;   // out: hangs from there
		bool Sleeps = false;                // out: lies down for the night, there and then
		bool Whistles = false;              // out: calls its friends back
		std::string Launched;               // out: the vehicle it puts there (Vehicles/Vehicle.h)
		glm::vec3 LaunchedAt{ 0.0f };
		glm::ivec3 BuiltAt{ 0 };            // out: where a block went (BlockItem)
		bool Built = false;                 // out: it built something by itself
		bool Stoops = false;                // Ctrl is held
		float Pause = 0.0f;                 // out: seconds before it can be used again (0: as usual)
	};

	// What a rune can be set in (Rune.h); they add up.
	enum class Gear : unsigned { None = 0, Arm = 1, Tool = 2, Shield = 4 };

	// A kind of thing that can be carried. Shared and constant, like Block.
	class Item
	{
	public:
		static constexpr int kDefaultStack = 50;

		Item(std::string key, std::string name) : m_Key(std::move(key)), m_Name(std::move(name)) {}
		virtual ~Item() = default;

		const std::string& Key() const { return m_Key; }
		const std::string& Name() const { return m_Name; }
		ItemId Id() const { return m_Id; }

		virtual int MaxStack() const { return kDefaultStack; }
		virtual Gear Kind() const { return Gear::None; }
		// The use button. True: one is spent.
		virtual bool Use(UseContext& /*context*/) const { return false; }
		// Seconds to draw it fully: it is then used when the button is let go. 0: used at once.
		virtual float DrawTime() const { return 0.0f; }
		// Whether it goes on being used while the button is held.
		virtual bool Repeats() const { return true; }
		// The colour of a dot beside it in the bag, for what is set to one (Brush.h).
		virtual std::optional<glm::vec3> Dot(int /*wear*/) const { return std::nullopt; }
		virtual Sound UseSound() const { return Sound::Build; }
		// How much faster than the hand it breaks a block.
		virtual float BreakingSpeed(const Block& /*block*/) const { return 1.0f; }
		// Whether what it breaks leaves something.
		virtual bool Harvests(const Block& block) const { return block.Grade() == 0; }
		// How many blocks further it digs on every side of the face it strikes.
		virtual int Wide() const { return 0; }
		// The share of a blow that also reaches those around whoever is struck.
		virtual float Sweeps() const { return 0.0f; }
		// How far it strikes, the seconds before it can again, how long whoever it strikes reels, and how much harder it
		// is on whoever does (Arms.h).
		virtual float Reach() const { return 3.6f; }
		virtual float Rest() const { return 0.45f; }
		virtual float Dazes() const { return 0.0f; }
		virtual float OnDazed() const { return 1.0f; }
		// The share of a blow from the front it takes while held up (Buckler.h); 0: it is no shield.
		virtual float Guards() const { return 0.0f; }
		// Whether one can hold up the shield of one's belt with this in hand.
		virtual bool LeavesAHand() const { return false; }
		// The force of a blow with it.
		virtual float Strength() const { return 2.0f; }
		// How many blocks it breaks before it is worn out (0: never wears).
		virtual int Lifetime() const { return 0; }
		// What only its kind knows of its worth, a line each (Facts.h).
		using Lines = std::vector<std::string>;
		virtual void Tell(const ItemStack& /*stack*/, Lines& /*out*/) const {}
		// Its picture in the interface.
		virtual std::vector<Pixel> Picture(const TileSet& tiles, int size) const = 0;

	private:
		friend class ItemRegistry;
		std::string m_Key, m_Name;
		ItemId m_Id = 0;
	};

	// A block carried in the bag, to be built with.
	class BlockItem final : public Item
	{
	public:
		explicit BlockItem(const Block& block) : Item(block.Key(), block.Name()), m_Block(block) {}
		const Block& Builds() const { return m_Block; }
		bool Use(UseContext& context) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		const Block& m_Block;
	};

	class ItemRegistry
	{
	public:
		template<typename T, typename... Args>
		const Item& Add(Args&&... args) { return Insert(std::make_unique<T>(std::forward<Args>(args)...)); }
		// One item for each block that can be carried.
		void AddBlocks(const BlockRegistry& blocks);

		const Item* Find(std::string_view key) const;
		const Item& Get(ItemId id) const { return *m_Items[id]; }
		std::size_t Count() const { return m_Items.size(); }

	private:
		const Item& Insert(std::unique_ptr<Item> item);
		std::vector<std::unique_ptr<Item>> m_Items;
		std::unordered_map<std::string, ItemId> m_ByKey;
	};
}
