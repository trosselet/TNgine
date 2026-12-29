#include "HomeBlocks.h"

#include <Game/Meshing/ShapeBuilder.h>
#include <Game/World/World.h>

#include "BlockRegistry.h"
#include "PaintedBlocks.h"

namespace Strates
{
	namespace
	{
		const glm::ivec3 kUp(0, 1, 0);

		// Whether something can be fixed under this block.
		bool Holds(const World& world, const glm::ivec3& at)
		{
			if (!world.IsLoaded(at)) return true;
			const BlockTraits& traits = world.TraitsAt(at);
			if (!traits.Solid || traits.Layered) return traits.Solid;   // layers lie on the bottom of their cell
			if (!traits.Shaped) return true;
			BoxList boxes;   // those that come down to it: not a slab at the top of its cell
			world.BlockAt(at).Boxes(world.GetMeta(at), boxes);
			for (const CellBox& box : boxes) if (box.Low.y <= 0.0f) return true;
			return false;
		}
	}

	void HatchBlock::Boxes(std::uint8_t meta, BoxList& out) const
	{
		constexpr float kThick = 0.1875f;
		const float low = meta & kHigh ? 1.0f - kThick : 0.0f;
		if (meta & kOpen) AddTurned(out, meta, { 1.0f - kThick, 0.0f, 0.0f }, glm::vec3(1.0f));
		else out.Add({ 0.0f, low, 0.0f }, { 1.0f, low + kThick, 1.0f });
	}

	bool HangingBlock::CanStay(const World& world, const glm::ivec3& at) const { return Holds(world, at + kUp) || dynamic_cast<const ChainBlock*>(&world.BlockAt(at + kUp)); }

	// Links across one another, none through the next.
	ChainBlock::ChainBlock(std::string id, std::string name) : HangingBlock(std::move(id), std::move(name),
		{ { { 0.375f, 0.0f, 0.4375f }, { 0.625f, 0.25f, 0.5625f } }, { { 0.4375f, 0.25f, 0.375f }, { 0.5625f, 0.5f, 0.625f } },
		  { { 0.375f, 0.5f, 0.4375f }, { 0.625f, 0.75f, 0.5625f } }, { { 0.4375f, 0.75f, 0.375f }, { 0.5625f, 1.0f, 0.625f } } })
	{
		m_Traits.Climbs = true;
	}

	bool CurtainBlock::CanStay(const World& world, const glm::ivec3& at) const { return Holds(world, at + kUp) || dynamic_cast<const CurtainBlock*>(&world.BlockAt(at + kUp)); }

	void CurtainBlock::OnUsed(World& world, const glm::ivec3& at) const
	{
		const auto same = [&](const glm::ivec3& cell) { return world.IsLoaded(cell) && world.GetBlock(cell) == Id(); };
		const bool opens = !(world.GetMeta(at) & kOpen);
		glm::ivec3 cell = at;
		while (same(cell + kUp)) cell += kUp;
		for (; same(cell); cell -= kUp) world.SetBlock(cell, Id(), std::uint8_t((world.GetMeta(cell) & ~kOpen) | (opens ? kOpen : 0)));
	}

	void CurtainBlock::Boxes(std::uint8_t meta, BoxList& out) const
	{
		if (!(meta & kOpen)) { AddTurned(out, meta, { 0.875f, 0.0f, 0.0f }, { 0.9375f, 1.0f, 1.0f }); return; }
		for (const float side : { 0.0f, 0.8125f }) AddTurned(out, meta, { 0.8125f, 0.0f, side }, { 0.9375f, 1.0f, side + 0.1875f });
	}

	std::uint8_t WallBlock::PlacedMeta(Face against, const glm::vec3& looks) const
	{
		for (std::uint8_t side = 0; side < 4; ++side) if (WayOf(side) == -FaceNormal(int(against))) return side;
		return FacingOf(looks);
	}

	bool WallBlock::CanBePut(const World& world, const glm::ivec3& at, std::uint8_t meta) const
	{
		const BlockTraits& wall = world.TraitsAt(at + WayOf(meta));
		return wall.Solid && wall.FullCube;
	}

	bool WallBlock::CanStay(const World& world, const glm::ivec3& at) const { return !world.IsLoaded(at + WayOf(world.GetMeta(at))) || CanBePut(world, at, world.GetMeta(at)); }

