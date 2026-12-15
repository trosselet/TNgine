#include "TriangleMesh.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <unordered_map>

using namespace TNgine;

TriangleMesh::TriangleMesh(std::vector<glm::vec3> positions, const std::vector<uint32>& indices) : m_Positions(std::move(positions))
{
	std::vector<Triangle> triangles;
	std::vector<Box> boxes;
	for (size_t i = 0; i + 2 < indices.size(); i += 3)
	{
		const uint32 a = indices[i], b = indices[i + 1], c = indices[i + 2];
		if (a >= m_Positions.size() || b >= m_Positions.size() || c >= m_Positions.size()) continue;
		const glm::vec3 &pa = m_Positions[a], &pb = m_Positions[b], &pc = m_Positions[c];
		if (!(glm::length(glm::cross(pb - pa, pc - pa)) > 1e-12f)) continue;   // no area
		Triangle triangle;
		triangle.Vertices = { a, b, c };
		triangles.push_back(triangle);
		boxes.push_back({ glm::min(pa, glm::min(pb, pc)), glm::max(pa, glm::max(pb, pc)) });
	}
	if (triangles.empty()) return;

	// Split in two halves along the widest axis, down to a few triangles.
	std::vector<uint32> order(triangles.size());
	std::iota(order.begin(), order.end(), 0u);
	m_Nodes.reserve(triangles.size());
	m_Nodes.push_back({ glm::vec3(0.0f), glm::vec3(0.0f), 0, static_cast<int32_t>(triangles.size()) });
	for (size_t n = 0; n < m_Nodes.size(); ++n)
	{
		const int32_t first = m_Nodes[n].First, count = m_Nodes[n].Count;
		glm::vec3 lo(FLT_MAX), hi(-FLT_MAX), centerLo(FLT_MAX), centerHi(-FLT_MAX);
		for (int32_t i = first; i < first + count; ++i)
		{
			const Box& box = boxes[order[static_cast<size_t>(i)]];
			lo = glm::min(lo, box.Min);
			hi = glm::max(hi, box.Max);
			const glm::vec3 center = (box.Min + box.Max) * 0.5f;
			centerLo = glm::min(centerLo, center);
			centerHi = glm::max(centerHi, center);
		}
		m_Nodes[n].Min = lo;
		m_Nodes[n].Max = hi;
		if (count <= 4) continue;
		const glm::vec3 size = centerHi - centerLo;
		const int axis = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
		const int32_t half = count / 2;
		std::nth_element(order.begin() + first, order.begin() + first + half, order.begin() + first + count, [&](uint32 a, uint32 b)
		{
			return boxes[a].Min[axis] + boxes[a].Max[axis] < boxes[b].Min[axis] + boxes[b].Max[axis];
		});
		const int32_t child = static_cast<int32_t>(m_Nodes.size());
		m_Nodes[n].First = child;
		m_Nodes[n].Count = 0;
		m_Nodes.push_back({ lo, hi, first, half });
		m_Nodes.push_back({ lo, hi, first + half, count - half });
	}
	for (uint32 index : order)
	{
		m_Triangles.push_back(triangles[index]);
		m_Boxes.push_back(boxes[index]);
	}
	m_Min = m_Nodes[0].Min;
	m_Max = m_Nodes[0].Max;
	FindNeighbors();
}

