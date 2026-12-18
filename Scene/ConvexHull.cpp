#include "ConvexHull.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>

#include <Render/Mesh/TriangleMesh.h>

namespace TNgine
{
	namespace
	{
		struct Triangle
		{
			uint32 V[3];
			glm::vec3 Normal;
			float Distance;
			bool Alive = true;
		};

		Triangle MakeTriangle(const std::vector<glm::vec3>& p, uint32 a, uint32 b, uint32 c)
		{
			Triangle t{ { a, b, c }, glm::vec3(0.0f), 0.0f };
			const glm::vec3 n = glm::cross(p[b] - p[a], p[c] - p[a]);
			const float length = glm::length(n);
			t.Normal = length > 0.0f ? n / length : glm::vec3(0.0f, 1.0f, 0.0f);
			t.Distance = glm::dot(t.Normal, p[a]);
			return t;
		}

		// Many points: those furthest along directions spread over the sphere (and the box's corners),
		// so that the hull keeps the shape with few points.
		std::vector<glm::vec3> Reduce(const std::vector<glm::vec3>& points)
		{
			if (points.size() <= ConvexHull::kMostPoints) return points;
			std::vector<glm::vec3> kept;
			auto keep = [&](const glm::vec3& p)
			{
				for (const glm::vec3& k : kept) if (glm::dot(k - p, k - p) < 1e-10f) return;
				kept.push_back(p);
			};
			const int directions = static_cast<int>(ConvexHull::kMostPoints) - 8;
			for (int i = 0; i < directions; ++i)
			{
				// A Fibonacci sphere.
				const float y = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(directions);
				const float r = std::sqrt(std::max(0.0f, 1.0f - y * y)), a = 2.39996323f * static_cast<float>(i);
				const glm::vec3 d(std::cos(a) * r, y, std::sin(a) * r);
				const glm::vec3* best = &points[0];
				for (const glm::vec3& p : points) if (glm::dot(p, d) > glm::dot(*best, d)) best = &p;
				keep(*best);
			}
			for (int corner = 0; corner < 8; ++corner)
			{
				const glm::vec3 d(corner & 1 ? 1.0f : -1.0f, corner & 2 ? 1.0f : -1.0f, corner & 4 ? 1.0f : -1.0f);
				const glm::vec3* best = &points[0];
				for (const glm::vec3& p : points) if (glm::dot(p, d) > glm::dot(*best, d)) best = &p;
				keep(*best);
			}
			return kept;
		}
	}

