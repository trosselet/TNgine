#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <random>

#include <Render/Mesh/Mesh.h>
#include <Scene/ConvexHull.h>
#include <Scene/Physics.h>
#include <Scene/SceneSerializer.h>

using namespace TNgine;

namespace
{
	struct Builder
	{
		std::vector<MeshVertex> Vertices;
		std::vector<uint32> Indices;

		// Seen counter-clockwise from its front. Each quad has its own vertices, as exported meshes do.
		void Quad(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d)
		{
			const uint32 first = static_cast<uint32>(Vertices.size());
			const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
			for (const glm::vec3& p : { a, b, c, d }) Vertices.push_back({ p, n, {} });
			for (uint32 i : { 0u, 1u, 2u, 0u, 2u, 3u }) Indices.push_back(first + i);
		}
		void Triangle(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c)
		{
			const uint32 first = static_cast<uint32>(Vertices.size());
			const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
			for (const glm::vec3& p : { a, b, c }) Vertices.push_back({ p, n, {} });
			for (uint32 i : { 0u, 1u, 2u }) Indices.push_back(first + i);
		}
		// A cylinder (or a cone: top radius 0) standing along Y, its middle at the origin.
		void Round(float bottom, float top, float half, int sides)
		{
			for (int i = 0; i < sides; ++i)
			{
				const float a0 = 6.2831853f * static_cast<float>(i) / static_cast<float>(sides), a1 = 6.2831853f * static_cast<float>(i + 1) / static_cast<float>(sides);
				const glm::vec3 d0(std::cos(a0), 0.0f, std::sin(a0)), d1(std::cos(a1), 0.0f, std::sin(a1));
				const glm::vec3 b0 = d0 * bottom - glm::vec3(0, half, 0), b1 = d1 * bottom - glm::vec3(0, half, 0);
				const glm::vec3 t0 = d0 * top + glm::vec3(0, half, 0), t1 = d1 * top + glm::vec3(0, half, 0);
				Triangle(b0, t1, b1);
				if (top > 0.0f) Triangle(b0, t0, t1);
				Triangle(glm::vec3(0, -half, 0), b0, b1);
				if (top > 0.0f) Triangle(glm::vec3(0, half, 0), t1, t0);
			}
		}
		// Ground made of cells, heights from a function.
		template<typename Height>
		void Ground(float half, int cells, Height&& height)
		{
			const float s = 2.0f * half / static_cast<float>(cells);
			for (int z = 0; z < cells; ++z)
			{
				for (int x = 0; x < cells; ++x)
				{
					auto p = [&](int i, int j) { const float px = -half + s * static_cast<float>(i), pz = -half + s * static_cast<float>(j); return glm::vec3(px, height(px, pz), pz); };
					Quad(p(x, z), p(x, z + 1), p(x + 1, z + 1), p(x + 1, z));
				}
			}
		}
		Ref<Mesh> Make() const { return std::make_shared<Mesh>(Vertices, Indices, "Test"); }
	};

	Builder Cube()
	{
		Builder b;
		const float h = 0.5f;
		b.Quad({ -h, h, -h }, { -h, h, h }, { h, h, h }, { h, h, -h });
		b.Quad({ -h, -h, -h }, { h, -h, -h }, { h, -h, h }, { -h, -h, h });
		b.Quad({ h, -h, -h }, { h, h, -h }, { h, h, h }, { h, -h, h });
		b.Quad({ -h, -h, -h }, { -h, -h, h }, { -h, h, h }, { -h, h, -h });
		b.Quad({ -h, -h, h }, { h, -h, h }, { h, h, h }, { -h, h, h });
		b.Quad({ -h, -h, -h }, { -h, h, -h }, { h, h, -h }, { h, -h, -h });
		return b;
	}

	Entity AddMesh(Scene& scene, const Builder& builder, const glm::vec3& position = glm::vec3(0.0f))
	{
		Entity e = scene.CreateEntity("Mesh");
		e.GetTransform().Position = position;
		e.AddComponent<MeshRendererComponent>().MeshAsset = builder.Make();
		e.AddComponent<MeshColliderComponent>();
		return e;
	}

