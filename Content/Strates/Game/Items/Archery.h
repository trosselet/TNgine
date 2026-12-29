#pragma once

#include "Tool.h"

namespace Strates
{
	// What a bow shoots. The first one in the bag goes, the belt before the rest.
	class Arrow final : public Item
	{
	public:
		Arrow(std::string key, std::string name, Shot shot) : Item(std::move(key), std::move(name)), m_Shot(std::move(shot)) {}
		const Shot& What() const { return m_Shot; }
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		Shot m_Shot;
	};

	// Drawn while the use button is held, it shoots when it is let go: the further drawn, the harder.
	class Bow final : public Item
	{
	public:
		Bow(std::string key, std::string name, float force, float drawTime, int lifetime, glm::vec3 color)
			: Item(std::move(key), std::move(name)), m_Force(force), m_DrawTime(drawTime), m_Lifetime(lifetime), m_Color(color) {}

		static constexpr float kLeast = 0.2f;   // let go before, nothing leaves
		int MaxStack() const override { return 1; }
		int Lifetime() const override { return m_Lifetime; }
		float DrawTime() const override { return m_DrawTime; }
		Sound UseSound() const override { return Sound::Throw; }
		bool Use(UseContext& context) const override;
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		float m_Force, m_DrawTime;
		int m_Lifetime;
		glm::vec3 m_Color;
	};

	// Needs nothing but the warmth of who holds it.
	class Staff final : public Item
	{
	public:
		Staff(std::string key, std::string name, Shot shot, float warmth, float pause, int lifetime)
			: Item(std::move(key), std::move(name)), m_Shot(std::move(shot)), m_Warmth(warmth), m_Pause(pause), m_Lifetime(lifetime) {}

		int MaxStack() const override { return 1; }
		int Lifetime() const override { return m_Lifetime; }
		Sound UseSound() const override { return Sound::Throw; }
		bool Use(UseContext& context) const override;
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		Shot m_Shot;
		float m_Warmth, m_Pause;
		int m_Lifetime;
	};

	// Thrown by hand, once.
	class Flask final : public Item
	{
	public:
		Flask(std::string key, std::string name, Shot shot) : Item(std::move(key), std::move(name)), m_Shot(std::move(shot)) {}
		int MaxStack() const override { return 16; }
		Sound UseSound() const override { return Sound::Throw; }
		bool Use(UseContext& context) const override;
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		Shot m_Shot;
	};
}
