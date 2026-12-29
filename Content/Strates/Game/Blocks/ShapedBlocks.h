#pragma once

#include "BlockKinds.h"

namespace Strates
{
	// Blocks made of a few boxes. Boxes() says it once for all: what is drawn, what stops bodies, what is
	// aimed at and the picture in the bag.
	class ShapedBlock : public Block
	{
	public:
		ShapedBlock(std::string id, std::string name);
		void Boxes(std::uint8_t meta, BoxList& out) const override = 0;
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;

	protected:
		// Made as if one looked to +X, then turned the way of the meta (its two lowest bits).
		static void AddTurned(BoxList& out, std::uint8_t meta, const glm::vec3& low, const glm::vec3& high);
	};

	// Climbs the way one looks. Put under a ceiling, it hangs from it.
	class StairBlock : public ShapedBlock
	{
	public:
		static constexpr std::uint8_t kHangs = 4;
		using ShapedBlock::ShapedBlock;
		std::uint8_t PlacedMeta(Face against, const glm::vec3& looks) const override { return std::uint8_t(FacingOf(looks) | (against == Face::Down ? kHangs : 0)); }
		void Boxes(std::uint8_t meta, BoxList& out) const override;
	};

	// A post, with arms towards what stands beside it: fences, walls, panes. A bit of the meta for each arm.
	class LinkedBlock final : public ShapedBlock
	{
	public:
		struct Shape { float Post, Arm; std::vector<glm::vec2> Rails; bool Tall; };   // half widths; from and to, upwards
		LinkedBlock(std::string id, std::string name, Shape shape, RenderPass pass = RenderPass::Opaque);
		void Boxes(std::uint8_t meta, BoxList& out) const override;
		std::uint8_t PictureMeta() const override { return 3; }
		void OnSet(World& world, const glm::ivec3& at) const override;
		void OnNeighbourChanged(World& world, const glm::ivec3& at) const override { OnSet(world, at); }

	private:
		Shape m_Shape;
	};

	// Opened and closed by hand, or by a signal that comes and goes.
	class OpeningBlock : public ShapedBlock
	{
	public:
		static constexpr std::uint8_t kOpen = 4, kHeard = 16;
		using ShapedBlock::ShapedBlock;
		std::uint8_t PlacedMeta(Face, const glm::vec3& looks) const override { return FacingOf(looks); }
		bool Usable() const override { return true; }
		void OnUsed(World& world, const glm::ivec3& at) const override { Toggle(world, at); }
		void OnNeighbourChanged(World& world, const glm::ivec3& at) const override;

	protected:
		virtual bool Hears(const World& world, const glm::ivec3& at) const;

	private:
		void Toggle(World& world, const glm::ivec3& at) const;
	};

	class GateBlock final : public OpeningBlock
	{
	public:
		GateBlock(std::string id, std::string name);
		void Boxes(std::uint8_t meta, BoxList& out) const override;
	};

	// Two cells that go together: one is put, the other comes with it, and they leave together.
	// kOther marks the second one; the rest of the meta is the same in both.
	template <class Base>
	class PairedBlock : public Base
	{
	public:
		static constexpr std::uint8_t kOther = 8;
		using Base::Base;
		virtual glm::ivec3 Partner(std::uint8_t meta) const = 0;   // from this one to the other
		bool CanBePut(const World& world, const glm::ivec3& at, std::uint8_t meta) const override;
		bool CanStay(const World& world, const glm::ivec3& at) const override;
		void OnSet(World& world, const glm::ivec3& at) const override;
		std::vector<Drop> Leaves(const BrokenBlock& broken, Random&) const override { return broken.Meta & kOther ? std::vector<Drop>{} : std::vector<Drop>{ Base::GetDrop() }; }
	};

	// Tiles: top for the upper half, side for the lower one.
	class DoorBlock final : public PairedBlock<OpeningBlock>
	{
	public:
		using PairedBlock::PairedBlock;
		glm::ivec3 Partner(std::uint8_t meta) const override { return { 0, meta & kOther ? -1 : 1, 0 }; }
		void Boxes(std::uint8_t meta, BoxList& out) const override;
		std::uint16_t BoxTile(int, int, std::uint8_t meta) const override { return m_Traits.Tiles[std::size_t(meta & kOther ? Face::Up : Face::East)]; }

	protected:
		bool Hears(const World& world, const glm::ivec3& at) const override;
	};

