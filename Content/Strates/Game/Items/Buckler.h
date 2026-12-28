#pragma once

#include "Tool.h"

namespace Strates
{
	// Held up while the use button is, by itself or from the belt when a sword is in hand (Player::Raise). It takes a
	// share of what comes from the front; raised just in time, all of it, and whoever struck is dazed.
	class Buckler final : public Item
	{
	public:
		Buckler(std::string key, std::string name, float guards, int lifetime, glm::vec3 color, glm::vec3 rim)
			: Item(std::move(key), std::move(name)), m_Guards(guards), m_Lifetime(lifetime), m_Color(color), m_Rim(rim) {}

		int MaxStack() const override { return 1; }
		Gear Kind() const override { return Gear::Shield; }
		int Lifetime() const override { return m_Lifetime; }   // blows
		float Guards() const override { return m_Guards; }
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		float m_Guards;
		int m_Lifetime;
		glm::vec3 m_Color, m_Rim;
	};
}
