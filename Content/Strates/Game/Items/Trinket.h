#pragma once

#include <array>

#include "Boons.h"
#include "Inventory.h"
#include "Tool.h"

namespace Strates
{
	// Something small of the ones before, worn three at a time. It is only found.
	class Trinket final : public Item
	{
	public:
		static constexpr int kWorn = 3;
		using Set = std::array<ItemStack, kWorn>;
		enum class Shape { Bead, Ring, Fang };

		Trinket(std::string key, std::string name, std::string told, const Boons& boons, Shape shape, glm::vec3 color)
			: Item(std::move(key), std::move(name)), m_Told(std::move(told)), m_Boons(boons), m_Shape(shape), m_Color(color) {}

		const Boons& Worth() const { return m_Boons; }
		const std::string& Told() const { return m_Told; }   // what it does, in a few words
		int MaxStack() const override { return 1; }
		Sound UseSound() const override { return Sound::Rise; }
		bool Use(UseContext& context) const override;        // puts it on, in the place of the oldest when there is no room
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

		static Boons Sum(const Set& worn);

	private:
		std::string m_Told;
		Boons m_Boons;
		Shape m_Shape;
		glm::vec3 m_Color;
	};
}
