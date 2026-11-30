#include "Physics.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <unordered_map>

namespace TNgine::Physics
{
	namespace
	{
		constexpr float kSlop = 0.005f;              // penetration left alone (no jitter at rest)
		constexpr float kCorrection = 0.8f;          // share of the remaining penetration removed per step
		constexpr float kBounceThreshold = 1.0f;     // slower impacts do not bounce (resting contacts stay put)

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

		bool BoxBox(const Shape& a, const Shape& b, Contact& contact)
		{
			const glm::vec3 d = b.Center - a.Center;
			float best = FLT_MAX;
			float bestOverlap = 0.0f;
			glm::vec3 bestAxis(0.0f, 1.0f, 0.0f);

			auto test = [&](glm::vec3 axis, bool face) -> bool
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
				const float biased = face ? overlap : overlap * 1.05f + 1e-4f;   // faces win ties: steadier normals
				if (biased < best)
				{
					best = biased;
					bestOverlap = overlap;
					bestAxis = distance < 0.0f ? -axis : axis;
				}
				return true;
			};

			for (int i = 0; i < 3; ++i) if (!test(a.Axes[i], true)) return false;
			for (int i = 0; i < 3; ++i) if (!test(b.Axes[i], true)) return false;
			for (int i = 0; i < 3; ++i)
			{
				for (int j = 0; j < 3; ++j)
				{
					if (!test(glm::cross(a.Axes[i], b.Axes[j]), false)) return false;
				}
			}

			contact.Normal = bestAxis;
			contact.Depth = bestOverlap;
			// B's deepest corner into A, moved half-way back: a point between the two surfaces.
			glm::vec3 corner = b.Center;
			for (int i = 0; i < 3; ++i)
			{
				const float side = glm::dot(b.Axes[i], bestAxis) > 0.0f ? -1.0f : 1.0f;
				corner += b.Axes[i] * (side * b.HalfExtents[i]);
			}
			contact.Point = corner + bestAxis * (bestOverlap * 0.5f);
			return true;
		}

		bool SphereSphere(const Shape& a, const Shape& b, Contact& contact)
		{
			const glm::vec3 d = b.Center - a.Center;
			const float distance = glm::length(d);
			const float overlap = a.Radius + b.Radius - distance;
			if (overlap < 0.0f) return false;
			contact.Normal = distance > 1e-6f ? d / distance : glm::vec3(0.0f, 1.0f, 0.0f);
			contact.Depth = overlap;
			contact.Point = a.Center + contact.Normal * (a.Radius - overlap * 0.5f);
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

			if (distance2 > 1e-12f)
			{
				if (distance2 > sphere.Radius * sphere.Radius) return false;
				const float distance = std::sqrt(distance2);
				contact.Normal = box.Axes * (diff / distance);
				contact.Depth = sphere.Radius - distance;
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
				contact.Depth = sphere.Radius + nearest;
			}
			contact.Point = box.Center + box.Axes * clamped;
			return true;
		}

		struct Body
		{
			Entity Owner;
			RigidbodyComponent* Rigidbody = nullptr;   // null: a static collider
			float InverseMass = 0.0f;
			bool Moves = false;                        // dynamic or kinematic
			float Restitution = 0.0f;
			float Friction = 0.5f;
		};

		struct ContactConstraint
		{
			int A = 0, B = 0;          // bodies
			Contact Data;
			bool Trigger = false;
			float Bounce = 0.0f;       // target separating speed
			float NormalImpulse = 0.0f;
		};