	// Slept in: the night goes by, and one comes back there. Tiles: sheet above, wood to the east, pillow to the west.
	class BedBlock final : public PairedBlock<ShapedBlock>
	{
	public:
		using PairedBlock::PairedBlock;
		std::uint8_t PlacedMeta(Face, const glm::vec3& looks) const override { return FacingOf(looks); }
		glm::ivec3 Partner(std::uint8_t meta) const override { return meta & kOther ? -WayOf(meta) : WayOf(meta); }
		Station GetStation() const override { return Station::Rest; }
		void Boxes(std::uint8_t meta, BoxList& out) const override;
		std::uint16_t BoxTile(int box, int face, std::uint8_t meta) const override;
		std::uint8_t PictureMeta() const override { return kOther | 1; }   // the head, seen from its foot
	};

	// Against a wall; one goes up by walking into it, or with Jump.
	class LadderBlock final : public ShapedBlock
	{
	public:
		LadderBlock(std::string id, std::string name);
		std::uint8_t PlacedMeta(Face against, const glm::vec3& looks) const override;
		bool CanBePut(const World& world, const glm::ivec3& at, std::uint8_t meta) const override;
		bool CanStay(const World& world, const glm::ivec3& at) const override;
		void Boxes(std::uint8_t meta, BoxList& out) const override { AddTurned(out, meta, { 0.875f, 0.0f, 0.0f }, glm::vec3(1.0f)); }
	};

	// Stands on the ground and faces whoever puts it there.
	class FurnitureBlock : public ShapedBlock
	{
	public:
		FurnitureBlock(std::string id, std::string name, std::vector<CellBox> boxes, Station station = Station::Hand) : ShapedBlock(std::move(id), std::move(name)), m_Boxes(std::move(boxes)), m_Station(station) {}
		std::uint8_t PlacedMeta(Face, const glm::vec3& looks) const override { return FacingOf(looks); }
		bool CanStay(const World& world, const glm::ivec3& at) const override;
		Station GetStation() const override { return m_Station; }
		void Boxes(std::uint8_t meta, BoxList& out) const override { for (const CellBox& box : m_Boxes) AddTurned(out, meta, box.Low, box.High); }

	private:
		std::vector<CellBox> m_Boxes;
		Station m_Station;
	};

	// A wheel of stone in a wooden frame: worn tools are repaired there. Tiles: the wheel above, wood to the sides.
	class GrindstoneBlock final : public FurnitureBlock
	{
	public:
		GrindstoneBlock(std::string id, std::string name);
		std::uint16_t BoxTile(int box, int, std::uint8_t) const override { return m_Traits.Tiles[std::size_t(box < kWheel ? Face::Up : Face::East)]; }

	private:
		static constexpr int kWheel = 3;   // its boxes, the first ones
	};

	// Shows one thing (Session/Stands.h). Tiles: the cloth it lies on above, wood to the sides.
	class StandBlock final : public FurnitureBlock
	{
	public:
		StandBlock(std::string id, std::string name);
		std::uint16_t BoxTile(int box, int face, std::uint8_t) const override { return m_Traits.Tiles[std::size_t(box == kPlate && face == int(Face::Up) ? Face::Up : Face::East)]; }

	private:
		static constexpr int kPlate = 2;
	};

	// Two cells high; keeps hostile creatures from coming (Session/Scarecrows.h). Tiles: straw above, its shirt to the
	// east, its face to the west, wood below.
	class ScarecrowBlock final : public PairedBlock<ShapedBlock>
	{
	public:
		using PairedBlock::PairedBlock;
		std::uint8_t PlacedMeta(Face, const glm::vec3& looks) const override { return FacingOf(looks); }
		glm::ivec3 Partner(std::uint8_t meta) const override { return { 0, meta & kOther ? -1 : 1, 0 }; }
		void Boxes(std::uint8_t meta, BoxList& out) const override;
		std::uint16_t BoxTile(int box, int face, std::uint8_t meta) const override;
		std::uint8_t PictureMeta() const override { return kOther | 1; }   // from the waist up
	};

	// Takes blows without harm and says what they are worth (Session/Practice.h). Tiles: a target above, straw to
	// the sides, wood below.
	class DummyBlock final : public FurnitureBlock
	{
	public:
		DummyBlock(std::string id, std::string name);
		std::uint16_t BoxTile(int box, int face, std::uint8_t meta) const override;
	};
}
