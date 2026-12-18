#include "MeshCollision.h"

#include <algorithm>
#include <cmath>

#include <Render/Mesh/TriangleMesh.h>

// Everything below happens in the mesh's own axes (its scale applied to the triangles), where the
// other shape is placed. One triangle at a time, then the points are gathered by direction.
//
// Flat ground is many triangles, and a body sliding on it would catch on the edges between them if
// each were treated alone. An edge only pushes sideways when it really sticks out (convex), and
// only in the directions between its two faces; the rest is left to the faces.

namespace TNgine::Physics
{
	namespace
	{
		struct Hit
		{
			glm::vec3 Point;
			glm::vec3 Normal;   // from the mesh
			float Depth;
		};
		constexpr int kMaxHits = 256;

		struct HitList
		{
			Hit Items[kMaxHits];
			int Count = 0;
			void Add(const glm::vec3& point, const glm::vec3& normal, float depth)
			{
				if (Count < kMaxHits) Items[Count++] = { point, normal, depth };
			}
		};

		struct Face
		{
			const TriangleMesh* Mesh = nullptr;
			glm::vec3 Scale = glm::vec3(1.0f);
			uint32 Index = 0;
			float Side = 1.0f;   // -1: touched from behind (double-sided meshes)
			glm::vec3 V[3];
			glm::vec3 N;

			glm::vec3 NormalOf(uint32 triangle) const
			{
				const auto& v = Mesh->GetTriangles()[triangle].Vertices;
				const glm::vec3 a = Mesh->GetPosition(v[0]) * Scale, b = Mesh->GetPosition(v[1]) * Scale, c = Mesh->GetPosition(v[2]) * Scale;
				return glm::normalize(glm::cross(b - a, c - a)) * Side;
			}

			// Whether edge e sticks out (a border counts), and may push along n.
			bool Convex(int e, const glm::vec3* n = nullptr) const
			{
				const int32_t neighbor = Mesh->GetTriangles()[Index].Neighbors[static_cast<size_t>(e)];
				if (neighbor < 0) return true;
				const glm::vec3 other = NormalOf(static_cast<uint32>(neighbor));
				const float between = glm::dot(other, N);
				if (between > 0.9999f) return false;   // flat
				// The other face falls away behind this one: across the edge, its plane's inside.
				const glm::vec3 outward = glm::cross(V[(e + 1) % 3] - V[e], N) * Side;   // in this face's plane, leaving it
				if (glm::dot(other, outward) <= 0.0f) return false;   // a hollow
				return !n || (glm::dot(*n, N) >= between - 0.01f && glm::dot(*n, other) >= between - 0.01f);
			}
		};

