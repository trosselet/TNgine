#include "BlockKinds.h"

#include <algorithm>

#include <Game/Render/TileSet.h>
#include <iterator>

#include <Game/Base/Noise.h>
#include <Game/Meshing/ShapeBuilder.h>
#include <Game/World/World.h>

namespace Strates
{
	Block& Block::Tiles(const std::string& top, const std::string& side, const std::string& bottom)
	{
		m_TileNames.fill(side);
		m_TileNames[std::size_t(Face::Up)] = top;
		m_TileNames[std::size_t(Face::Down)] = bottom;
		return *this;
	}

	void Block::OnNeighbourChanged(World& world, const glm::ivec3& at) const
	{
		if (!CanStay(world, at)) world.Break(at);
	}

	EmptyBlock::EmptyBlock() : Block("vide", "Vide")
	{
		m_Traits.Visible = m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = m_Traits.Targetable = false;
		m_Traits.Replaceable = true;
		m_Traits.LightLoss = 0;
	}

	std::uint8_t OreBlock::MetaIn(const Block& rock) const
	{
		const auto it = std::find(m_Rocks.begin(), m_Rocks.end(), rock.Key());
		return it == m_Rocks.end() ? std::uint8_t(0) : std::uint8_t(it - m_Rocks.begin());
	}

	void OreBlock::FindTiles(TileSet& tiles)
	{
		m_Looks.clear();
		for (std::size_t rock = 0; rock < m_Rocks.size(); ++rock) m_Looks.push_back(tiles.Index(TileIn(rock)));
	}

	std::uint16_t PillarBlock::FaceTile(int face, std::uint8_t meta) const
	{
		const int axis = meta == 0 ? 1 : meta == 1 ? 0 : 2;   // meta 0: upright
		return m_Traits.Tiles[std::size_t(face / 2 == axis ? Face::Up : Face::East)];
	}

	FoliageBlock::FoliageBlock(std::string id, std::string name) : SolidBlock(std::move(id), std::move(name))
	{
		m_Traits.HidesNeighbours = false;
		m_Traits.HidesItself = true;   // no inner leaves: far fewer triangles
		m_Traits.LightLoss = 1;
		m_Traits.Pass = RenderPass::Cutout;
	}

	GlassBlock::GlassBlock(std::string id, std::string name, RenderPass pass) : SolidBlock(std::move(id), std::move(name))
	{
		m_Traits.HidesNeighbours = false;
		m_Traits.HidesItself = true;
		m_Traits.LightLoss = 0;
		m_Traits.Pass = pass;
	}

	bool GroundedBlock::CanStay(const World& world, const glm::ivec3& at) const
	{
		return world.TopOf(at - glm::ivec3(0, 1, 0)) >= 1.0f;
	}

