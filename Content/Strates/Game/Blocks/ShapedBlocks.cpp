#include "ShapedBlocks.h"

#include <Game/Meshing/ShapeBuilder.h>
#include <Game/World/World.h>

#include "SignalBlocks.h"

namespace Strates
{
	namespace
	{
		constexpr int kSides[4] = { int(Face::East), int(Face::West), int(Face::South), int(Face::North) };   // in the order of WayOf
		const glm::ivec3 kUp(0, 1, 0);
	}

	ShapedBlock::ShapedBlock(std::string id, std::string name) : Block(std::move(id), std::move(name))
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = false;
		m_Traits.Shaped = true;
		m_Traits.LightLoss = 1;
	}

	void ShapedBlock::BuildShape(ShapeBuilder& shape, std::uint8_t meta) const
	{
		BoxList boxes;
		Boxes(meta, boxes);
		int i = 0;
		for (const CellBox& box : boxes)
		{
			std::array<std::uint16_t, kFaces> tiles;
			for (int face = 0; face < kFaces; ++face) tiles[std::size_t(face)] = BoxTile(i, face, meta);
			shape.Box(box.Low, box.High, tiles, 0);
			++i;
		}
	}

	void ShapedBlock::AddTurned(BoxList& out, std::uint8_t meta, const glm::vec3& low, const glm::vec3& high)
	{
		const auto turn = [&](const glm::vec3& p) -> glm::vec3
		{
			switch (meta & 3)
			{
			case 0: return p;
			case 1: return { 1.0f - p.x, p.y, 1.0f - p.z };
			case 2: return { 1.0f - p.z, p.y, p.x };
			default: return { p.z, p.y, 1.0f - p.x };
			}
		};
		const glm::vec3 a = turn(low), b = turn(high);
		out.Add(glm::min(a, b), glm::max(a, b));
	}

	void StairBlock::Boxes(std::uint8_t meta, BoxList& out) const
	{
		const bool hangs = meta & kHangs;
		out.Add({ 0.0f, hangs ? 0.5f : 0.0f, 0.0f }, { 1.0f, hangs ? 1.0f : 0.5f, 1.0f });
		AddTurned(out, meta, { 0.5f, hangs ? 0.0f : 0.5f, 0.0f }, { 1.0f, hangs ? 0.5f : 1.0f, 1.0f });
	}

	// ---- Fences, walls, panes ----
	LinkedBlock::LinkedBlock(std::string id, std::string name, Shape shape, RenderPass pass) : ShapedBlock(std::move(id), std::move(name)), m_Shape(std::move(shape))
	{
		m_Traits.Tall = m_Shape.Tall;
		m_Traits.Pass = pass;
		m_Traits.LightLoss = 0;
	}

	void LinkedBlock::Boxes(std::uint8_t meta, BoxList& out) const
	{
		out.Add({ 0.5f - m_Shape.Post, 0.0f, 0.5f - m_Shape.Post }, { 0.5f + m_Shape.Post, 1.0f, 0.5f + m_Shape.Post });
		for (std::uint8_t side = 0; side < 4; ++side)
			if (meta & (1 << side))
				for (const glm::vec2& rail : m_Shape.Rails) AddTurned(out, side, { 0.5f + m_Shape.Post, rail.x, 0.5f - m_Shape.Arm }, { 1.0f, rail.y, 0.5f + m_Shape.Arm });
	}

	void LinkedBlock::OnSet(World& world, const glm::ivec3& at) const
	{
		std::uint8_t arms = 0;
		for (int side = 0; side < 4; ++side)
		{
			const Block& next = world.BlockAt(at + FaceNormal(kSides[side]));
			const bool whole = next.Traits().FullCube && next.Traits().Solid && next.Traits().Pass != RenderPass::Cutout;
			if (whole || dynamic_cast<const LinkedBlock*>(&next) || dynamic_cast<const GateBlock*>(&next)) arms |= std::uint8_t(1 << side);
		}
		if (arms != world.GetMeta(at)) world.SetBlock(at, Id(), arms);
	}

	// ---- Doors and gates ----
	void OpeningBlock::Toggle(World& world, const glm::ivec3& at) const { world.SetBlock(at, Id(), world.GetMeta(at) ^ kOpen); }

	bool OpeningBlock::Hears(const World& world, const glm::ivec3& at) const
	{
		for (int face = 0; face < kFaces; ++face) if (CarrierBlock::Hears(world, at, Face(face))) return true;
		return false;
	}

	void OpeningBlock::OnNeighbourChanged(World& world, const glm::ivec3& at) const
	{
		if (!CanStay(world, at)) { world.Break(at); return; }
		const std::uint8_t meta = world.GetMeta(at);
		const bool hears = Hears(world, at);
		if (hears != bool(meta & kHeard)) world.SetBlock(at, Id(), std::uint8_t((meta & ~(kOpen | kHeard)) | (hears ? kOpen | kHeard : 0)));
	}

	GateBlock::GateBlock(std::string id, std::string name) : OpeningBlock(std::move(id), std::move(name))
	{
		m_Traits.Tall = true;
		m_Traits.LightLoss = 0;
	}

	void GateBlock::Boxes(std::uint8_t meta, BoxList& out) const
	{
		for (const float side : { 0.0f, 0.875f })
		{
			AddTurned(out, meta, { 0.4375f, 0.0f, side }, { 0.5625f, 1.0f, side + 0.125f });
			if (meta & kOpen) for (const float rail : { 0.3125f, 0.6875f }) AddTurned(out, meta, { 0.5625f, rail, side }, { 1.0f, rail + 0.1875f, side + 0.125f });
		}
		if (!(meta & kOpen)) for (const float rail : { 0.3125f, 0.6875f }) AddTurned(out, meta, { 0.4375f, rail, 0.125f }, { 0.5625f, rail + 0.1875f, 0.875f });
	}

	// ---- Pairs ----
	template <class Base>
	bool PairedBlock<Base>::CanBePut(const World& world, const glm::ivec3& at, std::uint8_t meta) const
	{
		const glm::ivec3 other = at + Partner(meta), low = Partner(meta).y == 0 ? other : at;
		return world.IsLoaded(other) && world.TraitsAt(other).Replaceable && !(world.Occupied && world.Occupied(other)) && world.TopOf(at - glm::ivec3(0, 1, 0)) >= 1.0f && world.TopOf(low - glm::ivec3(0, 1, 0)) >= 1.0f;
	}

	template <class Base>
	bool PairedBlock<Base>::CanStay(const World& world, const glm::ivec3& at) const
	{
		const std::uint8_t meta = world.GetMeta(at);
		const glm::ivec3 other = at + Partner(meta);
		if (!world.IsLoaded(other)) return true;
		if (world.GetBlock(other) != this->Id() || ((world.GetMeta(other) ^ meta) & (kOther | 3)) != kOther) return false;
		return Partner(meta).y < 0 || world.TopOf(at - glm::ivec3(0, 1, 0)) >= 1.0f;
	}

	template <class Base>
	void PairedBlock<Base>::OnSet(World& world, const glm::ivec3& at) const
	{
		const std::uint8_t meta = world.GetMeta(at);
		const glm::ivec3 other = at + Partner(meta);
		const bool there = world.GetBlock(other) == this->Id();
		if (there ? world.GetMeta(other) != (meta ^ kOther) : !(meta & kOther)) world.SetBlock(other, this->Id(), meta ^ kOther);
	}

	template class PairedBlock<OpeningBlock>;
	template class PairedBlock<ShapedBlock>;

	void DoorBlock::Boxes(std::uint8_t meta, BoxList& out) const
	{
		if (meta & kOpen) AddTurned(out, meta, glm::vec3(0.0f), { 1.0f, 1.0f, 0.1875f });
		else AddTurned(out, meta, glm::vec3(0.0f), { 0.1875f, 1.0f, 1.0f });
	}

	bool DoorBlock::Hears(const World& world, const glm::ivec3& at) const { return OpeningBlock::Hears(world, at) || OpeningBlock::Hears(world, at + Partner(world.GetMeta(at))); }

	// None goes through another: two faces at the same place would flicker.
	void BedBlock::Boxes(std::uint8_t meta, BoxList& out) const
	{
		const bool head = meta & kOther;
		const float from = head ? 0.0f : 0.125f, to = head ? 0.875f : 1.0f;
		AddTurned(out, meta, { from, 0.125f, 0.0f }, { to, 0.3125f, 1.0f });         // the frame
		AddTurned(out, meta, { from, 0.3125f, 0.0625f }, { to, 0.5f, 0.9375f });     // the sheet
		AddTurned(out, meta, { head ? 0.875f : 0.0f, 0.0f, 0.0f }, { head ? 1.0f : 0.125f, head ? 0.9375f : 0.625f, 1.0f });
		if (head) AddTurned(out, meta, { 0.4375f, 0.5f, 0.1875f }, { 0.8125f, 0.625f, 0.8125f });   // the pillow
	}

	std::uint16_t BedBlock::BoxTile(int box, int, std::uint8_t) const { return m_Traits.Tiles[std::size_t(box == 1 ? Face::Up : box == 3 ? Face::West : Face::East)]; }

	// ---- Ladders ----
	LadderBlock::LadderBlock(std::string id, std::string name) : ShapedBlock(std::move(id), std::move(name))
	{
		m_Traits.Solid = false;
		m_Traits.Climbs = true;
		m_Traits.LightLoss = 0;
		m_Traits.Pass = RenderPass::Cutout;
	}

	std::uint8_t LadderBlock::PlacedMeta(Face against, const glm::vec3& looks) const
	{
		for (int side = 0; side < 4; ++side) if (Face(kSides[side] ^ 1) == against) return std::uint8_t(side);
		return FacingOf(looks);
	}

	bool LadderBlock::CanBePut(const World& world, const glm::ivec3& at, std::uint8_t meta) const
	{
		const BlockTraits& wall = world.TraitsAt(at + WayOf(meta));
		return wall.Solid && wall.FullCube;
	}

	bool LadderBlock::CanStay(const World& world, const glm::ivec3& at) const { return !world.IsLoaded(at + WayOf(world.GetMeta(at))) || CanBePut(world, at, world.GetMeta(at)); }

	void ScarecrowBlock::Boxes(std::uint8_t meta, BoxList& out) const
	{
		if (!(meta & kOther))
		{
			AddTurned(out, meta, { 0.4375f, 0.0f, 0.4375f }, { 0.5625f, 0.5f, 0.5625f });       // post
			AddTurned(out, meta, { 0.3125f, 0.5f, 0.21875f }, { 0.6875f, 1.0f, 0.78125f });     // the shirt hangs
			return;
		}
		AddTurned(out, meta, { 0.34375f, 0.0f, 0.25f }, { 0.65625f, 0.4375f, 0.75f });          // shirt
		AddTurned(out, meta, { 0.40625f, 0.21875f, 0.0625f }, { 0.59375f, 0.40625f, 0.25f });   // sleeves, then the straw out of them
		AddTurned(out, meta, { 0.40625f, 0.21875f, 0.75f }, { 0.59375f, 0.40625f, 0.9375f });
		AddTurned(out, meta, { 0.4375f, 0.25f, 0.0f }, { 0.5625f, 0.375f, 0.0625f });
		AddTurned(out, meta, { 0.4375f, 0.25f, 0.9375f }, { 0.5625f, 0.375f, 1.0f });
		AddTurned(out, meta, { 0.34375f, 0.4375f, 0.34375f }, { 0.65625f, 0.75f, 0.65625f });   // head
		AddTurned(out, meta, { 0.21875f, 0.75f, 0.21875f }, { 0.78125f, 0.8125f, 0.78125f });   // hat
		AddTurned(out, meta, { 0.34375f, 0.8125f, 0.34375f }, { 0.65625f, 1.0f, 0.65625f });
	}

	std::uint16_t ScarecrowBlock::BoxTile(int box, int face, std::uint8_t meta) const
	{
		static constexpr int ahead[4] = { int(Face::West), int(Face::East), int(Face::North), int(Face::South) };   // it looks at who put it there
		const auto tile = [&](Face of) { return m_Traits.Tiles[std::size_t(of)]; };
		if (!(meta & kOther)) return tile(box == 0 ? Face::Down : Face::East);
		if (box < 3) return tile(Face::East);
		if (box == 5 && face == ahead[meta & 3]) return tile(Face::West);
		return tile(box < 6 ? Face::Up : Face::Down);
	}

	GrindstoneBlock::GrindstoneBlock(std::string id, std::string name) : FurnitureBlock(std::move(id), std::move(name), {
		{ { 0.3125f, 0.1875f, 0.3125f }, { 0.6875f, 1.0f, 0.6875f } }, { { 0.3125f, 0.375f, 0.125f }, { 0.6875f, 0.8125f, 0.3125f } }, { { 0.3125f, 0.375f, 0.6875f }, { 0.6875f, 0.8125f, 0.875f } },   // wheel
		{ { 0.1875f, 0.5f, 0.4375f }, { 0.3125f, 0.6875f, 0.5625f } }, { { 0.6875f, 0.5f, 0.4375f }, { 0.8125f, 0.6875f, 0.5625f } },   // axle
		{ { 0.0625f, 0.125f, 0.40625f }, { 0.1875f, 0.75f, 0.59375f } }, { { 0.8125f, 0.125f, 0.40625f }, { 0.9375f, 0.75f, 0.59375f } },   // sides
		{ { 0.0625f, 0.0f, 0.125f }, { 0.9375f, 0.125f, 0.875f } } }, Station::Mend)
	{
	}

	StandBlock::StandBlock(std::string id, std::string name) : FurnitureBlock(std::move(id), std::move(name), {
		{ { 0.1875f, 0.0f, 0.1875f }, { 0.8125f, 0.125f, 0.8125f } }, { { 0.3125f, 0.125f, 0.3125f }, { 0.6875f, 0.5f, 0.6875f } },   // foot, post
		{ { 0.125f, 0.5f, 0.125f }, { 0.875f, 0.6875f, 0.875f } } }, Station::Stand)
	{
	}

	DummyBlock::DummyBlock(std::string id, std::string name) : FurnitureBlock(std::move(id), std::move(name), {
		{ { 0.25f, 0.0f, 0.25f }, { 0.75f, 0.125f, 0.75f } }, { { 0.4375f, 0.125f, 0.4375f }, { 0.5625f, 0.25f, 0.5625f } },   // foot, post
		{ { 0.4375f, 0.5f, 0.0f }, { 0.5625f, 0.625f, 0.25f } }, { { 0.4375f, 0.5f, 0.75f }, { 0.5625f, 0.625f, 1.0f } },         // arms
		{ { 0.34375f, 0.25f, 0.25f }, { 0.65625f, 0.75f, 0.75f } }, { { 0.375f, 0.75f, 0.375f }, { 0.625f, 1.0f, 0.625f } } })   // body, head
	{
	}

	std::uint16_t DummyBlock::BoxTile(int box, int face, std::uint8_t meta) const
	{
		const bool ahead = (meta & 3) < 2 ? face < 2 : face >= 4;
		return m_Traits.Tiles[std::size_t(box < 4 ? Face::Down : box == 4 && ahead ? Face::Up : Face::East)];
	}

	bool FurnitureBlock::CanStay(const World& world, const glm::ivec3& at) const { return world.TopOf(at - kUp) >= 1.0f; }
}
