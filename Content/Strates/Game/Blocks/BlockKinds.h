#pragma once

#include "Block.h"

namespace Strates
{
	// Nothing: what the sky and the caves are made of.
	class EmptyBlock final : public Block
	{
	public:
		EmptyBlock();
		Drop GetDrop() const override { return {}; }
	};

	// A full cube of matter.
	class SolidBlock : public Block
	{
	public:
		using Block::Block;
	};

	// A mineral in the rock it grew in: one look for each of the rocks it can lie in. The meta says which; the
	// first one is what it has when nothing is known. Its tiles are called "mineral@rock" (TilePainter).
	class OreBlock final : public SolidBlock
	{
	public:
		OreBlock(std::string id, std::string name, std::vector<std::string> rocks) : SolidBlock(std::move(id), std::move(name)), m_Rocks(std::move(rocks)) { Tile(TileIn(0)); }
		const std::vector<std::string>& Rocks() const { return m_Rocks; }
		std::uint8_t MetaIn(const Block& rock) const override;
		void FindTiles(TileSet& tiles) override;
		std::uint16_t FaceTile(int, std::uint8_t meta) const override { return m_Looks[meta < m_Looks.size() ? meta : 0]; }

	private:
		std::string TileIn(std::size_t rock) const { return Key() + '@' + m_Rocks[rock]; }
		std::vector<std::string> m_Rocks;
		std::vector<std::uint16_t> m_Looks;
	};

	// Its air rises: it holds wings up, and everybody when it `blows`.
	class DraftBlock final : public SolidBlock
	{
	public:
		DraftBlock(std::string id, std::string name, int high, bool blows) : SolidBlock(std::move(id), std::move(name)) { m_Traits.Lifts = std::uint8_t(high); m_Traits.Blows = blows; }
	};

	// Throws back up who falls on it, higher when they hold the jump.
	class SpringBlock final : public SolidBlock
	{
	public:
		SpringBlock(std::string id, std::string name) : SolidBlock(std::move(id), std::move(name)) { m_Traits.Springs = true; }
	};

	// A block to work at.
	class StationBlock final : public SolidBlock
	{
	public:
		StationBlock(std::string id, std::string name, Station station) : SolidBlock(std::move(id), std::move(name)), m_Station(station) {}
		Station GetStation() const override { return m_Station; }
		bool Links() const override { return m_Station == Station::Shelf || m_Station == Station::Press || m_Station == Station::Hearth || m_Station == Station::Still; }

	private:
		Station m_Station;
	};

	// Matter with a grain (trunks, columns): the ends face the way it was laid.
	class PillarBlock final : public SolidBlock
	{
	public:
		using SolidBlock::SolidBlock;
		std::uint8_t PlacedMeta(Face against, const glm::vec3&) const override { return std::uint8_t(static_cast<int>(against) / 2 == 1 ? 0 : static_cast<int>(against) / 2 == 0 ? 1 : 2); }
		std::uint16_t FaceTile(int face, std::uint8_t meta) const override;
	};

	// Lets light and the eye through its holes.
	class FoliageBlock final : public SolidBlock
	{
	public:
		FoliageBlock(std::string id, std::string name);
	};

	// Seen through, without inner faces.
	class GlassBlock : public SolidBlock
	{
	public:
		GlassBlock(std::string id, std::string name, RenderPass pass = RenderPass::Cutout);
	};

	// Falls apart without the ground it stands on.
	class GroundedBlock : public Block
	{
	public:
		using Block::Block;
		bool CanStay(const World& world, const glm::ivec3& at) const override;
	};

	// Small plants: crossed blades that sway.
	class PlantBlock : public GroundedBlock
	{
	public:
		PlantBlock(std::string id, std::string name, float height = 1.0f);
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;

	private:
		float m_Height;
	};

	// A wild plant that sometimes also leaves something to sow.
	class SeedingPlant final : public PlantBlock
	{
	public:
		SeedingPlant(std::string id, std::string name, float height, std::string seed, float chance)
			: PlantBlock(std::move(id), std::move(name), height), m_Seed(std::move(seed)), m_Chance(chance) {}
		std::vector<Drop> Leaves(const BrokenBlock& broken, Random& dice) const override;

	private:
		std::string m_Seed;
		float m_Chance;
	};

	// Sown on bare loam. It feeds on the depth of the bed: each layer of loam under it, up to three, gives
	// one more when it is ripe. Some crops want light, others the dark.
	// Tiles: top young, bottom growing, side ripe.
	class CropBlock final : public PlantBlock
	{
	public:
		static constexpr int kRipe = 3, kDeepest = 3;

		CropBlock(std::string id, std::string name, std::string yield, bool wantsDark);
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
		bool CanStay(const World& world, const glm::ivec3& at) const override;
		const char* Needs() const override { return "Seeds grow on bare Dirt: dig off the Moss, then plant on the Dirt below"; }
		void OnTick(World& world, const glm::ivec3& at, Random& dice) const override;
		std::vector<Drop> Leaves(const BrokenBlock& broken, Random& dice) const override;
		bool Grows() const override { return true; }
		bool Feed(World& world, const glm::ivec3& at, Random& dice) const override;
		const std::string& Yield() const { return m_Yield; }
		// What picking it by hand gives, once ripe: one of its seeds stays, to grow again.
		std::vector<Drop> Pick(const BrokenBlock& ripe, Random& dice) const;

	private:
		std::string m_Yield;
		bool m_WantsDark;
	};

	// A small standing box (lanterns, pots).
	class PropBlock : public GroundedBlock
	{
	public:
		PropBlock(std::string id, std::string name, glm::vec3 low, glm::vec3 high);
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;

	private:
		glm::vec3 m_Low, m_High;   // in cells, 0..1
	};

	// Thin beds laid one on the other in a cell, up to four. For steps, paths and low walls.
	class LayerBlock final : public SolidBlock
	{
	public:
		static constexpr int kMost = 4;

		LayerBlock(std::string id, std::string name);
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
		std::vector<Drop> Leaves(const BrokenBlock& broken, Random& dice) const override { return { { Key(), 1 + broken.Meta } }; }
		static float Height(std::uint8_t meta) { return float(meta + 1) / float(kMost); }
	};

	// Snow that lies on the ground, a few layers deep. One walks through it and builds in its place.
	class SnowLayer final : public GroundedBlock
	{
	public:
		static constexpr const char* kKey = "neige";
		static constexpr int kMost = 3;

		SnowLayer(std::string id, std::string name);
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
		std::vector<Drop> Leaves(const BrokenBlock&, Random&) const override { return {}; }
	};

	// A stone box sealed long ago. Broken open, it gives what was laid inside.
	// On its feet, something simmers in it: meals are made there.
	class PotBlock final : public GroundedBlock
	{
	public:
		PotBlock(std::string id, std::string name);
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
		Station GetStation() const override { return Station::Pot; }
		bool Links() const override { return true; }
	};

	class CacheBlock : public GroundedBlock
	{
	public:
		CacheBlock(std::string id, std::string name);
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;
		std::vector<Drop> Leaves(const BrokenBlock& broken, Random& dice) const override;
	};

	// A reliquary no longer kept: a trinket, always.
	class OpenReliquary final : public CacheBlock
	{
	public:
		using CacheBlock::CacheBlock;
		std::vector<Drop> Leaves(const BrokenBlock& broken, Random& dice) const override;
	};
}
