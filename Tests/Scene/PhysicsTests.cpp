#include <cmath>

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>

#include <Scene/Physics.h>
#include <Scene/SceneSerializer.h>

#include "TestHelpers.h"

using namespace TNgine;
using namespace TNgine::Physics;
using TNgine::Tests::Near;

namespace
{
	Entity Ground(Scene& scene)
	{
		Entity ground = scene.CreateEntity("Ground");
		ground.GetTransform().Position = { 0.0f, -0.5f, 0.0f };
		ground.GetTransform().Scale = { 40.0f, 1.0f, 40.0f };
		ground.AddComponent<BoxColliderComponent>();   // static: no rigidbody; top at y = 0
		return ground;
	}

	Entity Crate(Scene& scene, const std::string& name, const glm::vec3& position)
	{
		Entity crate = scene.CreateEntity(name);
		crate.GetTransform().Position = position;
		crate.AddComponent<BoxColliderComponent>();
		crate.AddComponent<RigidbodyComponent>();
		return crate;
	}

	Entity Ball(Scene& scene, const std::string& name, const glm::vec3& position, float radius = 0.5f)
	{
		Entity ball = scene.CreateEntity(name);
		ball.GetTransform().Position = position;
		ball.AddComponent<SphereColliderComponent>().Radius = radius;
		ball.AddComponent<RigidbodyComponent>();
		return ball;
	}

	void Run(PhysicsWorld& world, Scene& scene, float seconds)
	{
		for (float t = 0.0f; t < seconds; t += world.FixedStep) world.StepOnce(scene);
	}

	Shape Box(const glm::vec3& center, const glm::vec3& half, const glm::mat3& axes = glm::mat3(1.0f))
	{
		Shape s;
		s.Type = Shape::Kind::Box;
		s.Center = center;
		s.HalfExtents = half;
		s.Axes = axes;
		return s;
	}

	Shape Sphere(const glm::vec3& center, float radius)
	{
		Shape s;
		s.Type = Shape::Kind::Sphere;
		s.Center = center;
		s.Radius = radius;
		return s;
	}
}

