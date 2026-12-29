#pragma once

#include "Tool.h"

namespace Strates
{
	// Worn on the back, in a place of its own: the jump held in the air, one flies (Player::Soar).
	class Wing final : public Item
	{
	public:
		Wing(std::string key, std::string name, std::string told, float thrust, float sink, glm::vec3 color)
			: Item(std::move(key), std::move(name)), m_Told(std::move(told)), m_Thrust(thrust), m_Sink(sink), m_Color(color) {}

		float Thrust() const { return m_Thrust; }   // how fast it goes when level
		float Sink() const { return m_Sink; }       // blocks lost each second meanwhile
		const glm::vec3& Color() const { return m_Color; }
		const std::string& Told() const { return m_Told; }
		int MaxStack() const override { return 1; }
		Sound UseSound() const override { return Sound::Rise; }
		bool Use(UseContext& context) const override;   // puts it on, in the place of the other
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		std::string m_Told;
		float m_Thrust, m_Sink;
		glm::vec3 m_Color;
	};
}
