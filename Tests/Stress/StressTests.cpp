// Stress tests: the engine under load (many bodies, entities, voices, particles...). They check
// that nothing breaks, drifts or explodes at scale, and print how long things take.
//
// Skipped by the quick run after each build (they take a while, more so in Debug). Run them with
// the TNgineStress target, or:   TNgineTests --no-skip --test-suite=Stress

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <Audio/AudioMixer.h>
#include <Core/Utils/Profiler.h>
#include <Render/Mesh/Mesh.h>
#include <Scene/LightClusters.h>
#include <Scene/Navigation.h>
#include <Scene/Particles.h>
#include <Scene/Physics.h>
#include <Scene/Prefab.h>
#include <Scene/PrefabOverrides.h>
#include <Scene/SceneSerializer.h>
#include <Scene/Terrain.h>

#include "TestHelpers.h"

using namespace TNgine;
using namespace TNgine::Physics;
using namespace TNgine::Tests;

namespace
{
	using Clock = std::chrono::steady_clock;

	double Milliseconds(Clock::time_point since)
	{
		return std::chrono::duration<double, std::milli>(Clock::now() - since).count();
	}

	bool Finite(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

	// A walled pit 12 x 12 m: the ground and four walls (static colliders).
	void MakePit(Scene& scene, float half = 6.0f)
	{
		Entity ground = scene.CreateEntity("Ground");
		ground.GetTransform().Position = { 0, -0.5f, 0 };
		ground.GetTransform().Scale = { half * 2.0f + 2.0f, 1, half * 2.0f + 2.0f };
		ground.AddComponent<BoxColliderComponent>();
		const glm::vec3 walls[4][2] = {
			{ { half + 0.5f, 5, 0 }, { 1, 10, half * 2.0f + 2.0f } }, { { -half - 0.5f, 5, 0 }, { 1, 10, half * 2.0f + 2.0f } },
			{ { 0, 5, half + 0.5f }, { half * 2.0f + 2.0f, 10, 1 } }, { { 0, 5, -half - 0.5f }, { half * 2.0f + 2.0f, 10, 1 } },
		};
		for (const auto& wall : walls)
		{
			Entity e = scene.CreateEntity("Wall");
			e.GetTransform().Position = wall[0];
			e.GetTransform().Scale = wall[1];
			e.AddComponent<BoxColliderComponent>();
		}
	}
}

TEST_SUITE("Stress" * doctest::skip())
{
	TEST_CASE("Stress: 600 boxes, spheres and capsules poured into a pit settle, stay inside and fall asleep")
	{
		Scene scene;
		MakePit(scene);
		std::mt19937 random(1234);
		std::uniform_real_distribution<float> spread(-4.5f, 4.5f), angle(0.0f, 360.0f);
		std::vector<Entity> bodies;
		for (int i = 0; i < 600; ++i)
		{
			Entity e = scene.CreateEntity("Body");
			e.GetTransform().Position = { spread(random), 1.0f + static_cast<float>(i) * 0.06f, spread(random) };
			e.GetTransform().Rotation = { angle(random), angle(random), angle(random) };
			e.GetTransform().Scale = glm::vec3(0.6f);
			switch (i % 3)
			{
			case 0: e.AddComponent<BoxColliderComponent>(); break;
			case 1: e.AddComponent<SphereColliderComponent>(); break;
			default: e.AddComponent<CapsuleColliderComponent>().Height = 1.6f; break;
			}
			e.AddComponent<RigidbodyComponent>().Restitution = 0.1f;
			bodies.push_back(e);
		}

		PhysicsWorld world;
		double activeMs = 0.0, worstMs = 0.0;
		int activeSteps = 0;
		const auto start = Clock::now();
		for (int step = 0; step < 60 * 12; ++step)
		{
			const auto t = Clock::now();
			world.StepOnce(scene);
			const double ms = Milliseconds(t);
			worstMs = std::max(worstMs, ms);
			if (step < 120) { activeMs += ms; ++activeSteps; }
		}
		const double totalMs = Milliseconds(start);

		// Asleep: a few more steps are cheap.
		const auto quiet = Clock::now();
		for (int step = 0; step < 60; ++step) world.StepOnce(scene);
		const double sleepingMs = Milliseconds(quiet) / 60.0;

		{
			// Who is still awake, by kind, and the fastest of each.
			int awake[3] = {}; float fastest[3] = {};
			for (size_t i = 0; i < bodies.size(); ++i)
			{
				if (world.IsSleeping(bodies[i])) continue;
				++awake[i % 3];
				const auto& rb = bodies[i].GetComponent<RigidbodyComponent>();
				fastest[i % 3] = std::max(fastest[i % 3], std::max(glm::length(rb.Velocity), glm::length(rb.AngularVelocity)));
			}
			MESSAGE("awake boxes ", awake[0], " (", fastest[0], ") spheres ", awake[1], " (", fastest[1], ") capsules ", awake[2], " (", fastest[2], ")");
		}
		int outside = 0, broken = 0;
		float highest = 0.0f;
		for (Entity e : bodies)
		{
			const glm::vec3 p = e.GetTransform().Position;
			if (!Finite(p) || !Finite(e.GetComponent<RigidbodyComponent>().Velocity)) ++broken;
			else if (p.y < -0.05f || std::abs(p.x) > 6.0f || std::abs(p.z) > 6.0f) ++outside;
			highest = std::max(highest, p.y);
		}
		const size_t asleep = world.GetSleepingCount();
		// The same settled pile with sleeping off: every body solved again.
		world.AllowSleep = false;
		const auto awakeStart = Clock::now();
		for (int step = 0; step < 30; ++step) world.StepOnce(scene);
		const double awakeMs = Milliseconds(awakeStart) / 30.0;
		MESSAGE("600 bodies: 12 s simulated in ", totalMs, " ms; pouring ", activeMs / activeSteps, " ms/step, worst ", worstMs,
			" ms; settled: ", asleep, " asleep -> ", sleepingMs, " ms/step, all awake ", awakeMs, " ms/step; pile top ", highest, " m");
		CHECK(broken == 0);               // no NaN, no infinity
		CHECK(outside == 0);              // nothing fell through the ground or out of the pit
		CHECK(highest < 6.0f);            // the pile settled low (nothing launched up)
		CHECK(asleep >= 360);             // most of them sleep once settled (a chaotic pile: the count varies from run to run)
		CHECK(sleepingMs < awakeMs * 0.5);   // sleeping makes the settled pile much cheaper
	}

	TEST_CASE("Stress: 200 convex hulls (cylinders, cones, rocks) poured into a pit")
	{
		Scene scene;
		MakePit(scene);
		// Three meshes: a cylinder and a cone of 24 sides, a rock of 40 random points' triangles.
		auto round = [](float bottom, float top, int sides)
		{
			std::vector<MeshVertex> vertices;
			std::vector<uint32> indices;
			auto triangle = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c)
			{
				for (const glm::vec3& p : { a, b, c }) { indices.push_back(static_cast<uint32>(vertices.size())); vertices.push_back({ p, glm::vec3(0, 1, 0), {} }); }
			};
			for (int i = 0; i < sides; ++i)
			{
				const float a0 = 6.2831853f * static_cast<float>(i) / static_cast<float>(sides), a1 = 6.2831853f * static_cast<float>(i + 1) / static_cast<float>(sides);
				const glm::vec3 d0(std::cos(a0), 0.0f, std::sin(a0)), d1(std::cos(a1), 0.0f, std::sin(a1));
				triangle(d0 * bottom - glm::vec3(0, 0.5f, 0), d1 * top + glm::vec3(0, 0.5f, 0), d1 * bottom - glm::vec3(0, 0.5f, 0));
				triangle(d0 * bottom - glm::vec3(0, 0.5f, 0), d0 * top + glm::vec3(0, 0.5f, 0), d1 * top + glm::vec3(0, 0.5f, 0));
			}
			return std::make_shared<Mesh>(vertices, indices, "Round");
		};
		std::vector<Ref<Mesh>> meshes = { round(0.5f, 0.5f, 24), round(0.5f, 0.05f, 24) };
		{
			std::mt19937 rock(9);
			std::normal_distribution<float> n(0.0f, 1.0f);
			std::vector<MeshVertex> vertices;
			std::vector<uint32> indices;
			for (int i = 0; i < 120; ++i)
			{
				const glm::vec3 p = glm::normalize(glm::vec3(n(rock), n(rock) * 0.7f, n(rock))) * 0.5f;
				indices.push_back(static_cast<uint32>(vertices.size()));
				vertices.push_back({ p, glm::vec3(0, 1, 0), {} });
			}
			meshes.push_back(std::make_shared<Mesh>(vertices, indices, "Rock"));
		}
		std::mt19937 random(77);
		std::uniform_real_distribution<float> spread(-4.0f, 4.0f), angle(0.0f, 360.0f);
		std::vector<Entity> bodies;
		for (int i = 0; i < 200; ++i)
		{
			Entity e = scene.CreateEntity("Hull");
			e.GetTransform().Position = { spread(random), 1.0f + static_cast<float>(i) * 0.08f, spread(random) };
			e.GetTransform().Rotation = glm::radians(glm::vec3(angle(random), angle(random), angle(random)));
			e.GetTransform().Scale = glm::vec3(0.7f);
			e.AddComponent<MeshRendererComponent>().MeshAsset = meshes[static_cast<size_t>(i) % meshes.size()];
			e.AddComponent<MeshColliderComponent>();
			e.AddComponent<RigidbodyComponent>().Restitution = 0.1f;
			bodies.push_back(e);
		}
		PhysicsWorld world;
		const auto start = Clock::now();
		double worstMs = 0.0, firstMs = 0.0;
		for (int step = 0; step < 60 * 10; ++step)
		{
			const auto t = Clock::now();
			world.StepOnce(scene);
			const double ms = Milliseconds(t);
			worstMs = std::max(worstMs, ms);
			if (step < 120) firstMs += ms / 120.0;
		}
		int outside = 0, broken = 0;
		for (Entity e : bodies)
		{
			const glm::vec3 p = e.GetTransform().Position;
			if (!Finite(p)) ++broken;
			else if (p.y < -0.1f || std::abs(p.x) > 6.0f || std::abs(p.z) > 6.0f) ++outside;
		}
		MESSAGE("200 convex hulls: 10 s in ", Milliseconds(start), " ms; pouring ", firstMs, " ms/step, worst ", worstMs, " ms; ", world.GetSleepingCount(), " asleep, ", outside, " outside");
		CHECK(broken == 0);
		CHECK(outside <= 4);
	}