		// Nearest point of the triangle; feature: -1 inside, 0-2 on that edge, 3-5 at that vertex.
		glm::vec3 ClosestOnTriangle(const Face& f, const glm::vec3& p, int& feature)
		{
			const glm::vec3 ab = f.V[1] - f.V[0], ac = f.V[2] - f.V[0], ap = p - f.V[0];
			const float d1 = glm::dot(ab, ap), d2 = glm::dot(ac, ap);
			if (d1 <= 0.0f && d2 <= 0.0f) { feature = 3; return f.V[0]; }
			const glm::vec3 bp = p - f.V[1];
			const float d3 = glm::dot(ab, bp), d4 = glm::dot(ac, bp);
			if (d3 >= 0.0f && d4 <= d3) { feature = 4; return f.V[1]; }
			const float vc = d1 * d4 - d3 * d2;
			if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) { feature = 0; return f.V[0] + ab * (d1 / (d1 - d3)); }
			const glm::vec3 cp = p - f.V[2];
			const float d5 = glm::dot(ab, cp), d6 = glm::dot(ac, cp);
			if (d6 >= 0.0f && d5 <= d6) { feature = 5; return f.V[2]; }
			const float vb = d5 * d2 - d1 * d6;
			if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) { feature = 2; return f.V[0] + ac * (d2 / (d2 - d6)); }
			const float va = d3 * d6 - d5 * d4;
			if (va <= 0.0f && d4 - d3 >= 0.0f && d5 - d6 >= 0.0f)
			{
				feature = 1;
				return f.V[1] + (f.V[2] - f.V[1]) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
			}
			const float sum = 1.0f / (va + vb + vc);
			feature = -1;
			return f.V[0] + ab * (vb * sum) + ac * (vc * sum);
		}

		void ClosestOnSegments(const glm::vec3& p1, const glm::vec3& q1, const glm::vec3& p2, const glm::vec3& q2, float& s, float& t)
		{
			const glm::vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
			const float a = glm::dot(d1, d1), e = glm::dot(d2, d2), f = glm::dot(d2, r), c = glm::dot(d1, r), b = glm::dot(d1, d2);
			const float denominator = a * e - b * b;
			s = denominator > 1e-10f * a * e ? std::clamp((b * f - c * e) / denominator, 0.0f, 1.0f) : 0.0f;
			t = e > 1e-12f ? (b * s + f) / e : 0.0f;
			if (t < 0.0f) { t = 0.0f; s = a > 1e-12f ? std::clamp(-c / a, 0.0f, 1.0f) : 0.0f; }
			else if (t > 1.0f) { t = 1.0f; s = a > 1e-12f ? std::clamp((b - c) / a, 0.0f, 1.0f) : 0.0f; }
		}

		// edgesOnly: a point along a capsule, whose ends already answer for the face.
		void SphereHit(const Face& f, const glm::vec3& center, float radius, bool edgesOnly, HitList& hits)
		{
			if (glm::dot(center - f.V[0], f.N) < 0.0f) return;   // behind: the other side's business
			int feature;
			const glm::vec3 closest = ClosestOnTriangle(f, center, feature);
			if (edgesOnly && feature < 0) return;
			const glm::vec3 away = center - closest;
			const float distance = glm::length(away);
			if (distance >= radius) return;
			const glm::vec3 n = distance > 1e-6f ? away / distance : f.N;
			if (feature >= 0 && glm::dot(n, f.N) < 0.9995f)
			{
				if (feature < 3 ? !f.Convex(feature, &n) : !f.Convex(feature - 3) && !f.Convex((feature - 3 + 2) % 3)) return;
			}
			hits.Add(closest, n, radius - distance);
		}

		void CapsuleHit(const Face& f, const glm::vec3& a, const glm::vec3& b, float radius, HitList& hits)
		{
			// Through the triangle: out along its face, by its end that went the furthest.
			const float da = glm::dot(a - f.V[0], f.N), db = glm::dot(b - f.V[0], f.N);
			if ((da < 0.0f) != (db < 0.0f))
			{
				const glm::vec3 crossing = glm::mix(a, b, da / (da - db));
				bool inside = true;
				for (int e = 0; e < 3 && inside; ++e) inside = glm::dot(glm::cross(f.V[(e + 1) % 3] - f.V[e], crossing - f.V[e]), f.N) * f.Side >= 0.0f;
				if (inside)
				{
					const float depth = radius - std::min(da, db);
					if (depth < radius * 3.0f) hits.Add(crossing, f.N, depth);
					return;
				}
			}
			SphereHit(f, a, radius, false, hits);
			SphereHit(f, b, radius, false, hits);
			for (int e = 0; e < 3; ++e)
			{
				float s, t;
				ClosestOnSegments(a, b, f.V[e], f.V[(e + 1) % 3], s, t);
				if (s > 0.001f && s < 0.999f) SphereHit(f, glm::mix(a, b, s), radius, true, hits);
			}
		}

		// Keeps the part of a polygon where dot(p, n) <= d.
		int Clip(glm::vec3* polygon, int count, const glm::vec3& n, float d)
		{
			glm::vec3 result[16];
			int kept = 0;
			for (int i = 0; i < count; ++i)
			{
				const glm::vec3 &p = polygon[i], &q = polygon[(i + 1) % count];
				const float dp = glm::dot(p, n) - d, dq = glm::dot(q, n) - d;
				if (dp <= 0.0f && kept < 16) result[kept++] = p;
				if ((dp < 0.0f) != (dq < 0.0f) && dp != dq && kept < 16) result[kept++] = glm::mix(p, q, std::clamp(dp / (dp - dq), 0.0f, 1.0f));
			}
			std::copy(result, result + kept, polygon);
			return kept;
		}

		// A convex hull's corners (in the mesh's space) that are under the face, above it: like a box's.
		void PointsHit(const Face& f, const glm::vec3& center, const glm::vec3* points, int count, float thickness, float margin, HitList& hits)
		{
			if (glm::dot(center - f.V[0], f.N) < 0.0f) return;   // its middle behind the face
			for (int i = 0; i < count; ++i)
			{
				const float front = glm::dot(points[i] - f.V[0], f.N);
				if (front > margin || front < -thickness) continue;
				int feature = 0;
				const glm::vec3 foot = points[i] - f.N * front;
				ClosestOnTriangle(f, foot, feature);
				if (feature != -1) continue;   // beside the face
				hits.Add(points[i] - f.N * (front * 0.5f), f.N, -front);
			}
		}

		void BoxHit(const Face& f, const glm::vec3& center, const glm::mat3& axes, const glm::vec3& half, float margin, HitList& hits)
		{
			const float front = glm::dot(center - f.V[0], f.N);
			if (front < 0.0f) return;
			const float reach = std::abs(glm::dot(axes[0], f.N)) * half.x + std::abs(glm::dot(axes[1], f.N)) * half.y + std::abs(glm::dot(axes[2], f.N)) * half.z;
			const float faceDepth = reach - front;
			if (faceDepth < -margin) return;

			// The least way out along the other directions: the box's axes, then edge against edge.
			float bestDepth = FLT_MAX;
			glm::vec3 bestNormal(0.0f);
			int bestAxis = -1, bestEdge = -1;
			const glm::vec3 v[3] = { f.V[0] - center, f.V[1] - center, f.V[2] - center };
			auto test = [&](const glm::vec3& axis, float extent, int boxAxis, int edge)   // false: apart
			{
				const float p0 = glm::dot(v[0], axis), p1 = glm::dot(v[1], axis), p2 = glm::dot(v[2], axis);
				const float up = std::max({ p0, p1, p2 }) + extent, down = extent - std::min({ p0, p1, p2 });
				if (up < -margin || down < -margin) return false;
				const float depth = std::min(up, down) + (edge >= 0 ? 1e-4f : 0.0f);   // (as deep: the simpler one)
				if (depth < bestDepth)
				{
					bestDepth = depth;
					bestNormal = up < down ? axis : -axis;
					bestAxis = boxAxis;
					bestEdge = edge;
				}
				return true;
			};
			for (int i = 0; i < 3; ++i) if (!test(axes[i], half[i], i, -1)) return;
			for (int e = 0; e < 3; ++e)
			{
				const glm::vec3 edge = f.V[(e + 1) % 3] - f.V[e];
				for (int i = 0; i < 3; ++i)
				{
					glm::vec3 axis = glm::cross(edge, axes[i]);
					const float length = glm::length(axis);
					if (length < 1e-4f * glm::length(edge)) continue;
					axis /= length;
					const float extent = std::abs(glm::dot(axes[0], axis)) * half.x + std::abs(glm::dot(axes[1], axis)) * half.y + std::abs(glm::dot(axes[2], axis)) * half.z;
					if (!test(axis, extent, i, e)) return;
				}
			}

			// A way out other than the face's: only through an edge or a corner that sticks out.
			bool useFace = bestDepth >= faceDepth * 0.95f - 0.001f || glm::dot(bestNormal, f.N) < -0.01f;
			if (!useFace)
			{
				const float s[3] = { glm::dot(v[0], bestNormal), glm::dot(v[1], bestNormal), glm::dot(v[2], bestNormal) };
				const float most = std::max({ s[0], s[1], s[2] });
				int front3 = 0;
				for (int i = 0; i < 3; ++i) front3 |= s[i] > most - 0.001f ? 1 << i : 0;
				bool allowed = true;
				switch (front3)
				{
				case 1: allowed = f.Convex(0) || f.Convex(2); break;
				case 2: allowed = f.Convex(0) || f.Convex(1); break;
				case 4: allowed = f.Convex(1) || f.Convex(2); break;
				case 3: allowed = f.Convex(0, &bestNormal); break;
				case 6: allowed = f.Convex(1, &bestNormal); break;
				case 5: allowed = f.Convex(2, &bestNormal); break;
				default: break;
				}
				if (!allowed)
				{
					// Deep behind the face but barely over its edge: the neighbour answers.
					if (faceDepth > std::max(bestDepth * 4.0f, 0.02f) && faceDepth > 0.5f * std::min({ half.x, half.y, half.z })) return;
					useFace = true;
				}
			}

			glm::vec3 polygon[16];
			if (useFace)
			{
				// The box's face turned towards the triangle, cut to the triangle's sides.
				int axis = 0;
				for (int i = 1; i < 3; ++i) if (std::abs(glm::dot(axes[i], f.N)) > std::abs(glm::dot(axes[axis], f.N))) axis = i;
				const float sign = glm::dot(axes[axis], f.N) > 0.0f ? -1.0f : 1.0f;
				const int u = (axis + 1) % 3, w = (axis + 2) % 3;
				const glm::vec3 middle = center + axes[axis] * (half[axis] * sign), du = axes[u] * half[u], dw = axes[w] * half[w];
				polygon[0] = middle + du + dw; polygon[1] = middle + du - dw; polygon[2] = middle - du - dw; polygon[3] = middle - du + dw;
				int count = 4;
				for (int e = 0; e < 3 && count > 0; ++e)
				{
					const glm::vec3 outward = glm::normalize(glm::cross(f.V[(e + 1) % 3] - f.V[e], f.N) * f.Side);
					count = Clip(polygon, count, outward, glm::dot(f.V[e], outward) + 1e-4f);
				}
				for (int i = 0; i < count; ++i)
				{
					const float depth = glm::dot(f.V[0] - polygon[i], f.N);
					if (depth > -margin) hits.Add(polygon[i], f.N, depth);
				}
			}
			else if (bestEdge < 0)
			{
				// The triangle, cut to the sides of the box's face.
				for (int i = 0; i < 3; ++i) polygon[i] = f.V[i];
				int count = 3;
				for (int i = 0; i < 3 && count > 0; ++i)
				{
					if (i == bestAxis) continue;
					count = Clip(polygon, count, axes[i], glm::dot(center, axes[i]) + half[i]);
					if (count > 0) count = Clip(polygon, count, -axes[i], half[i] - glm::dot(center, axes[i]));
				}
				for (int i = 0; i < count; ++i)
				{
					const float depth = glm::dot(polygon[i] - center, bestNormal) + half[bestAxis];
					if (depth > -margin) hits.Add(polygon[i], bestNormal, depth);
				}
			}
			else
			{
				// Edge against edge: one point, where they are nearest.
				glm::vec3 middle = center;
				for (int i = 0; i < 3; ++i) if (i != bestAxis) middle -= axes[i] * (glm::dot(axes[i], bestNormal) > 0.0f ? half[i] : -half[i]);
				const glm::vec3 along = axes[bestAxis] * half[bestAxis];
				float s, t;
				ClosestOnSegments(middle - along, middle + along, f.V[bestEdge], f.V[(bestEdge + 1) % 3], s, t);
				hits.Add(glm::mix(f.V[bestEdge], f.V[(bestEdge + 1) % 3], t), bestNormal, bestDepth);
			}
		}

		glm::vec3 MeshOrigin(const Shape& mesh)
		{
			return mesh.Center - mesh.Axes * ((mesh.Triangles->GetMin() + mesh.Triangles->GetMax()) * 0.5f * mesh.Scale);
		}

		// The 4 points that hold the best among those pushing along one direction.
		void Reduce(const Hit* const* points, int count, Contact& contact)
		{
			contact.Count = 0;
			auto add = [&](const Hit& hit)
			{
				contact.Points[static_cast<size_t>(contact.Count)] = hit.Point;
				contact.Depths[static_cast<size_t>(contact.Count)] = hit.Depth;
				++contact.Count;
			};
			const Hit& deepest = *points[0];   // sorted
			add(deepest);
			auto furthest = [&](auto&& score) -> const Hit*
			{
				const Hit* best = nullptr;
				float most = 1e-6f;
				for (int i = 1; i < count; ++i) if (const float value = score(points[i]->Point); value > most) { most = value; best = points[i]; }
				return best;
			};
			const Hit* second = furthest([&](const glm::vec3& p) { return glm::dot(p - deepest.Point, p - deepest.Point); });
			if (!second) return;
			add(*second);
			const glm::vec3 across = glm::cross(second->Point - deepest.Point, deepest.Normal);
			const float scale = 1.0f / std::max(glm::length(across), 1e-6f);
			const Hit* third = furthest([&](const glm::vec3& p) { return glm::dot(p - deepest.Point, across) * scale - 1e-3f; });
			const Hit* fourth = furthest([&](const glm::vec3& p) { return -glm::dot(p - deepest.Point, across) * scale - 1e-3f; });
			if (third) add(*third);
			if (fourth) add(*fourth);
		}
	}

	int CollideMesh(const Shape& mesh, const Shape& other, float margin, Contact (&out)[4])
	{
		if (!mesh.Triangles || other.Type == Shape::Kind::Mesh || other.Type == Shape::Kind::Terrain || other.Type == Shape::Kind::Foliage) return 0;
		const glm::vec3 origin = MeshOrigin(mesh);
		const glm::mat3 toLocal = glm::transpose(mesh.Axes);
		const glm::vec3 center = toLocal * (other.Center - origin);
		const glm::mat3 axes = toLocal * other.Axes;
		const glm::vec3 up = axes[1] * other.HalfSegment;
		glm::vec3 reach(other.Radius);
		if (other.Type == Shape::Kind::Box || other.Type == Shape::Kind::Convex) reach = glm::abs(axes[0]) * other.HalfExtents.x + glm::abs(axes[1]) * other.HalfExtents.y + glm::abs(axes[2]) * other.HalfExtents.z + glm::vec3(margin);
		else if (other.Type == Shape::Kind::Capsule) reach += glm::abs(up);
		// A hull: its corners, in the mesh's space (its scale on them).
		glm::vec3 corners[64];
		int cornerCount = 0;
		if (other.Type == Shape::Kind::Convex && other.Hull)
		{
			for (const glm::vec3& point : other.Hull->Points)
			{
				if (cornerCount == 64) break;
				corners[cornerCount++] = toLocal * (other.Center + other.Axes * (point * other.Scale) - origin);
			}
		}
		const float thickness = std::min({ other.HalfExtents.x, other.HalfExtents.y, other.HalfExtents.z }) * 2.0f;

		HitList hits;
		Face face;
		face.Mesh = mesh.Triangles;
		face.Scale = mesh.Scale;
		mesh.Triangles->Query((center - reach) / mesh.Scale, (center + reach) / mesh.Scale, [&](uint32 index)
		{
			face.Index = index;
			face.Side = 1.0f;
			const auto& v = mesh.Triangles->GetTriangles()[index].Vertices;
			for (int i = 0; i < 3; ++i) face.V[i] = mesh.Triangles->GetPosition(v[static_cast<size_t>(i)]) * mesh.Scale;
			face.N = face.NormalOf(index);
			if (mesh.DoubleSided && glm::dot(center - face.V[0], face.N) < 0.0f)
			{
				face.Side = -1.0f;
				face.N = -face.N;
			}
			if (other.Type == Shape::Kind::Sphere) SphereHit(face, center, other.Radius, false, hits);
			else if (other.Type == Shape::Kind::Capsule) CapsuleHit(face, center - up, center + up, other.Radius, hits);
			else if (other.Type == Shape::Kind::Convex) PointsHit(face, center, corners, cornerCount, thickness, margin, hits);
			else BoxHit(face, center, axes, other.HalfExtents, margin, hits);
		});
		if (hits.Count == 0) return 0;

		// By direction, the deepest of each first.
		const Hit* order[kMaxHits];
		for (int i = 0; i < hits.Count; ++i) order[i] = &hits.Items[i];
		std::sort(order, order + hits.Count, [](const Hit* a, const Hit* b) { return a->Depth != b->Depth ? a->Depth > b->Depth : a < b; });
		int contacts = 0;
		bool taken[kMaxHits] = {};
		for (int i = 0; i < hits.Count && contacts < 4; ++i)
		{
			if (taken[i]) continue;
			if (order[i]->Depth <= 0.0f) break;   // only near: not touching
			const Hit* group[kMaxHits];
			int count = 0;
			for (int j = i; j < hits.Count; ++j)
			{
				if (taken[j] || glm::dot(order[j]->Normal, order[i]->Normal) < 0.98f) continue;
				taken[j] = true;
				group[count++] = order[j];
			}
			Contact& contact = out[contacts++];
			contact = Contact{};
			Reduce(group, other.Type == Shape::Kind::Sphere ? 1 : count, contact);
			contact.Normal = glm::normalize(mesh.Axes * order[i]->Normal);
			contact.Depth = order[i]->Depth;
			contact.Point = glm::vec3(0.0f);
			for (int p = 0; p < contact.Count; ++p)
			{
				glm::vec3& point = contact.Points[static_cast<size_t>(p)];
				point = origin + mesh.Axes * point;
				contact.Point += point;
			}
			contact.Point /= static_cast<float>(contact.Count);
		}
		return contacts;
	}

	bool RaycastMesh(const Shape& mesh, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, float& distance, glm::vec3& normal)
	{
		if (!mesh.Triangles) return false;
		const glm::mat3 toLocal = glm::transpose(mesh.Axes);
		const glm::vec3 o = toLocal * (origin - MeshOrigin(mesh)), d = toLocal * direction;
		uint32 triangle = 0;
		if (!mesh.Triangles->Raycast(o / mesh.Scale, d / mesh.Scale, maxDistance, mesh.DoubleSided, distance, triangle)) return false;
		const auto& v = mesh.Triangles->GetTriangles()[triangle].Vertices;
		const glm::vec3 a = mesh.Triangles->GetPosition(v[0]) * mesh.Scale, b = mesh.Triangles->GetPosition(v[1]) * mesh.Scale, c = mesh.Triangles->GetPosition(v[2]) * mesh.Scale;
		glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
		if (glm::dot(n, d) > 0.0f) n = -n;
		normal = glm::normalize(mesh.Axes * n);
		return true;
	}
}
