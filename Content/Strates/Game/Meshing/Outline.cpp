#include "Outline.h"

#include <bitset>

#include <Game/Base/Noise.h>
#include <Game/World/World.h>

#include "ShapeBuilder.h"

namespace Strates
{
	std::vector<Edge> Outline::EdgesOf(const BoxList& boxes)
	{
		// On a grid of sixteenths. A step of it is an edge when what fills the four cells around it makes a
		// corner: one of them, three, or two that face each other.
		constexpr int kFine = 16, kRow = kFine + 2;
		std::bitset<kRow * kRow * kRow> full;
		const auto index = [](const glm::ivec3& p) { return std::size_t((p.x + 1) + (p.y + 1) * kRow + (p.z + 1) * kRow * kRow); };
		for (const CellBox& box : boxes)
		{
			const glm::ivec3 low = glm::clamp(glm::ivec3(glm::round(box.Low * float(kFine))), 0, kFine - 1);
			const glm::ivec3 high = glm::clamp(glm::ivec3(glm::round(box.High * float(kFine))), low + 1, glm::ivec3(kFine));
			for (int z = low.z; z < high.z; ++z) for (int y = low.y; y < high.y; ++y) for (int x = low.x; x < high.x; ++x) full.set(index({ x, y, z }));
		}
		std::vector<Edge> out;
		for (int axis = 0; axis < 3; ++axis)
		{
			glm::ivec3 along(0), side(0), up(0);
			along[axis] = side[(axis + 1) % 3] = up[(axis + 2) % 3] = 1;
			for (int b = 0; b <= kFine; ++b)
				for (int a = 0; a <= kFine; ++a)
				{
					int from = -1;
					for (int i = 0; i <= kFine; ++i)
					{
						bool edge = false;
						if (i < kFine)
						{
							const glm::ivec3 p = along * i + side * a + up * b;
							const bool one = full[index(p)], two = full[index(p - side)], three = full[index(p - up)], four = full[index(p - side - up)];
							const int count = one + two + three + four;
							edge = count == 1 || count == 3 || (count == 2 && one == four);
						}
						if (edge && from < 0) from = i;
						if (edge || from < 0) continue;
						const glm::vec3 foot(side * a + up * b);
						out.push_back({ (foot + glm::vec3(along * from)) / float(kFine), (foot + glm::vec3(along * i)) / float(kFine) });
						from = -1;
					}
				}
		}
		return out;
	}

	BoxList Outline::Seen(const World& world, const glm::ivec3& at)
	{
		BoxList boxes;
		const Block& block = world.BlockAt(at);
		if (block.Traits().FullCube) { boxes.Add(glm::vec3(0.0f), glm::vec3(1.0f)); return boxes; }
		SectionMesh unused;
		ShapeBuilder shape(unused);
		shape.Record(&boxes);
		ShapeBuilder::Cell cell;   // as the mesher does: plants are not quite in the middle
		const glm::ivec3 local = at & kSectionMask;
		cell.Seed = HashCell(local.x, local.y, local.z, 5);
		cell.Root = HashCell(local.x, 0, local.z, 5);
		shape.Begin(cell, block.Traits().Pass);
		block.BuildShape(shape, world.GetMeta(at));
		if (boxes.begin() == boxes.end()) boxes.Add(glm::vec3(0.0f), glm::vec3(1.0f));
		return boxes;
	}

	const std::vector<Edge>& Outline::Of(const World& world, const glm::ivec3& at) const
	{
		const BlockId block = world.GetBlock(at);
		const int meta = world.GetMeta(at);
		if (at != m_At || block != m_Block || meta != m_Meta)
		{
			m_At = at; m_Block = block; m_Meta = meta;
			m_Edges = EdgesOf(Seen(world, at));
		}
		return m_Edges;
	}
}