	TEST_CASE("Stress: 300 balls fall through a wall of 1200 pegs (every shape in the same slice along X)")
	{
		// A pachinko board standing in the Y-Z plane: every peg, ball and wall shares the same X range,
		// the worst case for a broad phase that sorts along one axis (it tests nearly every pair).
		Scene scene;
		auto box = [&](const glm::vec3& position, const glm::vec3& size)
		{
			Entity e = scene.CreateEntity("Static");
			e.GetTransform().Position = position;
			e.GetTransform().Scale = size;
			e.AddComponent<BoxColliderComponent>();
			return e;
		};
		box({ 0.0f, -0.5f, 0.0f }, { 2.0f, 1.0f, 24.0f });      // ground
		box({ -0.55f, 30.0f, 0.0f }, { 0.3f, 62.0f, 24.0f });   // glass in front
		box({ 0.55f, 30.0f, 0.0f }, { 0.3f, 62.0f, 24.0f });    // and behind
		box({ 0.0f, 30.0f, -12.0f }, { 1.4f, 62.0f, 0.4f });    // the ends
		box({ 0.0f, 30.0f, 12.0f }, { 1.4f, 62.0f, 0.4f });
		int pegs = 0;
		for (int row = 0; row < 40; ++row)
		{
			for (int column = 0; column < 30; ++column)
			{
				const float z = -9.5f + static_cast<float>(column) * 0.66f + (row % 2 ? 0.33f : 0.0f);
				Entity peg = box({ 0.0f, 3.0f + static_cast<float>(row) * 1.3f, z }, { 0.8f, 0.12f, 0.12f });
				peg.GetTransform().Rotation = { 45.0f, 0.0f, 0.0f };
				++pegs;
			}
		}
		std::mt19937 random(99);
		std::uniform_real_distribution<float> spread(-9.0f, 9.0f);
		std::vector<Entity> balls;
		for (int i = 0; i < 300; ++i)
		{
			Entity e = scene.CreateEntity("Ball");
			e.GetTransform().Position = { 0.0f, 58.0f + static_cast<float>(i) * 0.05f, spread(random) };
			e.GetTransform().Scale = glm::vec3(0.3f);
			e.AddComponent<SphereColliderComponent>();
			e.AddComponent<RigidbodyComponent>().Restitution = 0.3f;
			balls.push_back(e);
		}

		PhysicsWorld world;
		world.Iterations = 10;   // the broad phase is what is measured here
		const auto start = Clock::now();
		double worstMs = 0.0;
		for (int step = 0; step < 60 * 6; ++step)
		{
			const auto t = Clock::now();
			world.StepOnce(scene);
			worstMs = std::max(worstMs, Milliseconds(t));
		}
		const double totalMs = Milliseconds(start);
		int broken = 0, escaped = 0;
		float lowest = 1e9f, highest = -1e9f;
		for (Entity e : balls)
		{
			const glm::vec3 p = e.GetTransform().Position;
			if (!Finite(p)) { ++broken; continue; }
			if (std::abs(p.x) > 0.5f || p.y < -0.1f) ++escaped;
			lowest = std::min(lowest, p.y);
			highest = std::max(highest, p.y);
		}
		MESSAGE(pegs, " pegs, 300 balls: 6 s simulated in ", totalMs, " ms (", totalMs / 360.0, " ms/step, worst ", worstMs, " ms); balls between y ", lowest, " and ", highest);
		CHECK(broken == 0);
		CHECK(escaped == 0);      // none went through the glass, the pegs or the ground
		CHECK(highest < 57.0f);   // they all fell into the board
	}

