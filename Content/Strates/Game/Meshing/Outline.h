#pragma once

#include <vector>

#include <Game/Blocks/Block.h>
#include <Game/Render/Edge.h>

namespace Strates
{
	class World;

	// The edges of what a block really looks like, to frame the one aimed at: those of its boxes taken as one
	// shape, without the lines where two of them meet.
	class Outline
	{
	public:
		static std::vector<Edge> EdgesOf(const BoxList& boxes);
		static BoxList Seen(const World& world, const glm::ivec3& at);   // what is drawn in that cell

		// Kept as long as the same thing is there.
		const std::vector<Edge>& Of(const World& world, const glm::ivec3& at) const;

	private:
		mutable glm::ivec3 m_At{ 0 };
		mutable BlockId m_Block = kAir;
		mutable int m_Meta = -1;
		mutable std::vector<Edge> m_Edges;
	};
}
