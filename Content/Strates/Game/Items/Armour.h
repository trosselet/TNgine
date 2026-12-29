#pragma once

#include <array>
#include <memory>

#include "Boons.h"
#include "Inventory.h"
#include "Tool.h"

namespace Strates
{
	// What the pieces of one matter are worth, all worn together.
	struct ArmourSet
	{
		std::string Name, Told;
		Boons Whole;
		glm::vec3 Color, Edge;
	};

	// A piece of armour, worn in the place of its part. The coats are apart (Mantle).
	class Armour final : public Item
	{
	public:
		enum class Part { Head, Legs, Feet };
		static constexpr int kParts = 3;
		using Suit = std::array<ItemStack, kParts>;   // by part

		Armour(std::string key, std::string name, Part part, const Boons& boons, std::shared_ptr<const ArmourSet> set)
			: Item(std::move(key), std::move(name)), m_Part(part), m_Boons(boons), m_Set(std::move(set)) {}

		Part Goes() const { return m_Part; }
		const Boons& Worth() const { return m_Boons; }
		const ArmourSet& Of() const { return *m_Set; }
		int MaxStack() const override { return 1; }
		bool Use(UseContext& context) const override;   // puts it on, the old one goes back to the bag
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

		static const char* PartName(Part part);
		static const ArmourSet* Whole(const Suit& worn);   // the set worn entirely, if any
		static Boons Sum(const Suit& worn);
		static std::string Save(const Suit& worn);
		static Suit Load(const std::string& text, const ItemRegistry& items);

	private:
		Part m_Part;
		Boons m_Boons;
		std::shared_ptr<const ArmourSet> m_Set;
	};
}