	TEST_CASE("Stress: sculpting a 513 x 513 terrain only rebuilds the rows the brush touches")
	{
		Scene scene;
		Entity e = scene.CreateEntity("Terrain");
		auto& terrain = e.AddComponent<TerrainComponent>();
		terrain.Size = 256.0f;
		terrain.Resolution = 513;
		Terrain::EnsureHeights(terrain);
		e.AddComponent<MeshRendererComponent>();
		Terrain::UpdateMeshes(scene, nullptr);

		// The old way, for comparison: the whole mesh again (with its editor outline) after each stroke.
		const auto fullStart = Clock::now();
		for (int i = 0; i < 5; ++i)
		{
			const MeshData data = Terrain::BuildMesh(terrain);
			Mesh mesh(data.Vertices, data.Indices, "Full", true);
		}
		const double fullMs = Milliseconds(fullStart) / 5.0;

		// A brush stroke across it: 120 frames, each a sculpt and the mesh update.
		const auto start = Clock::now();
		double worst = 0.0;
		for (int frame = 0; frame < 120; ++frame)
		{
			const auto t = Clock::now();
			Terrain::Sculpt(terrain, { -100.0f + frame * 1.6f, 10.0f }, 6.0f, 5.0f, Terrain::Brush::Raise, 1.0f / 60.0f);
			Terrain::UpdateMeshes(scene, nullptr);
			worst = std::max(worst, Milliseconds(t));
		}
		const double strokeMs = Milliseconds(start) / 120.0;
		MESSAGE("513 x 513 terrain (263169 vertices): a brush frame ", strokeMs, " ms (worst ", worst, "), a full rebuild ", fullMs, " ms");
		CHECK(strokeMs < fullMs * 0.2);   // a few rows, not the whole grid
	}

