#include <doctest/doctest.h>

#include <algorithm>
#include <random>
#include <set>

#include <glm/gtc/matrix_transform.hpp>

#include <Scene/AabbTree.h>
#include <Scene/Frustum.h>
#include <Scene/Physics.h>

using namespace TNgine;

namespace
{
	Aabb RandomBox(std::mt19937& rng, float world, float maxSize)
	{
		std::uniform_real_distribution<float> position(-world, world);
		std::uniform_real_distribution<float> size(0.05f, maxSize);
		const glm::vec3 p(position(rng), position(rng), position(rng));
		const glm::vec3 half(size(rng), size(rng), size(rng));
		return { p - half, p + half };
	}

	bool RayHitsBox(const glm::vec3& origin, const glm::vec3& dir, const Aabb& box, float maxDistance)
	{
		float enter = 0.0f, leave = maxDistance;
		for (int a = 0; a < 3; ++a)
		{
			if (std::abs(dir[a]) < 1e-9f)
			{
				if (origin[a] < box.Min[a] || origin[a] > box.Max[a]) return false;
				continue;
			}
			float t0 = (box.Min[a] - origin[a]) / dir[a], t1 = (box.Max[a] - origin[a]) / dir[a];
			if (t0 > t1) std::swap(t0, t1);
			enter = std::max(enter, t0);
			leave = std::min(leave, t1);
		}
		return enter <= leave;
	}
}

