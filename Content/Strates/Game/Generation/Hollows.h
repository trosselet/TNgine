#pragma once

#include <functional>
#include <optional>
#include <vector>

#include "Feature.h"

namespace Strates
{
	// One great room under the ground: rounded, its floor flatter than its ceiling, sometimes a pool in the middle.
	struct Hollow
	{
		enum class Kind { Caps, Crystals, Bones };
		glm::ivec3 Middle{ 0 };
		float Wide = 0.0f, High = 0.0f;
		Kind What = Kind::Caps;
		std::uint32_t Seed = 0;
	};

	// The great rooms and all that grows in them. At most one in each square, never across two.
	class Hollows
	{
	public:
		static constexpr int kSpacing = 80, kWidest = 24, kRoof = 7;   // kRoof: what is always left over them
		using Heights = std::function<int(int x, int z)>;

		// `bones`: whether some of them hold the bones of a great creature. Not in older lands.
		Hollows(const BlockRegistry& blocks, std::uint32_t seed, bool bones);
		std::optional<Hollow> In(int squareX, int squareZ, const Heights& ground) const;
		// `ground`: anywhere. `opens`: whether there is any with that middle.
		void Place(ColumnBuilder& out, const Heights& ground, const std::function<bool(int x, int z)>& opens) const;
		static int Square(int v) { return v >= 0 ? v / kSpacing : -((-v + kSpacing - 1) / kSpacing); }

	private:
		// Under 1: inside. A little over: its walls.
		float Depth(const Hollow& hollow, int x, int y, int z) const;
		int FloorOf(const Hollow& hollow, int x, int z) const;   // the highest solid cell under the middle; -1: outside
		static int PoolOf(const Hollow& hollow) { return hollow.What == Hollow::Kind::Bones ? 0 : hollow.Middle.y - int(hollow.High * 0.58f); }   // its surface; 0: dry
		void Carve(ColumnBuilder& out, const Hollow& hollow, const Heights& ground) const;
		void Dress(ColumnBuilder& out, const Hollow& hollow) const;
		void Grow(ColumnBuilder& out, const Hollow& hollow) const;
		void Lay(ColumnBuilder& out, const Hollow& hollow) const;   // the great bones, half in the dust

		std::uint32_t m_Seed;
		bool m_Bones;
		Noise m_Rough;
		BlockId m_Moss, m_Cap, m_Stem, m_GreatCap, m_Crystal, m_Water, m_Rock, m_Bedrock, m_Dust, m_Bone, m_Amber, m_Cache;
	};
}