	TEST_CASE("Stress: a 120-link chain and a stack of 20 boxes keep their shape")
	{
		// Chain: each link tied to the previous one, the first to the world; it swings and hangs.
		{
			Scene scene;
			std::vector<Entity> links;
			Entity previous;
			for (int i = 0; i < 120; ++i)
			{
				Entity link = scene.CreateEntity("Link");
				link.GetTransform().Position = { 0.25f * static_cast<float>(i + 1), 40.0f, 0 };
				link.AddComponent<RigidbodyComponent>().Mass = 0.2f;
				auto& joint = link.AddComponent<JointComponent>();
				joint.Anchor = { -0.25f, 0, 0 };
				joint.Connected = previous ? previous.GetUUID() : 0;
				links.push_back(link);
				previous = link;
			}
			PhysicsWorld world;
			const auto start = Clock::now();
			for (int i = 0; i < 60 * 8; ++i) world.StepOnce(scene);
			float worstStretch = 0.0f;
			for (size_t i = 1; i < links.size(); ++i)
			{
				const float d = glm::length(scene.GetWorldPosition(links[i]) - scene.GetWorldPosition(links[i - 1]));
				worstStretch = std::max(worstStretch, std::abs(d - 0.25f) / 0.25f);
			}
			const float lowest = scene.GetWorldPosition(links.back()).y;
			MESSAGE("120-link chain: 8 s in ", Milliseconds(start), " ms; worst link stretch ", worstStretch * 100.0f, "%; end at y ", lowest);
			CHECK(Finite(scene.GetWorldPosition(links.back())));
			CHECK(worstStretch < 0.25f);           // links stay links (a long chain stretches a little)
			CHECK(lowest < 40.0f - 20.0f);         // it hangs down
		}

		// A tower of 20 boxes on the ground stands still.
		{
			Scene scene;
			MakePit(scene);
			std::vector<Entity> tower;
			for (int i = 0; i < 20; ++i)
			{
				Entity box = scene.CreateEntity("Box");
				box.GetTransform().Position = { 0, 0.5f + static_cast<float>(i), 0 };
				box.AddComponent<BoxColliderComponent>();
				box.AddComponent<RigidbodyComponent>();
				tower.push_back(box);
			}
			PhysicsWorld world;
			for (int i = 0; i < 60 * 6; ++i) world.StepOnce(scene);
			const glm::vec3 top = tower.back().GetTransform().Position;
			MESSAGE("20-box tower after 6 s: top at ", top.x, ", ", top.y, ", ", top.z);
			CHECK(top.y == doctest::Approx(19.5f).epsilon(0.02));
			CHECK(std::abs(top.x) + std::abs(top.z) < 0.1f);
		}
	}

