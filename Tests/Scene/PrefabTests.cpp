#include <algorithm>
#include <filesystem>
#include <fstream>

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>

#include <Scene/Prefab.h>
#include <Scene/PrefabOverrides.h>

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

	TEST_CASE("Prefab overrides: a copy's own changes, kept when the prefab changes")
	{
		const MeshLibrary meshes = Tests::MakeLibrary();
		SceneSerializerContext context;
		context.Meshes = &meshes;

		Scene scene;
		Entity original = BuildLampPost(scene, meshes);
		const Json prefab = Prefab::Save(scene, original, context);
		Entity copy = Prefab::Instantiate(scene, prefab, context, { 20, 0, 0 });
		REQUIRE(copy);

		// A fresh copy (somewhere else) has no overrides.
		CHECK(PrefabOverrides::Diff(prefab, scene, copy, context).empty());

		// Its own changes: a field on the root, one on the child, a component added on the child.
		copy.GetComponent<MeshRendererComponent>().Metallic = 0.25f;
		Entity lamp = scene.Wrap(copy.GetChildren()[0]);
		lamp.GetComponent<PointLightComponent>().Range = 2.0f;
		lamp.AddComponent<AudioSourceComponent>().Clip = "Audio://hum.wav";
		const std::vector<PrefabOverride> overrides = PrefabOverrides::Diff(prefab, scene, copy, context);
		REQUIRE(overrides.size() == 3);
		auto has = [&](const std::string& path, const std::string& component, const std::string& field)
		{
			return std::any_of(overrides.begin(), overrides.end(), [&](const PrefabOverride& o) { return o.Path == path && o.Component == component && o.Field == field; });
		};
		CHECK(has("", "MeshRenderer", "metallic"));
		CHECK(has("Lamp", "PointLight", "range"));
		CHECK(has("Lamp", "AudioSource", ""));
		CHECK(overrides[0].Describe().find(':') != std::string::npos);

		// The prefab changes (colour, intensity): a new copy gets the overrides back on top of it.
		original.GetComponent<MeshRendererComponent>().Color = { 1, 0, 0, 1 };
		scene.Wrap(original.GetChildren()[0]).GetComponent<PointLightComponent>().Intensity = 9.0f;
		const Json updated = Prefab::Save(scene, original, context);
		Entity rebuilt = Prefab::Instantiate(scene, updated, context, { 20, 0, 0 });
		CHECK(PrefabOverrides::Apply(scene, rebuilt, overrides, context) == 3);
		CHECK(rebuilt.GetComponent<MeshRendererComponent>().Metallic == doctest::Approx(0.25f));    // kept
		CHECK(rebuilt.GetComponent<MeshRendererComponent>().Color.g == doctest::Approx(0.0f));      // from the new prefab
		Entity rebuiltLamp = scene.Wrap(rebuilt.GetChildren()[0]);
		CHECK(rebuiltLamp.GetComponent<PointLightComponent>().Range == doctest::Approx(2.0f));      // kept
		CHECK(rebuiltLamp.GetComponent<PointLightComponent>().Intensity == doctest::Approx(9.0f));  // from the new prefab
		REQUIRE(rebuiltLamp.HasComponent<AudioSourceComponent>());
		CHECK(rebuiltLamp.GetComponent<AudioSourceComponent>().Clip == "Audio://hum.wav");
	}
}