TEST_SUITE("Physics")
{
	TEST_CASE("Shapes: overlap tests, normals from the first shape to the second")
	{
		Contact c;
		CHECK(Collide(Sphere({ 0, 0, 0 }, 1.0f), Sphere({ 1.5f, 0, 0 }, 1.0f), c));
		CHECK(Near(c.Normal, { 1, 0, 0 }));
		CHECK(c.Depth == doctest::Approx(0.5f));
		CHECK_FALSE(Collide(Sphere({ 0, 0, 0 }, 1.0f), Sphere({ 2.5f, 0, 0 }, 1.0f), c));

		CHECK(Collide(Box({ 0, 0, 0 }, { 1, 1, 1 }), Box({ 0, 1.8f, 0 }, { 1, 1, 1 }), c));
		CHECK(Near(c.Normal, { 0, 1, 0 }));
		CHECK(c.Depth == doctest::Approx(0.2f));
		CHECK_FALSE(Collide(Box({ 0, 0, 0 }, { 1, 1, 1 }), Box({ 0, 2.1f, 0 }, { 1, 1, 1 }), c));

		// A box turned 45 degrees: its corner reaches sqrt(2) along X.
		const glm::mat3 turned = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::quarter_pi<float>(), glm::vec3(0, 1, 0)));
		CHECK(Collide(Box({ 0, 0, 0 }, { 1, 1, 1 }, turned), Box({ 2.3f, 0, 0 }, { 1, 1, 1 }), c));
		CHECK_FALSE(Collide(Box({ 0, 0, 0 }, { 1, 1, 1 }, turned), Box({ 2.5f, 0, 0 }, { 1, 1, 1 }), c));

		// Box and sphere, both orders; a centre inside the box goes out through the nearest face.
		CHECK(Collide(Box({ 0, 0, 0 }, { 1, 1, 1 }), Sphere({ 0, 1.4f, 0 }, 0.5f), c));
		CHECK(Near(c.Normal, { 0, 1, 0 }));
		CHECK(c.Depth == doctest::Approx(0.1f));
		CHECK(Collide(Sphere({ 0, 1.4f, 0 }, 0.5f), Box({ 0, 0, 0 }, { 1, 1, 1 }), c));
		CHECK(Near(c.Normal, { 0, -1, 0 }));
		CHECK(Collide(Box({ 0, 0, 0 }, { 1, 1, 1 }), Sphere({ 0.8f, 0, 0 }, 0.5f), c));
		CHECK(Near(c.Normal, { 1, 0, 0 }));
		CHECK(c.Depth == doctest::Approx(0.7f));
		CHECK_FALSE(Collide(Box({ 0, 0, 0 }, { 1, 1, 1 }), Sphere({ 1.4f, 1.4f, 0 }, 0.5f), c));   // the corner is further
	}

	TEST_CASE("World shapes follow the entity's transform and the collider's size")
	{
		Scene scene;
		Entity e = scene.CreateEntity("E");
		e.GetTransform().Position = { 1, 2, 3 };
		e.GetTransform().Scale = { 2, 4, 2 };
		e.AddComponent<BoxColliderComponent>().Offset = { 0, 0.5f, 0 };
		e.AddComponent<SphereColliderComponent>().Radius = 0.5f;
		const std::vector<Shape> shapes = GetShapes(scene, e);
		REQUIRE(shapes.size() == 2);
		CHECK(Near(shapes[0].Center, { 1, 4, 3 }));          // offset scaled
		CHECK(Near(shapes[0].HalfExtents, { 1, 2, 1 }));
		CHECK(shapes[1].Radius == doctest::Approx(2.0f));     // largest axis
		CHECK(GetShapes(scene, scene.CreateEntity("None")).empty());
	}

	TEST_CASE("A falling crate lands on the ground and stays there; a stack stays up")
	{
		Scene scene;
		Ground(scene);
		Entity crate = Crate(scene, "Crate", { 0, 3, 0 });
		Entity top = Crate(scene, "Top", { 0.1f, 4.5f, 0 });
		Entity third = Crate(scene, "Third", { -0.1f, 6.0f, 0 });
		PhysicsWorld world;
		Run(world, scene, 4.0f);

		CHECK(crate.GetTransform().Position.y == doctest::Approx(0.5f).epsilon(0.02));
		CHECK(top.GetTransform().Position.y == doctest::Approx(1.5f).epsilon(0.02));
		CHECK(third.GetTransform().Position.y == doctest::Approx(2.5f).epsilon(0.02));
		CHECK(glm::length(crate.GetComponent<RigidbodyComponent>().Velocity) < 0.05f);

		// At rest it does not creep.
		const glm::vec3 before = third.GetTransform().Position;
		Run(world, scene, 2.0f);
		CHECK(glm::length(third.GetTransform().Position - before) < 0.01f);
	}

	TEST_CASE("Bounce, friction, kinematic bodies, damping-free gravity")
	{
		Scene scene;
		Ground(scene);

		// Free fall: v = g t.
		Entity faller = Ball(scene, "Faller", { 100, 50, 0 });
		faller.GetComponent<RigidbodyComponent>().LinearDamping = 0.0f;
		// Bouncy ball dropped from 3 m comes back up high; a dead one does not.
		Entity bouncy = Ball(scene, "Bouncy", { 0, 3, 0 });
		bouncy.GetComponent<RigidbodyComponent>().Restitution = 0.9f;
		Entity dead = Ball(scene, "Dead", { 3, 3, 0 });
		dead.GetComponent<RigidbodyComponent>().Restitution = 0.0f;

		PhysicsWorld world;
		Run(world, scene, 1.0f);
		CHECK(faller.GetComponent<RigidbodyComponent>().Velocity.y == doctest::Approx(-9.81f).epsilon(0.03));

		float bouncyPeak = 0.0f, deadPeak = 0.0f;
		for (int i = 0; i < 90; ++i)   // 1.5 s after the impact
		{
			world.StepOnce(scene);
			bouncyPeak = std::max(bouncyPeak, bouncy.GetTransform().Position.y);
			deadPeak = std::max(deadPeak, dead.GetTransform().Position.y);
		}
		CHECK(bouncyPeak > 1.8f);
		CHECK(deadPeak < 0.7f);

		// Sliding: friction stops a crate, an icy one keeps going.
		Scene floor;
		Ground(floor);
		Entity rough = Crate(floor, "Rough", { 0, 0.5f, 0 });
		rough.GetComponent<RigidbodyComponent>().Velocity = { 5, 0, 0 };
		rough.GetComponent<RigidbodyComponent>().Friction = 0.8f;
		Entity icy = Crate(floor, "Icy", { 0, 0.5f, 5 });
		icy.GetComponent<RigidbodyComponent>().Velocity = { 5, 0, 0 };
		icy.GetComponent<RigidbodyComponent>().Friction = 0.0f;
		icy.GetComponent<RigidbodyComponent>().LinearDamping = 0.0f;
		PhysicsWorld world2;
		Run(world2, floor, 2.0f);
		CHECK(std::abs(rough.GetComponent<RigidbodyComponent>().Velocity.x) < 0.05f);
		CHECK(icy.GetComponent<RigidbodyComponent>().Velocity.x == doctest::Approx(5.0f).epsilon(0.02));
		CHECK(icy.GetTransform().Position.x > 9.0f);

		// A kinematic wall moving +X pushes a crate and is never pushed back.
		Scene push;
		Ground(push);
		Entity wall = push.CreateEntity("Wall");
		wall.GetTransform().Position = { -1.2f, 1, 0 };
		wall.GetTransform().Scale = { 1, 2, 3 };
		wall.AddComponent<BoxColliderComponent>();
		auto& wallBody = wall.AddComponent<RigidbodyComponent>();
		wallBody.Type = BodyType::Kinematic;
		wallBody.Velocity = { 2, 0, 0 };
		Entity box = Crate(push, "Box", { 0, 0.5f, 0 });
		PhysicsWorld world3;
		Run(world3, push, 1.0f);
		CHECK(wall.GetTransform().Position.x == doctest::Approx(0.8f).epsilon(0.03));   // moved by its velocity only
		CHECK(wall.GetTransform().Position.y == doctest::Approx(1.0f));                 // no gravity
		CHECK(box.GetTransform().Position.x > wall.GetTransform().Position.x + 0.9f);   // in front of it
	}

	TEST_CASE("Collision and trigger events: Begin once, End when apart")
	{
		Scene scene;
		Entity ground = Ground(scene);
		Entity zone = scene.CreateEntity("Zone");
		zone.GetTransform().Position = { 0, 3, 0 };
		zone.AddComponent<BoxColliderComponent>().IsTrigger = true;
		Entity ball = Ball(scene, "Ball", { 0, 6, 0 }, 0.25f);
		ball.GetComponent<RigidbodyComponent>().Restitution = 0.0f;   // lands without bouncing (each bounce is a new contact)

		PhysicsWorld world;
		int triggerBegin = 0, triggerEnd = 0, groundBegin = 0, groundEnd = 0;
		for (int frame = 0; frame < 240; ++frame)
		{
			world.Step(scene, 1.0f / 60.0f);
			for (const CollisionEvent& e : world.GetEvents())
			{
				const bool withZone = e.A == zone || e.B == zone;
				const bool withGround = e.A == ground || e.B == ground;
				CHECK((e.A == ball || e.B == ball));
				if (withZone)
				{
					CHECK(e.Trigger);
					(e.Type == CollisionEvent::Phase::Begin ? triggerBegin : triggerEnd)++;
				}
				if (withGround)
				{
					CHECK_FALSE(e.Trigger);
					(e.Type == CollisionEvent::Phase::Begin ? groundBegin : groundEnd)++;
				}
			}
		}
		CHECK(triggerBegin == 1);   // fell through the trigger: no collision with it
		CHECK(triggerEnd == 1);
		CHECK(groundBegin == 1);    // landed and stays: one Begin, no End (no flicker at rest)
		CHECK(groundEnd == 0);
		CHECK(ball.GetTransform().Position.y == doctest::Approx(0.25f).epsilon(0.03));

		// Taken away: End.
		ball.GetTransform().Position.y = 10.0f;
		world.Step(scene, 1.0f / 60.0f);
		bool ended = false;
		for (const CollisionEvent& e : world.GetEvents()) ended |= e.Type == CollisionEvent::Phase::End && (e.A == ground || e.B == ground);
		CHECK(ended);
	}

	TEST_CASE("Raycast: closest collider, normal, triggers and ignored entities skipped")
	{
		Scene scene;
		Entity ground = Ground(scene);
		Entity near = scene.CreateEntity("Near");
		near.GetTransform().Position = { 0, 0, 5 };
		near.AddComponent<SphereColliderComponent>().Radius = 1.0f;
		Entity far = scene.CreateEntity("Far");
		far.GetTransform().Position = { 0, 0, 10 };
		far.AddComponent<BoxColliderComponent>();
		Entity zone = scene.CreateEntity("Zone");
		zone.GetTransform().Position = { 0, 0, 2 };
		zone.AddComponent<BoxColliderComponent>().IsTrigger = true;

		RaycastHit hit;
		REQUIRE(Raycast(scene, { 0, 0, 0 }, { 0, 0, 1 }, 100.0f, hit));
		CHECK(hit.Hit == near);
		CHECK(hit.Distance == doctest::Approx(4.0f));
		CHECK(Near(hit.Normal, { 0, 0, -1 }));
		REQUIRE(Raycast(scene, { 0, 0, 0 }, { 0, 0, 1 }, 100.0f, hit, true));
		CHECK(hit.Hit == zone);
		REQUIRE(Raycast(scene, { 0, 0, 0 }, { 0, 0, 3 }, 100.0f, hit, false, near));   // not normalized; ignoring Near
		CHECK(hit.Hit == far);
		CHECK(hit.Distance == doctest::Approx(9.5f));
		CHECK_FALSE(Raycast(scene, { 0, 0, 0 }, { 0, 0, 1 }, 3.0f, hit));              // too short

		REQUIRE(Raycast(scene, { 3, 10, 3 }, { 0, -1, 0 }, 100.0f, hit));
		CHECK(hit.Hit == ground);
		CHECK(hit.Point.y == doctest::Approx(0.0f).epsilon(0.001));
		CHECK(Near(hit.Normal, { 0, 1, 0 }));

		// Rotated box: the ray meets its turned face.
		Entity turned = scene.CreateEntity("Turned");
		turned.GetTransform().Position = { 20, 0, 0 };
		turned.GetTransform().Rotation = { 0, glm::quarter_pi<float>(), 0 };
		turned.AddComponent<BoxColliderComponent>();
		REQUIRE(Raycast(scene, { 20, 0, -5 }, { 0, 0, 1 }, 100.0f, hit));
		CHECK(hit.Hit == turned);
		CHECK(hit.Distance == doctest::Approx(5.0f - std::sqrt(0.5f)).epsilon(0.001));
	}

	TEST_CASE("Child bodies move in world space; inactive entities are left out; saved")
	{
		Scene scene;
		Ground(scene);
		Entity holder = scene.CreateEntity("Holder");
		holder.GetTransform().Position = { 5, 0, 0 };
		holder.GetTransform().Scale = { 2, 2, 2 };
		Entity ball = scene.CreateEntity("Ball", holder);
		ball.GetTransform().Position = { 0, 2, 0 };   // world y = 4
		ball.AddComponent<SphereColliderComponent>().Radius = 0.25f;   // world radius 0.5
		ball.AddComponent<RigidbodyComponent>();
		Entity off = Crate(scene, "Off", { -5, 3, 0 });
		off.GetComponent<TagComponent>().Active = false;

		PhysicsWorld world;
		Run(world, scene, 3.0f);
		CHECK(scene.GetWorldPosition(ball).y == doctest::Approx(0.5f).epsilon(0.03));
		CHECK(scene.GetWorldPosition(ball).x == doctest::Approx(5.0f));
		CHECK(off.GetTransform().Position.y == doctest::Approx(3.0f));   // inactive: frozen

		// Saved and loaded.
		auto& body = off.GetComponent<RigidbodyComponent>();
		body.Type = BodyType::Kinematic;
		body.Mass = 3.0f;
		body.Velocity = { 1, 0, 0 };
		off.GetComponent<BoxColliderComponent>().IsTrigger = true;
		off.GetComponent<BoxColliderComponent>().Size = { 2, 1, 1 };
		SceneSerializerContext context;
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, context), context));
		Entity copy = loaded.FindEntityByName("Off");
		REQUIRE(copy.HasComponent<RigidbodyComponent>());
		CHECK(copy.GetComponent<RigidbodyComponent>().Type == BodyType::Kinematic);
		CHECK(copy.GetComponent<RigidbodyComponent>().Mass == doctest::Approx(3.0f));
		CHECK(Near(copy.GetComponent<RigidbodyComponent>().Velocity, { 1, 0, 0 }));
		CHECK(copy.GetComponent<BoxColliderComponent>().IsTrigger);
		CHECK(Near(copy.GetComponent<BoxColliderComponent>().Size, { 2, 1, 1 }));
		CHECK(loaded.FindEntityByName("Ball").GetComponent<SphereColliderComponent>().Radius == doctest::Approx(0.25f));
	}

	TEST_CASE("Rotation: manifolds, settling flat, tipping over an edge, rolling, frozen rotation")
	{
		// A face on a face: 4 contact points.
		Contact c;
		REQUIRE(Collide(Box({ 0, 0, 0 }, { 1, 1, 1 }), Box({ 0.2f, 1.95f, 0.1f }, { 0.5f, 1, 0.5f }), c));
		CHECK(c.Count == 4);
		CHECK(c.Depth == doctest::Approx(0.05f).epsilon(0.01));
		for (int i = 0; i < c.Count; ++i) CHECK(c.Points[static_cast<size_t>(i)].y == doctest::Approx(0.975f).epsilon(0.01));

		// A tower of 6 crates placed on each other stands still.
		{
			Scene scene;
			Ground(scene);
			std::vector<Entity> tower;
			for (int i = 0; i < 6; ++i) tower.push_back(Crate(scene, "Level " + std::to_string(i), { (i % 2) * 0.08f, 0.5f + i * 1.0f, 0 }));
			PhysicsWorld world;
			Run(world, scene, 5.0f);
			for (int i = 0; i < 6; ++i)
			{
				const glm::vec3 p = tower[static_cast<size_t>(i)].GetTransform().Position;
				CHECK(p.y == doctest::Approx(0.5f + i * 1.0f).epsilon(0.01));
				CHECK(std::abs(p.x - (i % 2) * 0.08f) < 0.02f);
				CHECK(glm::length(tower[static_cast<size_t>(i)].GetTransform().Rotation) < 0.02f);
			}
		}

		// Dropped tilted on a corner: ends up flat on a face.
		{
			Scene scene;
			Ground(scene);
			Entity crate = Crate(scene, "Tilted", { 0, 2, 0 });
			crate.GetTransform().Rotation = { glm::radians(25.0f), glm::radians(10.0f), glm::radians(35.0f) };
			PhysicsWorld world;
			Run(world, scene, 5.0f);
			const glm::mat3 r = glm::mat3_cast(crate.GetTransform().GetRotationQuat());
			float upright = 0.0f;   // one of its axes points up
			for (int k = 0; k < 3; ++k) upright = std::max(upright, std::abs(r[k].y));
			CHECK(upright > 0.995f);
			CHECK(crate.GetTransform().Position.y == doctest::Approx(0.5f).epsilon(0.03));
			CHECK(glm::length(crate.GetComponent<RigidbodyComponent>().AngularVelocity) < 0.05f);
		}

		// Mostly past a ledge: it tips over and falls; frozen, it cannot turn and stays.
		for (bool frozen : { false, true })
		{
			Scene scene;
			Ground(scene);
			Entity ledge = scene.CreateEntity("Ledge");
			ledge.GetTransform().Position = { -2, 1, 0 };
			ledge.GetTransform().Scale = { 4, 2, 4 };   // top at y = 2, edge at x = 0
			ledge.AddComponent<BoxColliderComponent>();
			Entity crate = Crate(scene, "Crate", { 0.3f, 2.5f, 0 });   // 80% past the edge
			crate.GetComponent<RigidbodyComponent>().FreezeRotation = frozen;
			PhysicsWorld world;
			float spin = 0.0f;
			for (int i = 0; i < 180; ++i)
			{
				world.StepOnce(scene);
				spin = std::max(spin, glm::length(crate.GetComponent<RigidbodyComponent>().AngularVelocity));
			}
			if (frozen)
			{
				// It cannot turn: it stays on the 20% that is still supported, upright.
				CHECK(crate.GetTransform().Position.y == doctest::Approx(2.5f).epsilon(0.01));
				CHECK(spin == doctest::Approx(0.0f));
				CHECK(Near(crate.GetTransform().Rotation, { 0, 0, 0 }));
			}
			else
			{
				CHECK(crate.GetTransform().Position.y < 1.0f);   // tipped over the edge and fell
				CHECK(spin > 1.0f);
			}
		}

		// A ball on a slope rolls: its spin matches its speed (no sliding), around the right axis.
		{
			Scene scene;
			Entity slope = scene.CreateEntity("Slope");
			slope.GetTransform().Rotation = { 0, 0, glm::radians(-20.0f) };   // going down towards +X
			slope.GetTransform().Scale = { 60, 1, 10 };
			slope.AddComponent<BoxColliderComponent>();
			Entity ball = Ball(scene, "Ball", { -10.0f, 0.0f, 0.0f }, 0.5f);
			ball.GetTransform().Position.y = 10.0f * std::tan(glm::radians(20.0f)) + 0.5f / std::cos(glm::radians(20.0f)) + 0.53f;
			auto& body = ball.GetComponent<RigidbodyComponent>();
			body.Friction = 0.9f;
			body.LinearDamping = 0.0f;
			body.AngularDamping = 0.0f;
			body.Restitution = 0.0f;
			PhysicsWorld world;
			Run(world, scene, 1.5f);
			const float speed = glm::length(body.Velocity);
			CHECK(speed > 2.0f);
			CHECK(body.Velocity.x > 0.0f);
			CHECK(glm::length(body.AngularVelocity) * 0.5f == doctest::Approx(speed).epsilon(0.1));
			CHECK(body.AngularVelocity.z < 0.0f);   // rolling towards +X turns around -Z
			// Rolling (5/7 g sin) is slower than sliding (g sin): a = v / t.
			CHECK(speed / 1.5f < 9.81f * std::sin(glm::radians(20.0f)) * 0.85f);
		}
	}

	TEST_CASE("Capsules: contacts with every shape, ray casts, a standing character, a lying capsule")
	{
		Shape capsule;
		capsule.Type = Shape::Kind::Capsule;
		capsule.Center = { 0, 1, 0 };
		capsule.Radius = 0.5f;
		capsule.HalfSegment = 0.5f;   // 2 m end to end

		Contact c;
		CHECK(Collide(capsule, Sphere({ 0.9f, 1.4f, 0 }, 0.5f), c));   // beside the body
		CHECK(Near(c.Normal, { 1, 0, 0 }));
		CHECK(c.Depth == doctest::Approx(0.1f).epsilon(0.01));
		CHECK(Collide(Sphere({ 0, 2.4f, 0 }, 0.5f), capsule, c));      // on its top end
		CHECK(Near(c.Normal, { 0, -1, 0 }));
		CHECK_FALSE(Collide(capsule, Sphere({ 0, 2.6f, 0 }, 0.5f), c));
		CHECK(Collide(Box({ 0, -0.45f, 0 }, { 5, 0.5f, 5 }), capsule, c));   // standing on a floor
		CHECK(Near(c.Normal, { 0, 1, 0 }));
		CHECK(c.Depth == doctest::Approx(0.05f).epsilon(0.01));
		CHECK(Collide(capsule, Box({ 0, -0.45f, 0 }, { 5, 0.5f, 5 }), c));
		CHECK(Near(c.Normal, { 0, -1, 0 }));
		Shape other = capsule;
		other.Center = { 0.9f, 1.0f, 0 };
		CHECK(Collide(capsule, other, c));                               // side by side: a line of contact
		CHECK(Near(c.Normal, { 1, 0, 0 }));
		CHECK(c.Count >= 2);

		// Lying down on a floor: both round ends touch.
		Shape lying = capsule;
		lying.Center = { 0, 0.45f, 0 };
		lying.Axes = glm::mat3(glm::vec3(0, -1, 0), glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
		CHECK(Collide(Box({ 0, -0.5f, 0 }, { 5, 0.5f, 5 }), lying, c));
		CHECK(c.Count == 2);

		// Rays: the body, a round end, a miss.
		float t = 0.0f;
		glm::vec3 n;
		REQUIRE(RaycastShape(capsule, { 5, 1, 0 }, { -1, 0, 0 }, 100.0f, t, n));
		CHECK(t == doctest::Approx(4.5f));
		CHECK(Near(n, { 1, 0, 0 }));
		REQUIRE(RaycastShape(capsule, { 0, 10, 0 }, { 0, -1, 0 }, 100.0f, t, n));
		CHECK(t == doctest::Approx(8.0f));
		CHECK(Near(n, { 0, 1, 0 }));
		CHECK_FALSE(RaycastShape(capsule, { 5, 3, 0 }, { -1, 0, 0 }, 100.0f, t, n));

		// A character: a capsule with frozen rotation stands on the ground.
		Scene scene;
		Ground(scene);
		Entity hero = scene.CreateEntity("Hero");
		hero.GetTransform().Position = { 0, 3, 0 };
		hero.AddComponent<CapsuleColliderComponent>();   // radius 0.5, height 2
		hero.AddComponent<RigidbodyComponent>().FreezeRotation = true;
		// A capsule lying on its side settles on its length.
		Entity log = scene.CreateEntity("Log");
		log.GetTransform().Position = { 4, 2, 0 };
		log.GetTransform().Rotation = { 0, 0, glm::half_pi<float>() };
		log.AddComponent<CapsuleColliderComponent>();
		log.AddComponent<RigidbodyComponent>().Friction = 0.8f;
		PhysicsWorld world;
		Run(world, scene, 3.0f);
		CHECK(hero.GetTransform().Position.y == doctest::Approx(1.0f).epsilon(0.02));
		CHECK(Near(hero.GetTransform().Rotation, { 0, 0, 0 }));
		CHECK(log.GetTransform().Position.y == doctest::Approx(0.5f).epsilon(0.03));
		const glm::vec3 axis = glm::mat3_cast(log.GetTransform().GetRotationQuat())[1];
		CHECK(std::abs(axis.y) < 0.05f);   // still lying

		RaycastHit hit;
		REQUIRE(Raycast(scene, { 0, 1, -10 }, { 0, 0, 1 }, 100.0f, hit));
		CHECK(hit.Hit == hero);
	}

	TEST_CASE("Joints: pendulum, rope, spring, chain, saved")
	{
		// A pendulum: a ball joint to a world point 2 m above, started to the side: it swings, its length stays.
		{
			Scene scene;
			Entity bob = scene.CreateEntity("Bob");
			bob.GetTransform().Position = { 2, 5, 0 };
			bob.AddComponent<RigidbodyComponent>().LinearDamping = 0.0f;
			auto& joint = bob.AddComponent<JointComponent>();
			joint.Type = JointComponent::Kind::Ball;
			joint.Anchor = { -2, 0, 0 };   // the anchor 2 m to its left: the pivot (0, 5, 0)
			PhysicsWorld world;
			float lowest = 10.0f, leftmost = 10.0f;
			for (int i = 0; i < 180; ++i)
			{
				world.StepOnce(scene);
				const glm::vec3 p = bob.GetTransform().Position;
				lowest = std::min(lowest, p.y);
				leftmost = std::min(leftmost, p.x);
			}
			CHECK(Near(joint.ConnectedAnchor, { 0, 5, 0 }, 0.01f));   // set from where it was (AutoConfigure)
			const glm::vec3 anchor(scene.GetWorldMatrix(bob) * glm::vec4(-2, 0, 0, 1));   // the anchor turns with the body
			CHECK(glm::length(anchor - glm::vec3(0, 5, 0)) < 0.05f);
			CHECK(glm::length(bob.GetTransform().Position - glm::vec3(0, 5, 0)) == doctest::Approx(2.0f).epsilon(0.03));
			CHECK(lowest < 3.2f);       // swung down
			CHECK(leftmost < -1.0f);    // and over to the other side
		}

		// A rope 3 m long, the body 1 m below its point: it falls freely, then hangs at 3 m.
		{
			Scene scene;
			Entity load = scene.CreateEntity("Load");
			load.GetTransform().Position = { 0, 9, 0 };
			load.AddComponent<RigidbodyComponent>();
			auto& rope = load.AddComponent<JointComponent>();
			rope.Type = JointComponent::Kind::Rope;
			rope.AutoConfigure = false;
			rope.ConnectedAnchor = { 0, 10, 0 };
			rope.Length = 3.0f;
			PhysicsWorld world;
			for (int i = 0; i < 20; ++i) world.StepOnce(scene);
			CHECK(load.GetComponent<RigidbodyComponent>().Velocity.y < -2.0f);   // falling, the rope is slack
			Run(world, scene, 4.0f);
			CHECK(load.GetTransform().Position.y == doctest::Approx(7.0f).epsilon(0.02));
		}

		// A spring: the mass settles where the spring holds its weight (rest + m g / k).
		{
			Scene scene;
			Entity mass = scene.CreateEntity("Mass");
			mass.GetTransform().Position = { 0, 8, 0 };
			mass.AddComponent<RigidbodyComponent>().Mass = 2.0f;
			auto& spring = mass.AddComponent<JointComponent>();
			spring.Type = JointComponent::Kind::Spring;
			spring.AutoConfigure = false;
			spring.ConnectedAnchor = { 0, 10, 0 };
			spring.Length = 2.0f;
			spring.Stiffness = 100.0f;
			spring.Damping = 8.0f;
			PhysicsWorld world;
			Run(world, scene, 8.0f);
			CHECK(mass.GetTransform().Position.y == doctest::Approx(10.0f - 2.0f - 2.0f * 9.81f / 100.0f).epsilon(0.02));
		}

		// A hinge around Z: it swings down in the XY plane only, even pushed sideways.
		auto makeHinged = [](Scene& scene) -> Entity
		{
			Entity bar = scene.CreateEntity("Bar");
			bar.GetTransform().Position = { 2, 5, 0 };
			bar.GetTransform().Scale = { 4, 0.2f, 0.2f };
			bar.AddComponent<RigidbodyComponent>();
			bar.AddComponent<BoxColliderComponent>();
			auto& hinge = bar.AddComponent<JointComponent>();
			hinge.Type = JointComponent::Kind::Hinge;
			hinge.Anchor = { -0.5f, 0, 0 };   // the bar's left end (local, before the scale)
			hinge.Axis = { 0, 0, 1 };
			return bar;
		};
		{
			Scene scene;
			Entity bar = makeHinged(scene);
			bar.GetComponent<RigidbodyComponent>().Velocity = { 0, 0, 3 };
			PhysicsWorld world;
			float lowest = 5.0f, widest = 0.0f;
			for (int i = 0; i < 120; ++i)
			{
				world.StepOnce(scene);
				lowest = std::min(lowest, bar.GetTransform().Position.y);
				widest = std::max(widest, std::abs(bar.GetTransform().Position.z));
			}
			CHECK(lowest < 3.5f);       // it swung down
			CHECK(widest < 0.08f);      // and never left its plane
			const glm::vec3 anchor(scene.GetWorldMatrix(bar) * glm::vec4(-0.5f, 0, 0, 1));
			CHECK(glm::length(anchor - glm::vec3(0, 5, 0)) < 0.05f);
			const glm::vec3 spin = bar.GetComponent<RigidbodyComponent>().AngularVelocity;
			CHECK(std::abs(spin.x) + std::abs(spin.y) < 0.05f);   // turning around Z only
		}

		// Limits: it stops at -45 degrees instead of hanging straight down.
		{
			Scene scene;
			Entity bar = makeHinged(scene);
			auto& hinge = bar.GetComponent<JointComponent>();
			hinge.UseLimits = true;
			hinge.LowerAngle = -45.0f;
			hinge.UpperAngle = 45.0f;
			PhysicsWorld world;
			float least = 0.0f;
			for (int i = 0; i < 240; ++i)
			{
				world.StepOnce(scene);
				least = std::min(least, hinge.Angle);
			}
			CHECK(least > -52.0f);
			CHECK(hinge.Angle == doctest::Approx(-45.0f).epsilon(0.06));
		}

		// Continuous collision: a fast bullet stops at a thin wall, whether marked Continuous or not.
		auto shoot = [](bool continuous) -> float
		{
			Scene scene;
			Entity wall = scene.CreateEntity("Wall");
			wall.GetTransform().Position = { 5, 2, 0 };
			wall.GetTransform().Scale = { 0.05f, 4, 4 };
			wall.AddComponent<BoxColliderComponent>();
			Entity bullet = scene.CreateEntity("Bullet");
			bullet.GetTransform().Position = { 0, 2, 0 };
			bullet.GetTransform().Scale = glm::vec3(0.2f);
			auto& body = bullet.AddComponent<RigidbodyComponent>();
			body.Velocity = { 240, 0, 0 };   // 4 m per step
			body.GravityScale = 0.0f;
			body.Restitution = 0.0f;
			body.Continuous = continuous;
			bullet.AddComponent<SphereColliderComponent>();
			PhysicsWorld world;
			for (int i = 0; i < 30; ++i) world.StepOnce(scene);
			return bullet.GetTransform().Position.x;
		};
		for (bool continuous : { false, true })
		{
			CHECK(shoot(continuous) < 5.0f);     // stopped by the wall
			CHECK(shoot(continuous) > 4.7f);     // against it
		}

		// A fast ball gives its speed to the ball it hits (stopping short of it keeps the momentum).
		{
			Scene scene;
			auto ball = [&](float x, float speed)
			{
				Entity e = scene.CreateEntity("Ball");
				e.GetTransform().Position = { x, 0, 0 };
				e.AddComponent<SphereColliderComponent>();
				auto& body = e.AddComponent<RigidbodyComponent>();
				body.Velocity = { speed, 0, 0 };
				body.GravityScale = 0.0f;
				body.LinearDamping = 0.0f;
				body.Restitution = 1.0f;
				return e;
			};
			Entity thrown = ball(0.0f, 120.0f);   // 2 m per step
			Entity target = ball(15.0f, 0.0f);
			PhysicsWorld world;
			for (int i = 0; i < 30; ++i) world.StepOnce(scene);
			CHECK(target.GetComponent<RigidbodyComponent>().Velocity.x == doctest::Approx(120.0f).epsilon(0.05));
			CHECK(std::abs(thrown.GetComponent<RigidbodyComponent>().Velocity.x) < 6.0f);
		}

		// A ball dropped at 60 m/s never sinks past its middle into the floor, and bounces off it.
		{
			Scene scene;
			Entity floor = scene.CreateEntity("Floor");
			floor.GetTransform().Position = { 0, -0.5f, 0 };
			floor.GetTransform().Scale = { 20, 1, 20 };
			floor.AddComponent<BoxColliderComponent>();
			Entity e = scene.CreateEntity("Ball");
			e.GetTransform().Position = { 0, 20.3f, 0 };
			e.GetTransform().Scale = glm::vec3(0.3f);
			e.AddComponent<SphereColliderComponent>();
			auto& body = e.AddComponent<RigidbodyComponent>();
			body.Velocity = { 5, -60, 0 };
			body.Restitution = 0.5f;
			PhysicsWorld world;
			float lowest = 1e9f, up = 0.0f;
			for (int i = 0; i < 60; ++i)
			{
				world.StepOnce(scene);
				lowest = std::min(lowest, e.GetTransform().Position.y);
				up = std::max(up, e.GetComponent<RigidbodyComponent>().Velocity.y);
			}
			CHECK(lowest > 0.0f);
			CHECK(up > 25.0f);   // half its speed back
		}

		// A slider along X: gravity, a sideways push and a spin cannot move it off its rail or turn it.
		{
			Scene scene;
			Entity box = scene.CreateEntity("Box");
			box.GetTransform().Position = { 0, 5, 0 };
			auto& body = box.AddComponent<RigidbodyComponent>();
			body.Velocity = { 2, 3, 1 };
			body.AngularVelocity = { 1, 2, 3 };
			box.AddComponent<BoxColliderComponent>();
			auto& slider = box.AddComponent<JointComponent>();
			slider.Type = JointComponent::Kind::Slider;
			slider.Axis = { 1, 0, 0 };
			slider.UseLimits = true;
			slider.LowerDistance = -1.0f;
			slider.UpperDistance = 1.5f;
			PhysicsWorld world;
			float furthest = 0.0f;
			for (int i = 0; i < 120; ++i)
			{
				world.StepOnce(scene);
				furthest = std::max(furthest, box.GetTransform().Position.x);
			}
			const glm::vec3 p = box.GetTransform().Position;
			CHECK(p.y == doctest::Approx(5.0f).epsilon(0.01));
			CHECK(std::abs(p.z) < 0.03f);
			CHECK(furthest < 1.6f);                                   // the upper limit held it
			CHECK(p.x == doctest::Approx(1.5f).epsilon(0.05));
			CHECK(slider.Position == doctest::Approx(p.x).epsilon(0.02));
			const glm::quat r = glm::quat(glm::radians(box.GetTransform().Rotation));
			CHECK(std::abs(r.w) > 0.999f);                            // still upright
		}

		// A motorized lift raises its load at its speed (its force beats the weight).
		{
			Scene scene;
			Entity lift = scene.CreateEntity("Lift");
			lift.GetTransform().Position = { 0, 1, 0 };
			lift.AddComponent<RigidbodyComponent>().Mass = 2.0f;
			lift.AddComponent<BoxColliderComponent>();
			auto& slider = lift.AddComponent<JointComponent>();
			slider.Type = JointComponent::Kind::Slider;
			slider.Axis = { 0, 1, 0 };
			slider.UseMotor = true;
			slider.MotorSpeed = 1.0f;
			slider.MotorTorque = 100.0f;
			PhysicsWorld world;
			Run(world, scene, 2.0f);
			CHECK(lift.GetComponent<RigidbodyComponent>().Velocity.y == doctest::Approx(1.0f).epsilon(0.03));
			CHECK(lift.GetTransform().Position.y == doctest::Approx(3.0f).epsilon(0.03));

			SceneSerializerContext context;
			Scene loaded;
			REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, context), context));
			const auto& copy = loaded.FindEntityByName("Lift").GetComponent<JointComponent>();
			CHECK(copy.Type == JointComponent::Kind::Slider);
			CHECK(copy.MotorSpeed == doctest::Approx(1.0f));
			CHECK(copy.LowerDistance == doctest::Approx(-1.0f));
		}

		// A motor turns a weightless wheel at its speed.
		{
			Scene scene;
			Entity wheel = scene.CreateEntity("Wheel");
			wheel.GetTransform().Position = { 0, 3, 0 };
			wheel.AddComponent<RigidbodyComponent>().GravityScale = 0.0f;
			wheel.AddComponent<SphereColliderComponent>();
			auto& hinge = wheel.AddComponent<JointComponent>();
			hinge.Type = JointComponent::Kind::Hinge;
			hinge.Axis = { 1, 0, 0 };
			hinge.UseMotor = true;
			hinge.MotorSpeed = 180.0f;
			hinge.MotorTorque = 100.0f;
			PhysicsWorld world;
			Run(world, scene, 1.0f);
			const glm::vec3 spin = wheel.GetComponent<RigidbodyComponent>().AngularVelocity;
			CHECK(spin.x == doctest::Approx(glm::pi<float>()).epsilon(0.03));
			CHECK(std::abs(spin.y) + std::abs(spin.z) < 0.01f);
			CHECK(glm::length(wheel.GetTransform().Position - glm::vec3(0, 3, 0)) < 0.01f);

			SceneSerializerContext context;
			Scene loaded;
			REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, context), context));
			const auto& copy = loaded.FindEntityByName("Wheel").GetComponent<JointComponent>();
			CHECK(copy.Type == JointComponent::Kind::Hinge);
			CHECK(Near(copy.Axis, { 1, 0, 0 }));
			CHECK(copy.UseMotor);
			CHECK(copy.MotorSpeed == doctest::Approx(180.0f));
		}

		// A chain of three links (each tied to the previous one, the first to the world) keeps its links.
		{
			Scene scene;
			Entity previous;
			std::vector<Entity> links;
			for (int i = 0; i < 3; ++i)
			{
				Entity link = scene.CreateEntity("Link " + std::to_string(i));
				link.GetTransform().Position = { 0.8f * (i + 1), 10, 0 };
				link.AddComponent<RigidbodyComponent>();
				auto& joint = link.AddComponent<JointComponent>();
				joint.Anchor = { -0.8f, 0, 0 };
				joint.Connected = previous ? previous.GetUUID() : 0;
				links.push_back(link);
				previous = link;
			}
			PhysicsWorld world;
			float lowest = 10.0f;
			for (int i = 0; i < 180; ++i)
			{
				world.StepOnce(scene);
				lowest = std::min(lowest, scene.GetWorldPosition(links[2]).y);
			}
			CHECK(glm::length(scene.GetWorldPosition(links[0]) - glm::vec3(0, 10, 0)) == doctest::Approx(0.8f).epsilon(0.03));
			CHECK(glm::length(scene.GetWorldPosition(links[1]) - scene.GetWorldPosition(links[0])) == doctest::Approx(0.8f).epsilon(0.03));
			CHECK(glm::length(scene.GetWorldPosition(links[2]) - scene.GetWorldPosition(links[1])) == doctest::Approx(0.8f).epsilon(0.03));
			CHECK(lowest < 8.0f);   // it swung down

			SceneSerializerContext context;
			Scene loaded;
			REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, context), context));
			const auto& copy = loaded.FindEntityByName("Link 2").GetComponent<JointComponent>();
			CHECK(copy.Connected == links[1].GetUUID());
			CHECK(copy.Type == JointComponent::Kind::Ball);
			CHECK(Near(copy.Anchor, { -0.8f, 0, 0 }));
		}
	}

	TEST_CASE("Sleeping: bodies at rest sleep, and wake when hit, unsupported, pushed or moved")
	{
		auto makeScene = [](Scene& scene) -> std::pair<Entity, Entity>
		{
			Entity ground = scene.CreateEntity("Ground");
			ground.GetTransform().Position = { 0, -0.5f, 0 };
			ground.GetTransform().Scale = { 20, 1, 20 };
			ground.AddComponent<BoxColliderComponent>();
			Entity box = scene.CreateEntity("Box");
			box.GetTransform().Position = { 0, 0.5f, 0 };
			box.AddComponent<BoxColliderComponent>();
			box.AddComponent<RigidbodyComponent>();
			return { ground, box };
		};

		// At rest for a while: asleep, and its contact with the ground goes on (no End event).
		{
			Scene scene;
			auto [ground, box] = makeScene(scene);
			PhysicsWorld world;
			Run(world, scene, 0.5f);
			CHECK_FALSE(world.IsSleeping(box));
			Run(world, scene, 1.5f);
			CHECK(world.IsSleeping(box));
			CHECK_FALSE(world.IsSleeping(ground));   // static things are not bodies that sleep
			CHECK(world.GetSleepingCount() == 1);
			bool ended = false;
			for (int i = 0; i < 60; ++i)
			{
				world.StepOnce(scene);
				for (const auto& e : world.GetEvents()) ended = ended || e.Type == CollisionEvent::Phase::End;
			}
			CHECK_FALSE(ended);
			CHECK(world.IsSleeping(box));
			CHECK(box.GetTransform().Position.y == doctest::Approx(0.5f).epsilon(0.01));

			// A script's push wakes it.
			box.GetComponent<RigidbodyComponent>().Velocity = { 3, 0, 0 };
			world.StepOnce(scene);
			CHECK_FALSE(world.IsSleeping(box));
			CHECK(box.GetTransform().Position.x > 0.0f);
		}

		// Its support removed: it wakes and falls.
		{
			Scene scene;
			auto [ground, box] = makeScene(scene);
			PhysicsWorld world;
			Run(world, scene, 2.0f);
			REQUIRE(world.IsSleeping(box));
			scene.DestroyEntity(ground);
			scene.FlushDestroyed();
			Run(world, scene, 0.5f);
			CHECK_FALSE(world.IsSleeping(box));
			CHECK(box.GetTransform().Position.y < -0.3f);
		}

		// Hit by a falling ball: it wakes and gets pushed.
		{
			Scene scene;
			auto [ground, box] = makeScene(scene);
			PhysicsWorld world;
			Run(world, scene, 2.0f);
			REQUIRE(world.IsSleeping(box));
			Entity ball = Ball(scene, "Ball", { -0.3f, 4.0f, 0 }, 0.3f);
			bool woke = false;
			for (int i = 0; i < 60; ++i)
			{
				world.StepOnce(scene);
				woke = woke || !world.IsSleeping(box);
			}
			CHECK(woke);
			CHECK(ball.GetTransform().Position.y > 1.2f);   // it landed on the box, not through it
		}

		// Moved by hand (editor, script): it wakes.
		{
			Scene scene;
			auto [ground, box] = makeScene(scene);
			PhysicsWorld world;
			Run(world, scene, 2.0f);
			REQUIRE(world.IsSleeping(box));
			box.GetTransform().Position.y = 3.0f;
			Run(world, scene, 0.3f);
			CHECK_FALSE(world.IsSleeping(box));
			CHECK(box.GetTransform().Position.y < 3.0f);

			// Sleep turned off: nothing sleeps.
			world.AllowSleep = false;
			Run(world, scene, 3.0f);
			CHECK(world.GetSleepingCount() == 0);
		}

		// A stack falls asleep as a whole and stays put.
		{
			Scene scene;
			auto [ground, box] = makeScene(scene);
			std::vector<Entity> stack{ box };
			for (int i = 1; i < 5; ++i)
			{
				Entity crate = scene.CreateEntity("Crate");
				crate.GetTransform().Position = { 0, 0.5f + i, 0 };
				crate.AddComponent<BoxColliderComponent>();
				crate.AddComponent<RigidbodyComponent>();
				stack.push_back(crate);
			}
			PhysicsWorld world;
			Run(world, scene, 6.0f);
			CHECK(world.GetSleepingCount() == 5);
			CHECK(stack.back().GetTransform().Position.y == doctest::Approx(4.5f).epsilon(0.02));
		}
	}

	TEST_CASE("Character controller: ground, walls, slopes, steps, going down, pushing")
	{
		auto makeWorld = [](Scene& scene) -> Entity
		{
			Entity ground = scene.CreateEntity("Ground");
			ground.GetTransform().Position = { 0, -0.5f, 0 };
			ground.GetTransform().Scale = { 60, 1, 60 };
			ground.AddComponent<BoxColliderComponent>();
			Entity hero = scene.CreateEntity("Hero");
			hero.GetTransform().Position = { 0, 2, 0 };
			hero.AddComponent<CharacterControllerComponent>();
			return hero;
		};
		auto walk = [](Scene& scene, Entity hero, const glm::vec3& velocity, float seconds)
		{
			float vertical = 0.0f;
			for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f)
			{
				vertical = hero.GetComponent<CharacterControllerComponent>().Grounded ? -1.0f : vertical - 9.81f / 60.0f;   // gravity, kept to the ground
				Physics::MoveCharacter(scene, hero, (velocity + glm::vec3(0, vertical, 0)) / 60.0f);
			}
		};
		auto box = [](Scene& scene, const glm::vec3& position, const glm::vec3& size, const glm::vec3& rotation = glm::vec3(0.0f))
		{
			Entity e = scene.CreateEntity("Block");
			e.GetTransform().Position = position;
			e.GetTransform().Scale = size;
			e.GetTransform().Rotation = glm::radians(rotation);
			e.AddComponent<BoxColliderComponent>();
			return e;
		};

		// Falls, lands with its feet on the ground, and says so.
		{
			Scene scene;
			Entity hero = makeWorld(scene);
			walk(scene, hero, glm::vec3(0.0f), 1.5f);
			CHECK(hero.GetComponent<CharacterControllerComponent>().Grounded);
			CHECK(hero.GetTransform().Position.y == doctest::Approx(0.0f).epsilon(0.02));

			// A wall: stops at it (radius away), slides along it.
			box(scene, { 3, 1, 0 }, { 1, 2, 10 });
			walk(scene, hero, { 4, 0, 1 }, 2.0f);
			CHECK(hero.GetTransform().Position.x == doctest::Approx(2.5f - 0.4f).epsilon(0.02));
			CHECK(hero.GetTransform().Position.z > 1.5f);   // slid along the wall
			CHECK(hero.GetComponent<CharacterControllerComponent>().HitSide);
		}

		// A gentle ramp (20 degrees) is walked up; a steep one (60 degrees) is a wall.
		for (const float angle : { 20.0f, 60.0f })
		{
			Scene scene;
			Entity hero = makeWorld(scene);
			hero.GetTransform().Position = { -3, 0, 0 };
			box(scene, { 2, 0, 0 }, { 6, 0.2f, 4 }, { 0, 0, angle });
			walk(scene, hero, { 2, 0, 0 }, 3.0f);
			const float y = hero.GetTransform().Position.y;
			if (angle < 45.0f) CHECK(y > 0.4f);   // climbed (1 m up the ramp: about 0.5 m)
			else CHECK(y < 0.35f);                 // stopped at the foot
		}

		// A step lower than StepOffset (0.3) is climbed; a higher one stops it.
		for (const float height : { 0.25f, 0.6f })
		{
			Scene scene;
			Entity hero = makeWorld(scene);
			hero.GetTransform().Position = { -2, 0, 0 };
			box(scene, { 2, height * 0.5f, 0 }, { 4, height, 4 });
			walk(scene, hero, { 2, 0, 0 }, 2.5f);
			const glm::vec3 p = hero.GetTransform().Position;
			if (height < 0.3f) { CHECK(p.y == doctest::Approx(height).epsilon(0.05)); CHECK(p.x > 0.5f); }
			else { CHECK(p.y < 0.05f); CHECK(p.x < 0.0f); }
		}

		// Walking down stairs keeps to them (grounded all the way, no flying off).
		{
			Scene scene;
			Entity hero = makeWorld(scene);
			for (int i = 0; i < 4; ++i) box(scene, { 1.0f + i * 0.6f, 0.9f - i * 0.25f, 0 }, { 0.6f, 0.25f, 3 });
			// A platform at the top (its top at 1.025 m) to start from.
			box(scene, { -1.0f, 0.5f, 0 }, { 3.4f, 1.05f, 3 });
			hero.GetTransform().Position = { -1.0f, 1.5f, 0 };
			walk(scene, hero, glm::vec3(0.0f), 0.5f);
			int airborne = 0;
			for (int i = 0; i < 150; ++i)
			{
				walk(scene, hero, { 1.5f, 0, 0 }, 1.0f / 60.0f);
				airborne += !hero.GetComponent<CharacterControllerComponent>().Grounded;
			}
			CHECK(airborne < 10);
			CHECK(hero.GetTransform().Position.y < 0.3f);   // reached the bottom
		}

		// A dynamic crate in the way gets pushed; raycasts see the character.
		{
			Scene scene;
			Entity hero = makeWorld(scene);
			hero.GetTransform().Position = { 0, 0, 0 };
			Entity crate = scene.CreateEntity("Crate");
			crate.GetTransform().Position = { 1.2f, 0.5f, 0 };
			crate.AddComponent<BoxColliderComponent>();
			crate.AddComponent<RigidbodyComponent>();
			PhysicsWorld world;
			for (int i = 0; i < 90; ++i)
			{
				walk(scene, hero, { 2, 0, 0 }, 1.0f / 60.0f);
				world.StepOnce(scene);
			}
			CHECK(crate.GetTransform().Position.x > 2.0f);
			RaycastHit hit;
			REQUIRE(Raycast(scene, hero.GetTransform().Position + glm::vec3(-5, 1, 0), { 1, 0, 0 }, 10.0f, hit));
			CHECK(hit.Hit == hero);

			SceneSerializerContext context;
			hero.GetComponent<CharacterControllerComponent>().SlopeLimit = 30.0f;
			Scene loaded;
			REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, context), context));
			CHECK(loaded.FindEntityByName("Hero").GetComponent<CharacterControllerComponent>().SlopeLimit == doctest::Approx(30.0f));
		}
	}
}
