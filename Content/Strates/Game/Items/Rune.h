#pragma once

#include "Inventory.h"

namespace Strates
{
	// What a rune adds to the thing it is set in.
	struct RunePower
	{
		float Burn = 0.0f, Chill = 0.0f;   // seconds, on whoever is struck
		float Leech = 0.0f;                // share of a blow that comes back as vigour
		float Haste = 0.0f;                // share taken off the wait between two blows
		float Dig = 0.0f, Finds = 0.0f;    // share added to its digging; chance to find twice as much
		float Lasts = 0.0f;                // share added to its lifetime
		float Thorns = 0.0f;               // share of what the shield meets that goes back
		float Parry = 0.0f;                // seconds added to parry
	};

	// Set in a weapon, a tool or a shield at an Upgrade Stone, one in each. The one it replaces comes back.
	class Rune final : public Item
	{
	public:
		Rune(std::string key, std::string name, std::string told, unsigned fits, const RunePower& power, glm::vec3 color)
			: Item(std::move(key), std::move(name)), m_Told(std::move(told)), m_Fits(fits), m_Power(power), m_Color(color) {}

		const RunePower& Power() const { return m_Power; }
		const std::string& Told() const { return m_Told; }   // what it does, in a few words
		const glm::vec3& Color() const { return m_Color; }
		bool Fits(const Item& item) const { return (unsigned(item.Kind()) & m_Fits) != 0; }
		bool Use(UseContext& context) const override;        // says where to set it
		bool Repeats() const override { return false; }
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

		// From the bag into what is in that slot. False, and nothing changes, when it does not go there.
		static bool Set(Inventory& bag, int slot, const Rune& rune);
		// Those of the bag that go in what is in that slot, each once.
		static std::vector<const Rune*> For(const Inventory& bag, int slot);

	private:
		std::string m_Told;
		unsigned m_Fits;
		RunePower m_Power;
		glm::vec3 m_Color;
	};
}
