#pragma once

#include <optional>

#include "ShapedBlocks.h"

namespace Strates
{
	// A single bar on sleepers, that joins the rails around it, even one step higher or lower. Low bits of
	// the meta: the sides it is joined to; high bits: those where it climbs.
	class RailBlock final : public ShapedBlock
	{
	public:
		RailBlock(std::string id, std::string name, bool pushes);
		bool Pushes() const { return m_Pushes; }   // carts run on it by themselves; a signal holds them

		// The rail that follows on a side (in the order of WayOf), if there is one.
		static std::optional<glm::ivec3> Next(const World& world, const glm::ivec3& at, int side);
		static bool IsRail(const World& world, const glm::ivec3& at);
		// Those around look again at what they are joined to: one came or went.
		static void Join(World& world, const glm::ivec3& at);

		void Boxes(std::uint8_t meta, BoxList& out) const override;
		std::uint16_t BoxTile(int box, int face, std::uint8_t meta) const override;
		std::uint8_t PictureMeta() const override { return 3; }
		bool CanStay(const World& world, const glm::ivec3& at) const override;
		void OnSet(World& world, const glm::ivec3& at) const override;
		void OnNeighbourChanged(World& world, const glm::ivec3& at) const override;

	private:
		// Calls fn(low, high, sleeper) for each box.
		template <class Fn> static void Lay(std::uint8_t meta, Fn&& fn);
		bool m_Pushes;
	};
}
