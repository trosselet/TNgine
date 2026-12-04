#include <doctest/doctest.h>

#include <Scene/Components.h>
#include <Scene/Movement.h>
#include <Scene/SceneSerializer.h>
#include <Scene/Spline.h>

#include "TestHelpers.h"

using namespace TNgine;
using namespace TNgine::Tests;

namespace
{
	void Run(Scene& scene, float seconds)
	{
		const int steps = std::max(1, static_cast<int>(std::lround(seconds * 60.0f)));   // a whole number of 1/60 s steps
		for (int i = 0; i < steps; ++i)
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

	TEST_CASE("Spline: through its points, length, distance; followers loop, ping-pong, stop")
	{
		SplineComponent line;
		line.Points = { { 0, 0, 0 }, { 5, 0, 0 }, { 10, 0, 0 } };
		CHECK(Spline::SegmentCount(line) == 2);
		CHECK(Near(Spline::Evaluate(line, 0.0f), { 0, 0, 0 }));
		CHECK(Near(Spline::Evaluate(line, 1.0f), { 5, 0, 0 }));   // through every point
		CHECK(Near(Spline::Evaluate(line, 2.0f), { 10, 0, 0 }));
		CHECK(Spline::Length(line) == doctest::Approx(10.0f).epsilon(0.001));
		CHECK(Near(Spline::Evaluate(line, Spline::ParameterAtDistance(line, 2.5f)), { 2.5f, 0, 0 }, 0.02f));

		// A closed square-ish loop: it comes back to the start, smoothly.
		SplineComponent loop;
		loop.Points = { { 0, 0, 0 }, { 4, 0, 0 }, { 4, 0, 4 }, { 0, 0, 4 } };
		loop.Closed = true;
		CHECK(Spline::SegmentCount(loop) == 4);
		CHECK(Near(Spline::Evaluate(loop, 4.0f), { 0, 0, 0 }, 1e-4f));
		CHECK(Spline::Length(loop) > 16.0f * 0.85f);

		Scene scene;
		Entity rail = scene.CreateEntity("Rail");
		rail.GetTransform().Position = { 0, 1, 0 };   // the curve moves with its entity
		rail.AddComponent<SplineComponent>(line);
		auto follow = [&](const char* name, SplineFollowerComponent::Mode mode)
		{
			Entity e = scene.CreateEntity(name);
			auto& f = e.AddComponent<SplineFollowerComponent>();
			f.Spline = rail.GetUUID();
			f.Speed = 4.0f;
			f.Repeat = mode;
			return e;
		};
		Entity looper = follow("Looper", SplineFollowerComponent::Mode::Loop);
		Entity bouncer = follow("Bouncer", SplineFollowerComponent::Mode::PingPong);
		Entity once = follow("Once", SplineFollowerComponent::Mode::Once);
		Movement::Begin(scene);
		Run(scene, 1.0f);   // 4 m along
		CHECK(Near(scene.GetWorldPosition(looper), { 4, 1, 0 }, 0.05f));
		CHECK(Near(looper.GetTransform().Forward(), { 1, 0, 0 }, 0.02f));   // facing along the rail
		Run(scene, 2.0f);   // 12 m: past the 10 m end
		CHECK(Near(scene.GetWorldPosition(looper), { 2, 1, 0 }, 0.1f));     // round again from the start
		CHECK(Near(scene.GetWorldPosition(bouncer), { 8, 1, 0 }, 0.1f));    // coming back
		CHECK(Near(bouncer.GetTransform().Forward(), { -1, 0, 0 }, 0.02f));
		CHECK(Near(scene.GetWorldPosition(once), { 10, 1, 0 }, 0.05f));     // stopped at the end
		CHECK(once.GetComponent<SplineFollowerComponent>().Finished);
	}

	TEST_CASE("Radial force: a blast outwards (falling off), a steady pull, saved")
	{
		Scene scene;
		Entity bomb = scene.CreateEntity("Bomb");
		auto& force = bomb.AddComponent<RadialForceComponent>();
		force.Radius = 5.0f;
		force.ImpulseStrength = 10.0f;
		force.UpwardBias = 0.0f;
		auto body = [&](const char* name, const glm::vec3& p)
		{
			Entity e = scene.CreateEntity(name);
			e.GetTransform().Position = p;
			e.AddComponent<RigidbodyComponent>();
			return e;
		};
		Entity near = body("Near", { 1, 0, 0 });
		Entity far = body("Far", { 0, 0, 4 });
		Entity outside = body("Outside", { 8, 0, 0 });
		Movement::Begin(scene);
		Run(scene, 1.0f / 60.0f);   // nothing yet: not fired
		CHECK(near.GetComponent<RigidbodyComponent>().Velocity == glm::vec3(0.0f));
		force.FireImpulse();
		Run(scene, 1.0f / 60.0f);
		CHECK(Near(near.GetComponent<RigidbodyComponent>().Velocity, { 8, 0, 0 }, 1e-3f));   // 10 x (1 - 1/5), outwards
		CHECK(Near(far.GetComponent<RigidbodyComponent>().Velocity, { 0, 0, 2 }, 1e-3f));    // 10 x (1 - 4/5)
		CHECK(outside.GetComponent<RigidbodyComponent>().Velocity == glm::vec3(0.0f));
		CHECK(force.Fired == 1);

		// Every half second, by itself.
		force.RepeatInterval = 0.5f;
		Run(scene, 1.05f);
		CHECK(force.Fired == 3);

		// A steady pull towards it: a force on the bodies inside (applied by the next physics step).
		force.RepeatInterval = 0.0f;
		force.ForceStrength = -20.0f;
		near.GetComponent<RigidbodyComponent>().Force = glm::vec3(0.0f);
		Run(scene, 1.0f / 60.0f);
		CHECK(near.GetComponent<RigidbodyComponent>().Force.x < 0.0f);

		bomb.AddComponent<BillboardComponent>().LockY = false;
		SceneSerializerContext context;
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, context), context));
		Entity copy = loaded.FindEntityByName("Bomb");
		CHECK(copy.GetComponent<RadialForceComponent>().ForceStrength == doctest::Approx(-20.0f));
		CHECK_FALSE(copy.GetComponent<BillboardComponent>().LockY);
	}

	TEST_CASE("Text render: saved with its lines, size, colour and alignment")
	{
		Scene scene;
		auto& text = scene.CreateEntity("Sign").AddComponent<TextRenderComponent>();
		text.Text = "Score\n42";
		text.Size = 0.8f;
		text.Color = { 1.0f, 0.5f, 0.2f, 0.9f };
		text.Align = TextRenderComponent::Alignment::Right;
		text.FaceCamera = true;
		SceneSerializerContext context;
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, context), context));
		const auto& copy = loaded.FindEntityByName("Sign").GetComponent<TextRenderComponent>();
		CHECK(copy.Text == "Score\n42");
		CHECK(copy.Size == doctest::Approx(0.8f));
		CHECK(copy.Color.a == doctest::Approx(0.9f));
		CHECK(copy.Align == TextRenderComponent::Alignment::Right);
		CHECK(copy.FaceCamera);
	}
}
