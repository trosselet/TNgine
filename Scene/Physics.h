#ifndef PHYSICS_H__INCLUDED
#define PHYSICS_H__INCLUDED

// TNgine's own rigid body physics, no external library: gravity, forces, collisions with
// bounce and friction, triggers, collision events and ray casts, on the scene's components:
//
//   RigidbodyComponent        Dynamic (falls, gets pushed), Kinematic (moved by its Velocity),
//                             Static (or no rigidbody: a collider alone never moves)
//   BoxColliderComponent      oriented box (the entity's rotation and scale apply)
//   SphereColliderComponent   sphere
//   CapsuleColliderComponent  capsule along the entity's Y axis (characters)
//
// Bodies move and turn: boxes tip over edges and tumble, balls roll (FreezeRotation keeps a body
// upright). Box contacts have up to 4 points (face clipping), so stacks stand; impulses are kept
// from one step to the next (warm starting). Fixed time step (60 Hz by default).

#include <array>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "Scene.h"

namespace TNgine::Physics
{
	// A collider in world space.
	struct Shape
	{
		enum class Kind : uint8 { Box, Sphere, Capsule };
		Kind Type = Kind::Box;
		Entity Owner;
		glm::vec3 Center = glm::vec3(0.0f);
		glm::mat3 Axes = glm::mat3(1.0f);        // box: unit axes (columns)
		glm::vec3 HalfExtents = glm::vec3(0.5f); // box
		float Radius = 0.5f;                     // sphere, capsule
		float HalfSegment = 0.5f;                // capsule: half the distance between its end centres, along Axes[1]

		glm::vec3 SegmentA() const { return Center - Axes[1] * HalfSegment; }
		glm::vec3 SegmentB() const { return Center + Axes[1] * HalfSegment; }
		bool IsTrigger = false;

		glm::vec3 BoundsMin() const;
		glm::vec3 BoundsMax() const;
	};

	struct Contact
	{
		glm::vec3 Normal = glm::vec3(0.0f, 1.0f, 0.0f);   // from the first shape to the second
		float Depth = 0.0f;                                 // deepest penetration, > 0
		glm::vec3 Point = glm::vec3(0.0f);                  // the points' average
		// The contact manifold: 1 point (spheres, edge against edge) to 4 (a face on a face).
		int Count = 0;
		std::array<glm::vec3, 4> Points{};
		std::array<float, 4> Depths{};
	};

	// The entity's colliders in world space (none when it has none).
	std::vector<Shape> GetShapes(Scene& scene, Entity entity);
	// The same without allocating (hot paths): writes up to 3 shapes, returns how many.
	int GetShapes(Scene& scene, Entity entity, Shape (&out)[4]);

	// Moves a character (CharacterControllerComponent) by `delta` (world space, this frame's
	// motion: velocity x dt) through the colliders. The component's Grounded, HitSide, HitCeiling
	// and GroundNormal tell what happened; returns how far it really went.
	glm::vec3 MoveCharacter(Scene& scene, Entity entity, const glm::vec3& delta);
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
		int Iterations = 40;   // solver passes per step (more: steadier stacks)
		int MaxSubSteps = 5;   // a slow frame does not make the physics spiral
		float RestSpeed = 0.04f;     // below this (m/s and rad/s) for RestDelay seconds, a body is at rest:
		float RestDelay = 0.5f;      // its leftover speeds are dropped, so stacks do not creep
		bool AllowSleep = true;      // bodies at rest for SleepDelay seconds sleep: no gravity, no solving, no
		float SleepDelay = 1.0f;     // contact tests against other sleeping or static things (large scenes stay cheap)
		float WakeSpeed = 0.25f;     // a body this fast (m/s, rad/s) wakes the sleeping ones it touches (piles' small jolts do not)

		// Advances the simulation by dt (in fixed steps) and records this frame's events.
		void Step(Scene& scene, float dt);
		// One fixed step, now (tests, frame-by-frame stepping).
		void StepOnce(Scene& scene);

		// Begin / End of contacts and trigger overlaps during the last Step.
		const std::vector<CollisionEvent>& GetEvents() const { return m_Events; }
		// Forget contacts and time (play mode stopped, scene reloaded).
		void Reset();

		// Sleeping bodies wake when something moving touches them, their support goes, a script
		// sets their velocity or a force, they are moved, or a joint ties them to a moving body.
		bool IsSleeping(Entity entity) const { return entity && m_Asleep.count(entity.GetUUID()) > 0; }
		size_t GetSleepingCount() const { return m_Asleep.size(); }
		void WakeUp(Entity entity) { if (entity) { m_Asleep.erase(entity.GetUUID()); m_RestTime.erase(entity.GetUUID()); } }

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
		// Impulses of last step's contact points, reused when a point is found again (stability).
		struct CachedPoint
		{
			glm::vec3 Point = glm::vec3(0.0f);
			float Normal = 0.0f, Tangent1 = 0.0f, Tangent2 = 0.0f;
		};

		void Simulate(Scene& scene, float dt, std::unordered_map<PairKey, Touch, PairHash>& touching);

		float m_Accumulator = 0.0f;
		std::unordered_set<PairKey, PairHash> m_Touching;   // pairs in contact at the end of the last Step
		std::unordered_map<PairKey, std::vector<CachedPoint>, PairHash> m_Cache;   // warm starting
		std::unordered_map<PairKey, glm::vec3, PairHash> m_FrictionCache;           // each pair's friction impulses (T1, T2, twist)
		std::unordered_map<uint64, float> m_RestTime;   // how long each body has been almost still (resting: no creep)
		std::unordered_set<uint64> m_ConfiguredJoints;  // joints whose AutoConfigure ran this session
		struct SleepState
		{
			glm::vec3 Position = glm::vec3(0.0f);   // where it fell asleep (moved since: woken)
			glm::quat Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		};
		std::unordered_map<uint64, SleepState> m_Asleep;
		std::unordered_map<PairKey, Touch, PairHash> m_LastContacts;   // pairs touching in the last fixed step
		std::unordered_map<uint64, glm::quat> m_HingeRest;   // each hinge's rotation against its other end at the start (angle 0)
		std::vector<CollisionEvent> m_Events;
	};
}

#endif // !PHYSICS_H__INCLUDED
