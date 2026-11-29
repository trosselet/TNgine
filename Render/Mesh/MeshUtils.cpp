#include "MeshUtils.h"

#include <cmath>
#include <unordered_map>

#include "Mesh.h"

using namespace TNgine;

namespace
{
	// Vertices split per face (cube: 24 vertices for 8 corners) are welded by position.
	struct PositionKey
	{
		int64 X, Y, Z;
		bool operator==(const PositionKey&) const = default;
	};

	struct PositionKeyHash
	{
		size_t operator()(const PositionKey& k) const noexcept
		{
			return std::hash<int64>()(k.X * 73856093LL ^ k.Y * 19349663LL ^ k.Z * 83492791LL);
		}
	};

	PositionKey MakeKey(const glm::vec3& p)
	{
		constexpr double kQuantum = 1e5;   // 0.01 mm at 1 unit = 1 m
		return { static_cast<int64>(std::llround(p.x * kQuantum)), static_cast<int64>(std::llround(p.y * kQuantum)), static_cast<int64>(std::llround(p.z * kQuantum)) };
	}

	struct EdgeInfo
	{
		uint32 A = 0, B = 0;        // welded corner ids (A < B)
		glm::vec3 FirstNormal{};
		uint32 Faces = 0;
		bool Crease = false;
	};
}

std::vector<glm::vec3> MeshUtils::ComputeOutlineEdges(const std::vector<MeshVertex>& vertices, const std::vector<uint32>& indices, float creaseCosine)
{
	// Weld corners.
	std::unordered_map<PositionKey, uint32, PositionKeyHash> ids;
	std::vector<glm::vec3> corners;
	std::vector<uint32> welded(vertices.size());
	for (size_t i = 0; i < vertices.size(); ++i)
	{
		auto [it, inserted] = ids.try_emplace(MakeKey(vertices[i].Position), static_cast<uint32>(corners.size()));
		if (inserted) corners.push_back(vertices[i].Position);
		welded[i] = it->second;
	}

	// Collect each edge with the normals of the faces around it.
	std::unordered_map<uint64, EdgeInfo> edges;
	std::vector<uint64> order;   // first-seen order: deterministic output

	for (size_t t = 0; t + 2 < indices.size(); t += 3)
	{
		const uint32 c[3] = { welded[indices[t]], welded[indices[t + 1]], welded[indices[t + 2]] };
		if (c[0] == c[1] || c[1] == c[2] || c[0] == c[2])
		{
			continue;   // degenerate (sphere poles)
		}

		const glm::vec3 cross = glm::cross(corners[c[1]] - corners[c[0]], corners[c[2]] - corners[c[0]]);
		const float length = glm::length(cross);
		if (length < 1e-12f)
		{
			continue;
		}
		const glm::vec3 normal = cross / length;

		for (int e = 0; e < 3; ++e)
		{
			uint32 a = c[e], b = c[(e + 1) % 3];
			if (a > b) std::swap(a, b);
			const uint64 key = (static_cast<uint64>(a) << 32) | b;

			auto [it, inserted] = edges.try_emplace(key);
			EdgeInfo& edge = it->second;
			if (inserted)
			{
				edge.A = a;
				edge.B = b;
				edge.FirstNormal = normal;
				order.push_back(key);
			}
			else if (glm::dot(edge.FirstNormal, normal) < creaseCosine)
			{
				edge.Crease = true;
			}
			++edge.Faces;
		}
	}

	std::vector<glm::vec3> lines;
	for (uint64 key : order)
	{
		const EdgeInfo& edge = edges[key];
		if (edge.Faces == 1 || edge.Crease || edge.Faces > 2)
		{
			lines.push_back(corners[edge.A]);
			lines.push_back(corners[edge.B]);
		}
	}
	return lines;
}