	Entity AddBody(Scene& scene, const glm::vec3& position, int kind, const glm::vec3& scale = glm::vec3(1.0f))
	{
		Entity e = scene.CreateEntity("Body");
		e.GetTransform().Position = position;
		e.GetTransform().Scale = scale;
		if (kind == 0) e.AddComponent<BoxColliderComponent>();
		else if (kind == 1) e.AddComponent<SphereColliderComponent>();
		else e.AddComponent<CapsuleColliderComponent>();
		e.AddComponent<RigidbodyComponent>();
		return e;
	}
}

TEST_SUITE("MeshCollider")
{
	TEST_CASE("A cube's triangles collide and stop rays as the box does")
	{
		Scene scene;
		Entity mesh = AddMesh(scene, Cube(), { 1, 2, 3 });
		mesh.GetTransform().Rotation = { 0.3f, 0.8f, -0.2f };
		mesh.GetTransform().Scale = { 2.0f, 1.0f, 3.0f };
		Entity box = scene.CreateEntity("Box");
		box.GetTransform() = mesh.GetTransform();
		box.AddComponent<BoxColliderComponent>();
		const Physics::Shape a = Physics::GetShapes(scene, mesh).at(0), b = Physics::GetShapes(scene, box).at(0);
		REQUIRE(a.Type == Physics::Shape::Kind::Mesh);

		std::mt19937 random(7);
		std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
		int rays = 0, edges = 0, spheres = 0, boxes = 0, capsules = 0;
		for (int i = 0; i < 4000; ++i)
		{
			const glm::vec3 from = glm::vec3(1, 2, 3) + glm::vec3(unit(random), unit(random), unit(random)) * 6.0f;
			const glm::vec3 direction = glm::normalize(glm::vec3(1, 2, 3) + glm::vec3(unit(random), unit(random), unit(random)) * 1.5f - from);
			float ta = 0, tb = 0;
			glm::vec3 na, nb;
			const bool ha = Physics::RaycastShape(a, from, direction, 20.0f, ta, na), hb = Physics::RaycastShape(b, from, direction, 20.0f, tb, nb);
			if (hb != ha)
			{
				// From inside, neither is hit; a hair's breadth at the edges may differ.
				continue;
			}
			if (ha)
			{
				++rays;
				CHECK(ta == doctest::Approx(tb).epsilon(0.001));
				edges += glm::dot(na, nb) < 0.999f;   // (right on an edge, either face answers)
			}

			// A sphere whose centre is outside: the same depth and direction.
			Physics::Shape ball;
			ball.Type = Physics::Shape::Kind::Sphere;
			ball.Center = from;
			ball.Radius = 1.0f;
			Physics::Contact ca, cb;
			const glm::vec3 local = glm::abs(glm::transpose(b.Axes) * (from - b.Center));
			if (glm::any(glm::greaterThan(local, b.HalfExtents + 0.01f)))
			{
				const bool sa = Physics::Collide(a, ball, ca), sb = Physics::Collide(b, ball, cb);
				if (sa && sb)
				{
					++spheres;
					CHECK(ca.Depth == doctest::Approx(cb.Depth).epsilon(0.01));
					CHECK(glm::dot(ca.Normal, cb.Normal) > 0.99f);
				}
				else CHECK(std::max(ca.Depth, cb.Depth) < 0.01f);
			}
			// Boxes and capsules: touching or not.
			Physics::Shape other;
			other.Center = from;
			other.Axes = glm::mat3_cast(glm::normalize(glm::quat(unit(random), unit(random), unit(random), unit(random))));
			other.HalfExtents = { 0.3f, 0.5f, 0.4f };
			if (Physics::Collide(a, other, ca))
			{
				++boxes;
				CHECK(Physics::Collide(b, other, cb));
			}
			else if (Physics::Collide(b, other, cb)) CHECK((cb.Depth < 0.05f || glm::all(glm::lessThan(local, b.HalfExtents))));
			other.Type = Physics::Shape::Kind::Capsule;
			other.Radius = 0.3f;
			other.HalfSegment = 0.5f;
			if (Physics::Collide(a, other, ca))
			{
				++capsules;
				CHECK(Physics::Collide(b, other, cb));
			}
		}
		CHECK(rays > 500);
		CHECK(edges < 5);
		CHECK(spheres > 50);
		CHECK(boxes > 20);
		CHECK(capsules > 20);
	}

	TEST_CASE("Bodies rest on a mesh floor, slide over its inner edges without catching, stop at a wall")
	{
		Builder room;
		room.Ground(12.0f, 24, [](float, float) { return 0.0f; });
		room.Quad({ 8, 0, -12 }, { 8, 0, 12 }, { 8, 5, 12 }, { 8, 5, -12 });   // a wall facing -X
		Scene scene;
		AddMesh(scene, room);
		Entity box = AddBody(scene, { -3, 1, -5 }, 0), ball = AddBody(scene, { -3, 1, 0 }, 1), capsule = AddBody(scene, { -3, 1.2f, 5 }, 2);
		Physics::PhysicsWorld world;
		for (int i = 0; i < 120; ++i) world.StepOnce(scene);
		CHECK(box.GetTransform().Position.y == doctest::Approx(0.5f).epsilon(0.02));
		CHECK(ball.GetTransform().Position.y == doctest::Approx(0.5f).epsilon(0.02));
		CHECK(std::abs(box.GetTransform().Rotation.x) < 0.01f);

		// A frictionless box crosses the triangles at a steady speed, level.
		box.GetComponent<RigidbodyComponent>().Friction = 0.0f;
		box.GetComponent<RigidbodyComponent>().LinearDamping = 0.0f;
		box.GetComponent<RigidbodyComponent>().Velocity = { 5, 0, 0.7f };
		world.WakeUp(box);
		float highest = 0.0f, slowest = 10.0f;
		for (int i = 0; i < 100; ++i)
		{
			world.StepOnce(scene);
			highest = std::max(highest, box.GetTransform().Position.y);
			slowest = std::min(slowest, box.GetComponent<RigidbodyComponent>().Velocity.x);
		}
		CHECK(highest < 0.52f);
		CHECK(slowest > 4.9f);

		// On to the wall: stopped against it, still on the floor.
		for (int i = 0; i < 120; ++i) world.StepOnce(scene);
		CHECK(box.GetTransform().Position.x < 7.6f);
		CHECK(box.GetTransform().Position.y == doctest::Approx(0.5f).epsilon(0.04));

		// A fast ball does not go through.
		ball.GetComponent<RigidbodyComponent>().Velocity = { 200, 0, 0 };
		world.WakeUp(ball);
		for (int i = 0; i < 60; ++i) world.StepOnce(scene);
		CHECK(ball.GetTransform().Position.x < 8.0f);
		CHECK(ball.GetTransform().Position.y > 0.3f);
	}

	TEST_CASE("A hollow holds balls, crates stack in it; a dynamic mesh falls as its convex hull")
	{
		Builder bowl;
		bowl.Ground(6.0f, 30, [](float x, float z) { return 0.08f * (x * x + z * z); });
		Scene scene;
		AddMesh(scene, bowl);
		std::vector<Entity> bodies;
		for (int i = 0; i < 12; ++i) bodies.push_back(AddBody(scene, { std::cos(i * 2.1f) * 2.5f, 3.0f + 0.7f * static_cast<float>(i), std::sin(i * 2.1f) * 2.5f }, i % 3, glm::vec3(0.7f)));
		Entity falling = AddMesh(scene, Cube(), { 0, 14, 0 });
		falling.AddComponent<RigidbodyComponent>();
		CHECK(Physics::GetShapes(scene, falling).at(0).Type == Physics::Shape::Kind::Convex);
		bodies.push_back(falling);
		Physics::PhysicsWorld world;
		for (int i = 0; i < 60 * 12; ++i) world.StepOnce(scene);
		for (Entity e : bodies)
		{
			const glm::vec3 p = e.GetTransform().Position;
			CHECK(p.y > 0.08f * (p.x * p.x + p.z * p.z));   // above the surface
			CHECK(glm::length(glm::vec2(p.x, p.z)) < 5.0f);
			CHECK(glm::length(e.GetComponent<RigidbodyComponent>().Velocity) < 0.5f);
		}
	}

	TEST_CASE("One-sided from behind, solid both ways when double-sided; saved")
	{
		Builder sheet;
		sheet.Ground(5.0f, 4, [](float, float) { return 0.0f; });
		Scene scene;
		Entity mesh = AddMesh(scene, sheet);
		Physics::RaycastHit hit;
		CHECK(Physics::Raycast(scene, { 0.2f, 3, 0.1f }, { 0, -1, 0 }, 10.0f, hit));
		CHECK(hit.Normal.y == doctest::Approx(1.0f));
		CHECK_FALSE(Physics::Raycast(scene, { 0.2f, -3, 0.1f }, { 0, 1, 0 }, 10.0f, hit));
		mesh.GetComponent<MeshColliderComponent>().DoubleSided = true;
		Physics::SyncColliders(scene);
		CHECK(Physics::Raycast(scene, { 0.2f, -3, 0.1f }, { 0, 1, 0 }, 10.0f, hit));
		CHECK(hit.Normal.y == doctest::Approx(-1.0f));

		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, {}), {}));
		REQUIRE(loaded.FindEntityByName("Mesh").HasComponent<MeshColliderComponent>());
		CHECK(loaded.FindEntityByName("Mesh").GetComponent<MeshColliderComponent>().DoubleSided);
	}

	TEST_CASE("A character walks a mesh level: up stairs and a ramp, along a wall in a corner")
	{
		Builder level;
		level.Ground(10.0f, 10, [](float, float) { return 0.0f; });
		for (int i = 0; i < 4; ++i)   // stairs along +X, 0.2 m each
		{
			const float x = 2.0f + 0.4f * static_cast<float>(i), y = 0.2f * static_cast<float>(i);
			level.Quad({ x, y, -2 }, { x, y, 2 }, { x, y + 0.2f, 2 }, { x, y + 0.2f, -2 });
			const float end = i == 3 ? 8.0f : x + 0.4f;
			level.Quad({ x, y + 0.2f, -2 }, { x, y + 0.2f, 2 }, { end, y + 0.2f, 2 }, { end, y + 0.2f, -2 });
		}
		level.Quad({ -6, 0, -10 }, { -6, 3, -10 }, { -6, 3, 10 }, { -6, 0, 10 });   // a wall facing +X
		Scene scene;
		AddMesh(scene, level);
		Entity character = scene.CreateEntity("Character");
		character.GetTransform().Position = { 0, 0.05f, 0 };
		character.AddComponent<CharacterControllerComponent>();
		auto walk = [&](const glm::vec3& velocity, int frames)
		{
			for (int i = 0; i < frames; ++i) Physics::MoveCharacter(scene, character, (velocity + glm::vec3(0, -3, 0)) / 60.0f);
		};
		walk({ 3, 0, 0 }, 110);
		CHECK(character.GetTransform().Position.x > 4.5f);
		CHECK(character.GetTransform().Position.y == doctest::Approx(0.8f).epsilon(0.05));
		CHECK(character.GetComponent<CharacterControllerComponent>().Grounded);

		character.GetTransform().Position = { -4, 0.05f, 0 };
		walk({ -3, 0, 2 }, 120);
		CHECK(character.GetTransform().Position.x == doctest::Approx(-5.6f).epsilon(0.02));   // the wall, its radius away
		CHECK(character.GetTransform().Position.z > 3.5f);                                     // slid along it
		CHECK(character.GetTransform().Position.y == doctest::Approx(0.0f).epsilon(0.02));
		CHECK(character.GetComponent<CharacterControllerComponent>().HitSide);
	}

	TEST_CASE("A character climbs stairs of boxes with narrow treads, and not a steep slope")
	{
		Scene scene;
		auto add = [&](const glm::vec3& position, const glm::vec3& size, float turn = 0.0f)
		{
			Entity b = scene.CreateEntity("Block");
			b.GetTransform().Position = position;
			b.GetTransform().Rotation.z = turn;
			b.GetTransform().Scale = size;
			b.AddComponent<BoxColliderComponent>();
		};
		add({ 0, -0.5f, 0 }, { 40, 1, 40 });
		for (int i = 0; i < 5; ++i) add({ 5.0f + 0.15f * static_cast<float>(i), 0.1f + 0.2f * static_cast<float>(i), 0 }, { 6.0f - 0.3f * static_cast<float>(i), 0.2f, 4 });
		add({ -6, 0, 0 }, { 8, 1, 4 }, -1.05f);   // 60 degrees
		for (float speed : { 1.0f, 3.0f, 6.0f })
		{
			Entity character = scene.CreateEntity("Character");
			character.AddComponent<CharacterControllerComponent>();
			for (int i = 0; i < static_cast<int>(300.0f / speed); ++i) Physics::MoveCharacter(scene, character, glm::vec3(speed, -3, 0) / 60.0f);
			CHECK(character.GetTransform().Position.x > 4.0f);
			CHECK(character.GetTransform().Position.y == doctest::Approx(1.0f).epsilon(0.02));
			character.GetTransform().Position = glm::vec3(0.0f);
			Physics::SyncColliders(scene);
			for (int i = 0; i < static_cast<int>(480.0f / speed); ++i) Physics::MoveCharacter(scene, character, glm::vec3(-speed, -3, 0) / 60.0f);
			CHECK(character.GetTransform().Position.y < 0.35f);
			scene.DestroyEntity(character);
		}
	}

	TEST_CASE("Convex hulls: a cube's, a cylinder's from many points, every point inside; flat sets have none")
	{
		const Ref<Mesh> cubeMesh = Cube().Make();   // (its hull goes with it)
		const ConvexHull* cube = ConvexHull::Of(*cubeMesh->GetTriangles());
		REQUIRE(cube);
		CHECK(cube->Points.size() == 8);
		CHECK(cube->Faces.size() == 6);
		CHECK(cube->Edges.size() == 12);
		CHECK(cube->Volume == doctest::Approx(1.0f));
		CHECK(cube->Spread.x == doctest::Approx(1.0f / 12.0f));

		Builder cylinder;
		cylinder.Round(0.5f, 0.5f, 1.0f, 48);   // 96 corners: fewer kept
		const Ref<Mesh> roundMesh = cylinder.Make();
		const ConvexHull* round = ConvexHull::Of(*roundMesh->GetTriangles());
		REQUIRE(round);
		CHECK(round->Points.size() <= ConvexHull::kMostPoints);
		CHECK(round->Volume == doctest::Approx(3.14159f * 0.25f * 2.0f).epsilon(0.06));
		CHECK(round->HalfExtents.y == doctest::Approx(1.0f));

		// A cloud: every point in or on its hull.
		std::vector<glm::vec3> cloud;
		uint32 seed = 7;
		auto random = [&] { seed = seed * 1664525u + 1013904223u; return static_cast<float>(seed >> 8) / 16777216.0f * 2.0f - 1.0f; };
		for (int i = 0; i < 400; ++i) cloud.push_back(glm::vec3(random(), random() * 0.5f, random()));
		const ConvexHull hull = ConvexHull::Build(cloud);
		REQUIRE(hull.IsValid());
		float outside = 0.0f;
		for (const glm::vec3& point : cloud)
			for (const ConvexHull::Face& face : hull.Faces) outside = std::max(outside, glm::dot(face.Normal, point - hull.Offset) - face.Distance);
		CHECK(outside < 0.16f);   // (a random cloud reduced to 64 points: within 8 % of its size)
		CHECK_FALSE(ConvexHull::Build({ { 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 1, 0, 1 } }).IsValid());
	}

	TEST_CASE("Convex bodies: a cone stands on its base, a cylinder rolls down a slope, hulls stack; rays and characters meet them")
	{
		Scene scene;
		Entity ground = scene.CreateEntity("Ground");
		ground.GetTransform().Position = { 0, -0.5f, 0 };
		ground.GetTransform().Scale = { 40, 1, 40 };
		ground.AddComponent<BoxColliderComponent>();
		Entity slope = scene.CreateEntity("Slope");
		slope.GetTransform().Position = { 30, 2.0f, 0 };
		slope.GetTransform().Rotation = { 0, 0, glm::radians(-12.0f) };   // going down towards +x
		slope.GetTransform().Scale = { 20, 1, 6 };
		slope.AddComponent<BoxColliderComponent>();

		Builder coneShape, cylinderShape;
		coneShape.Round(0.6f, 0.0f, 0.5f, 24);
		cylinderShape.Round(0.4f, 0.4f, 0.6f, 24);
		auto body = [&](const Builder& shape, const glm::vec3& at, const glm::vec3& degrees = glm::vec3(0.0f))
		{
			Entity e = AddMesh(scene, shape, at);
			e.GetTransform().Rotation = glm::radians(degrees);
			e.AddComponent<RigidbodyComponent>();
			return e;
		};
		Entity cone = body(coneShape, { 0, 2, 0 });
		Entity cylinder = body(cylinderShape, { 24, 4.0f, 0 }, { 90, 0, 0 });   // lying, its axis across the slope
		std::vector<Entity> stack;
		for (int i = 0; i < 3; ++i) stack.push_back(body(Cube(), { -5, 0.5f + 1.02f * static_cast<float>(i), 0 }));
		Physics::PhysicsWorld world;
		for (int i = 0; i < 60 * 4; ++i) world.StepOnce(scene);

		CHECK(cone.GetTransform().Position.y == doctest::Approx(0.5f).epsilon(0.05));   // on its base
		CHECK(glm::dot(cone.GetTransform().GetRotationQuat() * glm::vec3(0, 1, 0), glm::vec3(0, 1, 0)) > 0.99f);
		CHECK(glm::length(cone.GetComponent<RigidbodyComponent>().Velocity) < 0.05f);
		CHECK(cylinder.GetTransform().Position.x > 30.0f);                                // it rolled down
		for (int i = 0; i < 3; ++i)
		{
			CHECK(stack[static_cast<size_t>(i)].GetTransform().Position.y == doctest::Approx(0.5f + static_cast<float>(i)).epsilon(0.03));
			CHECK(std::abs(stack[static_cast<size_t>(i)].GetTransform().Position.x + 5.0f) < 0.05f);
		}

		Physics::SyncColliders(scene);
		Physics::RaycastHit hit;
		REQUIRE(Physics::Raycast(scene, { 0.0f, 0.75f, -5.0f }, { 0, 0, 1 }, 10.0f, hit));
		CHECK(hit.Hit == cone);
		CHECK(hit.Distance == doctest::Approx(5.0f - 0.15f).epsilon(0.03));   // the cone is narrower up there

		Entity walker = scene.CreateEntity("Walker");
		walker.GetTransform().Position = { -8, 0, 0 };
		walker.AddComponent<CharacterControllerComponent>();
		for (int i = 0; i < 60; ++i) Physics::MoveCharacter(scene, walker, { 0.1f, -0.05f, 0.0f });
		CHECK(walker.GetTransform().Position.x == doctest::Approx(-5.5f - 0.4f).epsilon(0.02));   // stopped by the crates
	}
}
