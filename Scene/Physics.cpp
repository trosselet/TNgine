#include "Physics.h"
#include "Terrain.h"
#include "Foliage.h"
#include "MeshCollision.h"
#include "ConvexHull.h"
#include "Water.h"

#include <algorithm>
#include <chrono>
#include <cfloat>
#include <cmath>
#include <unordered_map>

#include <glm/gtc/quaternion.hpp>

namespace TNgine::Physics
{
	namespace
	{
		constexpr float kSlop = 0.005f;              // penetration left alone (no jitter at rest)
		constexpr float kCorrection = 0.6f;          // share of the remaining penetration removed per step
		constexpr float kBounceThreshold = 1.0f;     // slower impacts do not bounce (resting contacts stay put)
		constexpr float kMatchDistance = 0.05f;      // a contact point this close to last step's is the same one
		constexpr float kWarmStart = 1.0f;           // last step's impulses applied first (full: tall stacks hold)
		constexpr float kRollingFriction = 0.02f;    // rolling resistance (x radius): balls and logs come to a stop
		constexpr float kSpeculative = 0.02f;        // face corners this close in front still count (negative depth)          // share of last step's impulses applied first

		glm::mat3 Abs(const glm::mat3& m)
		{
			return glm::mat3(glm::abs(m[0]), glm::abs(m[1]), glm::abs(m[2]));
		}

		// Moves an entity by a world-space offset (its parent may be moved, rotated, scaled).
		void MoveWorld(Scene& scene, Entity entity, const glm::vec3& delta)
		{
			TransformComponent& transform = entity.GetTransform();
			if (Entity parent = entity.GetParent())
			{
				transform.Position += glm::vec3(glm::inverse(scene.GetWorldMatrix(parent)) * glm::vec4(delta, 0.0f));
			}
			else
			{
				transform.Position += delta;
			}
		}

		glm::quat RotationOf(const glm::mat4& world)
		{
			glm::mat3 r(world);
			for (int i = 0; i < 3; ++i)
			{
				const float length = glm::length(r[i]);
				r[i] = length > 1e-6f ? r[i] / length : glm::vec3(i == 0, i == 1, i == 2);
			}
			return glm::normalize(glm::quat_cast(r));
		}

		// Gives an entity a world orientation (through its parent's).
		void SetWorldRotation(Scene& scene, Entity entity, const glm::quat& world)
		{
			glm::quat local = world;
			if (Entity parent = entity.GetParent()) local = glm::inverse(RotationOf(scene.GetWorldMatrix(parent))) * world;
			entity.GetTransform().Rotation = glm::eulerAngles(glm::normalize(local));
		}

		void AddPoint(Contact& contact, const glm::vec3& point, float depth)
		{
			if (contact.Count < 4)
			{
				contact.Points[static_cast<size_t>(contact.Count)] = point;
				contact.Depths[static_cast<size_t>(contact.Count)] = depth;
				++contact.Count;
			}
		}

		void Finish(Contact& contact)
		{
			contact.Depth = 0.0f;
			contact.Point = glm::vec3(0.0f);
			for (int i = 0; i < contact.Count; ++i)
			{
				contact.Depth = std::max(contact.Depth, contact.Depths[static_cast<size_t>(i)]);
				contact.Point += contact.Points[static_cast<size_t>(i)];
			}
			if (contact.Count > 0) contact.Point /= static_cast<float>(contact.Count);
		}

		// Keeps the points of `in` on the inner side of the plane dot(p, n) <= d (Sutherland-Hodgman).
		int ClipPolygon(const glm::vec3* in, int count, const glm::vec3& n, float d, glm::vec3* out)
		{
			int written = 0;
			for (int i = 0; i < count; ++i)
			{
				const glm::vec3& a = in[i];
				const glm::vec3& b = in[(i + 1) % count];
				const float da = glm::dot(a, n) - d;
				const float db = glm::dot(b, n) - d;
				if (da <= 0.0f) out[written++] = a;
				if ((da < 0.0f && db > 0.0f) || (da > 0.0f && db < 0.0f)) out[written++] = a + (b - a) * (da / (da - db));
			}
			return written;
		}

		// Closest points of segments p1-q1 and p2-q2 (Ericson, Real-Time Collision Detection 5.1.9).
		void ClosestPoints(const glm::vec3& p1, const glm::vec3& q1, const glm::vec3& p2, const glm::vec3& q2, glm::vec3& c1, glm::vec3& c2)
		{
			const glm::vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
			const float a = glm::dot(d1, d1), e = glm::dot(d2, d2), f = glm::dot(d2, r);
			float s = 0.0f, t = 0.0f;
			if (a <= 1e-9f && e <= 1e-9f) { c1 = p1; c2 = p2; return; }
			if (a <= 1e-9f) t = std::clamp(f / e, 0.0f, 1.0f);
			else
			{
				const float c = glm::dot(d1, r);
				if (e <= 1e-9f) s = std::clamp(-c / a, 0.0f, 1.0f);
				else
				{
					const float b = glm::dot(d1, d2);
					const float denominator = a * e - b * b;
					s = denominator > 1e-9f ? std::clamp((b * f - c * e) / denominator, 0.0f, 1.0f) : 0.0f;
					t = (b * s + f) / e;
					if (t < 0.0f) { t = 0.0f; s = std::clamp(-c / a, 0.0f, 1.0f); }
					else if (t > 1.0f) { t = 1.0f; s = std::clamp((b - c) / a, 0.0f, 1.0f); }
				}
			}
			c1 = p1 + d1 * s;
			c2 = p2 + d2 * t;
		}

		// Up to 4 points of a larger set: the deepest, the farthest from it, then the widest spread.
		void ReduceTo4(const glm::vec3* points, const float* depths, int count, Contact& contact)
		{
			if (count <= 4)
			{
				for (int i = 0; i < count; ++i) AddPoint(contact, points[i], depths[i]);
				return;
			}
			int chosen[4] = { 0, 0, 0, 0 };
			for (int i = 1; i < count; ++i) if (depths[i] > depths[chosen[0]]) chosen[0] = i;
			float best = -1.0f;
			for (int i = 0; i < count; ++i)
			{
				const float d = glm::length(points[i] - points[chosen[0]]);
				if (d > best) { best = d; chosen[1] = i; }
			}
			const glm::vec3 edge = points[chosen[1]] - points[chosen[0]];
			best = -1.0f;
			glm::vec3 side(0.0f);
			for (int i = 0; i < count; ++i)
			{
				const glm::vec3 c = glm::cross(edge, points[i] - points[chosen[0]]);
				if (glm::length(c) > best) { best = glm::length(c); chosen[2] = i; side = c; }
			}
			best = -1.0f;
			for (int i = 0; i < count; ++i)
			{
				// The other side of the first edge, as far as possible.
				const float d = -glm::dot(glm::cross(edge, points[i] - points[chosen[0]]), side);
				if (d > best) { best = d; chosen[3] = i; }
			}
			for (int k = 0; k < 4; ++k)
			{
				bool repeated = false;
				for (int m = 0; m < k; ++m) repeated |= chosen[m] == chosen[k];
				if (!repeated) AddPoint(contact, points[chosen[k]], depths[chosen[k]]);
			}
		}

		bool BoxBox(const Shape& a, const Shape& b, Contact& contact)
		{
			const glm::vec3 d = b.Center - a.Center;
			float best = FLT_MAX;
			float bestOverlap = 0.0f;
			glm::vec3 bestAxis(0.0f, 1.0f, 0.0f);
			int bestKind = 0;   // 0: face of A, 1: face of B, 2: edge of A x edge of B
			int bestI = 0, bestJ = 0;

			auto test = [&](glm::vec3 axis, int kind, int i, int j) -> bool
			{
				const float length = glm::length(axis);
				if (length < 1e-5f) return true;   // parallel edges: no separating axis here
				axis /= length;
				const float ra = a.HalfExtents.x * std::abs(glm::dot(a.Axes[0], axis)) + a.HalfExtents.y * std::abs(glm::dot(a.Axes[1], axis)) +
					a.HalfExtents.z * std::abs(glm::dot(a.Axes[2], axis));
				const float rb = b.HalfExtents.x * std::abs(glm::dot(b.Axes[0], axis)) + b.HalfExtents.y * std::abs(glm::dot(b.Axes[1], axis)) +
					b.HalfExtents.z * std::abs(glm::dot(b.Axes[2], axis));
				const float distance = glm::dot(d, axis);
				const float overlap = ra + rb - std::abs(distance);
				if (overlap < 0.0f) return false;
				const float biased = kind < 2 ? overlap : overlap * 1.05f + 1e-3f;   // faces win ties: steadier contacts
				if (biased < best)
				{
					best = biased;
					bestOverlap = overlap;
					bestAxis = distance < 0.0f ? -axis : axis;
					bestKind = kind;
					bestI = i;
					bestJ = j;
				}
				return true;
			};

			for (int i = 0; i < 3; ++i) if (!test(a.Axes[i], 0, i, 0)) return false;
			for (int i = 0; i < 3; ++i) if (!test(b.Axes[i], 1, i, 0)) return false;
			for (int i = 0; i < 3; ++i)
			{
				for (int j = 0; j < 3; ++j)
				{
					if (!test(glm::cross(a.Axes[i], b.Axes[j]), 2, i, j)) return false;
				}
			}

			contact.Normal = bestAxis;
			contact.Count = 0;

			if (bestKind == 2)
			{
				// Edge against edge: one point between the two closest edges.
				auto supportEdge = [](const Shape& box, int axis, const glm::vec3& direction, glm::vec3& p, glm::vec3& q)
				{
					glm::vec3 center = box.Center;
					for (int k = 0; k < 3; ++k)
					{
						if (k == axis) continue;
						center += box.Axes[k] * (glm::dot(box.Axes[k], direction) > 0.0f ? box.HalfExtents[k] : -box.HalfExtents[k]);
					}
					p = center - box.Axes[axis] * box.HalfExtents[axis];
					q = center + box.Axes[axis] * box.HalfExtents[axis];
				};
				glm::vec3 p1, q1, p2, q2, c1, c2;
				supportEdge(a, bestI, bestAxis, p1, q1);
				supportEdge(b, bestJ, -bestAxis, p2, q2);
				ClosestPoints(p1, q1, p2, q2, c1, c2);
				AddPoint(contact, (c1 + c2) * 0.5f, bestOverlap);
				Finish(contact);
				return true;
			}

			// A face against a face: the incident face clipped by the reference face's sides.
			const Shape& ref = bestKind == 0 ? a : b;
			const Shape& inc = bestKind == 0 ? b : a;
			const glm::vec3 refNormal = bestKind == 0 ? bestAxis : -bestAxis;   // out of the reference face, towards the other box
			const int k = bestI;
			const int u = (k + 1) % 3, v = (k + 2) % 3;
			const glm::vec3 faceCenter = ref.Center + refNormal * ref.HalfExtents[k];

			int m = 0;
			float most = -1.0f;
			for (int i = 0; i < 3; ++i)
			{
				const float alignment = std::abs(glm::dot(inc.Axes[i], refNormal));
				if (alignment > most) { most = alignment; m = i; }
			}
			const glm::vec3 incNormal = inc.Axes[m] * (glm::dot(inc.Axes[m], refNormal) > 0.0f ? -1.0f : 1.0f);
			const glm::vec3 incCenter = inc.Center + incNormal * inc.HalfExtents[m];
			const int iu = (m + 1) % 3, iv = (m + 2) % 3;
			const glm::vec3 eu = inc.Axes[iu] * inc.HalfExtents[iu];
			const glm::vec3 ev = inc.Axes[iv] * inc.HalfExtents[iv];

			glm::vec3 polygon[16] = { incCenter + eu + ev, incCenter - eu + ev, incCenter - eu - ev, incCenter + eu - ev };
			glm::vec3 scratch[16];
			int count = 4;
			const glm::vec3 sides[4] = { ref.Axes[u], -ref.Axes[u], ref.Axes[v], -ref.Axes[v] };
			const float limits[4] = { ref.HalfExtents[u], ref.HalfExtents[u], ref.HalfExtents[v], ref.HalfExtents[v] };
			for (int s = 0; s < 4 && count > 0; ++s)
			{
				count = ClipPolygon(polygon, count, sides[s], glm::dot(faceCenter, sides[s]) + limits[s], scratch);
				std::copy(scratch, scratch + count, polygon);
			}

			glm::vec3 points[16];
			float depths[16];
			int kept = 0;
			for (int i = 0; i < count; ++i)
			{
				const float separation = glm::dot(polygon[i] - faceCenter, refNormal);
				// Just in front of the reference face still counts (speculative): faces resting on each
				// other keep all their corners whatever the rounding, so the push stays even (no spin).
				if (separation > kSpeculative) continue;
				points[kept] = polygon[i] - refNormal * (separation * 0.5f);   // half-way between the surfaces
				depths[kept] = -separation;
				++kept;
			}
			if (kept == 0)
			{
				// Rounding: the SAT says they overlap; fall back to one point.
				AddPoint(contact, faceCenter, bestOverlap);
			}
			else
			{
				ReduceTo4(points, depths, kept, contact);
			}
			Finish(contact);
			return true;
		}

		bool SphereSphere(const Shape& a, const Shape& b, Contact& contact)
		{
			const glm::vec3 d = b.Center - a.Center;
			const float distance = glm::length(d);
			const float overlap = a.Radius + b.Radius - distance;
			if (overlap < 0.0f) return false;
			contact.Normal = distance > 1e-6f ? d / distance : glm::vec3(0.0f, 1.0f, 0.0f);
			contact.Count = 0;
			AddPoint(contact, a.Center + contact.Normal * (a.Radius - overlap * 0.5f), overlap);
			Finish(contact);
			return true;
		}

		// Normal from the box to the sphere.
		bool BoxSphere(const Shape& box, const Shape& sphere, Contact& contact)
		{
			const glm::mat3 toLocal = glm::transpose(box.Axes);
			const glm::vec3 local = toLocal * (sphere.Center - box.Center);
			const glm::vec3 clamped = glm::clamp(local, -box.HalfExtents, box.HalfExtents);
			const glm::vec3 diff = local - clamped;
			const float distance2 = glm::dot(diff, diff);

			float depth = 0.0f;
			if (distance2 > 1e-12f)
			{
				if (distance2 > sphere.Radius * sphere.Radius) return false;
				const float distance = std::sqrt(distance2);
				contact.Normal = box.Axes * (diff / distance);
				depth = sphere.Radius - distance;
			}
			else
			{
				// The centre is inside the box: out through the nearest face.
				int axis = 0;
				float nearest = FLT_MAX;
				for (int i = 0; i < 3; ++i)
				{
					const float gap = box.HalfExtents[i] - std::abs(local[i]);
					if (gap < nearest) { nearest = gap; axis = i; }
				}
				const float side = local[axis] < 0.0f ? -1.0f : 1.0f;
				contact.Normal = box.Axes[axis] * side;
				depth = sphere.Radius + nearest;
			}
			contact.Count = 0;
			AddPoint(contact, box.Center + box.Axes * clamped, depth);
			Finish(contact);
			return true;
		}

		glm::vec3 ClosestOnSegment(const glm::vec3& a, const glm::vec3& b, const glm::vec3& p)
		{
			const glm::vec3 ab = b - a;
			const float length2 = glm::dot(ab, ab);
			const float t = length2 > 1e-12f ? std::clamp(glm::dot(p - a, ab) / length2, 0.0f, 1.0f) : 0.0f;
			return a + ab * t;
		}

		Shape SphereAt(const Shape& capsule, const glm::vec3& center)
		{
			Shape sphere;
			sphere.Type = Shape::Kind::Sphere;
			sphere.Owner = capsule.Owner;
			sphere.Center = center;
			sphere.Radius = capsule.Radius;
			sphere.IsTrigger = capsule.IsTrigger;
			return sphere;
		}

		// Capsule against sphere / capsule: their closest points as two spheres.
		bool CapsuleSphere(const Shape& capsule, const Shape& sphere, Contact& contact)
		{
			return SphereSphere(SphereAt(capsule, ClosestOnSegment(capsule.SegmentA(), capsule.SegmentB(), sphere.Center)), sphere, contact);
		}

		bool CapsuleCapsule(const Shape& a, const Shape& b, Contact& contact)
		{
			glm::vec3 ca, cb;
			ClosestPoints(a.SegmentA(), a.SegmentB(), b.SegmentA(), b.SegmentB(), ca, cb);
			if (!SphereSphere(SphereAt(a, ca), SphereAt(b, cb), contact)) return false;
			// Lying side by side: also their ends, so they rest on a line, not a point.
			const glm::vec3 ends[2][2] = { { a.SegmentA(), a.SegmentB() }, { b.SegmentA(), b.SegmentB() } };
			for (int i = 0; i < 2 && contact.Count < 4; ++i)
			{
				Contact extra;
				const glm::vec3 onB = ClosestOnSegment(b.SegmentA(), b.SegmentB(), ends[0][i]);
				if (glm::length(ends[0][i] - ca) > 1e-3f && SphereSphere(SphereAt(a, ends[0][i]), SphereAt(b, onB), extra) && glm::dot(extra.Normal, contact.Normal) > 0.95f)
				{
					AddPoint(contact, extra.Points[0], extra.Depths[0]);
				}
			}
			Finish(contact);
			return true;
		}