	TEST_CASE("Stress: 5000 raycasts into 1000 boxes agree with testing every box")
	{
		Scene scene;
		std::mt19937 random(99);
		std::uniform_real_distribution<float> place(-20.0f, 20.0f), size(0.3f, 2.0f), unit(-1.0f, 1.0f);
		for (int i = 0; i < 1000; ++i)
		{
			Entity e = scene.CreateEntity("Box");
			e.GetTransform().Position = { place(random), place(random), place(random) };
			e.GetTransform().Scale = { size(random), size(random), size(random) };
			e.GetTransform().Rotation = { place(random) * 9.0f, place(random) * 9.0f, 0.0f };
			e.AddComponent<BoxColliderComponent>();
		}
		std::vector<Shape> shapes;
		for (auto handle : scene.View<BoxColliderComponent>())
		{
			for (const Shape& s : GetShapes(scene, scene.Wrap(handle))) shapes.push_back(s);
		}

		int hits = 0, mismatches = 0;
		double raycastMs = 0.0;
		for (int i = 0; i < 5000; ++i)
		{
			const glm::vec3 origin(unit(random) * 30.0f, unit(random) * 30.0f, unit(random) * 30.0f);
			glm::vec3 direction(unit(random), unit(random), unit(random));
			if (glm::length(direction) < 1e-3f) direction = { 1, 0, 0 };
			RaycastHit hit;
			const auto cast = Clock::now();
			const bool found = Raycast(scene, origin, direction, 100.0f, hit);
			raycastMs += Milliseconds(cast);
			// Brute force over every shape.
			float best = 100.0f;
			bool any = false;
			for (const Shape& s : shapes)
			{
				float t = 0.0f;
				glm::vec3 normal;
				if (RaycastShape(s, origin, glm::normalize(direction), best, t, normal)) { best = t; any = true; }
			}
			if (found != any || (found && std::abs(hit.Distance - best) > 1e-3f)) ++mismatches;
			hits += found;
		}
		MESSAGE("5000 raycasts over 1000 boxes: ", raycastMs, " ms (", raycastMs * 1000.0 / 5000.0, " us each), ", hits, " hits");
		CHECK(mismatches == 0);
		CHECK(hits > 500);
	}

	TEST_CASE("Stress: 20000 entities in deep hierarchies: transforms, save, load, destroy")
	{
		Scene scene;
		SceneSerializerContext context;
		const auto build = Clock::now();
		std::vector<Entity> roots;
		for (int r = 0; r < 200; ++r)
		{
			Entity parent = scene.CreateEntity("Root " + std::to_string(r));
			parent.GetTransform().Position = { static_cast<float>(r), 0, 0 };
			roots.push_back(parent);
			for (int depth = 1; depth < 100; ++depth)   // a chain 100 deep
			{
				Entity child = scene.CreateEntity("Node", parent);
				child.GetTransform().Position = { 0, 1, 0 };
				child.GetTransform().Rotation = { 0, 3.6f, 0 };
				parent = child;
			}
		}
		const double buildMs = Milliseconds(build);
		REQUIRE(scene.GetEntityCount() == 20000);

		// The deepest node of a chain: 99 m up, turned 99 x 3.6 degrees (world matrices through 100 levels).
		const auto world = Clock::now();
		double sum = 0.0;
		for (auto [handle, transform] : scene.View<TransformComponent>().each()) sum += scene.GetWorldMatrix(scene.Wrap(handle))[3].y;
		const double worldMs = Milliseconds(world);
		CHECK(std::isfinite(sum));
		CHECK(sum == doctest::Approx(200.0 * (99.0 * 100.0 / 2.0)).epsilon(1e-4));   // each chain: 0 + 1 + ... + 99

		const auto save = Clock::now();
		const SceneSerializer::Json saved = SceneSerializer::Save(scene, context);
		const double saveMs = Milliseconds(save);
		const std::string text = saved.dump();
		Scene loaded;
		const auto load = Clock::now();
		REQUIRE(SceneSerializer::Load(loaded, saved, context));
		const double loadMs = Milliseconds(load);
		CHECK(loaded.GetEntityCount() == 20000);
		CHECK(loaded.GetRootEntities().size() == 200);

		// Half the roots destroyed: their whole chains go.
		const auto destroy = Clock::now();
		for (size_t r = 0; r < roots.size(); r += 2) scene.DestroyEntity(roots[r]);
		scene.FlushDestroyed();
		const double destroyMs = Milliseconds(destroy);
		CHECK(scene.GetEntityCount() == 10000);

		MESSAGE("20000 entities: build ", buildMs, " ms, world matrices ", worldMs, " ms, save ", saveMs, " ms (", text.size() / 1024,
			" KB), load ", loadMs, " ms, destroy half ", destroyMs, " ms");
	}