TEST_SUITE("Spatial partitioning")
{
	TEST_CASE("The AABB tree finds exactly what a brute-force search finds, while objects move")
	{
		std::mt19937 rng(7);
		AabbTree tree(0.1f);
		std::vector<Aabb> boxes;
		std::vector<int32_t> proxies;
		for (int i = 0; i < 500; ++i)
		{
			boxes.push_back(RandomBox(rng, 50.0f, 2.0f));
			proxies.push_back(tree.CreateProxy(boxes.back(), i));
		}
		CHECK(tree.Validate());
		CHECK(tree.GetProxyCount() == 500);
		CHECK(tree.GetHeight() <= 24);   // balanced: about 2 log2(n), not n

		std::uniform_real_distribution<float> step(-0.3f, 0.3f);
		for (int round = 0; round < 20; ++round)
		{
			// Every object moves a little; a few go far away; some are removed and added back.
			for (size_t i = 0; i < boxes.size(); ++i)
			{
				const glm::vec3 d = (i % 37 == 0) ? glm::vec3(step(rng), step(rng), step(rng)) * 100.0f : glm::vec3(step(rng), step(rng), step(rng));
				boxes[i].Min += d;
				boxes[i].Max += d;
				tree.MoveProxy(proxies[i], boxes[i], d);
			}
			for (size_t i = round; i < boxes.size(); i += 50)
			{
				tree.DestroyProxy(proxies[i]);
				boxes[i] = RandomBox(rng, 50.0f, 2.0f);
				proxies[i] = tree.CreateProxy(boxes[i], static_cast<int32_t>(i));
			}
			REQUIRE(tree.Validate());

			// Overlap queries: the tree's answer (filtered by the real boxes) is the brute-force one.
			for (int q = 0; q < 20; ++q)
			{
				const Aabb query = RandomBox(rng, 50.0f, 6.0f);
				std::set<int> expected, found;
				for (size_t i = 0; i < boxes.size(); ++i) if (boxes[i].Overlaps(query)) expected.insert(static_cast<int>(i));
				tree.Query(query, [&](int32_t proxy)
				{
					const int i = tree.GetUserData(proxy);
					if (boxes[static_cast<size_t>(i)].Overlaps(query)) found.insert(i);
					return true;
				});
				CHECK(found == expected);
			}

			// Rays: every box the ray crosses is reported.
			std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
			for (int q = 0; q < 20; ++q)
			{
				const glm::vec3 origin(unit(rng) * 60.0f, unit(rng) * 60.0f, unit(rng) * 60.0f);
				glm::vec3 dir(unit(rng), unit(rng), unit(rng));
				if (glm::length(dir) < 0.1f) dir = glm::vec3(1, 0, 0);
				dir = glm::normalize(dir);
				std::set<int> expected, found;
				for (size_t i = 0; i < boxes.size(); ++i) if (RayHitsBox(origin, dir, boxes[i], 200.0f)) expected.insert(static_cast<int>(i));
				tree.Raycast(origin, dir, 200.0f, [&](int32_t proxy, float maxDistance)
				{
					const int i = tree.GetUserData(proxy);
					if (RayHitsBox(origin, dir, boxes[static_cast<size_t>(i)], 200.0f)) found.insert(i);
					return maxDistance;
				});
				CHECK(found == expected);
			}
		}

		// It visits far fewer nodes than there are objects.
		tree.ResetVisited();
		const Aabb small{ glm::vec3(-1.0f), glm::vec3(1.0f) };
		tree.Query(small, [](int32_t) { return true; });
		CHECK(tree.GetVisited() < 100);

		for (int32_t proxy : proxies) tree.DestroyProxy(proxy);
		CHECK(tree.GetProxyCount() == 0);
		CHECK(tree.Validate());
	}

	TEST_CASE("A small move stays in the fat box and costs nothing")
	{
		AabbTree tree(0.2f);
		const int32_t proxy = tree.CreateProxy({ glm::vec3(0.0f), glm::vec3(1.0f) }, 0);
		CHECK_FALSE(tree.MoveProxy(proxy, { glm::vec3(0.1f), glm::vec3(1.1f) }));
		CHECK(tree.MoveProxy(proxy, { glm::vec3(1.0f), glm::vec3(2.0f) }, glm::vec3(1.0f, 0.0f, 0.0f)));
		// Stretched ahead where it moves.
		CHECK(tree.GetFatBox(proxy).Max.x > 2.0f + 1.5f);
		CHECK(tree.GetFatBox(proxy).Min.x < 1.0f);
	}

	TEST_CASE("The camera frustum keeps what is in view and drops what is behind or beside")
	{
		const glm::mat4 projection = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 100.0f);
		const glm::mat4 view = glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
		const Frustum frustum = Frustum::FromMatrix(projection * view);

		CHECK(frustum.IntersectsSphere({ 0.0f, 0.0f, -10.0f }, 0.5f));    // ahead
		CHECK_FALSE(frustum.IntersectsSphere({ 0.0f, 0.0f, 10.0f }, 0.5f));   // behind
		CHECK_FALSE(frustum.IntersectsSphere({ 50.0f, 0.0f, -10.0f }, 1.0f)); // far to the right
		CHECK(frustum.IntersectsSphere({ 50.0f, 0.0f, -10.0f }, 60.0f));     // big enough to reach in
		CHECK_FALSE(frustum.IntersectsSphere({ 0.0f, 0.0f, -150.0f }, 1.0f)); // past the far plane
		CHECK(frustum.IntersectsSphere({ 0.0f, 0.0f, 0.5f }, 0.7f));        // across the near plane

		// Sides only (shadow maps): what is behind its near plane is kept.
		const glm::mat4 ortho = glm::ortho(-10.0f, 10.0f, -10.0f, 10.0f, 0.0f, 20.0f) * view;
		const Frustum sides = Frustum::FromMatrix(ortho, true);
		CHECK(sides.IntersectsSphere({ 0.0f, 0.0f, 30.0f }, 1.0f));
		CHECK_FALSE(sides.IntersectsSphere({ 15.0f, 0.0f, -5.0f }, 1.0f));
	}

	TEST_CASE("Physics queries use the scene's collider tree: added, removed and moved colliders")
	{
		Scene scene;
		Physics::RaycastHit hit;
		CHECK_FALSE(Physics::Raycast(scene, { 0, 0, 0 }, { 0, 0, 1 }, 100.0f, hit));

		// Added: seen by the very next query (component signals).
		Entity wall = scene.CreateEntity("Wall");
		wall.GetTransform().Position = { 0, 0, 5 };
		wall.AddComponent<BoxColliderComponent>();
		REQUIRE(Physics::Raycast(scene, { 0, 0, 0 }, { 0, 0, 1 }, 100.0f, hit));
		CHECK(hit.Hit == wall);

		// A small move stays inside its leaf: still found, at its new place.
		wall.GetTransform().Position = { 0.05f, 0, 5 };
		REQUIRE(Physics::Raycast(scene, { 0.5f, 0, 0 }, { 0, 0, 1 }, 100.0f, hit));
		CHECK(hit.Hit == wall);

		// Teleported far away: seen there after a sync (the engine syncs around the physics step and
		// after the scripts; Physics::SyncColliders syncs now).
		wall.GetTransform().Position = { 30, 0, 5 };
		Physics::SyncColliders(scene);
		CHECK_FALSE(Physics::Raycast(scene, { 0, 0, 0 }, { 0, 0, 1 }, 100.0f, hit));
		REQUIRE(Physics::Raycast(scene, { 30, 0, 0 }, { 0, 0, 1 }, 100.0f, hit));
		CHECK(hit.Hit == wall);
		wall.GetTransform().Position = { 0, 0, 5 };
		Physics::PhysicsWorld world;
		world.StepOnce(scene);
		REQUIRE(Physics::Raycast(scene, { 0, 0, 0 }, { 0, 0, 1 }, 100.0f, hit));
		CHECK(hit.Hit == wall);

		// Removed or destroyed: gone at once.
		wall.RemoveComponent<BoxColliderComponent>();
		CHECK_FALSE(Physics::Raycast(scene, { 0, 0, 0 }, { 0, 0, 1 }, 100.0f, hit));
		wall.AddComponent<SphereColliderComponent>();
		CHECK(Physics::Raycast(scene, { 0, 0, 0 }, { 0, 0, 1 }, 100.0f, hit));
		scene.DestroyEntity(wall);
		scene.FlushDestroyed();
		CHECK_FALSE(Physics::Raycast(scene, { 0, 0, 0 }, { 0, 0, 1 }, 100.0f, hit));

		// Many colliders moved around: the tree's answers match testing every one of them.
		std::mt19937 rng(3);
		std::uniform_real_distribution<float> place(-20.0f, 20.0f), unit(-1.0f, 1.0f);
		std::vector<Entity> boxes;
		for (int i = 0; i < 200; ++i)
		{
			Entity e = scene.CreateEntity("Box");
			e.GetTransform().Position = { place(rng), place(rng), place(rng) };
			e.GetTransform().Rotation = { unit(rng), unit(rng), unit(rng) };
			if (i % 2) e.AddComponent<BoxColliderComponent>(); else e.AddComponent<SphereColliderComponent>();
			boxes.push_back(e);
		}
		for (int round = 0; round < 5; ++round)
		{
			for (Entity e : boxes) e.GetTransform().Position += glm::vec3(unit(rng), unit(rng), unit(rng)) * 3.0f;
			Physics::SyncColliders(scene);
			for (int q = 0; q < 50; ++q)
			{
				const glm::vec3 origin(place(rng), place(rng), place(rng));
				glm::vec3 dir(unit(rng), unit(rng), unit(rng));
				if (glm::length(dir) < 0.1f) dir = { 0, 1, 0 };
				dir = glm::normalize(dir);
				float best = 80.0f;
				Entity expected;
				for (Entity e : boxes)
				{
					for (const Physics::Shape& shape : Physics::GetShapes(scene, e))
					{
						float t = 0.0f;
						glm::vec3 normal;
						if (Physics::RaycastShape(shape, origin, dir, best, t, normal)) { best = t; expected = e; }
					}
				}
				const bool found = Physics::Raycast(scene, origin, dir, 80.0f, hit);
				CHECK(found == static_cast<bool>(expected));
				if (found && expected) CHECK(hit.Hit == expected);
			}
		}
	}
}