		// Capsule against box: the end spheres touching the box (a lying capsule rests on two points),
		// else the segment's closest point to the box.
		bool BoxCapsule(const Shape& box, const Shape& capsule, Contact& contact)
		{
			Contact best;
			bool any = false;
			contact.Count = 0;
			auto consider = [&](const glm::vec3& center)
			{
				Contact c;
				if (!BoxSphere(box, SphereAt(capsule, center), c)) return;
				if (!any || c.Depth > best.Depth) best = c;
				if (!any) contact.Normal = c.Normal;
				any = true;
				if (glm::dot(c.Normal, contact.Normal) > 0.9f) AddPoint(contact, c.Points[0], c.Depths[0]);
			};
			consider(capsule.SegmentA());
			consider(capsule.SegmentB());
			if (contact.Count == 0)
			{
				// Neither end touches: the segment's point closest to the box (alternating projections).
				glm::vec3 p = capsule.Center;
				const glm::mat3 toLocal = glm::transpose(box.Axes);
				for (int i = 0; i < 8; ++i)
				{
					const glm::vec3 local = glm::clamp(toLocal * (p - box.Center), -box.HalfExtents, box.HalfExtents);
					p = ClosestOnSegment(capsule.SegmentA(), capsule.SegmentB(), box.Center + box.Axes * local);
				}
				consider(p);
			}
			if (!any || contact.Count == 0) return false;
			contact.Normal = best.Normal;
			Finish(contact);
			return true;
		}

		struct Body
		{
			Entity Owner;
			RigidbodyComponent* Rigidbody = nullptr;   // null: a static collider
			bool Moves = false;                        // dynamic or kinematic
			float InverseMass = 0.0f;
			glm::vec3 InverseInertiaLocal = glm::vec3(0.0f);
			glm::mat3 InverseInertia = glm::mat3(0.0f);   // world space
			glm::vec3 Position = glm::vec3(0.0f);         // centre of rotation: the entity's origin
			glm::quat Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
			float Restitution = 0.0f;
			float Friction = 0.5f;
			// Asleep: it acts like a static body (its real mass kept to wake up with).
			bool Sleeping = false;
			bool Woke = false;                            // woken this step (its rest time starts over)
			float StartSpeed = 0.0f;                      // fastest of its speeds before this step's forces
			float AwakeInverseMass = 0.0f;
			glm::mat3 AwakeInverseInertia = glm::mat3(0.0f);
			bool AwakeMoves = false;
		};

		void Sleep(Body& body)
		{
			body.Sleeping = true;
			body.AwakeInverseMass = body.InverseMass;
			body.AwakeInverseInertia = body.InverseInertia;
			body.AwakeMoves = body.Moves;
			body.InverseMass = 0.0f;
			body.InverseInertia = glm::mat3(0.0f);
			body.Moves = false;
		}

		glm::vec3 LinearOf(const Body& body) { return body.Rigidbody && body.Moves ? body.Rigidbody->Velocity : glm::vec3(0.0f); }
		glm::vec3 AngularOf(const Body& body) { return body.Rigidbody && body.Moves ? body.Rigidbody->AngularVelocity : glm::vec3(0.0f); }

		glm::vec3 PointVelocity(const Body& body, const glm::vec3& r)
		{
			return LinearOf(body) + glm::cross(AngularOf(body), r);
		}

		void ApplyImpulse(Body& body, const glm::vec3& r, const glm::vec3& impulse)
		{
			if (body.InverseMass <= 0.0f) return;   // static, kinematic
			body.Rigidbody->Velocity += impulse * body.InverseMass;
			body.Rigidbody->AngularVelocity += body.InverseInertia * glm::cross(r, impulse);
		}

		void ApplyAngularImpulse(Body& body, const glm::vec3& impulse)
		{
			if (body.InverseMass <= 0.0f) return;
			body.Rigidbody->AngularVelocity += body.InverseInertia * impulse;
		}

		float AngularMass(const Body& a, const Body& b, const glm::vec3& direction)
		{
			const float k = glm::dot(direction, a.InverseInertia * direction) + glm::dot(direction, b.InverseInertia * direction);
			return k > 1e-9f ? 1.0f / k : 0.0f;
		}

		void TangentBasis(const glm::vec3& n, glm::vec3& t1, glm::vec3& t2)
		{
			t1 = std::abs(n.x) > 0.57f ? glm::vec3(n.y, -n.x, 0.0f) : glm::vec3(0.0f, n.z, -n.y);
			t1 = glm::normalize(t1);
			t2 = glm::cross(n, t1);
		}

		// A short list kept inline (a contact has at most 4 points): no heap allocation per contact.
		template<typename T, size_t N>
		struct InlineList
		{
			T Items[N];
			size_t Count = 0;
			void push_back(const T& item) { if (Count < N) Items[Count++] = item; }
			size_t size() const { return Count; }
			bool empty() const { return Count == 0; }
			T& operator[](size_t i) { return Items[i]; }
			const T& operator[](size_t i) const { return Items[i]; }
			T* begin() { return Items; }
			T* end() { return Items + Count; }
			const T* begin() const { return Items; }
			const T* end() const { return Items + Count; }
		};

		struct PointConstraint
		{
			glm::vec3 Point;
			glm::vec3 RA, RB;
			float Depth = 0.0f;
			float MassNormal = 0.0f, MassT1 = 0.0f, MassT2 = 0.0f;
			float Bounce = 0.0f;
			float Normal = 0.0f, Tangent1 = 0.0f, Tangent2 = 0.0f;   // accumulated impulses
			// Solver, constant over a step: the lever arms crossed with the normal, and the turn a
			// unit push gives each body (inverse inertia times them).
			glm::vec3 CrossA = glm::vec3(0.0f), CrossB = glm::vec3(0.0f);
			glm::vec3 TurnA = glm::vec3(0.0f), TurnB = glm::vec3(0.0f);
		};

		struct ContactConstraint
		{
			int A = 0, B = 0;
			glm::vec3 Normal, T1, T2;
			float Friction = 0.5f;
			float Depth = 0.0f;
			InlineList<PointConstraint, 4> Points;
			uint64 KeyA = 0, KeyB = 0;   // the pair, ordered like the cache
			// Friction for the whole manifold at its centre (per-point friction solved one point
			// after another pushes stacks sideways): two directions and a twist around the normal.
			glm::vec3 Centre, CentreA, CentreB;
			float MassT1 = 0.0f, MassT2 = 0.0f, MassTwist = 0.0f;
			float TwistRadius = 0.0f;
			float FrictionT1 = 0.0f, FrictionT2 = 0.0f, FrictionTwist = 0.0f;   // accumulated
			float RollingArm = 0.0f;                 // round shapes: rolling resistance x radius (0: none)
			float Rolling1 = 0.0f, Rolling2 = 0.0f;  // accumulated
			// Solver, constant over a step (see PointConstraint): friction directions at the centre,
			// the twist and rolling axes.
			glm::vec3 CrossA1, CrossB1, TurnA1, TurnB1, CrossA2, CrossB2, TurnA2, TurnB2;
			glm::vec3 TwistA, TwistB, RollA1, RollB1, RollA2, RollB2;
			float MassRoll1 = 0.0f, MassRoll2 = 0.0f;
		};

		float EffectiveMass(const Body& a, const Body& b, const glm::vec3& ra, const glm::vec3& rb, const glm::vec3& direction)
		{
			const glm::vec3 ca = glm::cross(ra, direction), cb = glm::cross(rb, direction);
			const float k = a.InverseMass + b.InverseMass + glm::dot(ca, a.InverseInertia * ca) + glm::dot(cb, b.InverseInertia * cb);
			return k > 1e-9f ? 1.0f / k : 0.0f;
		}

		// What the velocity solver needs of a body, packed together (its iterations touch nothing
		// else): read from the rigidbodies before, written back after. A body that does not move,
		// or sleeps, has zero velocities here (like LinearOf / AngularOf).
		struct SolverBody
		{
			glm::vec3 V = glm::vec3(0.0f);
			glm::vec3 W = glm::vec3(0.0f);
			glm::mat3 InverseInertia = glm::mat3(0.0f);
			float InverseMass = 0.0f;
		};
		glm::vec3 AngularOf(const SolverBody& body) { return body.W; }
		glm::vec3 PointVelocity(const SolverBody& body, const glm::vec3& r) { return body.V + glm::cross(body.W, r); }
		void ApplyImpulse(SolverBody& body, const glm::vec3& r, const glm::vec3& impulse)
		{
			if (body.InverseMass <= 0.0f) return;
			body.V += impulse * body.InverseMass;
			body.W += body.InverseInertia * glm::cross(r, impulse);
		}
		void ApplyAngularImpulse(SolverBody& body, const glm::vec3& impulse)
		{
			if (body.InverseMass <= 0.0f) return;
			body.W += body.InverseInertia * impulse;
		}
		float AngularMass(const SolverBody& a, const SolverBody& b, const glm::vec3& direction)
		{
			const float k = glm::dot(direction, a.InverseInertia * direction) + glm::dot(direction, b.InverseInertia * direction);
			return k > 1e-9f ? 1.0f / k : 0.0f;
		}
		float EffectiveMass(const SolverBody& a, const SolverBody& b, const glm::vec3& ra, const glm::vec3& rb, const glm::vec3& direction)
		{
			const glm::vec3 ca = glm::cross(ra, direction), cb = glm::cross(rb, direction);
			const float k = a.InverseMass + b.InverseMass + glm::dot(ca, a.InverseInertia * ca) + glm::dot(cb, b.InverseInertia * cb);
			return k > 1e-9f ? 1.0f / k : 0.0f;
		}
	}

	glm::vec3 Shape::BoundsMin() const
	{
		if (Type == Kind::Sphere) return Center - glm::vec3(Radius);
		if (Type == Kind::Capsule) return glm::min(SegmentA(), SegmentB()) - glm::vec3(Radius);
		return Center - Abs(Axes) * HalfExtents;
	}

	glm::vec3 Shape::BoundsMax() const
	{
		if (Type == Kind::Sphere) return Center + glm::vec3(Radius);
		if (Type == Kind::Capsule) return glm::max(SegmentA(), SegmentB()) + glm::vec3(Radius);
		return Center + Abs(Axes) * HalfExtents;
	}

	std::vector<Shape> GetShapes(Scene& scene, Entity entity)
	{
		Shape out[4];
		const int count = GetShapes(scene, entity, out);
		return std::vector<Shape>(out, out + count);
	}

	int GetShapes(Scene& scene, Entity entity, Shape (&out)[4])
	{
		int count = 0;
		auto* box = entity.TryGetComponent<BoxColliderComponent>();
		auto* sphere = entity.TryGetComponent<SphereColliderComponent>();
		auto* capsule = entity.TryGetComponent<CapsuleColliderComponent>();
		auto* character = entity.TryGetComponent<CharacterControllerComponent>();
		auto* terrain = entity.TryGetComponent<TerrainComponent>();
		if (terrain && !terrain->Collides) terrain = nullptr;
		const TriangleMesh* triangles = nullptr;
		auto* meshCollider = entity.TryGetComponent<MeshColliderComponent>();
		if (meshCollider)
		{
			if (auto* renderer = entity.TryGetComponent<MeshRendererComponent>(); renderer && renderer->MeshAsset) triangles = renderer->MeshAsset->GetTriangles();
		}
		if (!box && !sphere && !capsule && !character && !terrain && !triangles) return 0;

		const glm::mat4 world = scene.GetWorldMatrix(entity);
		glm::vec3 scale;
		glm::mat3 axes;
		for (int i = 0; i < 3; ++i)
		{
			const glm::vec3 column(world[i]);
			scale[i] = glm::length(column);
			axes[i] = scale[i] > 1e-6f ? column / scale[i] : glm::vec3(i == 0, i == 1, i == 2);
		}

		if (box)
		{
			Shape shape;
			shape.Type = Shape::Kind::Box;
			shape.Owner = entity;
			shape.Center = glm::vec3(world * glm::vec4(box->Offset, 1.0f));
			shape.Axes = axes;
			shape.HalfExtents = glm::abs(box->Size) * 0.5f * scale;
			shape.IsTrigger = box->IsTrigger;
			out[count++] = shape;
		}
		if (sphere)
		{
			Shape shape;
			shape.Type = Shape::Kind::Sphere;
			shape.Owner = entity;
			shape.Center = glm::vec3(world * glm::vec4(sphere->Offset, 1.0f));
			shape.Axes = axes;
			shape.Radius = std::abs(sphere->Radius) * std::max({ scale.x, scale.y, scale.z });
			shape.IsTrigger = sphere->IsTrigger;
			out[count++] = shape;
		}
		if (capsule)
		{
			Shape shape;
			shape.Type = Shape::Kind::Capsule;
			shape.Owner = entity;
			shape.Center = glm::vec3(world * glm::vec4(capsule->Offset, 1.0f));
			shape.Axes = axes;
			shape.Radius = std::abs(capsule->Radius) * std::max(scale.x, scale.z);
			shape.HalfSegment = std::max(std::abs(capsule->Height) * scale.y * 0.5f - shape.Radius, 0.0f);
			shape.IsTrigger = capsule->IsTrigger;
			out[count++] = shape;
		}
		if (character)
		{
			// Always upright and unscaled (a character does not tip over).
			Shape shape;
			shape.Type = Shape::Kind::Capsule;
			shape.Owner = entity;
			shape.Center = glm::vec3(world[3]) + character->Offset;
			shape.Axes = glm::mat3(1.0f);
			shape.Radius = std::max(character->Radius, 0.01f);
			shape.HalfSegment = std::max(character->Height * 0.5f - shape.Radius, 0.0f);
			out[count++] = shape;
		}
		if (triangles && count < 4 && std::min({ scale.x, scale.y, scale.z }) > 1e-5f)
		{
			Shape shape;
			const auto* body = entity.TryGetComponent<RigidbodyComponent>();
			const bool moving = body && body->Type == BodyType::Dynamic;
			const ConvexHull* hull = moving || meshCollider->Convex ? ConvexHull::Of(*triangles) : nullptr;
			if (hull)
			{
				shape.Type = Shape::Kind::Convex;
				shape.Owner = entity;
				shape.Hull = hull;
				shape.Center = glm::vec3(world * glm::vec4(hull->Offset, 1.0f));
				shape.Axes = axes;
				shape.Scale = scale;
				shape.HalfExtents = glm::max(hull->HalfExtents * scale, glm::vec3(0.005f));
				out[count++] = shape;
				return count;   // (hull: no other shape after it, as the mesh's box before)
			}
			shape.Type = moving ? Shape::Kind::Box : Shape::Kind::Mesh;
			shape.Owner = entity;
			shape.Center = glm::vec3(world * glm::vec4((triangles->GetMin() + triangles->GetMax()) * 0.5f, 1.0f));
			shape.Axes = axes;
			shape.HalfExtents = (triangles->GetMax() - triangles->GetMin()) * 0.5f * scale;
			if (shape.Type == Shape::Kind::Box) shape.HalfExtents = glm::max(shape.HalfExtents, glm::vec3(0.005f));
			else shape.Triangles = triangles;
			shape.Scale = scale;
			shape.DoubleSided = meshCollider->DoubleSided;
			out[count++] = shape;
		}
		if (terrain && count < 4)
		{
			// Its box: the grid from height 0 to Height (rotated with the entity, not scaled).
			Shape shape;
			shape.Type = Shape::Kind::Terrain;
			shape.Owner = entity;
			shape.Axes = axes;
			const float half = std::max(terrain->Size, 0.01f) * 0.5f;
			const float height = std::max(terrain->Height, 0.0f);
			shape.HalfExtents = glm::vec3(half, height * 0.5f + 0.01f, half);
			shape.Center = glm::vec3(world[3]) + axes[1] * (height * 0.5f);
			shape.Terrain = terrain;
			out[count++] = shape;

			// Its solid plants, all in one shape.
			auto* foliage = entity.TryGetComponent<FoliageComponent>();
			const FoliageColliders* plants = foliage ? Foliage::GetColliders(*terrain, *foliage) : nullptr;
			if (plants && !plants->Capsules.empty() && count < 4)
			{
				Shape trees;
				trees.Type = Shape::Kind::Foliage;
				trees.Owner = entity;
				trees.Axes = axes;
				trees.HalfExtents = (plants->Max - plants->Min) * 0.5f;
				trees.Center = glm::vec3(world[3]) + axes * ((plants->Min + plants->Max) * 0.5f);
				trees.Foliage = plants;
				out[count++] = trees;
			}
		}
		return count;
	}