	TEST_CASE("Stress: 1000 prefab copies, each with its own overrides, kept through a prefab change")
	{
		Scene scene;
		SceneSerializerContext context;
		Entity lamp = scene.CreateEntity("Lamp");
		Entity bulb = scene.CreateEntity("Bulb", lamp);
		bulb.AddComponent<PointLightComponent>();
		scene.CreateEntity("Shade", lamp).AddComponent<BoxColliderComponent>();
		const SceneSerializer::Json prefab = Prefab::Save(scene, lamp, context);
		scene.DestroyEntity(lamp);
		scene.FlushDestroyed();

		const auto start = Clock::now();
		std::vector<Entity> copies;
		for (int i = 0; i < 1000; ++i)
		{
			Entity copy = Prefab::Instantiate(scene, prefab, context, { static_cast<float>(i % 40), 0, static_cast<float>(i / 40) });
			REQUIRE(copy);
			copies.push_back(copy);
		}
		const double instantiateMs = Milliseconds(start);
		CHECK(scene.GetEntityCount() == 3000);

		// Every third copy: its own range on the bulb.
		for (size_t i = 0; i < copies.size(); i += 3)
		{
			for (entt::entity child : copies[i].GetChildren())
			{
				if (auto* light = scene.Wrap(child).TryGetComponent<PointLightComponent>()) light->Range = 10.0f + static_cast<float>(i % 7);   // never the default (8)
			}
		}
		const auto diff = Clock::now();
		std::vector<std::vector<PrefabOverride>> overrides;
		size_t total = 0;
		for (Entity copy : copies)
		{
			overrides.push_back(PrefabOverrides::Diff(prefab, scene, copy, context));
			total += overrides.back().size();
		}
		const double diffMs = Milliseconds(diff);
		CHECK(total == (copies.size() + 2) / 3);   // one per changed copy, nothing for the others

		// Rebuilt from the prefab, then given back their overrides.
		int applied = 0;
		for (size_t i = 0; i < copies.size(); ++i)
		{
			const glm::vec3 where = copies[i].GetTransform().Position;
			scene.DestroyEntity(copies[i]);
			scene.FlushDestroyed();
			copies[i] = Prefab::Instantiate(scene, prefab, context, where);
			applied += PrefabOverrides::Apply(scene, copies[i], overrides[i], context);
		}
		CHECK(applied == static_cast<int>(total));
		CHECK(scene.GetEntityCount() == 3000);
		for (entt::entity child : copies[3].GetChildren())
		{
			if (auto* light = scene.Wrap(child).TryGetComponent<PointLightComponent>()) CHECK(light->Range == doctest::Approx(13.0f));
		}
		MESSAGE("1000 prefab copies: instantiate ", instantiateMs, " ms, diff all ", diffMs, " ms");
	}

	TEST_CASE("Stress: 300 voices mixed for 20 seconds stay finite and limited")
	{
		AudioMixer mixer;
		auto tone = std::make_shared<AudioClip>();
		tone->SampleRate = 44100;
		tone->Channels = 2;
		tone->Samples.resize(44100 * 2);
		for (size_t i = 0; i < 44100; ++i)
		{
			const float s = 0.8f * std::sin(static_cast<float>(i) * 0.05f);
			tone->Samples[i * 2] = s;
			tone->Samples[i * 2 + 1] = -s;
		}
		std::mt19937 random(7);
		std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
		for (int i = 0; i < 300; ++i)
		{
			AudioPlayParams params;
			params.Loop = true;
			params.Pitch = 0.5f + 0.005f * static_cast<float>(i);
			params.Spatial = i % 2 == 0;
			params.Position = { unit(random) * 20.0f, 0, unit(random) * 20.0f };
			params.LowPass = i % 3 == 0 ? 800.0f : 22000.0f;
			params.Reverb = i % 5 == 0 ? 0.5f : 0.0f;
			REQUIRE(mixer.Play(tone, params) != 0);
		}
		std::vector<float> out(480 * 2);
		float loudest = 0.0f;
		bool finite = true;
		const auto start = Clock::now();
		for (int block = 0; block < 2000; ++block)   // 20 s at 48 kHz
		{
			if (block % 50 == 0) mixer.SetListener({ unit(random) * 5.0f, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 });
			mixer.Mix(out.data(), 480, 2, 48000);
			for (float s : out)
			{
				finite = finite && std::isfinite(s);
				loudest = std::max(loudest, std::abs(s));
			}
		}
		const double ms = Milliseconds(start);
		MESSAGE("300 voices, 20 s of audio mixed in ", ms, " ms (", 20000.0 / ms, "x real time), loudest ", loudest);
		CHECK(finite);
		CHECK(loudest <= 1.0f);          // the soft limit holds however many voices add up
		CHECK(mixer.GetVoiceCount() == 300);
		CHECK(ms < 20000.0);             // faster than real time, even in Debug
	}

