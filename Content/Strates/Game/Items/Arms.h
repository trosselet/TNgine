#pragma once

#include "Tool.h"

namespace Strates
{
	// The other ways to fight, beside the Blade: what changes is how far, how often, and what a blow does.
	class Arm : public Item
	{
	public:
		Arm(std::string key, std::string name, float strength, const ToolGrade& grade) : Item(std::move(key), std::move(name)), m_Strength(strength), m_Grade(grade) {}

		int MaxStack() const override { return 1; }
		Gear Kind() const override { return Gear::Arm; }
		float Strength() const override { return m_Strength; }
		int Lifetime() const override { return m_Grade.Lifetime; }

	protected:
		glm::vec3 Color() const { return m_Grade.Color; }

	private:
		float m_Strength;
		ToolGrade m_Grade;
	};

	// Reaches far, one at a time, and leaves a hand for the shield.
	class Spear final : public Arm
	{
	public:
		using Arm::Arm;
		float Reach() const override { return 5.4f; }
		float Rest() const override { return 0.58f; }
		bool LeavesAHand() const override { return true; }
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;
	};

	// Quick and light: made for whoever reels, after a parry or a Maul.
	class Dagger final : public Arm
	{
	public:
		using Arm::Arm;
		float Reach() const override { return 3.0f; }
		float Rest() const override { return 0.24f; }
		float OnDazed() const override { return 2.5f; }
		bool LeavesAHand() const override { return true; }
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;
	};

	// Slow, takes both hands; whoever it strikes reels.
	class Maul final : public Arm
	{
	public:
		using Arm::Arm;
		float Rest() const override { return 0.95f; }
		float Dazes() const override { return 0.9f; }
		float Sweeps() const override { return 0.5f; }
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;
	};
}