		glm::vec3 VelocityOf(const Body& body)
		{
			return body.Rigidbody && body.Moves ? body.Rigidbody->Velocity : glm::vec3(0.0f);
		}
	}

	glm::vec3 Shape::BoundsMin() const
	{
		if (Type == Kind::Sphere) return Center - glm::vec3(Radius);
		return Center - Abs(Axes) * HalfExtents;
	}

	glm::vec3 Shape::BoundsMax() const
	{
		if (Type == Kind::Sphere) return Center + glm::vec3(Radius);
		return Center + Abs(Axes) * HalfExtents;
	}

	std::vector<Shape> GetShapes(Scene& scene, Entity entity)
	{
		std::vector<Shape> shapes;
		auto* box = entity.TryGetComponent<BoxColliderComponent>();
		auto* sphere = entity.TryGetComponent<SphereColliderComponent>();
		if (!box && !sphere) return shapes;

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
			shapes.push_back(shape);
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
			shapes.push_back(shape);
		}
		return shapes;
	}

	bool Collide(const Shape& a, const Shape& b, Contact& contact)
	{
		using Kind = Shape::Kind;
		if (a.Type == Kind::Box && b.Type == Kind::Box) return BoxBox(a, b, contact);
		if (a.Type == Kind::Sphere && b.Type == Kind::Sphere) return SphereSphere(a, b, contact);
		if (a.Type == Kind::Box) return BoxSphere(a, b, contact);
		if (!BoxSphere(b, a, contact)) return false;
		contact.Normal = -contact.Normal;   // computed from the box (b) to the sphere (a)
		return true;
	}

	bool RaycastShape(const Shape& shape, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, float& distance, glm::vec3& normal)
	{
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

	bool Raycast(Scene& scene, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, RaycastHit& hit, bool includeTriggers, Entity ignore)
	{
		const float length = glm::length(direction);
		if (length < 1e-8f) return false;
		const glm::vec3 dir = direction / length;

		bool found = false;
		float best = maxDistance;
		auto consider = [&](entt::entity handle)
		{
			Entity entity = scene.Wrap(handle);
			if (!scene.IsActive(entity)) return;
			for (Entity p = entity; ignore && p; p = p.GetParent())
			{
				if (p == ignore) return;
			}
			for (const Shape& shape : GetShapes(scene, entity))
			{
				if (shape.IsTrigger && !includeTriggers) continue;
				float t = 0.0f;
				glm::vec3 normal;
				if (RaycastShape(shape, origin, dir, best, t, normal))
				{
					found = true;
					best = t;
					hit.Hit = entity;
					hit.Distance = t;
					hit.Point = origin + dir * t;
					hit.Normal = normal;
				}
			}
		};
		for (auto handle : scene.View<BoxColliderComponent>()) consider(handle);
		for (auto handle : scene.View<SphereColliderComponent>())
		{
			if (!scene.GetRegistry().all_of<BoxColliderComponent>(handle)) consider(handle);   // both: already done
		}
		return found;
	}

	// ------------------------------------------------------------------------------------------------
	// World
	// ------------------------------------------------------------------------------------------------

	void PhysicsWorld::Reset()
	{
		m_Accumulator = 0.0f;
		m_Touching.clear();
		m_Events.clear();
	}

	void PhysicsWorld::Step(Scene& scene, float dt)
	{
		m_Events.clear();
		m_Accumulator += std::max(dt, 0.0f);
		int steps = 0;
		std::unordered_map<PairKey, Touch, PairHash> touching;
		while (m_Accumulator >= FixedStep && steps < MaxSubSteps)
		{
			Simulate(scene, FixedStep, touching);
			m_Accumulator -= FixedStep;
			++steps;
		}
		if (steps == MaxSubSteps) m_Accumulator = std::min(m_Accumulator, FixedStep);   // drop what cannot be caught up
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
		for (const PairKey& key : m_Touching)
		{
			if (touching.count(key)) continue;
			CollisionEvent e;
			e.Type = CollisionEvent::Phase::End;
			e.A = scene.FindEntityByUUID(key.A);
			e.B = scene.FindEntityByUUID(key.B);
			if (!e.A || !e.B) continue;   // destroyed meanwhile
			const bool triggerA = (e.A.HasComponent<BoxColliderComponent>() && e.A.GetComponent<BoxColliderComponent>().IsTrigger) ||
				(e.A.HasComponent<SphereColliderComponent>() && e.A.GetComponent<SphereColliderComponent>().IsTrigger);
			const bool triggerB = (e.B.HasComponent<BoxColliderComponent>() && e.B.GetComponent<BoxColliderComponent>().IsTrigger) ||
				(e.B.HasComponent<SphereColliderComponent>() && e.B.GetComponent<SphereColliderComponent>().IsTrigger);
			e.Trigger = triggerA || triggerB;
			m_Events.push_back(e);
		}

		m_Touching.clear();
		for (const auto& [key, touch] : touching) m_Touching.insert(key);
	}

	void PhysicsWorld::StepOnce(Scene& scene)
	{
		m_Accumulator = FixedStep;
		Step(scene, 0.0f);
	}

	void PhysicsWorld::Simulate(Scene& scene, float dt, std::unordered_map<PairKey, Touch, PairHash>& touching)
	{
		// ---- Bodies: every active entity with a collider or a rigidbody ----
		std::vector<Body> bodies;
		std::unordered_map<entt::entity, int> bodyOf;
		auto addBody = [&](entt::entity handle)
		{
			if (bodyOf.count(handle)) return;
			Entity entity = scene.Wrap(handle);
			if (!scene.IsActive(entity)) return;
			Body body;
			body.Owner = entity;
			body.Rigidbody = entity.TryGetComponent<RigidbodyComponent>();
			if (body.Rigidbody)
			{
				body.Moves = body.Rigidbody->Type != BodyType::Static;
				body.InverseMass = body.Rigidbody->Type == BodyType::Dynamic && body.Rigidbody->Mass > 0.0f ? 1.0f / body.Rigidbody->Mass : 0.0f;
				body.Restitution = std::clamp(body.Rigidbody->Restitution, 0.0f, 1.0f);
				body.Friction = std::max(body.Rigidbody->Friction, 0.0f);
			}
			bodyOf[handle] = static_cast<int>(bodies.size());
			bodies.push_back(body);
		};
		for (auto handle : scene.View<RigidbodyComponent>()) addBody(handle);
		for (auto handle : scene.View<BoxColliderComponent>()) addBody(handle);
		for (auto handle : scene.View<SphereColliderComponent>()) addBody(handle);

		// ---- Forces ----
		for (Body& body : bodies)
		{
			if (!body.Rigidbody || body.Rigidbody->Type != BodyType::Dynamic) continue;
			RigidbodyComponent& rb = *body.Rigidbody;
			rb.Velocity += (Gravity * rb.GravityScale + rb.Force * body.InverseMass) * dt;
			rb.Velocity /= 1.0f + std::max(rb.LinearDamping, 0.0f) * dt;
			rb.Force = glm::vec3(0.0f);
		}

		// ---- Shapes, broad phase (sweep along X), narrow phase ----
		struct Item
		{
			Shape Data;
			int Body = 0;
			glm::vec3 Min, Max;
		};
		std::vector<Item> items;
		for (int i = 0; i < static_cast<int>(bodies.size()); ++i)
		{
			for (const Shape& shape : GetShapes(scene, bodies[static_cast<size_t>(i)].Owner))
			{
				items.push_back({ shape, i, shape.BoundsMin(), shape.BoundsMax() });
			}
		}
		std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.Min.x < b.Min.x; });

		std::vector<ContactConstraint> contacts;
		for (size_t i = 0; i < items.size(); ++i)
		{
			for (size_t j = i + 1; j < items.size() && items[j].Min.x <= items[i].Max.x; ++j)
			{
				const Item& a = items[i];
				const Item& b = items[j];
				if (a.Body == b.Body) continue;
				const Body& bodyA = bodies[static_cast<size_t>(a.Body)];
				const Body& bodyB = bodies[static_cast<size_t>(b.Body)];
				if (!bodyA.Moves && !bodyB.Moves) continue;   // two static things never meet
				if (a.Min.y > b.Max.y || b.Min.y > a.Max.y || a.Min.z > b.Max.z || b.Min.z > a.Max.z) continue;

				ContactConstraint c;
				if (!Collide(a.Data, b.Data, c.Data)) continue;
				c.A = a.Body;
				c.B = b.Body;
				c.Trigger = a.Data.IsTrigger || b.Data.IsTrigger;

				// Remembered once per entity pair, ordered by UUID (stable across frames).
				const uint64 idA = bodyA.Owner.GetUUID(), idB = bodyB.Owner.GetUUID();
				PairKey key{ std::min(idA, idB), std::max(idA, idB) };
				auto [it, inserted] = touching.try_emplace(key);
				if (inserted)
				{
					const bool flip = idA > idB;
					it->second.A = flip ? bodyB.Owner : bodyA.Owner;
					it->second.B = flip ? bodyA.Owner : bodyB.Owner;
					it->second.First = c.Data;
					if (flip) it->second.First.Normal = -it->second.First.Normal;
				}
				it->second.Trigger = it->second.Trigger || c.Trigger;

				if (!c.Trigger && bodyA.InverseMass + bodyB.InverseMass > 0.0f) contacts.push_back(c);
			}
		}

		// ---- Velocities: sequential impulses ----
		for (ContactConstraint& c : contacts)
		{
			const Body& a = bodies[static_cast<size_t>(c.A)];
			const Body& b = bodies[static_cast<size_t>(c.B)];
			const float approach = glm::dot(VelocityOf(b) - VelocityOf(a), c.Data.Normal);
			const float restitution = std::max(a.Restitution, b.Restitution);
			c.Bounce = approach < -kBounceThreshold ? -approach * restitution : 0.0f;
		}
		for (int iteration = 0; iteration < Iterations; ++iteration)
		{
			for (ContactConstraint& c : contacts)
			{
				Body& a = bodies[static_cast<size_t>(c.A)];
				Body& b = bodies[static_cast<size_t>(c.B)];
				const float k = a.InverseMass + b.InverseMass;
				const glm::vec3& n = c.Data.Normal;

				glm::vec3 relative = VelocityOf(b) - VelocityOf(a);
				const float vn = glm::dot(relative, n);
				float impulse = (c.Bounce - vn) / k;
				const float previous = c.NormalImpulse;
				c.NormalImpulse = std::max(previous + impulse, 0.0f);
				impulse = c.NormalImpulse - previous;
				if (a.InverseMass > 0.0f) a.Rigidbody->Velocity -= n * (impulse * a.InverseMass);
				if (b.InverseMass > 0.0f) b.Rigidbody->Velocity += n * (impulse * b.InverseMass);

				// Friction: against the sliding, at most mu times the push.
				relative = VelocityOf(b) - VelocityOf(a);
				glm::vec3 tangent = relative - n * glm::dot(relative, n);
				const float slide = glm::length(tangent);
				if (slide > 1e-5f)
				{
					tangent /= slide;
					const float mu = std::sqrt(a.Friction * b.Friction);
					const float friction = std::min(slide / k, mu * c.NormalImpulse);
					if (a.InverseMass > 0.0f) a.Rigidbody->Velocity += tangent * (friction * a.InverseMass);
					if (b.InverseMass > 0.0f) b.Rigidbody->Velocity -= tangent * (friction * b.InverseMass);
				}
			}
		}

		// ---- Positions ----
		for (Body& body : bodies)
		{
			if (!body.Moves || !body.Rigidbody) continue;
			const glm::vec3 delta = body.Rigidbody->Velocity * dt;
			if (glm::dot(delta, delta) > 0.0f) MoveWorld(scene, body.Owner, delta);
		}
		for (const ContactConstraint& c : contacts)
		{
			const Body& a = bodies[static_cast<size_t>(c.A)];
			const Body& b = bodies[static_cast<size_t>(c.B)];
			const float k = a.InverseMass + b.InverseMass;
			const float push = std::max(c.Data.Depth - kSlop, 0.0f) * kCorrection / k;
			if (push <= 0.0f) continue;
			if (a.InverseMass > 0.0f) MoveWorld(scene, a.Owner, -c.Data.Normal * (push * a.InverseMass));
			if (b.InverseMass > 0.0f) MoveWorld(scene, b.Owner, c.Data.Normal * (push * b.InverseMass));
		}
	}
}
