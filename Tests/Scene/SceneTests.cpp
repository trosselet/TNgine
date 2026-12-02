#include <doctest/doctest.h>

#include <Scene/SceneSerializer.h>

#include <glm/gtc/constants.hpp>

#include <Scene/Scene.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;

TEST_SUITE("Scene")
{
	TEST_CASE("CreateEntity adds the base components")
	{
		Scene scene;
		Entity e = scene.CreateEntity("Player");

		CHECK(e.IsValid());
		CHECK(e.HasComponent<IDComponent>());
		CHECK(e.HasComponent<TagComponent>());
		CHECK(e.HasComponent<TransformComponent>());
		CHECK(e.HasComponent<RelationshipComponent>());
		CHECK(e.GetName() == "Player");
		CHECK(e.GetUUID() != 0);
		CHECK(scene.GetEntityCount() == 1);

		CHECK(scene.FindEntityByName("Player") == e);
		CHECK(scene.FindEntityByUUID(e.GetUUID()) == e);
		CHECK_FALSE(scene.FindEntityByName("Nobody").IsValid());
	}

	TEST_CASE("Components: add, set, try-get, remove")
	{
		Scene scene;
		Entity e = scene.CreateEntity();

		CHECK(e.TryGetComponent<CameraComponent>() == nullptr);
		e.AddComponent<CameraComponent>().Near = 0.5f;
		CHECK(e.GetComponent<CameraComponent>().Near == doctest::Approx(0.5f));

		e.SetComponent<CameraComponent>();   // replace with defaults
		CHECK(e.GetComponent<CameraComponent>().Near == doctest::Approx(0.1f));

		e.RemoveComponent<CameraComponent>();
		CHECK_FALSE(e.HasComponent<CameraComponent>());
	}

	TEST_CASE("Hierarchy: children inherit the parent's transform")
	{
		Scene scene;
		Entity parent = scene.CreateEntity("Parent");
		Entity child = scene.CreateEntity("Child", parent);

		parent.GetTransform().Position = { 10.0f, 0.0f, 0.0f };
		parent.GetTransform().Rotation = { 0.0f, glm::half_pi<float>(), 0.0f };   // 90 degrees around Y
		child.GetTransform().Position = { 1.0f, 0.0f, 0.0f };

		CHECK(child.GetParent() == parent);
		REQUIRE(parent.GetChildren().size() == 1);
		CHECK(Near(scene.GetWorldPosition(child), { 10.0f, 0.0f, -1.0f }));   // +X turned to -Z

		const auto roots = scene.GetRootEntities();
		REQUIRE(roots.size() == 1);
		CHECK(roots[0] == parent);
	}

	TEST_CASE("SetParent keeps the world position, refuses cycles")
	{
		Scene scene;
		Entity a = scene.CreateEntity("A");
		Entity b = scene.CreateEntity("B");
		a.GetTransform().Position = { 5.0f, 0.0f, 0.0f };
		a.GetTransform().Scale = glm::vec3(2.0f);
		b.GetTransform().Position = { 7.0f, 1.0f, 0.0f };

		b.SetParent(a);
		CHECK(b.GetParent() == a);
		CHECK(Near(scene.GetWorldPosition(b), { 7.0f, 1.0f, 0.0f }));
		CHECK(Near(b.GetTransform().Position, { 1.0f, 0.5f, 0.0f }));   // local, under a scale of 2

		a.SetParent(b);   // b is a's child: would create a cycle
		CHECK_FALSE(a.GetParent().IsValid());

		b.SetParent({});  // detach
		CHECK_FALSE(b.GetParent().IsValid());
		CHECK(Near(scene.GetWorldPosition(b), { 7.0f, 1.0f, 0.0f }));
		CHECK(a.GetChildren().empty());
	}

	TEST_CASE("DestroyEntity is deferred and takes the children along")
	{
		Scene scene;
		Entity parent = scene.CreateEntity("Parent");
		Entity child = scene.CreateEntity("Child", parent);
		Entity other = scene.CreateEntity("Other");

		scene.DestroyEntity(parent);
		scene.DestroyEntity(parent);   // twice is harmless
		CHECK(parent.IsValid());       // still there until the end of the frame
		CHECK(scene.GetEntityCount() == 3);

		scene.FlushDestroyed();
		CHECK_FALSE(parent.IsValid());
		CHECK_FALSE(child.IsValid());
		CHECK(other.IsValid());
		CHECK(scene.GetEntityCount() == 1);
	}

	TEST_CASE("Destroying a child detaches it from its parent")
	{
		Scene scene;
		Entity parent = scene.CreateEntity("Parent");
		Entity child = scene.CreateEntity("Child", parent);

		scene.DestroyEntity(child);
		scene.FlushDestroyed();
		CHECK(parent.GetChildren().empty());
	}

	TEST_CASE("Clear empties the scene and restarts entity ids")
	{
		Scene scene;
		const entt::entity first = scene.CreateEntity("A").GetHandle();
		scene.CreateEntity("B");
		scene.CreateEntity("C");

		scene.Clear();
		CHECK(scene.GetEntityCount() == 0);

		// Same handle as a fresh scene: reloading a scene reproduces the same ids and order.
		CHECK(scene.CreateEntity("A2").GetHandle() == first);
	}

	TEST_CASE("Clear notifies shutdown listeners while entities still exist")
	{
		Scene scene;
		scene.CreateEntity("A");

		size_t seen = 0;
		int calls = 0;
		int owner = 0;
		scene.AddShutdownListener(&owner, [&]() { seen = scene.GetEntityCount(); ++calls; });

		scene.Clear();
		CHECK(calls == 1);
		CHECK(seen == 1);

		scene.Clear();   // listeners stay registered
		CHECK(calls == 2);

		scene.RemoveShutdownListener(&owner);
		scene.Clear();
		CHECK(calls == 2);
	}

	TEST_CASE("GetPrimaryCamera")
	{
		Scene scene;
		CHECK_FALSE(scene.GetPrimaryCamera().IsValid());

		Entity secondary = scene.CreateEntity("Secondary");
		secondary.AddComponent<CameraComponent>().Primary = false;
		CHECK_FALSE(scene.GetPrimaryCamera().IsValid());

		Entity main = scene.CreateEntity("Main");
		main.AddComponent<CameraComponent>();
		CHECK(scene.GetPrimaryCamera() == main);
	}

	TEST_CASE("Active flag: inherited by children, saved, skipped by picking and the primary camera")
	{
		Scene scene;
		Entity parent = scene.CreateEntity("Parent");
		Entity child = scene.CreateEntity("Child", parent);
		CHECK(scene.IsActive(child));

		parent.GetComponent<TagComponent>().Active = false;
		CHECK_FALSE(scene.IsActive(parent));
		CHECK_FALSE(scene.IsActive(child));   // under an inactive parent
		CHECK(child.GetComponent<TagComponent>().Active);   // its own flag is unchanged
		CHECK_FALSE(scene.IsActive(Entity()));

		// Saved only when off; loads back.
		const SceneSerializer::Json saved = SceneSerializer::Save(scene, {});
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, saved, {}));
		CHECK_FALSE(loaded.FindEntityByName("Parent").GetComponent<TagComponent>().Active);
		CHECK(loaded.FindEntityByName("Child").GetComponent<TagComponent>().Active);

		// An inactive camera is not the primary one.
		Entity camera = scene.CreateEntity("Camera");
		camera.AddComponent<CameraComponent>();
		CHECK(scene.GetPrimaryCamera() == camera);
		camera.GetComponent<TagComponent>().Active = false;
		CHECK_FALSE(scene.GetPrimaryCamera());
	}

	TEST_CASE("Hierarchy order: move among roots and children, saved, duplicates after the original")
	{
		auto names = [](const std::vector<Entity>& entities)
		{
			std::vector<std::string> out;
			for (Entity e : entities) out.push_back(e.GetName());
			return out;
		};

		Scene scene;
		Entity a = scene.CreateEntity("A");
		Entity b = scene.CreateEntity("B");
		Entity c = scene.CreateEntity("C");
		CHECK(names(scene.GetRootEntities()) == std::vector<std::string>{ "A", "B", "C" });

		// Roots: C before A, then A last.
		REQUIRE(scene.MoveEntity(c, {}, a));
		CHECK(names(scene.GetRootEntities()) == std::vector<std::string>{ "C", "A", "B" });
		REQUIRE(scene.MoveEntity(a, {}));
		CHECK(names(scene.GetRootEntities()) == std::vector<std::string>{ "C", "B", "A" });
		CHECK(scene.GetNextSibling(c) == b);
		CHECK_FALSE(scene.GetNextSibling(a));
		Entity d = scene.CreateEntity("D");   // new entities go last
		CHECK(names(scene.GetRootEntities()).back() == "D");

		// Into a parent at a given place, keeping the world position.
		b.GetTransform().Position = { 10.0f, 0.0f, 0.0f };
		a.GetTransform().Position = { 1.0f, 0.0f, 0.0f };
		Entity x = scene.CreateEntity("X", b);
		Entity y = scene.CreateEntity("Y", b);
		REQUIRE(scene.MoveEntity(a, b, y));
		CHECK(names(scene.GetSiblings(x)) == std::vector<std::string>{ "X", "A", "Y" });
		CHECK(Near(scene.GetWorldPosition(a), { 1.0f, 0.0f, 0.0f }));
		REQUIRE(scene.MoveEntity(y, b, x));
		CHECK(names(scene.GetSiblings(x)) == std::vector<std::string>{ "Y", "X", "A" });
		CHECK(scene.MoveEntity(x, b, x));   // before itself: nothing changes
		CHECK(names(scene.GetSiblings(x)) == std::vector<std::string>{ "Y", "X", "A" });

		// No cycles.
		CHECK_FALSE(scene.MoveEntity(b, x));
		CHECK_FALSE(scene.MoveEntity(b, b));
		CHECK(b.GetParent() == Entity());

		// The order survives a save / load.
		SceneSerializerContext context;
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, context), context));
		CHECK(names(loaded.GetRootEntities()) == std::vector<std::string>{ "C", "B", "D" });
		CHECK(names(loaded.GetSiblings(loaded.FindEntityByName("X"))) == std::vector<std::string>{ "Y", "X", "A" });

		// A duplicate lands right after its original.
		Entity copy = SceneSerializer::Duplicate(scene, c, context);
		REQUIRE(copy);
		CHECK(names(scene.GetRootEntities()) == std::vector<std::string>{ "C", "C", "B", "D" });
		CHECK(scene.GetNextSibling(c) == copy);
		Entity childCopy = SceneSerializer::Duplicate(scene, y, context);
		CHECK(names(scene.GetSiblings(y)) == std::vector<std::string>{ "Y", "Y", "X", "A" });
		CHECK(scene.GetNextSibling(y) == childCopy);
		(void)d;
	}

	TEST_CASE("World matrix cache: follows every change of the entity and its parents")
	{
		Scene scene;
		Entity root = scene.CreateEntity("Root");
		Entity middle = scene.CreateEntity("Middle", root);
		Entity leaf = scene.CreateEntity("Leaf", middle);
		middle.GetTransform().Position = { 0, 1, 0 };
		leaf.GetTransform().Position = { 0, 0, 1 };
		CHECK(Near(scene.GetWorldPosition(leaf), { 0, 1, 1 }));

		// A grandparent moved, turned or scaled: the leaf follows (cached matrices are not stale).
		root.GetTransform().Position = { 5, 0, 0 };
		CHECK(Near(scene.GetWorldPosition(leaf), { 5, 1, 1 }));
		root.GetTransform().Rotation = { 0, glm::half_pi<float>(), 0 };
		CHECK(Near(scene.GetWorldPosition(leaf), { 6, 1, 0 }, 1e-4f));
		root.GetTransform().Scale = { 2, 2, 2 };
		CHECK(Near(scene.GetWorldPosition(leaf), { 7, 2, 0 }, 1e-4f));
		root.GetTransform() = TransformComponent();
		CHECK(Near(scene.GetWorldPosition(leaf), { 0, 1, 1 }));

		// The same values asked again: the same matrix (cached), and still right after a change.
		const glm::mat4 before = scene.GetWorldMatrix(leaf);
		CHECK(scene.GetWorldMatrix(leaf) == before);
		leaf.GetTransform().Position.z = 3.0f;
		CHECK(Near(scene.GetWorldPosition(leaf), { 0, 1, 3 }));

		// Another parent (the world position is kept by SetParent), then a parent removed.
		Entity other = scene.CreateEntity("Other");
		other.GetTransform().Position = { -4, 0, 0 };
		scene.SetParent(leaf, other);
		CHECK(Near(scene.GetWorldPosition(leaf), { 0, 1, 3 }, 1e-4f));
		other.GetTransform().Position = { -3, 0, 0 };
		CHECK(Near(scene.GetWorldPosition(leaf), { 1, 1, 3 }, 1e-4f));
		scene.DestroyEntity(other);
		scene.FlushDestroyed();
		CHECK_FALSE(scene.FindEntityByName("Leaf"));   // went with its parent

		// A transform copied onto an entity under another parent: its own world, not the copy's.
		Entity a = scene.CreateEntity("A", middle);
		Entity b = scene.CreateEntity("B");
		a.GetTransform().Position = { 1, 0, 0 };
		(void)scene.GetWorldMatrix(a);
		b.GetTransform() = a.GetTransform();
		CHECK(Near(scene.GetWorldPosition(a), { 1, 1, 0 }));
		CHECK(Near(scene.GetWorldPosition(b), { 1, 0, 0 }));
	}
}
