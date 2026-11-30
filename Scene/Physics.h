#ifndef PHYSICS_H__INCLUDED
#define PHYSICS_H__INCLUDED

// TNgine's own rigid body physics, no external library: gravity, forces, collisions with
// bounce and friction, triggers, collision events and ray casts, on the scene's components:
//
//   RigidbodyComponent        Dynamic (falls, gets pushed), Kinematic (moved by its Velocity),
//                             Static (or no rigidbody: a collider alone never moves)
//   BoxColliderComponent      oriented box (the entity's rotation and scale apply)
//   SphereColliderComponent   sphere
//
// Linear motion only for now: contacts push and slide bodies but never rotate them, which keeps
// stacks and characters stable. Fixed time step (60 Hz by default), several solver iterations.

#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <glm/glm.hpp>

#include "Scene.h"

namespace TNgine::Physics
{
	// A collider in world space.
	struct Shape
	{
		enum class Kind : uint8 { Box, Sphere };
		Kind Type = Kind::Box;
		Entity Owner;
		glm::vec3 Center = glm::vec3(0.0f);
		glm::mat3 Axes = glm::mat3(1.0f);        // box: unit axes (columns)
		glm::vec3 HalfExtents = glm::vec3(0.5f); // box
		float Radius = 0.5f;                     // sphere
		bool IsTrigger = false;

		glm::vec3 BoundsMin() const;
		glm::vec3 BoundsMax() const;
	};

	struct Contact
	{
		glm::vec3 Normal = glm::vec3(0.0f, 1.0f, 0.0f);   // from the first shape to the second
		float Depth = 0.0f;                                 // penetration, > 0
		glm::vec3 Point = glm::vec3(0.0f);
	};

	// The entity's colliders in world space (none when it has none).
	std::vector<Shape> GetShapes(Scene& scene, Entity entity);
	// Overlap test. False when the shapes are apart.
	bool Collide(const Shape& a, const Shape& b, Contact& contact);

	struct RaycastHit
	{
		Entity Hit;
		glm::vec3 Point = glm::vec3(0.0f);
		glm::vec3 Normal = glm::vec3(0.0f);
		float Distance = 0.0f;
	};
	// Closest collider along the ray (direction need not be normalized). Triggers are skipped
	// unless asked; `ignore` (e.g. the caster itself) is skipped with its children.
	bool Raycast(Scene& scene, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, RaycastHit& hit,
		bool includeTriggers = false, Entity ignore = {});
	bool RaycastShape(const Shape& shape, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, float& distance, glm::vec3& normal);

	struct CollisionEvent
	{
		enum class Phase : uint8 { Begin, End };
		Phase Type = Phase::Begin;
		Entity A, B;
		bool Trigger = false;                  // one of them is a trigger: no collision response
		glm::vec3 Normal = glm::vec3(0.0f);    // from A to B (Begin only)
		glm::vec3 Point = glm::vec3(0.0f);
	};

	class PhysicsWorld
	{
	public:
		glm::vec3 Gravity = glm::vec3(0.0f, -9.81f, 0.0f);
		float FixedStep = 1.0f / 60.0f;
		int Iterations = 8;
		int MaxSubSteps = 5;   // a slow frame does not make the physics spiral

		// Advances the simulation by dt (in fixed steps) and records this frame's events.
		void Step(Scene& scene, float dt);
		// One fixed step, now (tests, frame-by-frame stepping).
		void StepOnce(Scene& scene);

		// Begin / End of contacts and trigger overlaps during the last Step.
		const std::vector<CollisionEvent>& GetEvents() const { return m_Events; }
		// Forget contacts and time (play mode stopped, scene reloaded).
		void Reset();

	private:
		struct PairKey
		{
			uint64 A = 0, B = 0;
			bool operator==(const PairKey& o) const { return A == o.A && B == o.B; }
		};
		struct PairHash
		{
			size_t operator()(const PairKey& k) const { return std::hash<uint64>()(k.A) ^ (std::hash<uint64>()(k.B) * 0x9E3779B97F4A7C15ull); }
		};
		struct Touch
		{
			Entity A, B;
			bool Trigger = false;
			Contact First;
		};

		void Simulate(Scene& scene, float dt, std::unordered_map<PairKey, Touch, PairHash>& touching);

		float m_Accumulator = 0.0f;
		std::unordered_set<PairKey, PairHash> m_Touching;   // pairs in contact at the end of the last Step
		std::vector<CollisionEvent> m_Events;
	};
}

#endif // !PHYSICS_H__INCLUDED