	// ---- Convex hulls ----
	namespace
	{
		// A polytope in the world: a convex hull (or a box, as the unit cube) placed and scaled.
		struct Polytope
		{
			static constexpr size_t kMost = 72;
			const ConvexHull* Hull = nullptr;
			glm::vec3 Center = glm::vec3(0.0f);
			glm::vec3 Points[kMost];
			glm::vec3 Normals[2 * kMost];
			float Distances[2 * kMost];
			size_t PointCount = 0, FaceCount = 0;

			explicit Polytope(const Shape& shape)
			{
				const bool box = shape.Type == Shape::Kind::Box;
				Hull = box ? &ConvexHull::Cube() : shape.Hull;
				Center = shape.Center;
				const glm::vec3 scale = box ? shape.HalfExtents * 2.0f : shape.Scale;
				PointCount = std::min(Hull->Points.size(), kMost);
				for (size_t i = 0; i < PointCount; ++i) Points[i] = shape.Center + shape.Axes * (Hull->Points[i] * scale);
				// Normals of a scaled solid: through the inverse scale.
				FaceCount = std::min(Hull->Faces.size(), 2 * kMost);
				for (size_t f = 0; f < FaceCount; ++f)
				{
					const ConvexHull::Face& face = Hull->Faces[f];
					Normals[f] = glm::normalize(shape.Axes * (face.Normal / glm::max(scale, glm::vec3(1e-6f))));
					Distances[f] = glm::dot(Normals[f], Points[Hull->FaceIndices[face.First]]);
				}
			}
			const glm::vec3& Corner(const ConvexHull::Face& face, uint32 k) const { return Points[Hull->FaceIndices[face.First + k % face.Count]]; }
			glm::vec3 Support(const glm::vec3& direction) const
			{
				size_t best = 0;
				float most = -FLT_MAX;
				for (size_t i = 0; i < PointCount; ++i) if (const float d = glm::dot(Points[i], direction); d > most) { most = d; best = i; }
				return Points[best];
			}
			// How far in front of its faces a point is (< 0: inside), and the face it is the most in front of.
			float Outside(const glm::vec3& p, size_t& face) const
			{
				float most = -FLT_MAX;
				for (size_t f = 0; f < FaceCount; ++f) if (const float d = glm::dot(Normals[f], p) - Distances[f]; d > most) { most = d; face = f; }
				return most;
			}
			// The nearest point of the solid; returns the signed distance (< 0: inside, how deep) and the
			// way out (outward).
			float Nearest(const glm::vec3& p, glm::vec3& nearest, glm::vec3& outward) const
			{
				size_t face = 0;
				const float outside = Outside(p, face);
				if (outside <= 0.0f)
				{
					outward = Normals[face];
					nearest = p - outward * outside;
					return outside;
				}
				float best = FLT_MAX;
				for (size_t f = 0; f < FaceCount; ++f)
				{
					if (glm::dot(Normals[f], p) - Distances[f] <= 0.0f) continue;   // behind it: not the nearest
					const ConvexHull::Face& hf = Hull->Faces[f];
					// On the face if its foot is inside every side, else on its sides.
					const glm::vec3 foot = p - Normals[f] * (glm::dot(Normals[f], p) - Distances[f]);
					bool inside = true;
					for (uint32 k = 0; k < hf.Count && inside; ++k) inside = glm::dot(glm::cross(Corner(hf, k + 1) - Corner(hf, k), foot - Corner(hf, k)), Normals[f]) >= 0.0f;
					if (inside)
					{
						const float d = glm::length(p - foot);
						if (d < best) { best = d; nearest = foot; }
						continue;
					}
					for (uint32 k = 0; k < hf.Count; ++k)
					{
						const glm::vec3 q = ClosestOnSegment(Corner(hf, k), Corner(hf, k + 1), p);
						const float d = glm::length(p - q);
						if (d < best) { best = d; nearest = q; }
					}
				}
				outward = best > 1e-7f ? (p - nearest) / best : Normals[face];
				return best;
			}
		};

		// Two polytopes (convex hulls, boxes): the axis they overlap least along, among both's faces and
		// the pairs of edges that make a face of their Minkowski difference (Gregorius). Face contacts are
		// clipped (up to 4 points: they rest steadily), edge contacts are one point. Normal: from a to b.
		bool PolytopePolytope(const Shape& sa, const Shape& sb, Contact& contact)
		{
			const Polytope a(sa), b(sb);
			auto faceQuery = [](const Polytope& p, const Polytope& q, size_t& face)
			{
				float most = -FLT_MAX;
				for (size_t f = 0; f < p.FaceCount; ++f)
				{
					const float separation = glm::dot(p.Normals[f], q.Support(-p.Normals[f])) - p.Distances[f];
					if (separation > most) { most = separation; face = f; }
				}
				return most;
			};
			size_t faceA = 0, faceB = 0;
			const float separationA = faceQuery(a, b, faceA);
			if (separationA > 0.0f) return false;
			const float separationB = faceQuery(b, a, faceB);
			if (separationB > 0.0f) return false;

			// Edge pairs.
			float edgeSeparation = -FLT_MAX;
			glm::vec3 edgeAxis(0.0f), edgeA0, edgeA1, edgeB0, edgeB1;
			for (const ConvexHull::Edge& ea : a.Hull->Edges)
			{
				if (ea.Left >= a.FaceCount || ea.Right >= a.FaceCount) continue;
				const glm::vec3 pa = a.Points[ea.A], qa = a.Points[ea.B];
				const glm::vec3 na1 = a.Normals[ea.Left], na2 = a.Normals[ea.Right];
				const glm::vec3 da = qa - pa;
				for (const ConvexHull::Edge& eb : b.Hull->Edges)
				{
					if (eb.Left >= b.FaceCount || eb.Right >= b.FaceCount) continue;
					const glm::vec3 nb1 = -b.Normals[eb.Left], nb2 = -b.Normals[eb.Right];
					// Do the arcs (na1, na2) and (nb1, nb2) cross on the Gauss map?
					const glm::vec3 bxa = glm::cross(na2, na1), dxc = glm::cross(nb2, nb1);
					const float cba = glm::dot(nb1, bxa), dba = glm::dot(nb2, bxa), adc = glm::dot(na1, dxc), bdc = glm::dot(na2, dxc);
					if (!(cba * dba < 0.0f && adc * bdc < 0.0f && cba * bdc > 0.0f)) continue;
					const glm::vec3 pb = b.Points[eb.A], qb = b.Points[eb.B];
					glm::vec3 axis = glm::cross(da, qb - pb);
					const float length = glm::length(axis);
					if (length < 1e-5f * glm::length(da) * glm::length(qb - pb)) continue;   // parallel
					axis /= length;
					if (glm::dot(axis, pa - a.Center) < 0.0f) axis = -axis;   // out of a
					const float separation = glm::dot(axis, pb - pa);
					if (separation > 0.0f) return false;
					if (separation > edgeSeparation) { edgeSeparation = separation; edgeAxis = axis; edgeA0 = pa; edgeA1 = qa; edgeB0 = pb; edgeB1 = qb; }
				}
			}

			contact = Contact{};
			const float faceSeparation = std::max(separationA, separationB);
			if (edgeSeparation > faceSeparation * 0.95f + 1e-3f)   // (faces win ties: steadier)
			{
				glm::vec3 ca, cb;
				ClosestPoints(edgeA0, edgeA1, edgeB0, edgeB1, ca, cb);
				contact.Normal = edgeAxis;
				AddPoint(contact, (ca + cb) * 0.5f, -edgeSeparation);
				Finish(contact);
				return true;
			}

			// The face of one, and the face of the other most against it.
			const bool onA = separationA >= separationB - 1e-4f;
			const Polytope& reference = onA ? a : b;
			const Polytope& incident = onA ? b : a;
			const size_t refFace = onA ? faceA : faceB;
			const glm::vec3 refNormal = reference.Normals[refFace];
			size_t incFace = 0;
			float least = FLT_MAX;
			for (size_t f = 0; f < incident.FaceCount; ++f) if (const float d = glm::dot(incident.Normals[f], refNormal); d < least) { least = d; incFace = f; }

			// The incident face, cut by the sides of the reference face.
			glm::vec3 polygon[64], scratch[64];
			int count = 0;
			const ConvexHull::Face& inc = incident.Hull->Faces[incFace];
			for (uint32 k = 0; k < inc.Count && count < 64; ++k) polygon[count++] = incident.Corner(inc, k);
			const ConvexHull::Face& ref = reference.Hull->Faces[refFace];
			for (uint32 k = 0; k < ref.Count && count > 0; ++k)
			{
				const glm::vec3 p0 = reference.Corner(ref, k), p1 = reference.Corner(ref, k + 1);
				const glm::vec3 sideNormal = glm::normalize(glm::cross(p1 - p0, refNormal));   // out of the face, in its plane
				int kept = 0;
				for (int i = 0; i < count && kept < 63; ++i)
				{
					const glm::vec3& u = polygon[i];
					const glm::vec3& v = polygon[(i + 1) % count];
					const float du = glm::dot(u - p0, sideNormal), dv = glm::dot(v - p0, sideNormal);
					if (du <= 0.0f) scratch[kept++] = u;
					if ((du < 0.0f) != (dv < 0.0f) && kept < 63) scratch[kept++] = u + (v - u) * (du / (du - dv));
				}
				count = kept;
				std::copy(scratch, scratch + count, polygon);
			}
			glm::vec3 points[64];
			float depths[64];
			int kept = 0;
			const float refDistance = reference.Distances[refFace];
			for (int i = 0; i < count; ++i)
			{
				const float separation = glm::dot(refNormal, polygon[i]) - refDistance;
				if (separation > kSpeculative) continue;
				points[kept] = polygon[i] - refNormal * (separation * 0.5f);
				depths[kept++] = -separation;
			}
			contact.Normal = onA ? refNormal : -refNormal;
			if (kept == 0) AddPoint(contact, incident.Support(-refNormal), -faceSeparation);
			else ReduceTo4(points, depths, kept, contact);
			Finish(contact);
			return true;
		}

		// A sphere or a capsule (a ball swept along a segment) against a polytope: where the segment is
		// nearest the solid (signed distances are convex along it), and its ends when they touch too (a
		// capsule lying on it). Normal: from the polytope to the round shape.
		bool PolytopeRound(const Shape& solid, const Shape& round, Contact& contact)
		{
			const Polytope p(solid);
			const glm::vec3 a = round.Type == Shape::Kind::Capsule ? round.SegmentA() : round.Center;
			const glm::vec3 b = round.Type == Shape::Kind::Capsule ? round.SegmentB() : round.Center;
			auto distanceAt = [&](float t) { glm::vec3 q, n; return p.Nearest(glm::mix(a, b, t), q, n); };
			float lo = 0.0f, hi = 1.0f;
			if (glm::dot(b - a, b - a) > 1e-10f)
			{
				for (int i = 0; i < 28; ++i)
				{
					const float m1 = lo + (hi - lo) / 3.0f, m2 = hi - (hi - lo) / 3.0f;
					if (distanceAt(m1) < distanceAt(m2)) hi = m2; else lo = m1;
				}
			}
			const float t = (lo + hi) * 0.5f;
			glm::vec3 nearest, outward;
			const float distance = p.Nearest(glm::mix(a, b, t), nearest, outward);
			if (distance >= round.Radius) return false;
			contact = Contact{};
			contact.Normal = outward;
			AddPoint(contact, nearest, round.Radius - distance);
			for (const float end : { 0.0f, 1.0f })
			{
				if (std::abs(end - t) < 0.05f || a == b) continue;
				glm::vec3 q, n;
				const float d = p.Nearest(end == 0.0f ? a : b, q, n);
				if (d < round.Radius && glm::dot(n, outward) > 0.95f) AddPoint(contact, q, round.Radius - d);
			}
			Finish(contact);
			return true;
		}

		bool RaycastPolytope(const Shape& shape, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, float& distance, glm::vec3& normal)
		{
			// The ray between the planes of every face: it enters at the last one it crosses into.
			const Polytope p(shape);
			float enter = 0.0f, leave = maxDistance;
			size_t entered = SIZE_MAX;
			for (size_t f = 0; f < p.FaceCount; ++f)
			{
				const float facing = glm::dot(p.Normals[f], direction), gap = p.Distances[f] - glm::dot(p.Normals[f], origin);
				if (std::abs(facing) < 1e-9f)
				{
					if (gap < 0.0f) return false;   // outside this face, along it
					continue;
				}
				const float t = gap / facing;
				if (facing < 0.0f) { if (t > enter) { enter = t; entered = f; } }
				else leave = std::min(leave, t);
				if (enter > leave) return false;
			}
			if (entered == SIZE_MAX) return false;   // starts inside: no hit
			distance = enter;
			normal = p.Normals[entered];
			return true;
		}
	}

	// ---- Terrain contacts ----
	namespace
	{
		// A shape against a terrain, from points of the shape (a sphere: its centre; a capsule: points
		// along its segment; a box: its corners and edge middles) each with a radius: a point closer to
		// the surface than its radius (along the surface's normal there) touches. Normal: from the
		// terrain to the shape.
		bool CollideTerrain(const Shape& ground, const Shape& other, Contact& contact)
		{
			if (!ground.Terrain || other.Type == Shape::Kind::Terrain || other.Type == Shape::Kind::Foliage || other.Type == Shape::Kind::Mesh) return false;
			const TerrainComponent& terrain = *ground.Terrain;
			const glm::vec3 origin = ground.Center - ground.Axes[1] * (ground.HalfExtents.y - 0.01f);
			const glm::mat3 toLocal = glm::transpose(ground.Axes);

			glm::vec3 points[Polytope::kMost];
			float radius = 0.0f;
			int count = 0;
			if (other.Type == Shape::Kind::Convex && other.Hull)
			{
				const Polytope solid(other);
				for (size_t i = 0; i < solid.PointCount; ++i) points[count++] = solid.Points[i];
			}
			else if (other.Type == Shape::Kind::Sphere)
			{
				points[count++] = other.Center;
				radius = other.Radius;
			}
			else if (other.Type == Shape::Kind::Capsule)
			{
				radius = other.Radius;
				const int steps = std::clamp(static_cast<int>(std::ceil(2.0f * other.HalfSegment / std::max(other.Radius, 0.05f))) + 1, 2, 8);
				for (int i = 0; i < steps; ++i)
				{
					const float t = static_cast<float>(i) / static_cast<float>(steps - 1);
					points[count++] = glm::mix(other.SegmentA(), other.SegmentB(), t);
				}
			}
			else
			{
				// Corners first (a box resting flat keeps its four corners as contacts), then edge middles.
				for (int wanted = 3; wanted >= 2; --wanted)
					for (int x = -1; x <= 1; ++x)
						for (int y = -1; y <= 1; ++y)
							for (int z = -1; z <= 1; ++z)
							{
								if (std::abs(x) + std::abs(y) + std::abs(z) != wanted) continue;
								points[count++] = other.Center + other.Axes * (glm::vec3(float(x), float(y), float(z)) * other.HalfExtents);
							}
			}

			struct Hit { glm::vec3 Point; float Depth; glm::vec3 Normal; };
			Hit hits[Polytope::kMost];
			int hitCount = 0;
			for (int i = 0; i < count; ++i)
			{
				const glm::vec3 q = toLocal * (points[i] - origin);
				float h;
				glm::vec3 n;
				if (!Terrain::Sample(terrain, q.x, q.z, h, n)) continue;
				float gap = glm::dot(q - glm::vec3(q.x, h, q.z), n);
				if (radius > 0.0f)
				{
					// Round shapes: once more, under the point the surface is closest to.
					const glm::vec3 foot = q - n * gap;
					float h2;
					glm::vec3 n2;
					if (Terrain::Sample(terrain, foot.x, foot.z, h2, n2))
					{
						h = h2;
						n = n2;
						gap = glm::dot(q - glm::vec3(foot.x, h2, foot.z), n2);
					}
				}
				const float depth = radius - gap;
				if (depth <= 0.0f || gap < -std::max(radius, 0.5f) * 4.0f) continue;   // apart, or far under (fell through: let it be)
				const glm::vec3 worldNormal = ground.Axes * n;
				hits[hitCount++] = { points[i] - worldNormal * radius, depth, worldNormal };
			}
			if (hitCount == 0) return false;

			// The deepest points (up to 4), the normal weighted by depth.
			// (as deep within a millimetre: the earlier point first, so corners before edge middles)
			std::stable_sort(hits, hits + hitCount, [](const Hit& a, const Hit& b) { return std::lround(a.Depth * 1000.0f) > std::lround(b.Depth * 1000.0f); });
			glm::vec3 normal(0.0f);
			for (int i = 0; i < hitCount; ++i) normal += hits[i].Normal * hits[i].Depth;
			contact.Normal = glm::length(normal) > 1e-9f ? glm::normalize(normal) : hits[0].Normal;
			contact.Depth = hits[0].Depth;
			contact.Count = std::min(hitCount, 4);
			contact.Point = glm::vec3(0.0f);
			for (int i = 0; i < contact.Count; ++i)
			{
				contact.Points[static_cast<size_t>(i)] = hits[i].Point;
				contact.Depths[static_cast<size_t>(i)] = hits[i].Depth;
				contact.Point += hits[i].Point;
			}
			contact.Point /= float(contact.Count);
			return true;
		}
	}