	TEST_CASE("Stress: 60 emitters at full rate for 10 seconds stay within their caps")
	{
		Scene scene;
		for (int i = 0; i < 60; ++i)
		{
			Entity e = scene.CreateEntity("Emitter");
			e.GetTransform().Position = { static_cast<float>(i % 10), 0, static_cast<float>(i / 10) };
			auto& emitter = e.AddComponent<ParticleEmitterComponent>();
			emitter.Rate = 2000.0f;
			emitter.MaxParticles = 1500;
			emitter.Burst = 500;
			emitter.Gravity = 1.0f;
			emitter.Drag = 0.3f;
			emitter.SpeedMin = 1.0f;
			emitter.SpeedMax = 8.0f;
			emitter.LifetimeMin = 1.0f;
			emitter.LifetimeMax = 3.0f;
		}
		size_t most = 0;
		const auto start = Clock::now();
		for (int frame = 0; frame < 600; ++frame)
		{
			Particles::Update(scene, 1.0f / 60.0f);
			most = std::max(most, Particles::CountParticles(scene));
		}
		const double ms = Milliseconds(start);
		MESSAGE("60 emitters x 1500 particles: 600 frames in ", ms, " ms (", ms / 600.0, " ms/frame), most alive ", most);
		CHECK(most <= 60u * 1500u);
		CHECK(most > 60u * 1000u);   // they did fill up
	}

	TEST_CASE("Stress: the profiler records a million sections without slowing down")
	{
		Profiler& profiler = Profiler::Get();
		profiler.Clear();
		const auto start = Clock::now();
		for (int frame = 0; frame < 1000; ++frame)
		{
			profiler.BeginFrame();
			for (int i = 0; i < 1000; ++i) { TNGINE_PROFILE("Stress section"); }
			profiler.EndFrame();
		}
		const double ms = Milliseconds(start);
		MESSAGE("1,000,000 profiled scopes in ", ms, " ms (", ms * 1000.0 / 1e6, " us each)");
		CHECK(profiler.GetFrameCount() == Profiler::kHistory);
		CHECK(ms / 1e6 < 0.01);   // under 10 microseconds a scope, even in Debug
		profiler.Clear();
	}

	TEST_CASE("Stress: navigation over a 60 x 60 m maze of 150 blocks, 200 paths, 50 agents")
	{
		Scene scene;
		Entity ground = scene.CreateEntity("Ground");
		ground.GetTransform().Position = { 0, -0.5f, 0 };
		ground.GetTransform().Scale = { 60, 1, 60 };
		ground.AddComponent<BoxColliderComponent>();
		std::mt19937 random(5);
		std::uniform_real_distribution<float> place(-27.0f, 27.0f), size(0.5f, 4.0f);
		for (int i = 0; i < 150; ++i)
		{
			Entity e = scene.CreateEntity("Block");
			e.GetTransform().Position = { place(random), 1.0f, place(random) };
			e.GetTransform().Scale = { size(random), 2.0f, size(random) };
			e.AddComponent<BoxColliderComponent>();
		}
		const auto bake = Clock::now();
		const Navigation::NavGrid grid = Navigation::Bake(scene, {});
		const double bakeMs = Milliseconds(bake);
		REQUIRE(grid.IsValid());

		int found = 0;
		std::vector<glm::vec3> path;
		const auto paths = Clock::now();
		for (int i = 0; i < 200; ++i)
		{
			found += Navigation::FindPath(grid, { place(random), 0, place(random) }, { place(random), 0, place(random) }, path);
		}
		const double pathMs = Milliseconds(paths);

		for (int i = 0; i < 50; ++i)
		{
			Entity agent = scene.CreateEntity("Agent");
			agent.GetTransform().Position = { place(random), 0, place(random) };
			agent.AddComponent<NavAgentComponent>().SetDestination({ place(random), 0, place(random) });
		}
		const auto walk = Clock::now();
		for (int frame = 0; frame < 60 * 30; ++frame) Navigation::UpdateAgents(scene, grid, 1.0f / 60.0f);   // 30 s: paths up to ~100 m
		const double walkMs = Milliseconds(walk);
		int arrived = 0, failed = 0;
		for (auto [handle, agent] : scene.View<NavAgentComponent>().each()) { arrived += agent.Arrived; failed += agent.PathFailed; }

		MESSAGE("navigation: ", grid.Width, " x ", grid.Depth, " cells (", grid.WalkableCount(), " walkable) baked in ", bakeMs, " ms; 200 paths (", found,
			" found) in ", pathMs, " ms; 50 agents x 1800 frames in ", walkMs, " ms, ", arrived, " arrived, ", failed, " without a way");
		CHECK(found > 150);                    // most random pairs are joined (some ends sit in closed pockets)
		CHECK(arrived + failed >= 45);         // nearly all got there, or knew they could not
	}