	ConvexHull ConvexHull::Build(const std::vector<glm::vec3>& input)
	{
		ConvexHull hull;
		if (input.size() < 4) return hull;
		glm::vec3 lo = input[0], hi = input[0];
		for (const glm::vec3& p : input) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
		const float size = std::max(glm::length(hi - lo), 1e-6f);
		const float eps = size * 1e-5f;
		hull.Offset = (lo + hi) * 0.5f;
		std::vector<glm::vec3> centred;
		centred.reserve(input.size());
		for (const glm::vec3& p : input) centred.push_back(p - hull.Offset);
		std::vector<glm::vec3> p = Reduce(centred);

		// ---- A first tetrahedron: the most spread points ----
		uint32 a = 0, b = 0, c = 0, d = 0;
		for (uint32 i = 0; i < p.size(); ++i) if (p[i].x < p[a].x) a = i;
		for (uint32 i = 0; i < p.size(); ++i) if (glm::length(p[i] - p[a]) > glm::length(p[b] - p[a])) b = i;
		float most = 0.0f;
		for (uint32 i = 0; i < p.size(); ++i)
		{
			const float area = glm::length(glm::cross(p[b] - p[a], p[i] - p[a]));
			if (area > most) { most = area; c = i; }
		}
		if (most < eps * size) return hull;   // all on a line
		const glm::vec3 n = glm::normalize(glm::cross(p[b] - p[a], p[c] - p[a]));
		most = 0.0f;
		for (uint32 i = 0; i < p.size(); ++i)
		{
			const float height = std::abs(glm::dot(p[i] - p[a], n));
			if (height > most) { most = height; d = i; }
		}
		if (most < eps) return hull;   // flat
		if (glm::dot(p[d] - p[a], n) > 0.0f) std::swap(b, c);   // the fourth behind the first face
		const glm::vec3 inside = (p[a] + p[b] + p[c] + p[d]) * 0.25f;
		std::vector<Triangle> triangles = { MakeTriangle(p, a, b, c), MakeTriangle(p, a, d, b), MakeTriangle(p, b, d, c), MakeTriangle(p, c, d, a) };
		for (Triangle& t : triangles)
		{
			if (glm::dot(t.Normal, inside) - t.Distance > 0.0f) { std::swap(t.V[1], t.V[2]); t = MakeTriangle(p, t.V[0], t.V[1], t.V[2]); }
		}

		// ---- Each other point: the faces it sees go, the hole is closed to it ----
		for (uint32 i = 0; i < p.size(); ++i)
		{
			if (i == a || i == b || i == c || i == d) continue;
			bool seen = false;
			for (Triangle& t : triangles)
			{
				if (t.Alive && glm::dot(t.Normal, p[i]) - t.Distance > eps) { t.Alive = false; seen = true; t.Distance = -1e30f; }
			}
			if (!seen) continue;
			// The border of what went: edges with a dead face on one side only.
			std::map<std::pair<uint32, uint32>, int> edges;
			for (const Triangle& t : triangles)
			{
				if (t.Alive || t.Distance != -1e30f) continue;
				for (int e = 0; e < 3; ++e) edges[{ t.V[e], t.V[(e + 1) % 3] }] += 1;
			}
			for (Triangle& t : triangles) if (!t.Alive && t.Distance == -1e30f) t.Distance = 0.0f;   // (done with)
			for (const auto& [edge, count] : edges)
			{
				if (edges.count({ edge.second, edge.first })) continue;   // inside the hole
				triangles.push_back(MakeTriangle(p, edge.first, edge.second, i));
			}
			std::erase_if(triangles, [](const Triangle& t) { return !t.Alive; });
		}

		// ---- Points used, faces as polygons (coplanar triangles together) ----
		std::vector<int> remap(p.size(), -1);
		for (const Triangle& t : triangles)
			for (uint32 v : t.V)
				if (remap[v] < 0) { remap[v] = static_cast<int>(hull.Points.size()); hull.Points.push_back(p[v]); }
		std::vector<bool> used(triangles.size(), false);
		for (size_t t = 0; t < triangles.size(); ++t)
		{
			if (used[t]) continue;
			const glm::vec3 normal = triangles[t].Normal;
			const float distance = triangles[t].Distance;
			std::vector<uint32> corners;
			for (size_t u = t; u < triangles.size(); ++u)
			{
				if (used[u] || glm::dot(triangles[u].Normal, normal) < 0.9995f || std::abs(triangles[u].Distance - distance) > eps * 20.0f) continue;
				used[u] = true;
				for (uint32 v : triangles[u].V)
				{
					const uint32 index = static_cast<uint32>(remap[v]);
					if (std::find(corners.begin(), corners.end(), index) == corners.end()) corners.push_back(index);
				}
			}
			// Around their middle, counter-clockwise seen from outside.
			glm::vec3 middle(0.0f);
			for (uint32 k : corners) middle += hull.Points[k];
			middle /= static_cast<float>(corners.size());
			const glm::vec3 u = glm::normalize(hull.Points[corners[0]] - middle), w = glm::cross(normal, u);
			std::sort(corners.begin(), corners.end(), [&](uint32 x, uint32 y)
			{
				const glm::vec3 dx = hull.Points[x] - middle, dy = hull.Points[y] - middle;
				return std::atan2(glm::dot(dx, w), glm::dot(dx, u)) < std::atan2(glm::dot(dy, w), glm::dot(dy, u));
			});
			// Corners in the middle of a straight side are not corners.
			std::vector<uint32> kept;
			for (size_t k = 0; k < corners.size(); ++k)
			{
				const glm::vec3 prev = hull.Points[corners[(k + corners.size() - 1) % corners.size()]], here = hull.Points[corners[k]], next = hull.Points[corners[(k + 1) % corners.size()]];
				if (glm::length(glm::cross(here - prev, next - here)) > eps * size) kept.push_back(corners[k]);
			}
			if (kept.size() < 3) continue;
			Face face;
			face.Normal = normal;
			face.First = static_cast<uint32>(hull.FaceIndices.size());
			face.Count = static_cast<uint32>(kept.size());
			face.Distance = glm::dot(normal, hull.Points[kept[0]]);
			hull.FaceIndices.insert(hull.FaceIndices.end(), kept.begin(), kept.end());
			hull.Faces.push_back(face);
		}
		// Edges: each side of a face, met again (reversed) on its neighbour.
		std::map<std::pair<uint32, uint32>, uint32> sides;
		for (uint32 f = 0; f < hull.Faces.size(); ++f)
		{
			const Face& face = hull.Faces[f];
			for (uint32 k = 0; k < face.Count; ++k) sides[{ hull.FaceIndices[face.First + k], hull.FaceIndices[face.First + (k + 1) % face.Count] }] = f;
		}
		for (const auto& [side, face] : sides)
		{
			if (side.first > side.second) continue;
			const auto other = sides.find({ side.second, side.first });
			if (other == sides.end()) continue;
			hull.Edges.push_back({ side.first, side.second, face, other->second });
		}

		// ---- Volume and inertia (tetrahedra from the centre) ----
		glm::vec3 lowest = hull.Points.empty() ? glm::vec3(0.0f) : hull.Points[0], highest = lowest;
		for (const glm::vec3& q : hull.Points) { lowest = glm::min(lowest, q); highest = glm::max(highest, q); }
		hull.HalfExtents = (highest - lowest) * 0.5f;
		glm::vec3 second(0.0f);   // integrals of x^2, y^2, z^2 over the solid
		for (const Face& face : hull.Faces)
		{
			const glm::vec3 p0 = hull.Points[hull.FaceIndices[face.First]];
			for (uint32 k = 1; k + 1 < face.Count; ++k)
			{
				const glm::vec3 p1 = hull.Points[hull.FaceIndices[face.First + k]], p2 = hull.Points[hull.FaceIndices[face.First + k + 1]];
				const float volume = glm::dot(p0, glm::cross(p1, p2)) / 6.0f;
				hull.Volume += volume;
				for (int axis = 0; axis < 3; ++axis)
				{
					const float x0 = p0[axis], x1 = p1[axis], x2 = p2[axis];
					second[axis] += volume * (x0 * x0 + x1 * x1 + x2 * x2 + x0 * x1 + x1 * x2 + x2 * x0) / 10.0f;
				}
			}
		}
		if (hull.Volume > 1e-12f)
		{
			hull.Spread = second / hull.Volume;
		}
		if (!hull.IsValid()) hull = ConvexHull{};
		return hull;
	}