	namespace
	{
		glm::vec3 FoliageOrigin(const Shape& trees)
		{
			return trees.Center - trees.Axes * ((trees.Foliage->Min + trees.Foliage->Max) * 0.5f);
		}

		// A plant's capsule as a shape in the world.
		Shape PlantShape(const Shape& trees, const glm::vec3& origin, const FoliageColliders::Capsule& capsule)
		{
			Shape shape;
			shape.Owner = trees.Owner;
			shape.Radius = capsule.Radius;
			const glm::vec3 a = origin + trees.Axes * capsule.A, b = origin + trees.Axes * capsule.B;
			shape.Center = (a + b) * 0.5f;
			const float length = glm::length(b - a);
			if (length < 1e-4f) { shape.Type = Shape::Kind::Sphere; return shape; }
			shape.Type = Shape::Kind::Capsule;
			shape.HalfSegment = length * 0.5f;
			const glm::vec3 up = (b - a) / length;
			const glm::vec3 side = glm::normalize(glm::cross(up, std::abs(up.x) < 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1)));
			shape.Axes = glm::mat3(side, up, glm::cross(side, up));
			return shape;
		}

		// The plant pushed into the deepest.
		bool CollideFoliage(const Shape& trees, const Shape& other, Contact& contact)
		{
			if (!trees.Foliage || other.Type == Shape::Kind::Terrain || other.Type == Shape::Kind::Foliage || other.Type == Shape::Kind::Mesh) return false;
			const glm::vec3 origin = FoliageOrigin(trees);
			// The other's box in terrain space.
			const glm::vec3 lo = other.BoundsMin(), hi = other.BoundsMax();
			const glm::vec3 center = glm::transpose(trees.Axes) * ((lo + hi) * 0.5f - origin);
			const glm::vec3 half = Abs(glm::transpose(trees.Axes)) * ((hi - lo) * 0.5f);
			bool hit = false;
			trees.Foliage->Near(center - half, center + half, [&](const FoliageColliders::Capsule& capsule)
			{
				Contact one;
				if (!Collide(PlantShape(trees, origin, capsule), other, one) || (hit && one.Depth <= contact.Depth)) return;
				contact = one;
				hit = true;
			});
			return hit;
		}

