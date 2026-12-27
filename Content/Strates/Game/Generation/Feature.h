#pragma once

#include <Game/Base/Noise.h>
#include <Game/Blocks/BlockRegistry.h>
#include <Game/World/Column.h>

namespace Strates
{
	// Something that stands on the ground: a tree, a rock. Placed the same way by every column it
	// crosses, each keeping only its own part, so columns can be made in any order.
	class Feature
	{
	public:
		virtual ~Feature() = default;
		// `ground` is the cell of the ground under it (world coordinates).
		virtual void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const = 0;
		static constexpr int kReach = 6;   // cells around its foot, at most
	};

	// The tree of Strates: a pale trunk carrying flat round canopies, one above the other.
	class LayeredTree final : public Feature
	{
	public:
		LayeredTree(const BlockRegistry& blocks, int smallest, int tallest);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		BlockId m_Trunk, m_Leaves;
		int m_Smallest, m_Tallest;
	};

	// A bare stem with a glowing bulb.
	class LanternReed final : public Feature
	{
	public:
		explicit LanternReed(const BlockRegistry& blocks);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		BlockId m_Stem, m_Bulb;
	};

	// A stack of slabs left by the wind.
	class Cairn final : public Feature
	{
	public:
		Cairn(const BlockRegistry& blocks, std::string_view stone);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		BlockId m_Stone;
	};

	// Many-sided columns of dark stone, side by side, each of its own height; something still burns between them.
	class StoneColumns final : public Feature
	{
	public:
		StoneColumns(const BlockRegistry& blocks, std::string_view stone, std::string_view fire);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		BlockId m_Stone, m_Fire;
	};

	// Thinner and thinner, leaning a little: ice, crystal.
	class Spire final : public Feature
	{
	public:
		Spire(const BlockRegistry& blocks, std::string_view matter, int smallest, int tallest);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		BlockId m_Matter;
		int m_Smallest, m_Tallest;
	};

	// A wide cap on a tall stem, its rim hanging, lights under it.
	class Parasol final : public Feature
	{
	public:
		explicit Parasol(const BlockRegistry& blocks);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		BlockId m_Stem, m_Cap, m_Light;
	};

	// A room of the ones before, under a winding stair marked by four broken posts.
	class SunkenVault final : public Feature
	{
	public:
		explicit SunkenVault(const BlockRegistry& blocks);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		BlockId m_Wall, m_Floor, m_Lamp, m_Cache, m_Glass;
	};

	// One small plant.
	class Tuft final : public Feature
	{
	public:
		Tuft(const BlockRegistry& blocks, std::string_view plant);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		BlockId m_Plant;
	};
}
