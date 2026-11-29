#include <filesystem>
#include <fstream>

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>

#include <Scene/Prefab.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;
using Json = SceneSerializer::Json;

namespace
{
	// A lamp post: a pole (mesh) with a lamp child (point light, scripted).
	Entity BuildLampPost(Scene& scene, const MeshLibrary& meshes)
	{
		Entity pole = scene.CreateEntity("Lamp post");
		pole.GetTransform().Position = { 5.0f, 0.0f, -3.0f };
		pole.GetTransform().Rotation = { 0.0f, glm::radians(30.0f), 0.0f };
		pole.GetTransform().Scale = { 0.2f, 3.0f, 0.2f };
		auto& renderer = pole.AddComponent<MeshRendererComponent>();
		renderer.MeshAsset = meshes.Get("cube");
		renderer.Metallic = 0.8f;

		Entity lamp = scene.CreateEntity("Lamp", pole);
		lamp.GetTransform().Position = { 0.0f, 0.55f, 0.0f };
		lamp.AddComponent<PointLightComponent>().Range = 6.0f;
		lamp.AddComponent<ScriptComponent>("Flicker");
		return pole;
	}
}

TEST_SUITE("Prefabs")
{
	TEST_CASE("Prefab: save, instantiate copies with new ids where asked")
	{
		const MeshLibrary meshes = Tests::MakeLibrary();
		SceneSerializerContext context;
		context.Meshes = &meshes;

		Scene source;
		Entity original = BuildLampPost(source, meshes);
		const Json prefab = Prefab::Save(source, original, context);
		CHECK(prefab["format"] == "TNgine.Prefab");
		CHECK(prefab["name"] == "Lamp post");
		REQUIRE(prefab["entities"].size() == 2);
		CHECK_FALSE(prefab["entities"][0].contains("parent"));   // the root is free
		CHECK(prefab["entities"][0]["components"]["Transform"]["position"] == Json::array({ 0.0, 0.0, 0.0 }));

		Scene scene;
		Entity street = scene.CreateEntity("Street");
		street.GetTransform().Position = { 100.0f, 0.0f, 0.0f };
		Entity a = Prefab::Instantiate(scene, prefab, context, { 1.0f, 0.0f, 2.0f });
		Entity b = Prefab::Instantiate(scene, prefab, context, { -4.0f, 0.0f, 0.0f }, street);
		REQUIRE(a);
		REQUIRE(b);

		// Each copy is complete and independent.
		CHECK(a.GetUUID() != b.GetUUID());
		CHECK(a.GetName() == "Lamp post");
		CHECK(Near(a.GetTransform().Position, { 1.0f, 0.0f, 2.0f }));
		CHECK(Near(a.GetTransform().Rotation, { 0.0f, glm::radians(30.0f), 0.0f }));   // rotation and scale are kept
		CHECK(Near(a.GetTransform().Scale, { 0.2f, 3.0f, 0.2f }));
		CHECK(a.GetComponent<MeshRendererComponent>().MeshAsset == meshes.Get("cube"));
		CHECK(Near(a.GetComponent<MeshRendererComponent>().Metallic, 0.8f));
		REQUIRE(a.GetChildren().size() == 1);
		Entity lampA = scene.Wrap(a.GetChildren()[0]);
		CHECK(lampA.GetName() == "Lamp");
		CHECK(Near(lampA.GetTransform().Position, { 0.0f, 0.55f, 0.0f }));
		CHECK(lampA.GetComponent<PointLightComponent>().Range == doctest::Approx(6.0f));
		CHECK(lampA.GetComponent<ScriptComponent>().ClassName == "Flicker");

		// Under a parent: the position is local to it.
		CHECK(b.GetParent() == street);
		CHECK(Near(scene.GetWorldPosition(b), { 96.0f, 0.0f, 0.0f }));
		Entity lampB = scene.Wrap(b.GetChildren()[0]);
		CHECK(lampB.GetUUID() != lampA.GetUUID());

		// Not a prefab: nothing is created.
		const size_t count = scene.GetEntityCount();
		std::string error;
		CHECK_FALSE(Prefab::Instantiate(scene, Json::object({ { "format", "TNgine.Scene" } }), context, {}, {}, &error));
		CHECK_FALSE(error.empty());
		CHECK(scene.GetEntityCount() == count);
	}

	TEST_CASE("PrefabLibrary: files, cache, updated prefabs, missing files")
	{
		const MeshLibrary meshes = Tests::MakeLibrary();
		SceneSerializerContext context;
		context.Meshes = &meshes;
		Tests::TempDirectory dir;
		const std::string path = (dir.Path / "prefabs" / "LampPost.tprefab").generic_string();

		Scene scene;
		Entity original = BuildLampPost(scene, meshes);
		PrefabLibrary library(context);
		REQUIRE(library.Save(scene, original, path));   // creates the folder
		CHECK(std::filesystem::exists(dir.Path / "prefabs" / "LampPost.tprefab"));

		Json fromFile;
		REQUIRE(Prefab::LoadFile(path, fromFile));
		CHECK(fromFile["entities"].size() == 2);

		// Cached: the file can go away, instances still come.
		std::filesystem::remove(path);
		Entity copy = library.Instantiate(scene, path, { 0.0f, 0.0f, 9.0f });
		REQUIRE(copy);
		CHECK(Near(copy.GetTransform().Position, { 0.0f, 0.0f, 9.0f }));

		// Saving again updates the cached version.
		original.GetComponent<MeshRendererComponent>().Metallic = 0.1f;
		REQUIRE(library.Save(scene, original, path));
		CHECK(Near(library.Instantiate(scene, path).GetComponent<MeshRendererComponent>().Metallic, 0.1f));

		// Missing file: invalid entity, no entities created.
		const size_t count = scene.GetEntityCount();
		CHECK_FALSE(library.Instantiate(scene, (dir.Path / "nope.tprefab").generic_string()));
		CHECK_FALSE(library.Instantiate(scene, (dir.Path / "nope.tprefab").generic_string()));   // remembered, not retried
		CHECK(scene.GetEntityCount() == count);
	}

	TEST_CASE("Prefab instances: linked to their prefab, saved, found")
	{
		const MeshLibrary meshes = Tests::MakeLibrary();
		SceneSerializerContext context;
		context.Meshes = &meshes;
		Tests::TempDirectory dir;
		const std::string path = (dir.Path / "LampPost.tprefab").generic_string();

		Scene scene;
		Entity original = BuildLampPost(scene, meshes);
		PrefabLibrary library(context);
		REQUIRE(library.Save(scene, original, path));

		Entity a = library.Instantiate(scene, path, { 1, 0, 0 });
		Entity b = library.Instantiate(scene, path, { 2, 0, 0 });
		REQUIRE(a.HasComponent<PrefabInstanceComponent>());
		CHECK(a.GetComponent<PrefabInstanceComponent>().Path == path);
		CHECK_FALSE(scene.Wrap(a.GetChildren()[0]).HasComponent<PrefabInstanceComponent>());   // only the root
		CHECK(PrefabLibrary::FindInstances(scene, path).size() == 2);

		// Saving a prefab from one of its copies: the file's root does not point at itself.
		REQUIRE(library.Save(scene, a, path));
		SceneSerializer::Json data;
		REQUIRE(Prefab::LoadFile(path, data));
		CHECK_FALSE(data["entities"][0]["components"].contains("PrefabInstance"));

		// The link survives a scene save / load.
		const SceneSerializer::Json saved = SceneSerializer::Save(scene, context);
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, saved, context));
		CHECK(PrefabLibrary::FindInstances(loaded, path).size() == 2);
		(void)b;
	}
}