	PlantBlock::PlantBlock(std::string id, std::string name, float height) : GroundedBlock(std::move(id), std::move(name)), m_Height(height)
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = false;
		m_Traits.Replaceable = true;
		m_Traits.LightLoss = 0;
		m_Traits.Pass = RenderPass::Cutout;
	}

	void PlantBlock::BuildShape(ShapeBuilder& shape, std::uint8_t) const
	{
		shape.Cross(m_Traits.Tiles[0], m_Height);
	}

	std::vector<Drop> SeedingPlant::Leaves(const BrokenBlock&, Random& dice) const
	{
		std::vector<Drop> out{ GetDrop() };
		if (dice.Chance(m_Chance)) out.push_back({ m_Seed, 1 });
		return out;
	}

	namespace { constexpr const char* kSoil = "terreau"; }

	CropBlock::CropBlock(std::string id, std::string name, std::string yield, bool wantsDark)
		: PlantBlock(std::move(id), std::move(name)), m_Yield(std::move(yield)), m_WantsDark(wantsDark)
	{
		m_Traits.Replaceable = false;
		m_Traits.Ticks = true;
	}

	void CropBlock::BuildShape(ShapeBuilder& shape, std::uint8_t meta) const
	{
		const Face look = meta >= kRipe ? Face::East : meta == 0 ? Face::Up : Face::Down;
		shape.Cross(m_Traits.Tiles[std::size_t(look)], 0.45f + 0.17f * float(std::min<int>(meta, kRipe)));
	}

	bool CropBlock::CanStay(const World& world, const glm::ivec3& at) const { return world.BlockAt(at - glm::ivec3(0, 1, 0)).Key() == kSoil; }

	void CropBlock::OnTick(World& world, const glm::ivec3& at, Random&) const
	{
		const int light = world.GetLight(at), sky = light >> 4, lamp = light & 15, meta = world.GetMeta(at);
		if (meta >= kRipe || (m_WantsDark ? std::max(sky, lamp) > 7 : sky < 10 && lamp < 8)) return;
		world.SetBlock(at, Id(), std::uint8_t(meta + 1));
	}

	bool CropBlock::Feed(World& world, const glm::ivec3& at, Random&) const { const int meta = world.GetMeta(at); return meta < kRipe && world.SetBlock(at, Id(), std::uint8_t(meta + 1)); }

	std::vector<Drop> CropBlock::Leaves(const BrokenBlock& broken, Random& dice) const
	{
		if (broken.Meta < kRipe) return { { Key(), 1 } };
		int beds = 0;
		while (beds < kDeepest && broken.Where.BlockAt(broken.At - glm::ivec3(0, beds + 1, 0)).Key() == kSoil) ++beds;
		return { { m_Yield, 1 + beds }, { Key(), dice.Range(1, 2) } };
	}

	std::vector<Drop> CropBlock::Pick(const BrokenBlock& ripe, Random& dice) const
	{
		std::vector<Drop> out = Leaves(ripe, dice);
		for (Drop& drop : out) if (drop.Item == Key()) --drop.Count;
		std::erase_if(out, [](const Drop& drop) { return drop.Count <= 0; });
		return out;
	}

	PropBlock::PropBlock(std::string id, std::string name, glm::vec3 low, glm::vec3 high) : GroundedBlock(std::move(id), std::move(name)), m_Low(low), m_High(high)
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = false;
		m_Traits.LightLoss = 0;
	}

	void PropBlock::BuildShape(ShapeBuilder& shape, std::uint8_t) const
	{
		shape.Box(m_Low, m_High, m_Traits.Tiles);
	}

	LayerBlock::LayerBlock(std::string id, std::string name) : SolidBlock(std::move(id), std::move(name))
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = false;
		m_Traits.Layered = true;
		m_Traits.LightLoss = 1;
	}

	void LayerBlock::BuildShape(ShapeBuilder& shape, std::uint8_t meta) const
	{
		shape.Box(glm::vec3(0.0f), { 1.0f, Height(meta), 1.0f }, m_Traits.Tiles, 0);
	}

	SnowLayer::SnowLayer(std::string id, std::string name) : GroundedBlock(std::move(id), std::move(name))
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = false;
		m_Traits.Replaceable = true;
		m_Traits.LightLoss = 0;
	}

	void SnowLayer::BuildShape(ShapeBuilder& shape, std::uint8_t meta) const
	{
		shape.Box(glm::vec3(0.0f), { 1.0f, float(meta + 1) * 0.125f, 1.0f }, m_Traits.Tiles, 0, true);
	}

	PotBlock::PotBlock(std::string id, std::string name) : GroundedBlock(std::move(id), std::move(name))
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = false;
		m_Traits.LightLoss = 0;
	}

	void PotBlock::BuildShape(ShapeBuilder& shape, std::uint8_t) const
	{
		for (const float x : { 0.1875f, 0.6875f }) for (const float z : { 0.1875f, 0.6875f }) shape.Box({ x, 0.0f, z }, { x + 0.125f, 0.125f, z + 0.125f }, m_Traits.Tiles);
		shape.Box({ 0.125f, 0.125f, 0.125f }, { 0.875f, 0.625f, 0.875f }, m_Traits.Tiles);
		shape.Box({ 0.0625f, 0.625f, 0.0625f }, { 0.9375f, 0.75f, 0.9375f }, m_Traits.Tiles);
	}

	CacheBlock::CacheBlock(std::string id, std::string name) : GroundedBlock(std::move(id), std::move(name))
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = false;
		m_Traits.LightLoss = 0;
	}

	void CacheBlock::BuildShape(ShapeBuilder& shape, std::uint8_t) const
	{
		shape.Box({ 0.125f, 0.0f, 0.125f }, { 0.875f, 0.5f, 0.875f }, m_Traits.Tiles);
		shape.Box({ 0.0625f, 0.5f, 0.0625f }, { 0.9375f, 0.75f, 0.9375f }, m_Traits.Tiles);
	}

	std::vector<Drop> CacheBlock::Leaves(const BrokenBlock&, Random& dice) const
	{
		static const Drop finds[] = { { "eclat_ferrane", 4 }, { "eclat_braisite", 5 }, { "eclat_verdine", 3 }, { "eclat_luminelle", 3 }, { "infusion", 2 }, { "plaque_ferrane", 2 }, { "burin_ferrane", 1 }, { "vitrail", 8 }, { "perlune", 3 }, { "perlune", 3 } };
		std::vector<Drop> out{ { "echo", 1 } };   // always: what the Deep Bell is made of
		for (int i = 0; i < 2; ++i) out.push_back(finds[dice.Range(0, int(std::size(finds)) - 1)]);
		return out;
	}

	std::vector<Drop> OpenReliquary::Leaves(const BrokenBlock& broken, Random& dice) const
	{
		static const char* const trinkets[] = { "perle_rebond", "crampon", "ruban", "longue_main", "bague_foreuse", "croc_strate", "braise_cousue", "poumon_nacre", "lest_plume" };
		std::vector<Drop> out = CacheBlock::Leaves(broken, dice);
		out.push_back({ trinkets[dice.Range(0, int(std::size(trinkets)) - 1)], 1 });
		return out;
	}
}