	void BeamBlock::Boxes(std::uint8_t meta, BoxList& out) const
	{
		glm::vec3 low(0.25f), high(0.75f);
		const int along = std::min(meta & 3, 2);   // x, y, z, like the faces
		low[along] = 0.0f;
		high[along] = 1.0f;
		out.Add(low, high);
	}

	PlanterBlock::PlanterBlock(std::string id, std::string name) : ShapedBlock(std::move(id), std::move(name))
	{
		m_Traits.LightLoss = 0;
		m_Traits.Pass = RenderPass::Cutout;
	}

	// On anything flat enough, a table or a shelf too.
	bool PlanterBlock::CanStay(const World& world, const glm::ivec3& at) const { return world.TopOf(at - kUp) >= 1.0f; }

	void PlanterBlock::Boxes(std::uint8_t meta, BoxList& out) const
	{
		out.Add({ 0.3125f, 0.0f, 0.3125f }, { 0.6875f, kRim, 0.6875f });
		if (meta & kShown) out.Add({ 0.125f, kRim, 0.46875f }, { 0.875f, 1.0f, 0.53125f });
	}

	void PlanterBlock::BuildShape(ShapeBuilder& shape, std::uint8_t) const
	{
		ShapedBlock::BuildShape(shape, 0);
		const std::array<glm::vec2, 4> uv = { { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } } };
		const glm::vec3 up(0.0f, 1.0f - kRim, 0.0f);
		const std::uint16_t plant = m_Traits.Tiles[std::size_t(Face::Down)];
		const auto blade = [&](const glm::vec3& a, const glm::vec3& b)
		{
			shape.Quad({ a, b, b + up, a + up }, uv, Face::Up, plant, 0);
			shape.Quad({ b, a, a + up, b + up }, uv, Face::Up, plant, 0);
		};
		blade({ 0.1875f, kRim, 0.1875f }, { 0.8125f, kRim, 0.8125f });
		blade({ 0.1875f, kRim, 0.8125f }, { 0.8125f, kRim, 0.1875f });
	}

	void RegisterHomeBlocks(BlockRegistry& blocks)
	{
		blocks.Add<HatchBlock>("trappe", "Trapdoor").Tile("volet").Hard(0.7f).Of(Matter::Fibre);
		blocks.Add<ChainBlock>("chaine", "Chain").Tile("machine").Hard(0.4f).Of(Matter::Rock);
		blocks.Add<HangingBlock>("lustre", "Hanging Lamp", std::vector<CellBox>{ { { 0.4375f, 0.625f, 0.4375f }, { 0.5625f, 1.0f, 0.5625f } }, { { 0.25f, 0.5f, 0.25f }, { 0.75f, 0.625f, 0.75f } }, { { 0.3125f, 0.125f, 0.3125f }, { 0.6875f, 0.5f, 0.6875f } } })
			.Tiles("machine", "bulbe", "bulbe").Hard(0.3f).Glow(14).Of(Matter::Rock);
		blocks.Add<Painted<CurtainBlock>>("laine", "rideau", "Curtain").Hard(0.2f).Of(Matter::Fibre);
		// A board on two brackets, with a row of books.
		blocks.Add<WallBlock>("etagere", "Wall Shelf", std::vector<CellBox>{ { { 0.5625f, 0.4375f, 0.0f }, { 1.0f, 0.5625f, 1.0f } }, { { 0.8125f, 0.25f, 0.125f }, { 1.0f, 0.4375f, 0.25f } }, { { 0.8125f, 0.25f, 0.75f }, { 1.0f, 0.4375f, 0.875f } },
			{ { 0.6875f, 0.5625f, 0.125f }, { 1.0f, 0.9375f, 0.625f } } }, 3).Faces({ "planches", "bibliotheque", "planches", "planches", "planches", "planches" }).Hard(0.5f).Of(Matter::Fibre);
		blocks.Add<BeamBlock>("poutre", "Beam").Tile("lamellier_ecorce").Hard(0.8f).Of(Matter::Fibre);
		const auto pot = [&](const char* plant, const char* name, int light) { blocks.Add<PlanterBlock>(std::string("pot_") + plant, std::string("Potted ") + name).Tiles("terreau", "terre_cuite", plant).Hard(0.2f).Glow(light); };
		pot("clochelume", "Glow Flower", 8);
		pot("plumeau", "Sky Flower", 0);
		pot("fougere_givre", "Frost Fern", 0);
		pot("fleur_cendre", "Cinder Bloom", 6);
		pot("bouton_spore", "Spore Button", 8);
		pot("fleur_cime", "Peak Flower", 0);
	}
}
