#pragma once

#include "Tool.h"

namespace Strates
{
	// Throws the shards that are in the bag, the most harmful first.
	class Sling final : public Item
	{
	public:
		Sling(std::string key, std::string name, float force, int lifetime, glm::vec3 color) : Item(std::move(key), std::move(name)), m_Force(force), m_Lifetime(lifetime), m_Color(color) {}

		int MaxStack() const override { return 1; }
		int Lifetime() const override { return m_Lifetime; }
		Sound UseSound() const override { return Sound::Throw; }
		bool Use(UseContext& context) const override;
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		float m_Force;
		int m_Lifetime;
		glm::vec3 m_Color;
	};
}