	TEST_CASE("Stress: 300 bodies on a mesh of 130,000 triangles")
	{
		const int cells = 256;
		const float size = 40.0f;
		std::vector<MeshVertex> vertices;
		std::vector<uint32> indices;
		auto height = [](float x, float z) { return 0.8f * std::sin(x * 0.7f) * std::cos(z * 0.6f) + 0.01f * (x * x + z * z); };
		for (int z = 0; z <= cells; ++z)
			for (int x = 0; x <= cells; ++x)
			{
				const float px = (static_cast<float>(x) / cells - 0.5f) * size, pz = (static_cast<float>(z) / cells - 0.5f) * size;
				vertices.push_back({ { px, height(px, pz), pz }, { 0, 1, 0 }, {} });
			}
		for (int z = 0; z < cells; ++z)
			for (int x = 0; x < cells; ++x)
			{
				const uint32 a = static_cast<uint32>(z * (cells + 1) + x), b = a + static_cast<uint32>(cells) + 1;
				for (uint32 i : { a, b, b + 1, a, b + 1, a + 1 }) indices.push_back(i);
			}
		auto mesh = std::make_shared<Mesh>(vertices, indices, "Ground");
		auto start = Clock::now();
		REQUIRE(mesh->GetTriangles());
		const double build = Milliseconds(start);

		Scene scene;
		Entity ground = scene.CreateEntity("Ground");
		ground.AddComponent<MeshRendererComponent>().MeshAsset = mesh;
		ground.AddComponent<MeshColliderComponent>();
		std::vector<Entity> bodies;
		for (int i = 0; i < 300; ++i)
		{
			Entity e = scene.CreateEntity("Body");
			e.GetTransform().Position = { static_cast<float>(i % 20) - 9.5f, 5.0f + static_cast<float>(i / 100), static_cast<float>(i / 20 % 15) - 7.0f };
			e.GetTransform().Scale = glm::vec3(0.6f);
			if (i % 2) e.AddComponent<BoxColliderComponent>(); else e.AddComponent<SphereColliderComponent>();
			e.AddComponent<RigidbodyComponent>();
			bodies.push_back(e);
		}
		Physics::PhysicsWorld world;
		double worst = 0.0;
		start = Clock::now();
		for (int i = 0; i < 480; ++i)
		{
			const auto step = Clock::now();
			world.StepOnce(scene);
			worst = std::max(worst, Milliseconds(step));
		}
		const double total = Milliseconds(start);
		int through = 0;
		for (Entity e : bodies)
		{
			const glm::vec3 p = e.GetTransform().Position;
			if (p.y < height(p.x, p.z)) ++through;
		}
		CHECK(through == 0);
		MESSAGE("tree built in ", build, " ms; 8 s in ", total, " ms (", total / 480.0, " ms/step, worst ", worst, " ms)");
	}

	TEST_CASE("Stress: 2000 lights sorted into the view's grid")
	{
		std::mt19937 random(5);
		std::uniform_real_distribution<float> unit(0.0f, 1.0f);
		std::vector<LightClusters::Light> lights(2000);
		for (LightClusters::Light& light : lights)
		{
			light.Position = { unit(random) * 100.0f - 50.0f, unit(random) * 6.0f, -unit(random) * 100.0f };
			light.Range = 3.0f + unit(random) * 4.0f;
		}
		LightClusters clusters;
		const glm::mat4 view = glm::lookAt(glm::vec3(0, 8, 5), glm::vec3(0, 0, -40), glm::vec3(0, 1, 0));
		const glm::mat4 projection = glm::perspective(glm::radians(55.0f), 16.0f / 9.0f, 0.1f, 300.0f);
		const auto start = Clock::now();
		for (int i = 0; i < 100; ++i) clusters.Build(view, projection, lights);
		MESSAGE("2000 lights: ", Milliseconds(start) / 100.0, " ms a frame; ", clusters.GetData().size() - LightClusters::Cells, " entries, ", clusters.GetMostInCell(), " lights at most in a cell");
		CHECK(clusters.GetMostInCell() < 400u);
	}
}
