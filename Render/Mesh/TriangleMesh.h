#ifndef TRIANGLE_MESH_H__INCLUDED
#define TRIANGLE_MESH_H__INCLUDED

#include <array>
#include <cfloat>
#include <memory>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include <RHI/RHI.h>

namespace TNgine
{
	// A mesh's triangles on the CPU, in a bounding volume tree: which ones are near a box, which one
	// a ray meets first (collisions, exact picking). Mesh space. Made on first use (Mesh::GetTriangles).
	class TriangleMesh
	{
	public:
		struct Triangle
		{
			std::array<uint32, 3> Vertices{};
			// The triangle across each edge (edge i: from vertex i to the next), -1: none (a border, or
			// an edge several surfaces share).
			std::array<int32_t, 3> Neighbors{ -1, -1, -1 };
		};

		TriangleMesh(std::vector<glm::vec3> positions, const std::vector<uint32>& indices);

		const std::vector<Triangle>& GetTriangles() const { return m_Triangles; }
		const glm::vec3& GetPosition(uint32 vertex) const { return m_Positions[vertex]; }
		const glm::vec3& GetMin() const { return m_Min; }
		const glm::vec3& GetMax() const { return m_Max; }
		// What other modules make from these triangles and keep with them (the physics' convex hull):
		// it goes with the mesh.
		std::shared_ptr<void>& GetDerived() const { return m_Derived; }

		// fn(triangle index) for each triangle whose box overlaps [min, max].
		template<typename Fn>
		void Query(const glm::vec3& min, const glm::vec3& max, Fn&& fn) const
		{
			if (m_Nodes.empty()) return;
			int32_t stack[64];
			int top = 0;
			stack[top++] = 0;
			while (top > 0)
			{
				const Node& node = m_Nodes[static_cast<size_t>(stack[--top])];
				if (glm::any(glm::greaterThan(node.Min, max)) || glm::any(glm::lessThan(node.Max, min))) continue;
				if (node.Count == 0)
				{
					stack[top++] = node.First;
					stack[top++] = node.First + 1;
					continue;
				}
				for (int32_t i = node.First; i < node.First + node.Count; ++i)
				{
					const Box& box = m_Boxes[static_cast<size_t>(i)];
					if (!glm::any(glm::greaterThan(box.Min, max)) && !glm::any(glm::lessThan(box.Max, min))) fn(static_cast<uint32>(i));
				}
			}
		}

		// The first triangle along the ray (direction: any length, distances are in its units).
		// Front faces only (counter-clockwise), unless both sides are asked for.
		bool Raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance, bool bothSides, float& distance, uint32& triangle) const;

	private:
		struct Node
		{
			glm::vec3 Min, Max;
			int32_t First = 0;   // inner node: its two children; leaf: its first triangle
			int32_t Count = 0;   // triangles (0: inner node)
		};
		struct Box { glm::vec3 Min, Max; };
		void FindNeighbors();

		std::vector<glm::vec3> m_Positions;
		std::vector<Triangle> m_Triangles;   // in the tree's order
		std::vector<Box> m_Boxes;
		std::vector<Node> m_Nodes;
		glm::vec3 m_Min = glm::vec3(0.0f), m_Max = glm::vec3(0.0f);
		mutable std::shared_ptr<void> m_Derived;
	};
}

#endif // !TRIANGLE_MESH_H__INCLUDED
