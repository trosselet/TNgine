#include "NetworkBlocks.h"

#include <Game/Meshing/ShapeBuilder.h>
#include <Game/World/World.h>

namespace Strates
{
	StorageCable::StorageCable(std::string id, std::string name) : NetworkBlock(std::move(id), std::move(name))
	{
		m_Traits.FullCube = m_Traits.HidesNeighbours = m_Traits.Solid = false;
		m_Traits.LightLoss = 0;
	}

	void StorageCable::OnSet(World& world, const glm::ivec3& at) const
	{
		std::uint8_t arms = 0;
		for (int face = 0; face < kFaces; ++face) if (world.BlockAt(at + FaceNormal(face)).Links()) arms |= std::uint8_t(1 << face);
		if (arms != world.GetMeta(at)) world.SetBlock(at, Id(), arms);
	}

	void StorageCable::BuildShape(ShapeBuilder& shape, std::uint8_t meta) const
	{
		constexpr float kLow = 0.375f, kHigh = 0.625f, kThin = 0.4375f, kWide = 0.5625f;
		shape.Box(glm::vec3(kLow), glm::vec3(kHigh), m_Traits.Tiles, VoxelGlows);
		for (int face = 0; face < kFaces; ++face)
		{
			if (!(meta & (1 << face))) continue;
			const int axis = face / 2;
			glm::vec3 low(kThin), high(kWide);
			if (face % 2 == 0) { low[axis] = kHigh; high[axis] = 1.0f; }
			else { low[axis] = 0.0f; high[axis] = kLow; }
			shape.Box(low, high, m_Traits.Tiles, 0);
		}
	}
}