void TriangleMesh::FindNeighbors()
{
	// Vertices at the same place count as one (meshes split them where normals or UVs change).
	const glm::vec3 size = m_Max - m_Min;
	const float cell = std::max({ size.x, size.y, size.z, 1e-6f }) * 1e-5f;
	struct Key { int64_t X, Y, Z; bool operator==(const Key& o) const { return X == o.X && Y == o.Y && Z == o.Z; } };
	struct Hash { size_t operator()(const Key& k) const { return static_cast<size_t>(k.X * 73856093ll ^ k.Y * 19349663ll ^ k.Z * 83492791ll); } };
	std::unordered_map<Key, uint32, Hash> places;
	std::vector<uint32> place(m_Positions.size(), 0u);
	for (size_t i = 0; i < m_Positions.size(); ++i)
	{
		const glm::vec3 p = (m_Positions[i] - m_Min) / cell;
		const Key key{ std::llround(p.x), std::llround(p.y), std::llround(p.z) };
		place[i] = places.try_emplace(key, static_cast<uint32>(places.size())).first->second;
	}

	// Two triangles going the same way around share an edge in opposite directions.
	struct Edge { int32_t Triangle; int Side; int Uses; };
	std::unordered_map<uint64, Edge> edges;
	auto edgeKey = [](uint32 from, uint32 to) { return (static_cast<uint64>(from) << 32) | to; };
	for (size_t t = 0; t < m_Triangles.size(); ++t)
	{
		for (int side = 0; side < 3; ++side)
		{
			const auto& v = m_Triangles[t].Vertices;
			Edge& edge = edges.try_emplace(edgeKey(place[v[static_cast<size_t>(side)]], place[v[static_cast<size_t>((side + 1) % 3)]]), Edge{ static_cast<int32_t>(t), side, 0 }).first->second;
			++edge.Uses;
		}
	}
	for (size_t t = 0; t < m_Triangles.size(); ++t)
	{
		for (int side = 0; side < 3; ++side)
		{
			const auto& v = m_Triangles[t].Vertices;
			const uint32 from = place[v[static_cast<size_t>(side)]], to = place[v[static_cast<size_t>((side + 1) % 3)]];
			auto other = edges.find(edgeKey(to, from));
			if (other != edges.end() && other->second.Uses == 1 && edges.at(edgeKey(from, to)).Uses == 1) m_Triangles[t].Neighbors[static_cast<size_t>(side)] = other->second.Triangle;
		}
	}
}

bool TriangleMesh::Raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance, bool bothSides, float& distance, uint32& triangle) const
{
	if (m_Nodes.empty()) return false;
	glm::vec3 inverse;
	for (int i = 0; i < 3; ++i) inverse[i] = std::abs(direction[i]) > 1e-12f ? 1.0f / direction[i] : (direction[i] < 0.0f ? -1e12f : 1e12f);
	float best = maxDistance;
	bool found = false;
	auto enter = [&](const Node& node)   // FLT_MAX: missed
	{
		const glm::vec3 a = (node.Min - origin) * inverse, b = (node.Max - origin) * inverse;
		const glm::vec3 lo = glm::min(a, b), hi = glm::max(a, b);
		const float t0 = std::max({ lo.x, lo.y, lo.z, 0.0f }), t1 = std::min({ hi.x, hi.y, hi.z, best });
		return t0 <= t1 * 1.00001f + 1e-6f ? t0 : FLT_MAX;
	};

	struct Pending { int32_t Node; float Distance; };
	Pending stack[64];
	int top = 0;
	if (const float t = enter(m_Nodes[0]); t < FLT_MAX) stack[top++] = { 0, t };
	while (top > 0)
	{
		const Pending pending = stack[--top];
		if (pending.Distance > best) continue;
		const Node& node = m_Nodes[static_cast<size_t>(pending.Node)];
		if (node.Count == 0)
		{
			Pending a{ node.First, enter(m_Nodes[static_cast<size_t>(node.First)]) }, b{ node.First + 1, enter(m_Nodes[static_cast<size_t>(node.First) + 1]) };
			if (a.Distance < b.Distance) std::swap(a, b);   // the nearer one on top
			if (a.Distance < FLT_MAX) stack[top++] = a;
			if (b.Distance < FLT_MAX) stack[top++] = b;
			continue;
		}
		for (int32_t i = node.First; i < node.First + node.Count; ++i)
		{
			const auto& v = m_Triangles[static_cast<size_t>(i)].Vertices;
			const glm::vec3 &p0 = m_Positions[v[0]], e1 = m_Positions[v[1]] - p0, e2 = m_Positions[v[2]] - p0;
			const glm::vec3 p = glm::cross(direction, e2);
			const float determinant = glm::dot(e1, p);   // > 0: seen from the front
			if (bothSides ? std::abs(determinant) < 1e-20f : determinant < 1e-20f) continue;
			const glm::vec3 s = (origin - p0) / determinant;
			const float u = glm::dot(s, p);
			if (u < -1e-6f || u > 1.000001f) continue;
			const glm::vec3 q = glm::cross(s, e1);
			const float w = glm::dot(direction, q);
			if (w < -1e-6f || u + w > 1.000001f) continue;
			const float t = glm::dot(e2, q);
			if (t < 0.0f || t > best) continue;
			best = t;
			triangle = static_cast<uint32>(i);
			found = true;
		}
	}
	if (found) distance = best;
	return found;
}
