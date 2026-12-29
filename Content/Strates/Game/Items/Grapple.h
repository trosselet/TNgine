#pragma once

#include "Tool.h"

namespace Strates
{
	// Bites into what one aims at, and pulls as long as the use button is held (Player::Hang).
	class Grapple final : public Item
	{
	public:
		Grapple(std::string key, std::string name, float reach, float pull, int lifetime, glm::vec3 color)
			: Item(std::move(key), std::move(name)), m_Reach(reach), m_Pull(pull), m_Lifetime(lifetime), m_Color(color) {}

		int MaxStack() const override { return 1; }
		int Lifetime() const override { return m_Lifetime; }
		bool Repeats() const override { return false; }
		Sound UseSound() const override { return Sound::Throw; }
		bool Use(UseContext& context) const override;
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		float m_Reach, m_Pull;   // blocks, blocks a second
		int m_Lifetime;
		glm::vec3 m_Color;
	};
}
