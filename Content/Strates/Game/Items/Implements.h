#pragma once

#include "Tool.h"

namespace Strates
{
	// Carries still water from one place to another. Taken from a wide stretch, the water closes again.
	class Jug final : public Item
	{
	public:
		Jug(std::string key, std::string name, std::string other, bool full) : Item(std::move(key), std::move(name)), m_Other(std::move(other)), m_Full(full) {}
		int MaxStack() const override { return 1; }
		Sound UseSound() const override { return Sound::Splash; }
		bool Use(UseContext& context) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		std::string m_Other;   // the same jug, full or empty
		bool m_Full;
	};

	// Spread on what grows: one step further at once. On Moss, grass and flowers come up around.
	class Fertilizer final : public Item
	{
	public:
		using Item::Item;
		Sound UseSound() const override { return Sound::StepEarth; }
		bool Use(UseContext& context) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;
	};

	// Folds the space ahead: whoever holds it comes out a little further, walls or not. It costs warmth.
	class Needle final : public Item
	{
	public:
		static constexpr float kFarthest = 9.0f, kCost = 8.0f;

		using Item::Item;
		int MaxStack() const override { return 1; }
		Sound UseSound() const override { return Sound::Rise; }
		bool Use(UseContext& context) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;
	};

	// Thrown in the water, and pulled when something bites (Session/Angling).
	class DriftLine final : public Item
	{
	public:
		using Item::Item;
		int MaxStack() const override { return 1; }
		int Lifetime() const override { return 90; }
		bool Use(UseContext& context) const override { context.Line = true; return false; }
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;
	};

	// A vehicle carried in the bag: put on the water or the ground, or on rails.
	class Carriage final : public Item
	{
	public:
		Carriage(std::string key, std::string name, bool rails) : Item(std::move(key), std::move(name)), m_Rails(rails) {}
		int MaxStack() const override { return 1; }
		bool Use(UseContext& context) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		bool m_Rails;
	};

	// A bed for one night, wherever one is: one wakes up there in the morning, but does not come back there after a faint.
	class SleepingBag final : public Item
	{
	public:
		using Item::Item;
		int MaxStack() const override { return 1; }
		bool Repeats() const override { return false; }
		bool Use(UseContext& context) const override { context.Sleeps = true; context.Pause = 1.0f; return false; }
		void Tell(const ItemStack& /*stack*/, Lines& out) const override { out.push_back("Sleeps until the morning, anywhere"); out.push_back("You do not wake up there if you faint"); }
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;
	};

	// One note from below, that throws back all there is around.
	class Horn final : public Item
	{
	public:
		Horn(std::string key, std::string name, float force, float wide) : Item(std::move(key), std::move(name)), m_Force(force), m_Wide(wide) {}
		int MaxStack() const override { return 1; }
		bool Use(UseContext& context) const override { context.Wave = { m_Force, m_Wide }; context.Pause = 5.0f; return false; }
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		float m_Force, m_Wide;
	};
}
