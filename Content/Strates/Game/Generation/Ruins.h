#pragma once

#include "Feature.h"

namespace Strates
{
	// What the ones before left standing. Each holds a warded reliquary, and those who keep it
	// (GameSession::Ward).

	// A round tower, open to the sky: thin steps wind up inside to a platform.
	class BrokenBelfry final : public Feature
	{
	public:
		explicit BrokenBelfry(const BlockRegistry& blocks);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		BlockId m_Wall, m_Step, m_Inlay, m_Lamp, m_Reliquary, m_Glass;
	};

	// A well whose water falls through the roof of a hall, far below: one dives in.
	class DrownedWell final : public Feature
	{
	public:
		explicit DrownedWell(const BlockRegistry& blocks);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		BlockId m_Wall, m_Floor, m_Inlay, m_Lamp, m_Reliquary, m_Water;
	};

	// A ring of arches on the isles of the Upper Fold.
	class FoldShrine final : public Feature
	{
	public:
		explicit FoldShrine(const BlockRegistry& blocks);
		void Place(ColumnBuilder& out, const glm::ivec3& ground, Random& dice) const override;

	private:
		BlockId m_Stone, m_Inlay, m_Lamp, m_Reliquary;
	};
}
