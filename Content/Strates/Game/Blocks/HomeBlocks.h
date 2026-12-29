#pragma once

#include "ShapedBlocks.h"

namespace Strates
{
	// What makes a house more than its walls. All from the tiles of other blocks.
	void RegisterHomeBlocks(BlockRegistry& blocks);

	// Keeps a lot of one thing, and shows it on its front, which looks at who put it there.
	class BarrelBlock final : public SolidBlock
	{
	public:
		using SolidBlock::SolidBlock;
		static glm::ivec3 Front(std::uint8_t meta) { return -WayOf(meta); }
		std::uint8_t PlacedMeta(Face, const glm::vec3& looks) const override { return FacingOf(looks); }
		// Its table: the front, the sides, the ends.
		std::uint16_t FaceTile(int face, std::uint8_t meta) const override { return m_Traits.Tiles[face / 2 == 1 ? 2u : FaceNormal(face) == Front(meta) ? 0u : 1u]; }
		Station GetStation() const override { return Station::Barrel; }
		bool Links() const override { return true; }
	};

	// A lid in a floor or under a ceiling, opened like a door.
	class HatchBlock final : public OpeningBlock
	{
	public:
		static constexpr std::uint8_t kHigh = 8;   // at the top of its cell
		using OpeningBlock::OpeningBlock;
		std::uint8_t PlacedMeta(Face against, const glm::vec3& looks) const override { return std::uint8_t(FacingOf(looks) | (against == Face::Up ? 0 : kHigh)); }
		void Boxes(std::uint8_t meta, BoxList& out) const override;
	};

	// Hangs from what is over it, and falls with it.
	class HangingBlock : public ShapedBlock
	{
	public:
		HangingBlock(std::string id, std::string name, std::vector<CellBox> boxes) : ShapedBlock(std::move(id), std::move(name)), m_Boxes(std::move(boxes)) { m_Traits.LightLoss = 0; m_Traits.Solid = false; }
		bool CanStay(const World& world, const glm::ivec3& at) const override;
		void Boxes(std::uint8_t, BoxList& out) const override { for (const CellBox& box : m_Boxes) out.Add(box.Low, box.High); }

	private:
		std::vector<CellBox> m_Boxes;
	};

	// Things hang from it, others of its kind first; one climbs along it.
	class ChainBlock final : public HangingBlock
	{
	public:
		ChainBlock(std::string id, std::string name);
	};

	// Cloth before a window: the use button draws it, all of its height at once.
	class CurtainBlock : public ShapedBlock
	{
	public:
		static constexpr std::uint8_t kOpen = 4;
		CurtainBlock(std::string id, std::string name) : ShapedBlock(std::move(id), std::move(name)) { m_Traits.LightLoss = 0; m_Traits.Solid = false; }
		std::uint8_t PlacedMeta(Face, const glm::vec3& looks) const override { return FacingOf(looks); }
		bool CanStay(const World& world, const glm::ivec3& at) const override;
		bool Usable() const override { return true; }
		void OnUsed(World& world, const glm::ivec3& at) const override;
		void Boxes(std::uint8_t meta, BoxList& out) const override;
	};

	// Fixed to a wall. Its boxes are said as if the wall were on the +X side; those from `other` on show the west tile.
	class WallBlock final : public ShapedBlock
	{
	public:
		WallBlock(std::string id, std::string name, std::vector<CellBox> boxes, int other) : ShapedBlock(std::move(id), std::move(name)), m_Boxes(std::move(boxes)), m_Other(other) { m_Traits.LightLoss = 0; }
		std::uint8_t PlacedMeta(Face against, const glm::vec3& looks) const override;
		bool CanBePut(const World& world, const glm::ivec3& at, std::uint8_t meta) const override;
		bool CanStay(const World& world, const glm::ivec3& at) const override;
		void Boxes(std::uint8_t meta, BoxList& out) const override { for (const CellBox& box : m_Boxes) AddTurned(out, meta, box.Low, box.High); }
		std::uint16_t BoxTile(int box, int face, std::uint8_t) const override { return box < m_Other ? m_Traits.Tiles[std::size_t(face)] : m_Traits.Tiles[std::size_t(Face::West)]; }

	private:
		std::vector<CellBox> m_Boxes;
		int m_Other;
	};

	// Laid along the face it is put against, like a log, but half as wide.
	class BeamBlock final : public ShapedBlock
	{
	public:
		using ShapedBlock::ShapedBlock;
		std::uint8_t PlacedMeta(Face against, const glm::vec3&) const override { return std::uint8_t(int(against) / 2); }
		void Boxes(std::uint8_t meta, BoxList& out) const override;
		std::uint8_t PictureMeta() const override { return 1; }
	};

	// A plant that needs no ground. Tiles: earth above, clay on the sides, the plant below (never seen from there).
	class PlanterBlock final : public ShapedBlock
	{
	public:
		PlanterBlock(std::string id, std::string name);
		bool CanStay(const World& world, const glm::ivec3& at) const override;
		void Boxes(std::uint8_t meta, BoxList& out) const override;
		std::uint16_t BoxTile(int box, int face, std::uint8_t) const override { return m_Traits.Tiles[std::size_t(box ? int(Face::Down) : face)]; }
		std::uint8_t PictureMeta() const override { return kShown; }
		void BuildShape(ShapeBuilder& shape, std::uint8_t meta) const override;

	private:
		static constexpr std::uint8_t kShown = 8;   // in the bag: its plant is a box too
		static constexpr float kRim = 0.3125f;
	};
}
