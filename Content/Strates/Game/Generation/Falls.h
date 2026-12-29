#pragma once

#include <functional>
#include <map>
#include <mutex>
#include <optional>

#include <Game/Blocks/BlockRegistry.h>
#include <Game/World/Column.h>

namespace Strates
{
	// Water that comes out of the rock at the edge of a cliff, and falls into a basin or a river.
	struct Waterfall
	{
		glm::ivec3 Lip{ 0 };        // the last cell of the cliff, where the water is
		glm::ivec2 Way{ 0 };        // where it falls
		int Half = 0;               // cells on each side of the middle one
		int Foot = 0;               // the ground where it lands
		bool River = false;         // it lands in the water of the land: no basin

		static constexpr int kOut = 3;   // cells from the lip to where it falls
		glm::vec3 Landing() const { return { float(Lip.x + Way.x * kOut) + 0.5f, float(Foot + 1), float(Lip.z + Way.y * kOut) + 0.5f }; }
	};

	// One at most in each square of the land, the highest one found there. Everything is still from the
	// start: the water is laid the way it would settle, so nothing has to flow when one comes near.
	class Falls
	{
	public:
		static constexpr int kSpacing = 64, kLeast = 14, kAround = 14;   // kAround: blocks it takes around its lip, at most

		using Heights = std::function<int(int x, int z)>;

		Falls(const BlockRegistry& blocks, std::uint32_t seed);
		static int Square(int at) { return at >= 0 ? at / kSpacing : -((-at + kSpacing - 1) / kSpacing); }
		std::optional<Waterfall> In(int squareX, int squareZ, const Heights& ground) const;
		void Place(ColumnBuilder& out, const Waterfall& fall, const Heights& ground) const;

	private:
		static constexpr int kOut = Waterfall::kOut, kBack = 4, kBasin = 4;   // cells of the spring, and across the basin

		std::uint32_t m_Seed;
		BlockId m_Water, m_Rock, m_Bed;
		mutable std::mutex m_Lock;   // asked from every thread
		mutable std::map<std::pair<int, int>, std::optional<Waterfall>> m_Known;
	};
}