		bool RaycastFoliage(const Shape& trees, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, float& distance, glm::vec3& normal)
		{
			const FoliageColliders& plants = *trees.Foliage;
			const glm::vec3 base = FoliageOrigin(trees);
			const glm::mat3 toLocal = glm::transpose(trees.Axes);
			const glm::vec3 o = toLocal * (origin - base), d = toLocal * direction;
			float enter = 0.0f, leave = maxDistance;
			for (int a = 0; a < 3; ++a)
			{
				if (std::abs(d[a]) < 1e-9f)
				{
					if (o[a] < plants.Min[a] || o[a] > plants.Max[a]) return false;
					continue;
				}
				float t0 = (plants.Min[a] - o[a]) / d[a], t1 = (plants.Max[a] - o[a]) / d[a];
				if (t0 > t1) std::swap(t0, t1);
				enter = std::max(enter, t0);
				leave = std::min(leave, t1);
			}
			if (enter > leave) return false;

			// From cell to cell along the ray, stopping at the first one a hit is closer than its far side.
			const glm::vec3 start = o + d * enter;
			int x = plants.CellOf(start.x), z = plants.CellOf(start.z);
			const int stepX = d.x > 0.0f ? 1 : -1, stepZ = d.z > 0.0f ? 1 : -1;
			auto border = [&](int cell, int step, float from, float along)
			{
				if (std::abs(along) < 1e-9f) return FLT_MAX;
				return (-plants.Half + static_cast<float>(cell + (step > 0 ? 1 : 0)) * plants.Cell - from) / along;
			};
			bool hit = false;
			float best = maxDistance;
			for (int guard = 0; guard < plants.Cells * 2 + 2; ++guard)
			{
				plants.InCell(x, z, [&](const FoliageColliders::Capsule& capsule)
				{
					float t;
					glm::vec3 n;
					if (RaycastShape(PlantShape(trees, base, capsule), origin, direction, best, t, n) && t < best) { best = t; normal = n; hit = true; }
				});
				const float outX = border(x, stepX, o.x, d.x), outZ = border(z, stepZ, o.z, d.z);
				const float out = std::min(outX, outZ);
				if ((hit && best <= out) || out > leave) break;
				if (outX < outZ) x += stepX; else z += stepZ;
				if (x < 0 || z < 0 || x >= plants.Cells || z >= plants.Cells) break;
			}
			distance = best;
			return hit;
		}
	}

	bool Collide(const Shape& a, const Shape& b, Contact& contact)
	{
		using Kind = Shape::Kind;
		// Each pair has one routine; the other order flips the normal.
		auto flipped = [&](bool hit) { if (hit) contact.Normal = -contact.Normal; return hit; };
		if (a.Type == Kind::Foliage) return CollideFoliage(a, b, contact);
		if (b.Type == Kind::Foliage) return flipped(CollideFoliage(b, a, contact));
		if (a.Type == Kind::Terrain) return CollideTerrain(a, b, contact);
		if (b.Type == Kind::Terrain) return flipped(CollideTerrain(b, a, contact));
		if (a.Type == Kind::Mesh || b.Type == Kind::Mesh)
		{
			Contact all[4];
			if (CollideAll(a, b, all) == 0) return false;
			contact = all[0];
			return true;
		}
		if (a.Type == Kind::Convex || b.Type == Kind::Convex)
		{
			const bool polyA = a.Type == Kind::Convex || a.Type == Kind::Box, polyB = b.Type == Kind::Convex || b.Type == Kind::Box;
			if (polyA && polyB) return PolytopePolytope(a, b, contact);
			if (polyA) return PolytopeRound(a, b, contact);
			return flipped(PolytopeRound(b, a, contact));
		}
		if (a.Type == Kind::Box && b.Type == Kind::Box) return BoxBox(a, b, contact);
		if (a.Type == Kind::Sphere && b.Type == Kind::Sphere) return SphereSphere(a, b, contact);
		if (a.Type == Kind::Capsule && b.Type == Kind::Capsule) return CapsuleCapsule(a, b, contact);
		if (a.Type == Kind::Box && b.Type == Kind::Sphere) return BoxSphere(a, b, contact);
		if (a.Type == Kind::Sphere && b.Type == Kind::Box) return flipped(BoxSphere(b, a, contact));
		if (a.Type == Kind::Box && b.Type == Kind::Capsule) return BoxCapsule(a, b, contact);
		if (a.Type == Kind::Capsule && b.Type == Kind::Box) return flipped(BoxCapsule(b, a, contact));
		if (a.Type == Kind::Capsule && b.Type == Kind::Sphere) return CapsuleSphere(a, b, contact);
		return flipped(CapsuleSphere(b, a, contact));   // sphere, capsule
	}

	int CollideAll(const Shape& a, const Shape& b, Contact (&contacts)[4])
	{
		if (a.Type == Shape::Kind::Mesh) return CollideMesh(a, b, kSpeculative, contacts);
		if (b.Type == Shape::Kind::Mesh)
		{
			const int count = CollideMesh(b, a, kSpeculative, contacts);
			for (int i = 0; i < count; ++i) contacts[i].Normal = -contacts[i].Normal;
			return count;
		}
		return Collide(a, b, contacts[0]) ? 1 : 0;
	}

	bool RaycastShape(const Shape& shape, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, float& distance, glm::vec3& normal)
	{
		if (shape.Type == Shape::Kind::Mesh) return RaycastMesh(shape, origin, direction, maxDistance, distance, normal);
		if (shape.Type == Shape::Kind::Convex) return shape.Hull && RaycastPolytope(shape, origin, direction, maxDistance, distance, normal);
		if (shape.Type == Shape::Kind::Foliage) return shape.Foliage && RaycastFoliage(shape, origin, direction, maxDistance, distance, normal);
		if (shape.Type == Shape::Kind::Terrain)
		{
			if (!shape.Terrain) return false;
			const glm::vec3 terrainOrigin = shape.Center - shape.Axes[1] * (shape.HalfExtents.y - 0.01f);
			const glm::mat3 toLocal = glm::transpose(shape.Axes);
			glm::vec3 localNormal;
			if (!Terrain::Raycast(*shape.Terrain, toLocal * (origin - terrainOrigin), toLocal * direction, maxDistance, distance, localNormal)) return false;
			normal = shape.Axes * localNormal;
			return true;
		}
		if (shape.Type == Shape::Kind::Capsule)
		{
			// Ray against a capsule (cylinder body, then the round end it would hit).
			const glm::vec3 pa = shape.SegmentA(), pb = shape.SegmentB();
			const glm::vec3 ba = pb - pa, oa = origin - pa;
			const float baba = glm::dot(ba, ba), bard = glm::dot(ba, direction), baoa = glm::dot(ba, oa);
			const float rdoa = glm::dot(direction, oa), oaoa = glm::dot(oa, oa);
			const float r = shape.Radius;
			float t = -1.0f;
			if (baba < 1e-10f)
			{
				const float b = rdoa, c = oaoa - r * r, h = b * b - c;
				if (h >= 0.0f && c > 0.0f) t = -b - std::sqrt(h);
			}
			else
			{
				const float a = baba - bard * bard;
				const float b = baba * rdoa - baoa * bard;
				const float c = baba * oaoa - baoa * baoa - r * r * baba;
				const float h = b * b - a * c;
				if (h >= 0.0f && std::abs(a) > 1e-10f)
				{
					const float tc = (-b - std::sqrt(h)) / a;
					const float y = baoa + tc * bard;
					if (y > 0.0f && y < baba) t = tc;
					else
					{
						const glm::vec3 oc = y <= 0.0f ? oa : origin - pb;
						const float b2 = glm::dot(direction, oc), c2 = glm::dot(oc, oc) - r * r, h2 = b2 * b2 - c2;
						if (h2 > 0.0f && c2 > 0.0f) t = -b2 - std::sqrt(h2);
					}
				}
				else if (std::abs(a) <= 1e-10f)
				{
					// Along the axis: the nearer end sphere.
					const glm::vec3 end = glm::dot(oa, ba) < 0.0f ? pa : pb;
					const glm::vec3 m = origin - end;
					const float b2 = glm::dot(m, direction), c2 = glm::dot(m, m) - r * r, h2 = b2 * b2 - c2;
					if (h2 >= 0.0f && c2 > 0.0f) t = -b2 - std::sqrt(h2);
				}
			}
			if (t < 0.0f || t > maxDistance) return false;
			distance = t;
			const glm::vec3 p = origin + direction * t;
			normal = glm::normalize(p - ClosestOnSegment(pa, pb, p));
			return true;
		}
		if (shape.Type == Shape::Kind::Sphere)
		{
			const glm::vec3 m = origin - shape.Center;
			const float b = glm::dot(m, direction);
			const float c = glm::dot(m, m) - shape.Radius * shape.Radius;
			if (c > 0.0f && b > 0.0f) return false;
			const float discriminant = b * b - c;
			if (discriminant < 0.0f) return false;
			const float t = -b - std::sqrt(discriminant);
			if (t < 0.0f || t > maxDistance) return false;   // starts inside: no hit (like Unity)
			distance = t;
			normal = glm::normalize(origin + direction * t - shape.Center);
			return true;
		}

		// Slabs in the box's space.
		const glm::mat3 toLocal = glm::transpose(shape.Axes);
		const glm::vec3 o = toLocal * (origin - shape.Center);
		const glm::vec3 d = toLocal * direction;
		float tMin = -FLT_MAX, tMax = FLT_MAX;
		int axis = -1;
		float side = 1.0f;
		for (int i = 0; i < 3; ++i)
		{
			if (std::abs(d[i]) < 1e-8f)
			{
				if (o[i] < -shape.HalfExtents[i] || o[i] > shape.HalfExtents[i]) return false;
				continue;
			}
			float t1 = (-shape.HalfExtents[i] - o[i]) / d[i];
			float t2 = (shape.HalfExtents[i] - o[i]) / d[i];
			float entrySide = -1.0f;
			if (t1 > t2) { std::swap(t1, t2); entrySide = 1.0f; }
			if (t1 > tMin) { tMin = t1; axis = i; side = entrySide; }
			tMax = std::min(tMax, t2);
			if (tMin > tMax) return false;
		}
		if (axis < 0 || tMin < 0.0f || tMin > maxDistance) return false;
		distance = tMin;
		normal = shape.Axes[axis] * side;
		return true;
	}

	// ------------------------------------------------------------------------------------------------
	// Collider index (queries)
	// ------------------------------------------------------------------------------------------------

	void ColliderIndex::Remove(Entry& entry)
	{
		for (int s = 0; s < entry.Count; ++s) m_Tree.DestroyProxy(entry.Proxies[s]);
		entry = Entry{};
	}

	void ColliderIndex::Visit(Scene& scene, entt::entity handle)
	{
		entt::registry& registry = scene.GetRegistry();
		const uint32 slot = static_cast<uint32>(entt::to_entity(handle));
		if (slot >= m_Entries.size()) m_Entries.resize(slot + 1);
		Entry& entry = m_Entries[slot];
		if (entry.Handle == handle && entry.Seen == m_Seen) return;   // several collider kinds: done
		if (entry.Handle != handle)
		{
			if (entry.Handle == entt::null) m_Used.push_back(slot);
			else Remove(entry);   // the slot's old entity is gone, a new one took its index
			entry.Handle = handle;
		}
		entry.Seen = m_Seen;

		// What the shapes are made from.
		std::array<float, 40> params{};
		size_t n = 0;
		auto put = [&](float v) { params[n++] = v; };
		auto put3 = [&](const glm::vec3& v) { put(v.x); put(v.y); put(v.z); };
		if (const auto* c = registry.try_get<BoxColliderComponent>(handle)) { put(1.0f); put3(c->Size); put3(c->Offset); put(c->IsTrigger ? 1.0f : 0.0f); } else n += 8;
		if (const auto* c = registry.try_get<SphereColliderComponent>(handle)) { put(1.0f); put(c->Radius); put3(c->Offset); put(c->IsTrigger ? 1.0f : 0.0f); } else n += 6;
		if (const auto* c = registry.try_get<CapsuleColliderComponent>(handle)) { put(1.0f); put(c->Radius); put(c->Height); put3(c->Offset); put(c->IsTrigger ? 1.0f : 0.0f); } else n += 7;
		if (const auto* c = registry.try_get<CharacterControllerComponent>(handle)) { put(1.0f); put(c->Radius); put(c->Height); put3(c->Offset); } else n += 6;
		if (const auto* c = registry.try_get<TerrainComponent>(handle)) { put(c->Collides ? 1.0f : 0.5f); put(c->Size); put(c->Height); put(static_cast<float>(c->Version)); } else n += 4;
		if (auto* c = registry.try_get<FoliageComponent>(handle))
		{
			const auto* ground = registry.try_get<TerrainComponent>(handle);
			if (ground) Foliage::GetColliders(*ground, *c);   // its key says when they change
			put(static_cast<float>(c->CollidersKey & 0xFFFFFFu));
		}
		else n += 1;
		if (const auto* c = registry.try_get<MeshColliderComponent>(handle))
		{
			const auto* renderer = registry.try_get<MeshRendererComponent>(handle);
			const auto* body = registry.try_get<RigidbodyComponent>(handle);
			const uint64 mesh = reinterpret_cast<uintptr_t>(renderer ? renderer->MeshAsset.get() : nullptr);
			put(c->DoubleSided ? 2.0f : 1.0f);
			put(static_cast<float>((mesh >> 4) & 0xFFFFFFu));
			put(static_cast<float>((mesh >> 28) & 0xFFFFFFu));
			put(body && body->Type == BodyType::Dynamic ? 1.0f : 0.0f);
		}
		Entity entity = scene.Wrap(handle);
		const glm::mat4 world = scene.GetWorldMatrix(entity);
		if (world == entry.World && params == entry.Params) return;   // unchanged: nothing to do

		Shape shapes[4];
		const int count = GetShapes(scene, entity, shapes);
		if (count != entry.Count)
		{
			for (int s = 0; s < entry.Count; ++s) m_Tree.DestroyProxy(entry.Proxies[s]);
			entry.Count = 0;
		}
		for (int s = 0; s < count; ++s)
		{
			const Aabb box{ shapes[s].BoundsMin(), shapes[s].BoundsMax() };
			const int32_t data = static_cast<int32_t>(slot) * 4 + s;
			if (s >= entry.Count) entry.Proxies[s] = m_Tree.CreateProxy(box, data);
			else m_Tree.MoveProxy(entry.Proxies[s], box, glm::vec3(world[3]) - glm::vec3(entry.World[3]));
		}
		entry.Count = count;
		entry.World = world;
		entry.Params = params;
		++m_LastUpdated;
	}

	void ColliderIndex::Sync(Scene& scene)
	{
		m_Stale = false;
		++m_Seen;
		m_LastUpdated = 0;
		entt::registry& registry = scene.GetRegistry();
		auto visit = [&](entt::entity handle) { Visit(scene, handle); };
		for (auto handle : registry.view<BoxColliderComponent>()) visit(handle);
		for (auto handle : registry.view<SphereColliderComponent>()) visit(handle);
		for (auto handle : registry.view<CapsuleColliderComponent>()) visit(handle);
		for (auto handle : registry.view<CharacterControllerComponent>()) visit(handle);
		for (auto handle : registry.view<TerrainComponent>()) visit(handle);
		for (auto handle : registry.view<MeshColliderComponent>()) visit(handle);

		// Entities gone, or without colliders now: out of the tree.
		for (size_t i = 0; i < m_Used.size();)
		{
			Entry& entry = m_Entries[m_Used[i]];
			if (entry.Seen == m_Seen) { ++i; continue; }
			Remove(entry);
			m_Used[i] = m_Used.back();
			m_Used.pop_back();
		}
	}

	namespace
	{
		void MarkColliderIndexStale(entt::registry& registry, entt::entity)
		{
			if (auto* index = registry.ctx().find<ColliderIndex>()) index->MarkStale();
		}
	}

	ColliderIndex& GetColliderIndex(Scene& scene)
	{
		auto& context = scene.GetRegistry().ctx();
		if (!context.contains<ColliderIndex>())
		{
			context.emplace<ColliderIndex>();
			// Colliders added, removed or destroyed: the next query syncs.
			entt::registry& registry = scene.GetRegistry();
			registry.on_construct<BoxColliderComponent>().connect<&MarkColliderIndexStale>();
			registry.on_construct<SphereColliderComponent>().connect<&MarkColliderIndexStale>();
			registry.on_construct<CapsuleColliderComponent>().connect<&MarkColliderIndexStale>();
			registry.on_construct<CharacterControllerComponent>().connect<&MarkColliderIndexStale>();
			registry.on_destroy<BoxColliderComponent>().connect<&MarkColliderIndexStale>();
			registry.on_destroy<SphereColliderComponent>().connect<&MarkColliderIndexStale>();
			registry.on_destroy<CapsuleColliderComponent>().connect<&MarkColliderIndexStale>();
			registry.on_destroy<CharacterControllerComponent>().connect<&MarkColliderIndexStale>();
			registry.on_construct<TerrainComponent>().connect<&MarkColliderIndexStale>();
			registry.on_destroy<TerrainComponent>().connect<&MarkColliderIndexStale>();
			registry.on_construct<MeshColliderComponent>().connect<&MarkColliderIndexStale>();
			registry.on_destroy<MeshColliderComponent>().connect<&MarkColliderIndexStale>();
			registry.on_construct<FoliageComponent>().connect<&MarkColliderIndexStale>();
			registry.on_destroy<FoliageComponent>().connect<&MarkColliderIndexStale>();
		}
		ColliderIndex& index = context.get<ColliderIndex>();
		if (index.IsStale()) index.Sync(scene);
		return index;
	}

	void ColliderIndex::Refresh(Scene& scene, entt::entity handle)
	{
		const uint32 slot = static_cast<uint32>(entt::to_entity(handle));
		if (slot < m_Entries.size() && m_Entries[slot].Handle == handle) m_Entries[slot].Seen = 0;   // checked again
		const int updated = m_LastUpdated;
		Visit(scene, handle);
		m_Entries[slot].Seen = m_Seen;
		m_LastUpdated = updated;
	}

	void InvalidateColliders(Scene& scene)
	{
		if (auto* index = scene.GetRegistry().ctx().find<ColliderIndex>()) index->MarkStale();
	}

	void SyncColliders(Scene& scene)
	{
		InvalidateColliders(scene);
		GetColliderIndex(scene);
	}

	bool Raycast(Scene& scene, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, RaycastHit& hit, bool includeTriggers, Entity ignore)
	{
		const float length = glm::length(direction);
		if (length < 1e-8f) return false;
		const glm::vec3 dir = direction / length;

		bool found = false;
		float best = maxDistance;
		// The tree gives the shapes whose boxes the ray crosses (clipped at the closest hit so far).
		entt::entity current = entt::null;
		Shape shapes[4];
		int count = 0;
		bool usable = false;
		GetColliderIndex(scene).Raycast(origin, dir, maxDistance, [&](entt::entity handle, int s, float) -> float
		{
			if (handle != current)
			{
				current = handle;
				Entity entity = scene.Wrap(handle);
				count = GetShapes(scene, entity, shapes);
				usable = scene.IsActive(entity);
				for (Entity p = entity; usable && ignore && p; p = p.GetParent())
				{
					if (p == ignore) usable = false;
				}
			}
			if (!usable || s >= count) return best;
			const Shape& shape = shapes[s];
			if (shape.IsTrigger && !includeTriggers) return best;
			float t = 0.0f;
			glm::vec3 normal;
			if (RaycastShape(shape, origin, dir, best, t, normal))
			{
				found = true;
				best = t;
				hit.Hit = scene.Wrap(handle);
				hit.Distance = t;
				hit.Point = origin + dir * t;
				hit.Normal = normal;
			}
			return std::max(best, 1e-6f);   // 0 would stop the search
		});
		return found;
	}

	// ------------------------------------------------------------------------------------------------
	// World
	// ------------------------------------------------------------------------------------------------

	static glm::vec3 Sweep(Scene& scene, const Body& body, const glm::vec3& delta)
	{
		// Continuous collision: a body moving further than its own thickness in a step could sink
		// deep into a floor or jump over a wall between two steps. A ray from its centre along the
		// move finds what is in the way; the body stops just into it and keeps its speed, so the next
		// step's contact answers the hit as any other (bounce, friction, momentum given to what it
		// hits). Every fast body does it; Continuous ones already from half their thickness.
		const float length = glm::length(delta);
		if (length < 1e-6f) return delta;
		Shape shapes[4];
		if (GetShapes(scene, body.Owner, shapes) == 0) return delta;
		const Shape& shape = shapes[0];
		if (shape.IsTrigger) return delta;
		const float thinnest = shape.Type == Shape::Kind::Box || shape.Type == Shape::Kind::Convex ? std::min({ shape.HalfExtents.x, shape.HalfExtents.y, shape.HalfExtents.z }) : shape.Radius;
		if (length < (body.Rigidbody->Continuous ? 0.5f : 1.0f) * thinnest) return delta;   // short moves: the contacts catch them

		const glm::vec3 direction = delta / length;
		RaycastHit hit;
		if (!Raycast(scene, shape.Center, direction, length + thinnest, hit, false, body.Owner)) return delta;
		// A little into the surface, not just up to it: the next step finds the contact.
		const float allowed = std::max(hit.Distance - thinnest * 0.9f, 0.0f);
		return allowed >= length ? delta : direction * allowed;
	}

	glm::vec3 MoveCharacter(Scene& scene, Entity entity, const glm::vec3& delta)
	{
		auto* controller = entity ? entity.TryGetComponent<CharacterControllerComponent>() : nullptr;
		if (!controller) return glm::vec3(0.0f);
		CharacterControllerComponent& cc = *controller;
		const bool wasGrounded = cc.Grounded;
		cc.Grounded = cc.HitSide = cc.HitCeiling = false;
		cc.GroundNormal = glm::vec3(0.0f, 1.0f, 0.0f);

		const glm::vec3 start = glm::vec3(scene.GetWorldMatrix(entity)[3]);
		const float radius = std::max(cc.Radius, 0.01f);
		const float halfSegment = std::max(cc.Height * 0.5f - radius, 0.0f);
		const float slopeCos = std::cos(glm::radians(std::clamp(cc.SlopeLimit, 0.0f, 89.0f)));
		const float step = std::max(cc.StepOffset, 0.0f);

		// What it may touch on the way: every solid collider near the path (not itself, its children or triggers).
		struct Obstacle { Shape Data; RigidbodyComponent* Body; };
		std::vector<Obstacle> obstacles;
		const glm::vec3 reach = glm::abs(delta) + glm::vec3(radius + step + 0.1f) + glm::vec3(0.0f, halfSegment, 0.0f);
		const glm::vec3 lo = glm::min(start, start + delta) + cc.Offset - reach, hi = glm::max(start, start + delta) + cc.Offset + reach;
		auto gather = [&](entt::entity handle)
		{
			Entity other = scene.Wrap(handle);
			if (!scene.IsActive(other)) return;
			for (Entity p = other; p; p = p.GetParent())
			{
				if (p == entity) return;
			}
			Shape shapes[4];
			const int count = GetShapes(scene, other, shapes);
			RigidbodyComponent* body = other.TryGetComponent<RigidbodyComponent>();
			if (body && body->Type != BodyType::Dynamic) body = nullptr;
			for (int i = 0; i < count; ++i)
			{
				if (shapes[i].IsTrigger) continue;
				const glm::vec3 smin = shapes[i].BoundsMin(), smax = shapes[i].BoundsMax();
				if (glm::any(glm::lessThan(smax, lo)) || glm::any(glm::greaterThan(smin, hi))) continue;
				obstacles.push_back({ shapes[i], body });
			}
		};
		// Only the colliders whose boxes reach the path (from the scene's tree).
		std::vector<entt::entity> seen;
		GetColliderIndex(scene).Query(Aabb{ lo, hi }, [&](entt::entity handle, int) { seen.push_back(handle); return true; });
		std::sort(seen.begin(), seen.end());
		seen.erase(std::unique(seen.begin(), seen.end()), seen.end());
		for (entt::entity handle : seen) gather(handle);

		auto capsuleAt = [&](const glm::vec3& feet)
		{
			Shape shape;
			shape.Type = Shape::Kind::Capsule;
			shape.Center = feet + cc.Offset;
			shape.Radius = radius;
			shape.HalfSegment = halfSegment;
			return shape;
		};

		// Pushed out of whatever it overlaps at `feet`: straight up off walkable ground (no sliding
		// down slopes), sideways off walls (sliding along them), down off ceilings.
		struct Resolve { bool Ground = false, Side = false, Ceiling = false; glm::vec3 Normal = glm::vec3(0.0f, 1.0f, 0.0f); };
		std::vector<std::pair<RigidbodyComponent*, glm::vec3>> pushes;
		// stepping: coming down onto a step, anything below the step height holds the feet (the
		// rounded bottom meets an edge at an angle that would otherwise read as a wall).
		auto resolve = [&](glm::vec3& feet, bool collectPushes, bool stepping = false) -> Resolve
		{
			Resolve result;
			for (int iteration = 0; iteration < 4; ++iteration)
			{
				bool moved = false;
				for (const Obstacle& obstacle : obstacles)
				{
					Contact contacts[4];
					const int contactCount = CollideAll(capsuleAt(feet), obstacle.Data, contacts);
					const glm::vec3 found = feet;
					for (int c = 0; c < contactCount; ++c)
					{
						const Contact& contact = contacts[c];
						const glm::vec3 out = -contact.Normal;   // from the obstacle towards the character
						const float depth = contact.Depth - glm::dot(feet - found, out);   // what the ones before left of it
						if (depth <= 1e-5f) continue;
						if (out.y >= slopeCos || (stepping && out.y > 0.05f && contact.Point.y <= feet.y + step + 0.01f))
						{
							feet.y += depth / std::max(out.y, 0.2f);
							result.Ground = true;
							result.Normal = out;
						}
						else if (out.y <= -0.7f)
						{
							feet += out * depth;
							result.Ceiling = true;
						}
						else
						{
							glm::vec3 flat(out.x, 0.0f, out.z);
							const float length = glm::length(flat);
							flat = length > 1e-4f ? flat / length : out;
							feet += flat * (depth / std::max(glm::dot(flat, out), 0.2f));
							result.Side = true;
							if (collectPushes && obstacle.Body) pushes.push_back({ obstacle.Body, -flat });
						}
						moved = true;
					}
				}
				if (!moved) break;
			}
			return result;
		};

		const glm::vec3 horizontal(delta.x, 0.0f, delta.z);
		const float distance = glm::length(delta);
		const int steps = std::clamp(static_cast<int>(std::ceil(distance / (radius * 0.5f))), 1, 16);
		glm::vec3 feet = start;
		bool grounded = false;
		for (int i = 0; i < steps; ++i)
		{
			// Across, then (if a wall stopped it while on the ground) over it as a step.
			const glm::vec3 before = feet;
			const glm::vec3 across = horizontal / static_cast<float>(steps);
			feet += across;
			const Resolve side = resolve(feet, true);
			cc.HitSide = cc.HitSide || side.Side;
			grounded = grounded || side.Ground;
			const float wanted = glm::length(across);
			const float made = glm::dot(feet - before, wanted > 1e-6f ? across / wanted : glm::vec3(0.0f));
			// A step, not a steep slope: just past the capsule, a short ray down finds a walkable top.
			auto stepTop = [&]() -> bool
			{
				const glm::vec3 direction = across / wanted;
				const glm::vec3 origin = before + direction * (radius + 0.05f) + glm::vec3(0.0f, step + 0.05f, 0.0f);
				float best = step + 0.1f;
				glm::vec3 normal(0.0f), bestNormal(0.0f);
				bool found = false;
				for (const Obstacle& obstacle : obstacles)
				{
					float t = 0.0f;
					if (RaycastShape(obstacle.Data, origin, glm::vec3(0.0f, -1.0f, 0.0f), best, t, normal)) { best = t; bestNormal = normal; found = true; }
				}
				return found && bestNormal.y >= slopeCos;
			};
			if (side.Side && step > 0.0f && (wasGrounded || grounded) && made < wanted * 0.9f && stepTop())
			{
				glm::vec3 raised = before + glm::vec3(0.0f, step, 0.0f);
				const Resolve up = resolve(raised, false);
				if (!up.Ceiling)
				{
					raised += across;
					resolve(raised, false);
					raised.y -= step;
					const Resolve down = resolve(raised, false, true);
					const float madeRaised = glm::dot(raised - before, across / wanted);
					if (down.Ground && madeRaised > made + wanted * 0.25f && raised.y <= before.y + step + 1e-3f)
					{
						feet = raised;
						grounded = true;
					}
				}
			}

			// Then up or down.
			feet.y += delta.y / static_cast<float>(steps);
			const glm::vec3 above = feet;
			Resolve vertical = resolve(feet, false);
			// On the edge of a step (its top just ahead): it holds the feet, it is not a wall to be
			// pushed back from.
			if (vertical.Side && delta.y <= 0.0f && step > 0.0f && wanted > 1e-6f && (wasGrounded || grounded) && stepTop())
			{
				feet = above;
				vertical = resolve(feet, false, true);
			}
			grounded = grounded || vertical.Ground;
			cc.HitCeiling = cc.HitCeiling || vertical.Ceiling;
			if (vertical.Ground) cc.GroundNormal = vertical.Normal;
		}

		// Walking down slopes and steps: keep to the ground instead of flying off it.
		if (wasGrounded && !grounded && delta.y <= 0.0f && step > 0.0f)
		{
			glm::vec3 probe = feet - glm::vec3(0.0f, step, 0.0f);
			const Resolve below = resolve(probe, false);
			if (below.Ground)
			{
				feet = probe;
				grounded = true;
				cc.GroundNormal = below.Normal;
			}
		}

		// Dynamic bodies in the way get pushed along (faster than they go, never slower).
		if (cc.PushStrength > 0.0f && !pushes.empty())
		{
			const float speed = glm::length(horizontal) * 60.0f * cc.PushStrength;   // delta per frame at ~60 Hz -> m/s
			for (const auto& [body, direction] : pushes)
			{
				const float along = glm::dot(body->Velocity, direction);
				if (along < speed) body->Velocity += direction * (speed - along) / std::max(body->Mass, 0.1f);
			}
		}

		cc.Grounded = grounded;
		MoveWorld(scene, entity, feet - start);
		// The other characters moving this frame see it where it is now (its children too stay
		// within their leaves for the small moves of a frame; the next sync places them exactly).
		if (auto* index = scene.GetRegistry().ctx().find<ColliderIndex>(); index && !index->IsStale()) index->Refresh(scene, entity.GetHandle());
		return feet - start;
	}

	void PhysicsWorld::Reset()
	{
		m_Accumulator = 0.0f;
		m_Touching.clear();
		m_Cache.clear();
		m_FrictionCache.clear();
		m_RestTime.clear();
		m_ConfiguredJoints.clear();
		m_HingeRest.clear();
		m_Asleep.clear();
		m_LastContacts.clear();
		m_Events.clear();
		m_Tree.Clear();
		m_Proxies.clear();
		m_BroadPhase = {};
	}

	void PhysicsWorld::Step(Scene& scene, float dt)
	{
		m_Events.clear();
		m_Accumulator += std::max(dt, 0.0f);
		int steps = 0;
		PairMap<Touch>& touching = m_StepTouching;
		touching.clear();
		const auto start = std::chrono::steady_clock::now();
		bool overBudget = false;
		while (m_Accumulator >= FixedStep && steps < MaxSubSteps)
		{
			Simulate(scene, FixedStep, touching);
			m_Accumulator -= FixedStep;
			++steps;
			// Another step would go past the frame's budget (judged by the average step so far): stop.
			const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
			if (MaxStepTime > 0.0f && m_Accumulator >= FixedStep && elapsed + elapsed / float(steps) > MaxStepTime)
			{
				overBudget = true;
				break;
			}
		}
		if (steps == MaxSubSteps || overBudget) m_Accumulator = std::min(m_Accumulator, FixedStep * 0.999f);   // drop what cannot be caught up
		if (steps == 0) return;   // no step this frame: contacts unchanged, no events

		for (const auto& [key, touch] : touching)
		{
			if (m_Touching.count(key)) continue;
			CollisionEvent e;
			e.Type = CollisionEvent::Phase::Begin;
			e.A = touch.A;
			e.B = touch.B;
			e.Trigger = touch.Trigger;
			e.Normal = touch.First.Normal;
			e.Point = touch.First.Point;
			m_Events.push_back(e);
		}
		auto isTrigger = [](Entity e)
		{
			const auto* box = e.TryGetComponent<BoxColliderComponent>();
			const auto* sphere = e.TryGetComponent<SphereColliderComponent>();
			const auto* capsule = e.TryGetComponent<CapsuleColliderComponent>();
			return (box && box->IsTrigger) || (sphere && sphere->IsTrigger) || (capsule && capsule->IsTrigger);
		};
		for (const auto& [key, unused] : m_Touching)
		{
			if (touching.count(key)) continue;
			CollisionEvent e;
			e.Type = CollisionEvent::Phase::End;
			e.A = scene.FindEntityByUUID(key.A);
			e.B = scene.FindEntityByUUID(key.B);
			if (!e.A || !e.B) continue;   // destroyed meanwhile
			e.Trigger = isTrigger(e.A) || isTrigger(e.B);
			m_Events.push_back(e);
		}

		m_Touching.clear();
		for (const auto& [key, touch] : touching) m_Touching.try_emplace(key, true);
	}

	void PhysicsWorld::StepOnce(Scene& scene)
	{
		m_Accumulator = FixedStep;
		Step(scene, 0.0f);
	}

	void PhysicsWorld::Simulate(Scene& scene, float dt, PairMap<Touch>& touching)
	{
		InvalidateColliders(scene);   // moved since (animation, scripts): the CCD rays see where things are now
		struct StaleAfter { Scene& S; ~StaleAfter() { InvalidateColliders(S); } } staleAfter{ scene };   // and the bodies moved
		// ---- Bodies: every active entity with a collider or a rigidbody ----
		std::vector<Body> bodies;
		bodies.reserve(m_ReserveBodies);   // last step's size: no regrowing
		FlatMap<entt::entity, int>& bodyOf = m_BodyOf;
		bodyOf.clear();
		auto addBody = [&](entt::entity handle)
		{
			if (bodyOf.count(handle)) return;
			Entity entity = scene.Wrap(handle);
			if (!scene.IsActive(entity)) return;
			Body body;
			body.Owner = entity;
			body.Rigidbody = entity.TryGetComponent<RigidbodyComponent>();
			const glm::mat4 world = scene.GetWorldMatrix(entity);
			body.Position = glm::vec3(world[3]);
			body.Rotation = RotationOf(world);
			if (body.Rigidbody)
			{
				RigidbodyComponent& rb = *body.Rigidbody;
				body.Moves = rb.Type != BodyType::Static;
				body.Restitution = std::clamp(rb.Restitution, 0.0f, 1.0f);
				body.Friction = std::max(rb.Friction, 0.0f);
				if (rb.Type == BodyType::Dynamic && rb.Mass > 0.0f)
				{
					body.InverseMass = 1.0f / rb.Mass;
					if (!rb.FreezeRotation)
					{
						// Inertia of the first collider, around the entity's origin.
						glm::vec3 inertia(0.0f);
						Shape shapeList[4];
						const int shapeCount = GetShapes(scene, entity, shapeList);   // no allocation (every body, every step)
						struct { const Shape* First; int Count; bool empty() const { return Count == 0; } const Shape& operator[](int i) const { return First[i]; } } shapes{ shapeList, shapeCount };
						if (!shapes.empty() && shapes[0].Type == Shape::Kind::Convex)
						{
							// Its own solid's spread (scaled): a long rod turns easily around its length.
							const glm::vec3 s2 = shapes[0].Scale * shapes[0].Scale, m = shapes[0].Hull->Spread * s2;
							inertia = rb.Mass * glm::vec3(m.y + m.z, m.x + m.z, m.x + m.y);
						}
						else if (!shapes.empty() && shapes[0].Type == Shape::Kind::Box)
						{
							const glm::vec3 h = shapes[0].HalfExtents;
							inertia = rb.Mass / 3.0f * glm::vec3(h.y * h.y + h.z * h.z, h.x * h.x + h.z * h.z, h.x * h.x + h.y * h.y);
						}
						else if (!shapes.empty() && shapes[0].Type == Shape::Kind::Capsule)
						{
							// A solid cylinder of the full height (close enough for a capsule).
							const float r = shapes[0].Radius, h = 2.0f * (shapes[0].HalfSegment + r);
							const float side = rb.Mass * (3.0f * r * r + h * h) / 12.0f;
							inertia = glm::vec3(side, 0.5f * rb.Mass * r * r, side);
						}
						else if (!shapes.empty())
						{
							inertia = glm::vec3(0.4f * rb.Mass * shapes[0].Radius * shapes[0].Radius);
						}
						else
						{
							inertia = glm::vec3(0.4f * rb.Mass * 0.25f * 0.25f);   // no collider: a small ball (it can still turn on a joint)
						}
						if (inertia.x > 1e-9f && inertia.y > 1e-9f && inertia.z > 1e-9f) body.InverseInertiaLocal = 1.0f / inertia;
					}
				}
				if (rb.FreezeRotation && rb.Type == BodyType::Dynamic) rb.AngularVelocity = glm::vec3(0.0f);
			}
			const glm::mat3 r = glm::mat3_cast(body.Rotation);
			body.InverseInertia = r * glm::mat3(glm::vec3(body.InverseInertiaLocal.x, 0, 0), glm::vec3(0, body.InverseInertiaLocal.y, 0),
				glm::vec3(0, 0, body.InverseInertiaLocal.z)) * glm::transpose(r);
			if (body.Rigidbody && body.Moves) body.StartSpeed = std::max(glm::length(body.Rigidbody->Velocity), glm::length(body.Rigidbody->AngularVelocity));
			// Asleep since an earlier step: stays so unless something changed it from outside.
			if (auto asleep = m_Asleep.find(entity.GetUUID()); asleep != m_Asleep.end())
			{
				const RigidbodyComponent* rb = body.Rigidbody;
				const bool disturbed = !AllowSleep || !rb || rb->Type != BodyType::Dynamic || glm::dot(rb->Velocity, rb->Velocity) > 0.0f ||
					glm::dot(rb->AngularVelocity, rb->AngularVelocity) > 0.0f || glm::dot(rb->Force, rb->Force) > 0.0f ||
					glm::length(body.Position - asleep->second.Position) > 1e-4f || std::abs(glm::dot(body.Rotation, asleep->second.Rotation)) < 0.99999f;
				if (disturbed)
				{
					m_Asleep.erase(asleep);
					body.Woke = true;
				}
				else
				{
					Sleep(body);
				}
			}
			bodyOf[handle] = static_cast<int>(bodies.size());
			bodies.push_back(body);
		};
		bool wokeAny = false;
		auto wake = [&](Body& body)
		{
			if (!body.Sleeping) return;
			wokeAny = true;
			body.Sleeping = false;
			body.Woke = true;
			body.InverseMass = body.AwakeInverseMass;
			body.InverseInertia = body.AwakeInverseInertia;
			body.Moves = body.AwakeMoves;
			m_Asleep.erase(body.Owner.GetUUID());
		};
		// Moving: fast enough to wake what it touches (bodies merely at rest do not wake their
		// neighbours). Measured before this step's gravity, which every awake body gets.
		auto moving = [&](const Body& body)
		{
			return body.Moves && !body.Sleeping && body.StartSpeed > WakeSpeed;
		};
		for (auto handle : scene.View<RigidbodyComponent>()) addBody(handle);
		for (auto handle : scene.View<BoxColliderComponent>()) addBody(handle);
		for (auto handle : scene.View<SphereColliderComponent>()) addBody(handle);
		for (auto handle : scene.View<CapsuleColliderComponent>()) addBody(handle);
		for (auto handle : scene.View<CharacterControllerComponent>()) addBody(handle);   // an obstacle for the bodies
		for (auto handle : scene.View<TerrainComponent>()) addBody(handle);
		for (auto handle : scene.View<MeshColliderComponent>()) addBody(handle);

		// ---- Forces ----
		for (Body& body : bodies)
		{
			if (!body.Rigidbody || body.Rigidbody->Type != BodyType::Dynamic || body.Sleeping) continue;
			RigidbodyComponent& rb = *body.Rigidbody;
			rb.Velocity += (Gravity * rb.GravityScale + rb.Force * body.InverseMass) * dt;
			rb.Velocity /= 1.0f + std::max(rb.LinearDamping, 0.0f) * dt;
			rb.AngularVelocity /= 1.0f + std::max(rb.AngularDamping, 0.0f) * dt;
			rb.Force = glm::vec3(0.0f);
		}

		// ---- Water: each part of a body under the surface is pushed up and slowed ----
		if (const std::vector<Water::Surface> waters = Water::Surfaces(scene); !waters.empty())
		{
			for (Body& body : bodies)
			{
				if (!body.Rigidbody || body.Rigidbody->Type != BodyType::Dynamic || body.Sleeping || body.InverseMass <= 0.0f) continue;
				RigidbodyComponent& rb = *body.Rigidbody;
				Shape shapes[4];
				const int shapeCount = GetShapes(scene, body.Owner, shapes);
				if (shapeCount == 0 || shapes[0].IsTrigger) continue;
				// The first shape as eight balls in a box's quarters, three along a capsule, or itself.
				const Shape& shape = shapes[0];
				glm::vec3 parts[8];
				int count = 0;
				float reach = shape.Radius;   // half the height of each part
				if (shape.Type == Shape::Kind::Box || shape.Type == Shape::Kind::Convex)   // (a hull: as its box)
				{
					for (int i = 0; i < 8; ++i) parts[count++] = shape.Center + shape.Axes * (shape.HalfExtents * glm::vec3(i & 1 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f, i & 4 ? 0.5f : -0.5f));
					reach = 0.5f * (std::abs(shape.Axes[0].y) * shape.HalfExtents.x + std::abs(shape.Axes[1].y) * shape.HalfExtents.y + std::abs(shape.Axes[2].y) * shape.HalfExtents.z);
				}
				else if (shape.Type == Shape::Kind::Capsule)
				{
					for (float t : { -1.0f, 0.0f, 1.0f }) parts[count++] = shape.Center + shape.Axes[1] * (shape.HalfSegment * t);
				}
				else if (shape.Type == Shape::Kind::Sphere) parts[count++] = shape.Center;
				else continue;
				reach = std::max(reach, 0.01f);

				float under = 0.0f, drag = 0.0f;
				bool waves = false;
				for (int i = 0; i < count; ++i)
				{
					for (const Water::Surface& water : waters)
					{
						float height;
						if (!water.HeightAt(parts[i], height)) continue;
						const float immersed = std::clamp((height - (parts[i].y - reach)) / (2.0f * reach), 0.0f, 1.0f);
						if (immersed <= 0.0f) continue;
						const float share = immersed / static_cast<float>(count);
						// Against gravity, in times the body's weight (a crate floats the same whatever its mass).
						const glm::vec3 push = -Gravity * (rb.GravityScale * water.Component->Buoyancy * rb.Buoyancy * share * dt);
						rb.Velocity += push;
						rb.AngularVelocity += body.InverseInertia * glm::cross(parts[i] - body.Position, push / body.InverseMass);
						under += share;
						drag = std::max(drag, water.Component->Drag);
						waves = waves || (water.Component->WaveHeight > 0.0f && water.Component->WaveSpeed != 0.0f);
						break;
					}
				}
				if (under <= 0.0f) continue;
				rb.Velocity /= 1.0f + drag * under * dt;
				rb.AngularVelocity /= 1.0f + drag * 1.5f * under * dt;
				if (waves) body.Woke = true;   // rocked by the waves: never at rest
			}
		}

		// ---- Joints: each one between this entity's body and another body or a world point ----
		struct JointConstraint
		{
			const JointComponent* Joint = nullptr;
			int A = -1, B = -1;                  // bodies (B -1: a world point)
			glm::vec3 PointA, PointB;            // world anchors
			glm::vec3 RA, RB;
			// Hinge (world space): the axis on each end, its two side directions, the angle now.
			glm::vec3 AxisA, AxisB, Side1, Side2;
			glm::vec3 TurnError = glm::vec3(0.0f);   // slider: the turn that brings A back to its start rotation against B
			float Angle = 0.0f;                      // hinge: radians; slider: metres along the axis
			float MotorImpulse = 0.0f;           // accumulated this step (clamped to the torque)
		};
		std::vector<JointConstraint> joints;
		for (auto [handle, jointRef] : scene.View<JointComponent>().each())
		{
			JointComponent& joint = jointRef;
			auto bodyIt = bodyOf.find(handle);
			if (bodyIt == bodyOf.end()) continue;
			Entity self = scene.Wrap(handle);
			Entity other = joint.Connected ? scene.FindEntityByUUID(joint.Connected) : Entity();
			if (joint.Connected && (!other || !scene.IsActive(other))) continue;   // its other end is gone

			const glm::mat4 selfWorld = scene.GetWorldMatrix(self);
			const glm::vec3 pointA(selfWorld * glm::vec4(joint.Anchor, 1.0f));
			if (joint.AutoConfigure && !m_ConfiguredJoints.count(self.GetUUID()))
			{
				// Holds things as they were placed: the other anchor at this anchor (ball), the current distance (rope, spring).
				m_ConfiguredJoints.insert(self.GetUUID());
				const glm::mat4 otherWorld = other ? scene.GetWorldMatrix(other) : glm::mat4(1.0f);
				if (joint.Type == JointComponent::Kind::Ball || joint.Type == JointComponent::Kind::Hinge || joint.Type == JointComponent::Kind::Slider) joint.ConnectedAnchor = glm::vec3(glm::inverse(otherWorld) * glm::vec4(pointA, 1.0f));
				else joint.Length = glm::length(pointA - glm::vec3(otherWorld * glm::vec4(joint.ConnectedAnchor, 1.0f)));
			}
			{
				Body& selfBody = bodies[static_cast<size_t>(bodyIt->second)];
				auto otherIt = other ? bodyOf.find(other.GetHandle()) : bodyOf.end();
				Body* otherBody = otherIt != bodyOf.end() ? &bodies[static_cast<size_t>(otherIt->second)] : nullptr;
				const bool driven = joint.UseMotor && joint.MotorSpeed != 0.0f && (joint.Type == JointComponent::Kind::Hinge || joint.Type == JointComponent::Kind::Slider);
				if (driven || (otherBody && moving(*otherBody)))
				{
					wake(selfBody);
					if (otherBody) wake(*otherBody);
				}
				else if (otherBody && moving(selfBody)) wake(*otherBody);
			}
			JointConstraint c;
			c.Joint = &joint;
			c.A = bodyIt->second;
			c.PointA = pointA;
			c.PointB = other ? glm::vec3(scene.GetWorldMatrix(other) * glm::vec4(joint.ConnectedAnchor, 1.0f)) : joint.ConnectedAnchor;
			if (other)
			{
				auto otherIt = bodyOf.find(other.GetHandle());
				if (otherIt != bodyOf.end()) c.B = otherIt->second;
			}
			c.RA = c.PointA - bodies[static_cast<size_t>(c.A)].Position;
			c.RB = c.B >= 0 ? c.PointB - bodies[static_cast<size_t>(c.B)].Position : glm::vec3(0.0f);
			if (joint.Type == JointComponent::Kind::Hinge)
			{
				const glm::quat qa = bodies[static_cast<size_t>(c.A)].Rotation;
				const glm::quat qb = other ? RotationOf(scene.GetWorldMatrix(other)) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
				const glm::quat relative = glm::inverse(qb) * qa;
				const glm::quat rest = m_HingeRest.try_emplace(self.GetUUID(), relative).first->second;   // angle 0: as things stood at the start
				const glm::vec3 axis = glm::length(joint.Axis) > 1e-6f ? glm::normalize(joint.Axis) : glm::vec3(0.0f, 1.0f, 0.0f);
				const glm::vec3 axisOnB = rest * axis;   // the axis in the other end's space
				c.AxisA = qa * axis;
				c.AxisB = qb * axisOnB;
				TangentBasis(c.AxisB, c.Side1, c.Side2);
				// The turn since the start, in the other end's space; its twist around the axis is the angle.
				const glm::quat delta = glm::normalize(relative * glm::inverse(rest));
				float angle = 2.0f * std::atan2(glm::dot(glm::vec3(delta.x, delta.y, delta.z), axisOnB), delta.w);
				if (angle > glm::pi<float>()) angle -= glm::two_pi<float>();
				if (angle < -glm::pi<float>()) angle += glm::two_pi<float>();
				c.Angle = angle;
				joint.Angle = glm::degrees(angle);
			}
			else if (joint.Type == JointComponent::Kind::Slider)
			{
				const glm::quat qa = bodies[static_cast<size_t>(c.A)].Rotation;
				const glm::quat qb = other ? RotationOf(scene.GetWorldMatrix(other)) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
				const glm::quat rest = m_HingeRest.try_emplace(self.GetUUID(), glm::inverse(qb) * qa).first->second;
				const glm::vec3 axis = glm::length(joint.Axis) > 1e-6f ? glm::normalize(joint.Axis) : glm::vec3(0.0f, 1.0f, 0.0f);
				c.AxisB = qb * (rest * axis);
				c.AxisA = c.AxisB;
				TangentBasis(c.AxisB, c.Side1, c.Side2);
				glm::quat error = glm::normalize((qb * rest) * glm::inverse(qa));
				if (error.w < 0.0f) error = -error;
				c.TurnError = 2.0f * glm::vec3(error.x, error.y, error.z);
				// B's point under A's anchor: A slides along B, the lever arm on B follows it.
				if (c.B >= 0) c.RB = c.PointA - bodies[static_cast<size_t>(c.B)].Position;
				c.Angle = glm::dot(c.PointA - c.PointB, c.AxisB);
				joint.Position = c.Angle;
			}
			joints.push_back(c);
		}
		Body world;   // the other end of joints to a world point (or to an entity without a body)
		auto bodyB = [&](const JointConstraint& c) -> Body& { return c.B >= 0 ? bodies[static_cast<size_t>(c.B)] : world; };

		// Springs pull before the solver (a force over the step).
		for (const JointConstraint& c : joints)
		{
			if (c.Joint->Type != JointComponent::Kind::Spring) continue;
			Body& a = bodies[static_cast<size_t>(c.A)];
			Body& b = bodyB(c);
			const glm::vec3 d = c.PointA - c.PointB;
			const float length = glm::length(d);
			if (length < 1e-6f) continue;
			const glm::vec3 n = d / length;
			const float speed = glm::dot(PointVelocity(a, c.RA) - PointVelocity(b, c.RB), n);
			const float force = -c.Joint->Stiffness * (length - c.Joint->Length) - c.Joint->Damping * speed;
			ApplyImpulse(a, c.RA, n * (force * dt));
			ApplyImpulse(b, c.RB, -n * (force * dt));
		}

		// ---- Shapes, broad phase (bounding volume tree), narrow phase ----
		struct Item
		{
			Shape Data;
			int Body = 0;
			glm::vec3 Min, Max;
		};
		std::vector<Item> items;
		items.reserve(m_ReserveItems);   // last step's size: no regrowing
		++m_Stamp;
		m_BroadPhase.Reinserted = 0;
		for (int i = 0; i < static_cast<int>(bodies.size()); ++i)
		{
			const Body& body = bodies[static_cast<size_t>(i)];
			Shape shapes[4];
			const int count = GetShapes(scene, body.Owner, shapes);
			ShapeProxies& proxies = m_Proxies[body.Owner.GetUUID()];
			if (proxies.Count != count)
			{
				// Colliders added or removed: its leaves are made again.
				for (int s = 0; s < proxies.Count; ++s) m_Tree.DestroyProxy(proxies.Ids[s]);
				proxies.Count = 0;
			}
			proxies.Stamp = m_Stamp;
			const glm::vec3 displacement = body.Rigidbody ? body.Rigidbody->Velocity * dt : glm::vec3(0.0f);
			for (int s = 0; s < count; ++s)
			{
				const int32_t itemIndex = static_cast<int32_t>(items.size());
				items.push_back({ shapes[s], i, shapes[s].BoundsMin(), shapes[s].BoundsMax() });
				const Aabb box{ items.back().Min, items.back().Max };
				if (s >= proxies.Count)
				{
					proxies.Ids[s] = m_Tree.CreateProxy(box, itemIndex);
					++m_BroadPhase.Reinserted;
				}
				else
				{
					if (m_Tree.MoveProxy(proxies.Ids[s], box, displacement)) ++m_BroadPhase.Reinserted;
					m_Tree.SetUserData(proxies.Ids[s], itemIndex);
				}
			}
			proxies.Count = count;
		}
		m_ReserveBodies = bodies.size();
		m_ReserveItems = items.size();
		// Bodies gone (destroyed, collider removed, switched off): their leaves leave the tree.
		for (auto it = m_Proxies.begin(); it != m_Proxies.end();)
		{
			if (it->second.Stamp == m_Stamp) { ++it; continue; }
			for (int s = 0; s < it->second.Count; ++s) m_Tree.DestroyProxy(it->second.Ids[s]);
			it = m_Proxies.erase(it);
		}

		// Pairs whose boxes overlap: each shape of an awake body asks the tree (sleeping and static
		// things only meet what moves). Two awake bodies: the pair is kept once, from the lower item.
		std::vector<std::pair<int, int>> candidates;
		candidates.reserve(m_ReservePairs);   // last step's size: no regrowing
		auto findPairs = [&]()
		{
			candidates.clear();
			m_Tree.ResetVisited();
			auto asks = [&](const Item& item) { const Body& b = bodies[static_cast<size_t>(item.Body)]; return b.Rigidbody && !b.Sleeping; };
			for (int i = 0; i < static_cast<int>(items.size()); ++i)
			{
				const Item& item = items[static_cast<size_t>(i)];
				if (!asks(item)) continue;
				m_Tree.Query(Aabb{ item.Min, item.Max }, [&](int32_t proxy)
				{
					const int j = m_Tree.GetUserData(proxy);
					const Item& other = items[static_cast<size_t>(j)];
					if (other.Body == item.Body) return true;
					if (j < i && asks(other)) return true;   // found from j's side
					if (item.Min.x > other.Max.x || other.Min.x > item.Max.x || item.Min.y > other.Max.y || other.Min.y > item.Max.y ||
						item.Min.z > other.Max.z || other.Min.z > item.Max.z)
					{
						return true;   // the fat boxes overlap, the shapes' boxes do not
					}
					candidates.emplace_back(std::min(i, j), std::max(i, j));
					return true;
				});
			}
			std::sort(candidates.begin(), candidates.end());   // the same order every step (steady solving)
			m_BroadPhase.Shapes = m_Tree.GetProxyCount();
			m_BroadPhase.TreeHeight = m_Tree.GetHeight();
			m_BroadPhase.Pairs = static_cast<int>(candidates.size());
			m_BroadPhase.NodesVisited = m_Tree.GetVisited();
			m_ReservePairs = candidates.size();
		};

		std::vector<ContactConstraint> contacts;
		contacts.reserve(m_ReservePairs);   // last step's size: no regrowing
		PairMap<Touch>& stepContacts = m_StepContacts;          // this step's pairs (m_LastContacts next step)
		PairMap<CachedPoints>& keptCache = m_KeptCache;         // sleeping pairs' impulses, kept
		FlatMap<uint64, int>& indexOf = m_IndexOf;
		stepContacts.clear();
		keptCache.clear();
		indexOf.clear();
		for (int i = 0; i < static_cast<int>(bodies.size()); ++i) indexOf[bodies[static_cast<size_t>(i)].Owner.GetUUID()] = i;
		// A body woken during the pass changes pairs already looked at (skipped as two still things):
		// the pass runs again then (rare: only when something wakes up).
		for (int pass = 0; pass < 8; ++pass)
		{
			findPairs();   // again after a wake: the woken bodies now meet the still things around them
			wokeAny = false;
			contacts.clear();
			stepContacts.clear();
			keptCache.clear();
			for (const auto& [i, j] : candidates)
			{
				{
					const Item* first = &items[static_cast<size_t>(i)];
					const Item* second = &items[static_cast<size_t>(j)];
					if (first->Body == second->Body) continue;
					// Same order every step (by UUID): the cache and the normals stay consistent.
					if (bodies[static_cast<size_t>(first->Body)].Owner.GetUUID() > bodies[static_cast<size_t>(second->Body)].Owner.GetUUID()) std::swap(first, second);
					Body& bodyA = bodies[static_cast<size_t>(first->Body)];
					Body& bodyB = bodies[static_cast<size_t>(second->Body)];
					if (!bodyA.Moves && !bodyB.Moves) continue;   // two still things (static, asleep): see below
					if (first->Min.y > second->Max.y || second->Min.y > first->Max.y || first->Min.z > second->Max.z || second->Min.z > first->Max.z)
					{
						continue;
					}

					Contact found[4];
					const int foundCount = CollideAll(first->Data, second->Data, found);
					if (foundCount == 0) continue;
					const bool trigger = first->Data.IsTrigger || second->Data.IsTrigger;
					if (!trigger)
					{
						if (bodyA.Sleeping && moving(bodyB)) wake(bodyA);
						if (bodyB.Sleeping && moving(bodyA)) wake(bodyB);
					}

					const PairKey key{ bodyA.Owner.GetUUID(), bodyB.Owner.GetUUID() };
					auto [it, inserted] = touching.try_emplace(key);
					if (inserted)
					{
						it->second.A = bodyA.Owner;
						it->second.B = bodyB.Owner;
						it->second.First = found[0];
					}
					it->second.Trigger = it->second.Trigger || trigger;
					stepContacts.try_emplace(key, it->second);
					if (trigger || bodyA.InverseMass + bodyB.InverseMass <= 0.0f) continue;

					for (int f = 0; f < foundCount; ++f)
					{
						const Contact& data = found[f];
						ContactConstraint c;
						c.A = first->Body;
						c.B = second->Body;
						c.KeyA = key.A;
						c.KeyB = key.B;
						c.Normal = data.Normal;
						TangentBasis(c.Normal, c.T1, c.T2);
						c.Friction = std::sqrt(bodyA.Friction * bodyB.Friction);
						// A ball or a capsule rolling on something slows down (rolling resistance), like on grass.
						for (const Shape* shape : { &first->Data, &second->Data })
						{
							if (shape->Type == Shape::Kind::Sphere || shape->Type == Shape::Kind::Capsule) c.RollingArm = std::max(c.RollingArm, kRollingFriction * shape->Radius);
						}
						c.Depth = data.Depth;
						for (int p = 0; p < data.Count; ++p)
						{
							PointConstraint point;
							point.Point = data.Points[static_cast<size_t>(p)];
							point.Depth = data.Depths[static_cast<size_t>(p)];
							c.Points.push_back(point);
						}
						contacts.push_back(std::move(c));
					}
				}
			}

			// A sleeping body keeps its contacts with other still things as they were (not tested again).
			for (const auto& [key, touch] : m_LastContacts)
			{
				if (stepContacts.count(key)) continue;
				auto a = indexOf.find(key.A), b = indexOf.find(key.B);
				if (a == indexOf.end() || b == indexOf.end()) continue;
				const Body& bodyA = bodies[static_cast<size_t>(a->second)];
				const Body& bodyB = bodies[static_cast<size_t>(b->second)];
				if (bodyA.Moves || bodyB.Moves || !(bodyA.Sleeping || bodyB.Sleeping)) continue;
				touching.try_emplace(key, touch);
				stepContacts.try_emplace(key, touch);
				if (auto cached = m_Cache.find(key); cached != m_Cache.end()) keptCache[key] = cached->second;
			}
			// A sleeping body that lost a contact wakes when the other side is gone (removed, switched
			// off) or moving away. A contact merely missed for a step (rounding at rest) wakes nothing.
			for (const auto& [key, touch] : m_LastContacts)
			{
				if (stepContacts.count(key)) continue;
				for (int side = 0; side < 2; ++side)
				{
					const uint64 id = side ? key.B : key.A, otherId = side ? key.A : key.B;
					auto self = indexOf.find(id);
					if (self == indexOf.end() || !bodies[static_cast<size_t>(self->second)].Sleeping) continue;
					auto other = indexOf.find(otherId);
					if (other == indexOf.end() || moving(bodies[static_cast<size_t>(other->second)])) wake(bodies[static_cast<size_t>(self->second)]);
				}
			}
			if (!wokeAny) break;
		}
		std::swap(m_LastContacts, m_StepContacts);

		// ---- Prepare: lever arms, masses, bounce, warm starting ----
		PairMap<CachedPoints>& cache = m_NextCache;
		cache.clear();
		for (ContactConstraint& c : contacts)
		{
			Body& a = bodies[static_cast<size_t>(c.A)];
			Body& b = bodies[static_cast<size_t>(c.B)];
			const float restitution = std::max(a.Restitution, b.Restitution);
			// One bounce for the whole manifold, measured at its centre: per-point targets would make
			// a flat landing uneven (the first point solved takes the impact and the box spins).
			glm::vec3 centre(0.0f);
			for (const PointConstraint& p : c.Points) centre += p.Point;
			centre /= static_cast<float>(std::max<size_t>(c.Points.size(), 1));
			const float approach = glm::dot(PointVelocity(b, centre - b.Position) - PointVelocity(a, centre - a.Position), c.Normal);
			const float bounce = approach < -kBounceThreshold ? -approach * restitution : 0.0f;
			c.Centre = centre;
			c.CentreA = centre - a.Position;
			c.CentreB = centre - b.Position;
			c.MassT1 = EffectiveMass(a, b, c.CentreA, c.CentreB, c.T1);
			c.MassT2 = EffectiveMass(a, b, c.CentreA, c.CentreB, c.T2);
			c.MassTwist = AngularMass(a, b, c.Normal);
			for (const PointConstraint& p : c.Points) c.TwistRadius = std::max(c.TwistRadius, glm::length(p.Point - centre));
			if (auto friction = m_FrictionCache.find(PairKey{ c.KeyA, c.KeyB }); friction != m_FrictionCache.end() && glm::dot(friction->second.Normal, c.Normal) > 0.9f)
			{
				c.FrictionT1 = friction->second.Impulses.x * kWarmStart;
				c.FrictionT2 = friction->second.Impulses.y * kWarmStart;
				c.FrictionTwist = friction->second.Impulses.z * kWarmStart;
				const glm::vec3 impulse = c.T1 * c.FrictionT1 + c.T2 * c.FrictionT2;
				ApplyImpulse(a, c.CentreA, -impulse);
				ApplyImpulse(b, c.CentreB, impulse);
				ApplyAngularImpulse(a, -c.Normal * c.FrictionTwist);
				ApplyAngularImpulse(b, c.Normal * c.FrictionTwist);
			}
			const auto previous = m_Cache.find(PairKey{ c.KeyA, c.KeyB });
			for (PointConstraint& p : c.Points)
			{
				p.RA = p.Point - a.Position;
				p.RB = p.Point - b.Position;
				p.MassNormal = EffectiveMass(a, b, p.RA, p.RB, c.Normal);
				p.MassT1 = EffectiveMass(a, b, p.RA, p.RB, c.T1);
				p.MassT2 = EffectiveMass(a, b, p.RA, p.RB, c.T2);
				p.Bounce = bounce;

				if (previous != m_Cache.end())
				{
					for (const CachedPoint& old : previous->second)
					{
						if (glm::length(old.Point - p.Point) > kMatchDistance) continue;
						p.Normal = old.Normal * kWarmStart;
						const glm::vec3 impulse = c.Normal * p.Normal;
						ApplyImpulse(a, p.RA, -impulse);
						ApplyImpulse(b, p.RB, impulse);
						break;
					}
				}
			}
		}

		// ---- Velocities: sequential impulses (on packed copies of the bodies' velocities) ----
		std::vector<SolverBody> solverBodies(bodies.size());
		for (size_t i = 0; i < bodies.size(); ++i)
		{
			const Body& body = bodies[i];
			SolverBody& s = solverBodies[i];
			s.V = LinearOf(body);
			s.W = AngularOf(body);
			s.InverseMass = body.InverseMass;
			s.InverseInertia = body.InverseInertia;
		}
		SolverBody solverWorld;   // joints to a world point
		// What does not change during the iterations, once (crossed arms, the turn a unit push gives).
		for (ContactConstraint& c : contacts)
		{
			const SolverBody& a = solverBodies[static_cast<size_t>(c.A)];
			const SolverBody& b = solverBodies[static_cast<size_t>(c.B)];
			// A body that does not respond turns by nothing (its inverse inertia may not be zero: kinematic).
			const glm::mat3 ia = a.InverseMass > 0.0f ? a.InverseInertia : glm::mat3(0.0f);
			const glm::mat3 ib = b.InverseMass > 0.0f ? b.InverseInertia : glm::mat3(0.0f);
			for (PointConstraint& p : c.Points)
			{
				p.CrossA = glm::cross(p.RA, c.Normal);
				p.CrossB = glm::cross(p.RB, c.Normal);
				p.TurnA = ia * p.CrossA;
				p.TurnB = ib * p.CrossB;
			}
			c.CrossA1 = glm::cross(c.CentreA, c.T1); c.CrossB1 = glm::cross(c.CentreB, c.T1);
			c.CrossA2 = glm::cross(c.CentreA, c.T2); c.CrossB2 = glm::cross(c.CentreB, c.T2);
			c.TurnA1 = ia * c.CrossA1; c.TurnB1 = ib * c.CrossB1;
			c.TurnA2 = ia * c.CrossA2; c.TurnB2 = ib * c.CrossB2;
			c.TwistA = ia * c.Normal; c.TwistB = ib * c.Normal;
			c.RollA1 = ia * c.T1; c.RollB1 = ib * c.T1;
			c.RollA2 = ia * c.T2; c.RollB2 = ib * c.T2;
			c.MassRoll1 = AngularMass(a, b, c.T1);
			c.MassRoll2 = AngularMass(a, b, c.T2);
		}
		// Raw pointers in the hot loop (no per-access checks in debug builds; same code in release).
		SolverBody* const solverData = solverBodies.data();
		ContactConstraint* const contactData = contacts.data();
		const size_t contactCount = contacts.size();
		for (int iteration = 0; iteration < Iterations; ++iteration)
		{
			float largestChange = 0.0f;   // the biggest impulse change this pass (converged: stop early)
			for (size_t ci = 0; ci < contactCount; ++ci)
			{
				ContactConstraint& c = contactData[ci];
				SolverBody& a = solverData[c.A];
				SolverBody& b = solverData[c.B];
				// Friction at the centre first (it uses last iteration's pushes), limited by them all.
				float pushed = 0.0f;
				for (const PointConstraint& p : c.Points) pushed += p.Normal;
				{
					const float limit = c.Friction * pushed;
					// (relative speed along a direction: linear part plus the turns times the crossed arms)
					auto friction = [&](const glm::vec3& tangent, const glm::vec3& crossA, const glm::vec3& crossB,
						const glm::vec3& turnA, const glm::vec3& turnB, float mass, float& accumulated)
					{
						const float speed = glm::dot(b.V - a.V, tangent) + glm::dot(b.W, crossB) - glm::dot(a.W, crossA);
						const float previous = accumulated;
						accumulated = std::clamp(previous - speed * mass, -limit, limit);
						const float impulse = accumulated - previous;
						largestChange = std::max(largestChange, std::abs(impulse));
						a.V -= tangent * (impulse * a.InverseMass);
						a.W -= turnA * impulse;
						b.V += tangent * (impulse * b.InverseMass);
						b.W += turnB * impulse;
					};
					friction(c.T1, c.CrossA1, c.CrossB1, c.TurnA1, c.TurnB1, c.MassT1, c.FrictionT1);
					friction(c.T2, c.CrossA2, c.CrossB2, c.TurnA2, c.TurnB2, c.MassT2, c.FrictionT2);
					// Twist: the two turning against each other around the normal (a box spinning on the floor).
					const float twistLimit = limit * c.TwistRadius * 0.5f;
					const float twistSpeed = glm::dot(b.W - a.W, c.Normal);
					const float previousTwist = c.FrictionTwist;
					c.FrictionTwist = std::clamp(previousTwist - twistSpeed * c.MassTwist, -twistLimit, twistLimit);
					const float twist = c.FrictionTwist - previousTwist;
					a.W -= c.TwistA * twist;
					b.W += c.TwistB * twist;

					// Rolling resistance: the turning across the normal, up to the push times the arm.
					if (c.RollingArm > 0.0f)
					{
						const float rollingLimit = c.RollingArm * pushed;
						auto roll = [&](const glm::vec3& axis, const glm::vec3& turnA, const glm::vec3& turnB, float mass, float& accumulated)
						{
							const float speed = glm::dot(b.W - a.W, axis);
							const float previous = accumulated;
							accumulated = std::clamp(previous - speed * mass, -rollingLimit, rollingLimit);
							const float impulse = accumulated - previous;
							a.W -= turnA * impulse;
							b.W += turnB * impulse;
						};
						roll(c.T1, c.RollA1, c.RollB1, c.MassRoll1, c.Rolling1);
						roll(c.T2, c.RollA2, c.RollB2, c.MassRoll2, c.Rolling2);
					}
				}

				// Alternate the order of the points each pass: no point gets all of an impact.
				const int count = static_cast<int>(c.Points.size());
				for (int n = 0; n < count; ++n)
				{
					PointConstraint& p = c.Points[static_cast<size_t>(iteration % 2 == 0 ? n : count - 1 - n)];
					const float vn = glm::dot(b.V - a.V, c.Normal) + glm::dot(b.W, p.CrossB) - glm::dot(a.W, p.CrossA);
					// A corner still apart (negative depth) may come closer, just not past the surface this step.
					const float target = p.Bounce > 0.0f ? p.Bounce : std::min(p.Depth, 0.0f) / dt;
					const float previous = p.Normal;
					p.Normal = std::max(previous + (target - vn) * p.MassNormal, 0.0f);
					const float impulse = p.Normal - previous;
					largestChange = std::max(largestChange, std::abs(impulse));
					a.V -= c.Normal * (impulse * a.InverseMass);
					a.W -= p.TurnA * impulse;
					b.V += c.Normal * (impulse * b.InverseMass);
					b.W += p.TurnB * impulse;
				}
			}

			// Settled: no impulse moved by more than a hundred-thousandth (velocities by about as many
			// m/s per kg), so the passes left would change nothing visible. Joints always get every pass.
			if (joints.empty() && iteration >= 3 && largestChange < 1e-5f) break;

			// Ball, hinge and rope joints: the anchors' relative speed, plus a share of their gap (Baumgarte).
			for (JointConstraint& j : joints)
			{
				if (j.Joint->Type == JointComponent::Kind::Spring) continue;
				SolverBody& a = solverBodies[static_cast<size_t>(j.A)];
				SolverBody& b = j.B >= 0 ? solverBodies[static_cast<size_t>(j.B)] : solverWorld;
				const glm::vec3 gap = j.PointA - j.PointB;
				if (j.Joint->Type == JointComponent::Kind::Hinge)
				{
					// The motor (before the limits: they win), up to its torque over the step.
					if (j.Joint->UseMotor)
					{
						const float mass = AngularMass(a, b, j.AxisB);
						const float most = std::max(j.Joint->MotorTorque, 0.0f) * dt;
						float impulse = (glm::radians(j.Joint->MotorSpeed) - glm::dot(AngularOf(a) - AngularOf(b), j.AxisB)) * mass;
						const float previous = j.MotorImpulse;
						j.MotorImpulse = std::clamp(previous + impulse, -most, most);
						impulse = j.MotorImpulse - previous;
						ApplyAngularImpulse(a, j.AxisB * impulse);
						ApplyAngularImpulse(b, -j.AxisB * impulse);
					}
					// Limits: past one, push back toward it (it only pushes, like a rope only pulls).
					if (j.Joint->UseLimits)
					{
						const float lower = glm::radians(std::min(j.Joint->LowerAngle, j.Joint->UpperAngle));
						const float upper = glm::radians(std::max(j.Joint->LowerAngle, j.Joint->UpperAngle));
						const float mass = AngularMass(a, b, j.AxisB);
						const float speed = glm::dot(AngularOf(a) - AngularOf(b), j.AxisB);
						float impulse = 0.0f;
						if (j.Angle < lower) impulse = std::max((0.2f / dt * (lower - j.Angle) - speed) * mass, 0.0f);
						else if (j.Angle > upper) impulse = std::min((0.2f / dt * (upper - j.Angle) - speed) * mass, 0.0f);
						ApplyAngularImpulse(a, j.AxisB * impulse);
						ApplyAngularImpulse(b, -j.AxisB * impulse);
					}
					// Only around the axis: no turn across it, and the two axes brought back together.
					const glm::vec3 error = glm::cross(j.AxisA, j.AxisB);   // A turned this way lines its axis up with B's
					for (const glm::vec3& side : { j.Side1, j.Side2 })
					{
						const float mass = AngularMass(a, b, side);
						const float speed = glm::dot(AngularOf(a) - AngularOf(b), side);
						const float impulse = (0.2f / dt * glm::dot(error, side) - speed) * mass;
						ApplyAngularImpulse(a, side * impulse);
						ApplyAngularImpulse(b, -side * impulse);
					}
				}
				if (j.Joint->Type == JointComponent::Kind::Slider)
				{
					const glm::vec3 n = j.AxisB;
					// The motor along the axis, up to its force over the step.
					if (j.Joint->UseMotor)
					{
						const float mass = EffectiveMass(a, b, j.RA, j.RB, n);
						const float most = std::max(j.Joint->MotorTorque, 0.0f) * dt;
						float impulse = (j.Joint->MotorSpeed - glm::dot(PointVelocity(a, j.RA) - PointVelocity(b, j.RB), n)) * mass;
						const float previous = j.MotorImpulse;
						j.MotorImpulse = std::clamp(previous + impulse, -most, most);
						impulse = j.MotorImpulse - previous;
						ApplyImpulse(a, j.RA, n * impulse);
						ApplyImpulse(b, j.RB, -n * impulse);
					}
					if (j.Joint->UseLimits)
					{
						const float lower = std::min(j.Joint->LowerDistance, j.Joint->UpperDistance);
						const float upper = std::max(j.Joint->LowerDistance, j.Joint->UpperDistance);
						const float mass = EffectiveMass(a, b, j.RA, j.RB, n);
						const float speed = glm::dot(PointVelocity(a, j.RA) - PointVelocity(b, j.RB), n);
						float impulse = 0.0f;
						if (j.Angle < lower) impulse = std::max((0.2f / dt * (lower - j.Angle) - speed) * mass, 0.0f);
						else if (j.Angle > upper) impulse = std::min((0.2f / dt * (upper - j.Angle) - speed) * mass, 0.0f);
						ApplyImpulse(a, j.RA, n * impulse);
						ApplyImpulse(b, j.RB, -n * impulse);
					}
					// No turning against the other end, and no moving across the axis.
					for (int axis = 0; axis < 3; ++axis)
					{
						const glm::vec3 direction(axis == 0, axis == 1, axis == 2);
						const float mass = AngularMass(a, b, direction);
						const float speed = glm::dot(AngularOf(a) - AngularOf(b), direction);
						const float impulse = (0.2f / dt * j.TurnError[axis] - speed) * mass;
						ApplyAngularImpulse(a, direction * impulse);
						ApplyAngularImpulse(b, -direction * impulse);
					}
					for (const glm::vec3& side : { j.Side1, j.Side2 })
					{
						const float mass = EffectiveMass(a, b, j.RA, j.RB, side);
						const float speed = glm::dot(PointVelocity(a, j.RA) - PointVelocity(b, j.RB), side);
						const float impulse = -(speed + 0.2f / dt * glm::dot(gap, side)) * mass;
						ApplyImpulse(a, j.RA, side * impulse);
						ApplyImpulse(b, j.RB, -side * impulse);
					}
				}
				else if (j.Joint->Type == JointComponent::Kind::Ball || j.Joint->Type == JointComponent::Kind::Hinge)
				{
					for (int axis = 0; axis < 3; ++axis)
					{
						const glm::vec3 direction(axis == 0, axis == 1, axis == 2);
						const float mass = EffectiveMass(a, b, j.RA, j.RB, direction);
						const float speed = glm::dot(PointVelocity(a, j.RA) - PointVelocity(b, j.RB), direction);
						const float impulse = -(speed + 0.2f / dt * gap[axis]) * mass;
						ApplyImpulse(a, j.RA, direction * impulse);
						ApplyImpulse(b, j.RB, -direction * impulse);
					}
				}
				else
				{
					const float length = glm::length(gap);
					if (length <= j.Joint->Length || length < 1e-6f) continue;   // slack
					const glm::vec3 n = gap / length;
					const float mass = EffectiveMass(a, b, j.RA, j.RB, n);
					const float speed = glm::dot(PointVelocity(a, j.RA) - PointVelocity(b, j.RB), n);
					const float impulse = -(speed + 0.2f / dt * (length - j.Joint->Length)) * mass;
					if (impulse >= 0.0f) continue;   // a rope only pulls
					ApplyImpulse(a, j.RA, n * impulse);
					ApplyImpulse(b, j.RB, -n * impulse);
				}
			}
		}

		// The solved velocities back into the bodies that respond (the others were not changed).
		for (size_t i = 0; i < bodies.size(); ++i)
		{
			if (bodies[i].InverseMass <= 0.0f || !bodies[i].Rigidbody) continue;
			bodies[i].Rigidbody->Velocity = solverBodies[i].V;
			bodies[i].Rigidbody->AngularVelocity = solverBodies[i].W;
		}

		// Remember the impulses for the next step.
		for (const ContactConstraint& c : contacts)
		{
			auto& points = cache[PairKey{ c.KeyA, c.KeyB }];
			for (const PointConstraint& p : c.Points) points.push_back({ p.Point, p.Normal, p.Tangent1, p.Tangent2 });
		}
		for (auto& [key, points] : keptCache) cache.try_emplace(key, std::move(points));
		std::swap(m_Cache, m_NextCache);
		PairMap<CachedFriction>& frictionCache = m_NextFriction;
		frictionCache.clear();
		for (const ContactConstraint& c : contacts)
		{
			// Two contacts of one pair (the ground and a trunk): the one that carries the most.
			float pushed = 0.0f;
			for (const PointConstraint& p : c.Points) pushed += p.Normal;
			CachedFriction& kept = frictionCache[PairKey{ c.KeyA, c.KeyB }];
			if (pushed >= kept.Pushed) kept = { { c.FrictionT1, c.FrictionT2, c.FrictionTwist }, c.Normal, pushed };
		}
		for (const auto& [key, friction] : m_FrictionCache)
		{
			if (keptCache.count(key) || m_LastContacts.count(key)) frictionCache.try_emplace(key, friction);   // sleeping pairs keep theirs
		}
		std::swap(m_FrictionCache, m_NextFriction);

		// ---- Rest: a body that has stayed almost still keeps still (no slow creep of stacks). A real
		// speed (a hit, its support gone, a script) is above the threshold and wakes it at once. ----
		FlatMap<uint64, float>& rest = m_NextRest;
		rest.clear();
		std::vector<Entity> fallingAsleep;   // recorded where they end this step (after the last corrections)
		for (Body& body : bodies)
		{
			if (!body.Rigidbody || body.Rigidbody->Type != BodyType::Dynamic) continue;
			RigidbodyComponent& rb = *body.Rigidbody;
			const uint64 id = body.Owner.GetUUID();
			const bool slow = glm::length(rb.Velocity) < RestSpeed && glm::length(rb.AngularVelocity) < RestSpeed && rb.GravityScale != 0.0f;
			float& time = rest[id];
			time = slow && !body.Woke ? (m_RestTime.count(id) ? m_RestTime[id] : 0.0f) + dt : 0.0f;
			if (time >= RestDelay)
			{
				rb.Velocity = glm::vec3(0.0f);
				rb.AngularVelocity = glm::vec3(0.0f);
			}
			if (AllowSleep && !body.Sleeping && time >= SleepDelay) fallingAsleep.push_back(body.Owner);
		}
		std::swap(m_RestTime, m_NextRest);

		// ---- Positions and rotations ----
		for (Body& body : bodies)
		{
			if (!body.Moves || !body.Rigidbody) continue;
			RigidbodyComponent& rb = *body.Rigidbody;
			glm::vec3 delta = rb.Velocity * dt;
			if (rb.Type == BodyType::Dynamic) delta = Sweep(scene, body, delta);
			if (glm::dot(delta, delta) > 0.0f) MoveWorld(scene, body.Owner, delta);
			const glm::vec3 w = rb.AngularVelocity;
			if (glm::dot(w, w) > 1e-12f && !(rb.Type == BodyType::Dynamic && rb.FreezeRotation))
			{
				const glm::quat spin(0.0f, w.x, w.y, w.z);
				const glm::quat turned = glm::normalize(body.Rotation + (spin * body.Rotation) * (0.5f * dt));
				SetWorldRotation(scene, body.Owner, turned);
			}
		}
		// Penetration left: moved apart along the normal (translation only, by inverse mass).
		for (const ContactConstraint& c : contacts)
		{
			const Body& a = bodies[static_cast<size_t>(c.A)];
			const Body& b = bodies[static_cast<size_t>(c.B)];
			const float k = a.InverseMass + b.InverseMass;
			const float push = std::max(c.Depth - kSlop, 0.0f) * kCorrection / k;
			if (push <= 0.0f) continue;
			if (a.InverseMass > 0.0f) MoveWorld(scene, a.Owner, -c.Normal * (push * a.InverseMass));
			if (b.InverseMass > 0.0f) MoveWorld(scene, b.Owner, c.Normal * (push * b.InverseMass));
		}

		// Fallen asleep: remembered where they stand now (moved from there: woken).
		for (Entity entity : fallingAsleep)
		{
			const glm::mat4 world = scene.GetWorldMatrix(entity);
			m_Asleep[entity.GetUUID()] = { glm::vec3(world[3]), RotationOf(world) };
		}
	}
}
