#pragma once

#include <string>
#include <vector>

#include "Boons.h"
#include "Tool.h"

namespace Strates
{
	// Drunk, it helps for a while. The same one again starts its time over.
	class Brew : public Item
	{
	public:
		Brew(std::string key, std::string name, std::string told, const Boons& boons, float seconds, glm::vec3 color)
			: Item(std::move(key), std::move(name)), m_Told(std::move(told)), m_Boons(boons), m_Seconds(seconds), m_Color(color) {}

		const Boons& Worth() const { return m_Boons; }
		const std::string& Told() const { return m_Told; }
		float Seconds() const { return m_Seconds; }
		int MaxStack() const override { return 8; }
		virtual bool Fills() const { return false; }   // a meal
		Sound UseSound() const override { return Sound::Eat; }
		bool Use(UseContext& context) const override;
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		std::string m_Told;
		Boons m_Boons;
		float m_Seconds;
		glm::vec3 m_Color;
	};

	// Eaten hot: feeds at once, then helps for a good while. One at a time: the next takes its place.
	class Meal final : public Brew
	{
	public:
		Meal(std::string key, std::string name, std::string told, const Boons& boons, float seconds, float warmth, float vigour, glm::vec3 color)
			: Brew(std::move(key), std::move(name), std::move(told), boons, seconds, color), m_Warmth(warmth), m_Vigour(vigour), m_Color(color) {}
		bool Fills() const override { return true; }
		bool Use(UseContext& context) const override;
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		float m_Warmth, m_Vigour;
		glm::vec3 m_Color;
	};

	// The brews at work in someone.
	class Draughts
	{
	public:
		struct Draught { const Brew* What; float Left; };   // seconds

		void Drink(const Brew& brew, float seconds);
		void Update(float dt);
		Boons Sum() const;
		const std::vector<Draught>& All() const { return m_All; }

		std::string Save() const;                                       // "key seconds key seconds ..."
		void Load(const std::string& text, const ItemRegistry& items);

	private:
		std::vector<Draught> m_All;
	};
}
