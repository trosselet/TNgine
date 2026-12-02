#include <doctest/doctest.h>

#include <Scene/Components.h>
#include <Scene/Navigation.h>
#include <Scene/SceneSerializer.h>

#include "TestHelpers.h"

using namespace TNgine;

namespace
{
	Entity Block(Scene& scene, const glm::vec3& position, const glm::vec3& size, const glm::vec3& rotationDegrees = glm::vec3(0.0f))
	{
		Entity e = scene.CreateEntity("Block");
		e.GetTransform().Position = position;
		e.GetTransform().Scale = size;
		e.GetTransform().Rotation = glm::radians(rotationDegrees);
		e.AddComponent<BoxColliderComponent>();
		return e;
	}

	void Ground(Scene& scene) { Block(scene, { 0, -0.5f, 0 }, { 24, 1, 24 }); }

	// The walls: x in [-0.5, 0.5], z in [-6, 6].
	bool InWall(const glm::vec3& p) { return std::abs(p.x) < 0.5f && std::abs(p.z) < 6.0f; }
}

TEST_SUITE("Scene")
{
	TEST_CASE("Navigation: bake, paths round walls, unreachable goals, ramps")
	{
		Scene scene;
		Ground(scene);
		Block(scene, { 0, 1.5f, 0 }, { 1, 3, 12 });   // a wall across the middle

		Navigation::NavGrid grid = Navigation::Bake(scene, {});
		REQUIRE(grid.IsValid());
		int x, z;
		REQUIRE(grid.CellOf({ -5, 0, 0 }, x, z));
		CHECK(grid.IsWalkable(x, z));
		REQUIRE(grid.CellOf({ 0.7f, 0, 0 }, x, z));
		CHECK_FALSE(grid.IsWalkable(x, z));          // too close to the wall for the agent's radius
		REQUIRE(grid.CellOf({ 0, 0, 8 }, x, z));
		CHECK(grid.IsWalkable(x, z));                // past the wall's end
		CHECK(grid.CellCenter(x, z).y == doctest::Approx(0.0f).epsilon(0.01));

		// Round the wall: some point beyond its end, and no stretch through it.
		std::vector<glm::vec3> path;
		REQUIRE(Navigation::FindPath(grid, { -5, 0, 0 }, { 5, 0, 0 }, path));
		REQUIRE(path.size() >= 3);
		bool aroundTheEnd = false;
		for (size_t i = 1; i < path.size(); ++i)
		{
			aroundTheEnd = aroundTheEnd || std::abs(path[i].z) > 6.0f;
			for (int s = 0; s <= 20; ++s) CHECK_FALSE(InWall(path[i - 1] + (path[i] - path[i - 1]) * (float(s) / 20.0f)));
		}
		CHECK(aroundTheEnd);
		CHECK(glm::length(path.back() - glm::vec3(5, 0, 0)) < 0.3f);
		CHECK(path.size() < 12);                     // smoothed into a few straight runs

		// A goal shut in by four walls cannot be reached.
		Block(scene, { 8, 1.5f, 6 }, { 4, 3, 0.4f });
		Block(scene, { 8, 1.5f, 10 }, { 4, 3, 0.4f });
		Block(scene, { 6, 1.5f, 8 }, { 0.4f, 3, 4 });
		Block(scene, { 10, 1.5f, 8 }, { 0.4f, 3, 4 });
		grid = Navigation::Bake(scene, {});
		CHECK_FALSE(Navigation::FindPath(grid, { -5, 0, 0 }, { 8, 0, 8 }, path));
	}

	TEST_CASE("Navigation: a platform reached by a gentle ramp, not by a steep one")
	{
		for (const float angle : { 20.0f, 60.0f })
		{
			Scene scene;
			Ground(scene);
			Block(scene, { 6, 1, 0 }, { 4, 2, 4 });                       // a platform 2 m high
			const float length = 2.0f / std::sin(glm::radians(angle));
			const float run = 2.0f / std::tan(glm::radians(angle));
			Block(scene, { 4.0f - run * 0.5f, 0.95f, 0 }, { length + 0.1f, 0.1f, 3 }, { 0, 0, angle });   // its ramp
			const Navigation::NavGrid grid = Navigation::Bake(scene, {});
			std::vector<glm::vec3> path;
			const bool found = Navigation::FindPath(grid, { -6, 0, 0 }, { 6, 2, 0 }, path);
			if (angle < 45.0f)
			{
				REQUIRE(found);
				CHECK(path.back().y == doctest::Approx(2.0f).epsilon(0.05));
			}
			else
			{
				CHECK_FALSE(found);   // the top is walkable but nothing leads there
			}
		}
	}

	TEST_CASE("Nav agents: walk to a destination round a wall; chase an entity with a character controller")
	{
		Scene scene;
		Ground(scene);
		Block(scene, { 0, 1.5f, 0 }, { 1, 3, 12 });
		const Navigation::NavGrid grid = Navigation::Bake(scene, {});

		// Without a controller: it glides along the surface.
		Entity walker = scene.CreateEntity("Walker");
		walker.GetTransform().Position = { -5, 0, 0 };
		auto& agent = walker.AddComponent<NavAgentComponent>();
		agent.SetDestination({ 5, 0, 1 });
		bool enteredWall = false;
		for (int i = 0; i < 60 * 12; ++i)
		{
			Navigation::UpdateAgents(scene, grid, 1.0f / 60.0f);
			enteredWall = enteredWall || InWall(walker.GetTransform().Position);
		}
		CHECK_FALSE(enteredWall);
		CHECK(agent.Arrived);
		CHECK(glm::length(walker.GetTransform().Position - glm::vec3(5, 0, 1)) < agent.StoppingDistance + 0.1f);

		// With a character controller: it chases a target and keeps up when the target moves.
		Entity target = scene.CreateEntity("Target");
		target.GetTransform().Position = { 6, 0, -3 };
		Entity chaser = scene.CreateEntity("Chaser");
		chaser.GetTransform().Position = { -6, 0, 3 };
		chaser.AddComponent<CharacterControllerComponent>();
		auto& chase = chaser.AddComponent<NavAgentComponent>();
		chase.SetFollow(target.GetUUID());
		for (int i = 0; i < 60 * 12; ++i) Navigation::UpdateAgents(scene, grid, 1.0f / 60.0f);
		CHECK(glm::length(glm::vec2(chaser.GetTransform().Position.x - 6, chaser.GetTransform().Position.z + 3)) < chase.StoppingDistance + 0.3f);
		target.GetTransform().Position = { -7, 0, -7 };   // the target goes back to the other side
		for (int i = 0; i < 60 * 12; ++i) Navigation::UpdateAgents(scene, grid, 1.0f / 60.0f);
		CHECK(glm::length(glm::vec2(chaser.GetTransform().Position.x + 7, chaser.GetTransform().Position.z + 7)) < chase.StoppingDistance + 0.3f);
		CHECK(chaser.GetComponent<CharacterControllerComponent>().Grounded);

		// Saved with the scene: the settings and who it follows.
		chase.Speed = 5.0f;
		SceneSerializerContext context;
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, context), context));
		const auto& copy = loaded.FindEntityByName("Chaser").GetComponent<NavAgentComponent>();
		CHECK(copy.Speed == doctest::Approx(5.0f));
		CHECK(copy.Follow == target.GetUUID());
	}
}
