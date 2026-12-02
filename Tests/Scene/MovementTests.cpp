#include <doctest/doctest.h>

#include <Scene/Components.h>
#include <Scene/Movement.h>
#include <Scene/SceneSerializer.h>

#include "TestHelpers.h"

using namespace TNgine;
using namespace TNgine::Tests;

namespace
{
	void Run(Scene& scene, float seconds)
	{
		for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f)
		{
			Movement::Update(scene, 1.0f / 60.0f);
			Movement::UpdateSpringArms(scene, 1.0f / 60.0f);
			scene.FlushDestroyed();
		}
	}

	Entity Ground(Scene& scene)
	{
		Entity ground = scene.CreateEntity("Ground");
		ground.GetTransform().Position = { 0, -0.5f, 0 };
		ground.GetTransform().Scale = { 100, 1, 100 };
		ground.AddComponent<BoxColliderComponent>();
		return ground;
	}
}

TEST_SUITE("Scene")
{
	TEST_CASE("Rotating movement: a quarter turn a second, around its own or the world's axes")
	{
		Scene scene;
		Entity fan = scene.CreateEntity("Fan");
		fan.AddComponent<RotatingMovementComponent>().RotationRate = { 0, 90, 0 };
		Run(scene, 1.0f);
		CHECK(Near(fan.GetTransform().Forward(), { -1, 0, 0 }, 0.03f));   // -Z turned 90 degrees left

		// Tilted, spinning around its own Y versus the world's Y.
		Entity local = scene.CreateEntity("Local");
		local.GetTransform().Rotation = { glm::radians(90.0f), 0, 0 };   // its Y now points along world Z
		local.AddComponent<RotatingMovementComponent>().RotationRate = { 0, 90, 0 };
		Entity world = scene.CreateEntity("World");
		world.GetTransform().Rotation = { glm::radians(90.0f), 0, 0 };
		auto& spinWorld = world.AddComponent<RotatingMovementComponent>();
		spinWorld.RotationRate = { 0, 90, 0 };
		spinWorld.LocalSpace = false;
		Run(scene, 1.0f);
		CHECK(Near(local.GetTransform().Up(), { 0, 0, 1 }, 0.03f));       // own axis: its up stays put
		CHECK_FALSE(Near(world.GetTransform().Up(), { 0, 0, 1 }, 0.1f));  // the world's: its up swung round
	}

	TEST_CASE("Projectile movement: sticks, bounces, follows its velocity, expires")
	{
		Scene scene;
		Ground(scene);

		// Thrown forward and up a little: lands and sticks.
		Entity arrow = scene.CreateEntity("Arrow");
		arrow.GetTransform().Position = { 0, 1, 0 };
		arrow.GetTransform().Rotation = { glm::radians(20.0f), 0, 0 };   // nose up
		auto& flying = arrow.AddComponent<ProjectileMovementComponent>();
		flying.InitialSpeed = 10.0f;
		Movement::Begin(scene);
		CHECK(flying.Velocity.y > 0.0f);
		CHECK(flying.Velocity.z < 0.0f);
		Run(scene, 0.3f);
		const bool noseUp = arrow.GetTransform().Forward().y > 0.0f, rising = flying.Velocity.y > 0.0f;
		CHECK(noseUp == rising);   // the nose along the flight
		Run(scene, 3.0f);
		CHECK(flying.Stopped);
		CHECK(flying.HitCount == 1);
		CHECK(arrow.GetTransform().Position.y == doctest::Approx(flying.Radius).epsilon(0.05));
		CHECK(arrow.GetTransform().Position.z < -3.0f);

		// A bouncing ball: several hits, never below the ground, comes to rest.
		Entity ball = scene.CreateEntity("Ball");
		ball.GetTransform().Position = { 5, 3, 0 };
		ball.GetTransform().Rotation = { glm::radians(-60.0f), 0, 0 };   // aimed down
		auto& bouncing = ball.AddComponent<ProjectileMovementComponent>();
		bouncing.ShouldBounce = true;
		bouncing.InitialSpeed = 8.0f;
		bouncing.Velocity = glm::vec3(0.0f);
		Movement::Begin(scene);
		float lowest = 10.0f;
		for (int i = 0; i < 60 * 8; ++i)
		{
			Run(scene, 1.0f / 60.0f);
			lowest = std::min(lowest, ball.GetTransform().Position.y);
		}
		CHECK(bouncing.HitCount >= 3);
		CHECK(lowest > bouncing.Radius * 0.5f);
		CHECK(bouncing.Stopped);

		// A lifetime: gone after it.
		Entity spark = scene.CreateEntity("Spark");
		spark.GetTransform().Position = { 0, 10, 0 };
		auto& shortLived = spark.AddComponent<ProjectileMovementComponent>();
		shortLived.Lifetime = 0.5f;
		shortLived.GravityScale = 0.0f;
		const uint64 id = spark.GetUUID();
		Run(scene, 0.4f);
		CHECK(scene.FindEntityByUUID(id));
		Run(scene, 0.2f);
		CHECK_FALSE(scene.FindEntityByUUID(id));
	}

	TEST_CASE("Spring arm: holds the camera behind, pulled in by a wall, back out with lag")
	{
		Scene scene;
		Entity arm = scene.CreateEntity("Arm");
		auto& spring = arm.AddComponent<SpringArmComponent>();
		spring.TargetArmLength = 4.0f;
		spring.TargetOffset = { 0, 1.5f, 0 };
		Entity camera = scene.CreateEntity("Camera", arm);
		Run(scene, 1.0f / 60.0f);
		CHECK(Near(scene.GetWorldPosition(camera), { 0, 1.5f, 4 }, 1e-3f));

		// A wall 2 m behind: the camera stays in front of it, at once.
		Entity wall = scene.CreateEntity("Wall");
		wall.GetTransform().Position = { 0, 1.5f, 2.2f };
		wall.GetTransform().Scale = { 6, 4, 0.2f };
		wall.AddComponent<BoxColliderComponent>();
		Run(scene, 1.0f / 60.0f);
		CHECK(scene.GetWorldPosition(camera).z < 2.0f);
		CHECK(scene.GetWorldPosition(camera).z > 1.5f);

		// The wall gone: the arm grows back, smoothly.
		scene.DestroyEntity(wall);
		scene.FlushDestroyed();
		Run(scene, 1.0f / 60.0f);
		const float early = scene.GetWorldPosition(camera).z;
		CHECK(early < 3.0f);
		Run(scene, 2.0f);
		CHECK(scene.GetWorldPosition(camera).z == doctest::Approx(4.0f).epsilon(0.02));

		// Turned around: the camera swings behind it.
		arm.GetTransform().Rotation = { 0, glm::radians(90.0f), 0 };
		spring.EnableLag = false;
		Run(scene, 1.0f / 60.0f);
		CHECK(Near(scene.GetWorldPosition(camera), { 4, 1.5f, 0 }, 1e-3f));
		CHECK(Near(camera.GetTransform().Forward(), glm::vec3(0, 0, -1)));   // local: looks along the arm
	}

	TEST_CASE("Trail: points while moving, fading out, saved settings")
	{
		Scene scene;
		Entity rocket = scene.CreateEntity("Rocket");
		auto& trail = rocket.AddComponent<TrailComponent>();
		trail.Lifetime = 0.5f;
		trail.MinDistance = 0.1f;
		Movement::Begin(scene);
		for (int i = 0; i < 30; ++i)
		{
			rocket.GetTransform().Position.x += 0.05f;   // 3 m/s
			Run(scene, 1.0f / 60.0f);
		}
		const size_t moving = trail.Points.size();
		CHECK(moving >= 6);
		CHECK(moving <= 16);   // about one per 0.1 m (and the last half second only)
		CHECK(trail.Points.back().Position.x == doctest::Approx(1.5f).epsilon(0.01));   // the head follows the entity
		Run(scene, 1.0f);   // standing still: the old points fade away
		CHECK(trail.Points.size() <= 1);

		trail.WidthStart = 0.7f;
		trail.Additive = false;
		Entity arm = scene.CreateEntity("Arm");
		arm.AddComponent<SpringArmComponent>().TargetArmLength = 7.0f;
		rocket.AddComponent<ProjectileMovementComponent>().ShouldBounce = true;
		rocket.AddComponent<RotatingMovementComponent>().RotationRate = { 10, 20, 30 };
		SceneSerializerContext context;
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, context), context));
		Entity copy = loaded.FindEntityByName("Rocket");
		CHECK(copy.GetComponent<TrailComponent>().WidthStart == doctest::Approx(0.7f));
		CHECK_FALSE(copy.GetComponent<TrailComponent>().Additive);
		CHECK(copy.GetComponent<ProjectileMovementComponent>().ShouldBounce);
		CHECK(Near(copy.GetComponent<RotatingMovementComponent>().RotationRate, { 10, 20, 30 }));
		CHECK(loaded.FindEntityByName("Arm").GetComponent<SpringArmComponent>().TargetArmLength == doctest::Approx(7.0f));
	}
}