	const ConvexHull* ConvexHull::Of(const TriangleMesh& mesh)
	{
		// Kept with the mesh (a mesh freed and another made at its address must not find it).
		static std::mutex lock;
		std::lock_guard guard(lock);
		std::shared_ptr<void>& slot = mesh.GetDerived();
		if (!slot)
		{
			std::vector<glm::vec3> points;
			for (const auto& triangle : mesh.GetTriangles())
				for (uint32 v : triangle.Vertices) points.push_back(mesh.GetPosition(v));
			std::sort(points.begin(), points.end(), [](const glm::vec3& x, const glm::vec3& y) { return x.x != y.x ? x.x < y.x : x.y != y.y ? x.y < y.y : x.z < y.z; });
			points.erase(std::unique(points.begin(), points.end()), points.end());
			slot = std::make_shared<ConvexHull>(Build(points));
		}
		const auto* hull = static_cast<const ConvexHull*>(slot.get());
		return hull->IsValid() ? hull : nullptr;
	}

	const ConvexHull& ConvexHull::Cube()
	{
		static const ConvexHull cube = []
		{
			std::vector<glm::vec3> corners;
			for (int i = 0; i < 8; ++i) corners.push_back({ i & 1 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f, i & 4 ? 0.5f : -0.5f });
			return Build(corners);
		}();
		return cube;
	}
}
