#pragma once

#include "Tool.h"

namespace Strates
{
	// Worn on the shoulders: keeps some of the warmth in and some of the blows out.
	class Mantle final : public Item
	{
	public:
		Mantle(std::string key, std::string name, float insulation, float warding, glm::vec3 color, glm::vec3 hem, bool glides = false)
			: Item(std::move(key), std::move(name)), m_Insulation(insulation), m_Warding(warding), m_Color(color), m_Hem(hem), m_Glides(glides) {}

		float Insulation() const { return m_Insulation; }   // share of the lost warmth it saves
		float Warding() const { return m_Warding; }         // share of a blow it takes
		bool Glides() const { return m_Glides; }            // falls slowly while the jump is held
		const glm::vec3& Color() const { return m_Color; }
		int MaxStack() const override { return 1; }
		bool Use(UseContext& context) const override;       // puts it on
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		float m_Insulation, m_Warding;
		glm::vec3 m_Color, m_Hem;
		bool m_Glides;
	};

	// Struck once, it calls something from below.
	class Bell final : public Item
	{
	public:
		Bell(std::string key, std::string name, std::string calls) : Item(std::move(key), std::move(name)), m_Calls(std::move(calls)) {}
		int MaxStack() const override { return 5; }
		Sound UseSound() const override { return Sound::Bell; }
		bool Use(UseContext& context) const override { context.Called = m_Calls; return true; }
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		std::string m_Calls;
	};
}
