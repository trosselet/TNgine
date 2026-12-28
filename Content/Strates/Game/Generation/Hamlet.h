#pragma once

#include "Feature.h"

namespace Strates
{
	// The hamlets of the Tierfolk: a hearth on an inlaid floor, and houses around it. Each part is a
	// feature of its own, so none reaches further than Feature::kReach; TerraceGenerator says where.
	struct Hamlet
	{
		static constexpr int kSpacing = 230;   // one at most in each square of this side
		static constexpr int kHouses = 6, kRing = 14, kWide = 24;   // how far from the centre nothing else grows
		// Where a house stands, from the centre.
		static glm::ivec2 Spot(int house);
	};

	// A house in two tiers, under wide flat roofs. The door looks towards `m_Door`.
	class TierHouse final : public Feature
	{
	public:
		TierHouse(const BlockRegistry& blocks, glm::ivec2 door);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		glm::ivec2 m_Door;
		BlockId m_Base, m_Boards, m_Post, m_Glass, m_Lamp, m_Press, m_Shelf;
		BlockId m_Roofs[3];
	};

	// The middle: a hearth, a tempering stone, a travel stone, four lamps.
	class Commons final : public Feature
	{
	public:
		explicit Commons(const BlockRegistry& blocks);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		BlockId m_Floor, m_Inlay, m_Post, m_Lamp, m_Hearth, m_Temper, m_Way;
	};
}
