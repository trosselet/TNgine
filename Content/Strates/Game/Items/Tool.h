#pragma once

#include "Item.h"

namespace Strates
{
	// What the head of a tool is made of.
	struct ToolGrade
	{
		int Grade = 1;            // the hardest blocks it harvests
		float Speed = 2.0f;       // against the hand
		int Lifetime = 60;        // blocks
		glm::vec3 Color{ 1.0f };
	};

	// A tool: quick on one matter, worn by use. Derive from it to give one another shape.
	class Tool : public Item
	{
	public:
		Tool(std::string key, std::string name, Matter matter, const ToolGrade& grade) : Item(std::move(key), std::move(name)), m_Matter(matter), m_Grade(grade) {}

		int MaxStack() const override { return 1; }
		Gear Kind() const override { return Gear::Tool; }
		float Strength() const override { return (m_Matter == Matter::Fibre ? 4.0f : 2.5f) + float(m_Grade.Grade) * 1.5f; }
		int Lifetime() const override { return m_Grade.Lifetime; }
		float BreakingSpeed(const Block& block) const override { return block.GetMatter() == m_Matter ? m_Grade.Speed : 1.0f; }
		bool Harvests(const Block& block) const override { return block.Grade() == 0 || (block.GetMatter() == m_Matter && m_Grade.Grade >= block.Grade()); }
		void Tell(const ItemStack& stack, Lines& out) const override;
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	protected:
		virtual const char* Drawing() const = 0;   // Render/Sprites

	private:
		Matter m_Matter;
		ToolGrade m_Grade;
	};

	// For rock.
	class Burin final : public Tool
	{
	public:
		Burin(std::string key, std::string name, const ToolGrade& grade) : Tool(std::move(key), std::move(name), Matter::Rock, grade) {}
	protected:
		const char* Drawing() const override { return "pickaxe"; }
	};

	// For rock too, nine blocks at a time: a heavy head across the handle.
	class Hammer final : public Tool
	{
	public:
		Hammer(std::string key, std::string name, const ToolGrade& grade) : Tool(std::move(key), std::move(name), Matter::Rock, grade) {}
		float Strength() const override { return Tool::Strength() + 3.0f; }
		int Wide() const override { return 1; }
	protected:
		const char* Drawing() const override { return "hammer"; }
	};

	// For wood and leaves.
	class Serpe final : public Tool
	{
	public:
		Serpe(std::string key, std::string name, const ToolGrade& grade) : Tool(std::move(key), std::move(name), Matter::Fibre, grade) {}
	protected:
		const char* Drawing() const override { return "axe"; }
	};

	// For loose ground.
	class Racloir final : public Tool
	{
	public:
		Racloir(std::string key, std::string name, const ToolGrade& grade) : Tool(std::move(key), std::move(name), Matter::Earth, grade) {}
	protected:
		const char* Drawing() const override { return "shovel"; }
	};

	// To fight with: strikes harder than any tool of its matter, and those around too. Digs nothing.
	class Blade final : public Item
	{
	public:
		Blade(std::string key, std::string name, float strength, int lifetime, glm::vec3 color, float sweeps = 0.35f) : Item(std::move(key), std::move(name)), m_Strength(strength), m_Sweeps(sweeps), m_Lifetime(lifetime), m_Color(color) {}
		int MaxStack() const override { return 1; }
		Gear Kind() const override { return Gear::Arm; }
		float Strength() const override { return m_Strength; }
		bool LeavesAHand() const override { return true; }
		float Sweeps() const override { return m_Sweeps; }
		int Lifetime() const override { return m_Lifetime; }
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		float m_Strength, m_Sweeps;
		int m_Lifetime;
		glm::vec3 m_Color;
	};

	// Something only good for making other things.
	class Material : public Item
	{
	public:
		enum class Shape { Shard, Rod, Plate, Drop };
		Material(std::string key, std::string name, Shape shape, glm::vec3 color) : Item(std::move(key), std::move(name)), m_Shape(shape), m_Color(color) {}
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		Shape m_Shape;
		glm::vec3 m_Color;
	};

	// Eaten: gives warmth, and some vigour.
	class Food final : public Material
	{
	public:
		Food(std::string key, std::string name, Shape shape, glm::vec3 color, float warmth, float vigour, float breath = 0.0f)
			: Material(std::move(key), std::move(name), shape, color), m_Warmth(warmth), m_Vigour(vigour), m_Breath(breath) {}
		float Warmth() const { return m_Warmth; }
		float Vigour() const { return m_Vigour; }
		float Breath() const { return m_Breath; }
		bool Use(UseContext& context) const override;
		void Tell(const ItemStack& stack, Lines& out) const override;
		Sound UseSound() const override { return Sound::Eat; }

	private:
		float m_Warmth, m_Vigour, m_Breath;
	};
}
