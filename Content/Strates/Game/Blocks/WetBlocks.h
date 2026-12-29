#pragma once

#include "Block.h"

namespace Strates
{
	// Lives in the water: its cell is water too, for who swims there, and water is what it leaves behind.
	class WetBlock : public Block
	{
	public:
		WetBlock(std::string id, std::string name);
		bool CanStay(const World& world, const glm::ivec3& at) const override;
		bool CanBePut(const World& world, const glm::ivec3& at, std::uint8_t meta) const override;
	};

	// Blades that sway. `climbs`: they grow as one long stem, as high as the water.
	class SeaPlant final : public WetBlock
	{
	public:
		SeaPlant(std::string id, std::string name, float height, bool climbs) : WetBlock(std::move(id), std::move(name)), m_Height(height), m_Climbs(climbs) {}
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
		bool CanStay(const World& world, const glm::ivec3& at) const override;

	private:
		float m_Height;
		bool m_Climbs;
	};

	// A basket on the bed of any water: fish come in by themselves (Freight::Fish), and it opens like a chest.
	class FishTrapBlock final : public WetBlock
	{
	public:
		static constexpr int kReach = 2, kNeeds = 12;   // the water counted around it, at its height, and how much it wants
		static constexpr int kApart = 6;                // nearer than that, traps share the fish
		static constexpr int kHolds = 16;               // it catches nothing more beyond
		static constexpr float kEvery = 60.0f;          // seconds for a catch, more or less

		using WetBlock::WetBlock;
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
		Station GetStation() const override { return Station::Shelf; }
		static bool HasRoom(const World& world, const glm::ivec3& at);
	};

	// Two halves ajar on the sea bed, and what shines inside.
	class ShellBlock final : public WetBlock
	{
	public:
		ShellBlock(std::string id, std::string name);
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
		std::vector<Drop> Leaves(const BrokenBlock& broken, Random& dice) const override;
	};
}
