#include <fstream>

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>

#include <Scene/SceneHistory.h>
#include <Scene/SceneSerializer.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;
using Json = SceneSerializer::Json;

namespace
{
	// Sun + camera + a parent mesh with a scripted child: every built-in component.
	void BuildSample(Scene& scene, const MeshLibrary& meshes)
	{
		scene.SetName("Sample");

		Entity sun = scene.CreateEntity("Sun");
		sun.GetTransform().Rotation = { glm::radians(-50.0f), glm::radians(30.0f), 0.0f };
		auto& light = sun.AddComponent<DirectionalLightComponent>();
		light.Intensity = 2.5f;
		light.Ambient = 0.3f;

		Entity camera = scene.CreateEntity("Camera");
		camera.AddComponent<CameraComponent>().FovY = glm::radians(75.0f);

		Entity box = scene.CreateEntity("Box");
		box.GetTransform().Position = { 1.0f, 2.0f, 3.0f };
		box.GetTransform().Scale = { 2.0f, 1.0f, 0.5f };
		auto& renderer = box.AddComponent<MeshRendererComponent>();
		renderer.MeshAsset = meshes.Get("cube");
		renderer.Color = { 0.2f, 0.4f, 0.6f, 1.0f };

		Entity ball = scene.CreateEntity("Ball", box);
		ball.GetTransform().Position = { 0.0f, 1.0f, 0.0f };
		ball.AddComponent<MeshRendererComponent>().MeshAsset = meshes.Get("sphere");
		ball.AddComponent<ScriptComponent>("Rotator");
	}

	struct Health
	{
		float Value = 100.0f;
	};
}

TEST_SUITE("Serialization")
{
	TEST_CASE("Save -> Load restores every built-in component")
	{
		const MeshLibrary meshes = Tests::MakeLibrary();
		SceneSerializerContext context;
		context.Meshes = &meshes;

		Scene source;
		BuildSample(source, meshes);
		const uint64 boxId = source.FindEntityByName("Box").GetUUID();
		const Json data = SceneSerializer::Save(source, context);

		Scene loaded;
		std::string error;
		REQUIRE(SceneSerializer::Load(loaded, data, context, &error));
		CHECK(error.empty());
		CHECK(loaded.GetName() == "Sample");
		CHECK(loaded.GetEntityCount() == 4);

		Entity box = loaded.FindEntityByName("Box");
		REQUIRE(box.IsValid());
		CHECK(box.GetUUID() == boxId);   // UUIDs survive
		CHECK(Near(box.GetTransform().Position, { 1.0f, 2.0f, 3.0f }));
		CHECK(Near(box.GetTransform().Scale, { 2.0f, 1.0f, 0.5f }));
		CHECK(box.GetComponent<MeshRendererComponent>().MeshAsset == meshes.Get("cube"));
		CHECK(Near(glm::vec3(box.GetComponent<MeshRendererComponent>().Color), { 0.2f, 0.4f, 0.6f }));

		Entity ball = loaded.FindEntityByName("Ball");
		REQUIRE(ball.IsValid());
		CHECK(ball.GetParent() == box);
		CHECK(ball.GetComponent<ScriptComponent>().ClassName == "Rotator");
		CHECK(ball.GetComponent<MeshRendererComponent>().MeshAsset == meshes.Get("sphere"));

		Entity sun = loaded.FindEntityByName("Sun");
		CHECK(sun.GetComponent<DirectionalLightComponent>().Intensity == doctest::Approx(2.5f));
		CHECK(Near(sun.GetTransform().Rotation, { glm::radians(-50.0f), glm::radians(30.0f), 0.0f }));

		CHECK(loaded.FindEntityByName("Camera").GetComponent<CameraComponent>().FovY == doctest::Approx(glm::radians(75.0f)));
	}

	TEST_CASE("Save -> Load -> Save is identical (stable snapshots)")
	{
		const MeshLibrary meshes = Tests::MakeLibrary();
		SceneSerializerContext context;
		context.Meshes = &meshes;

		Scene scene;
		BuildSample(scene, meshes);
		const Json first = SceneSerializer::Save(scene, context);

		// Load into the same scene (ids are recycled) several times: always the same output.
		for (int i = 0; i < 3; ++i)
		{
			REQUIRE(SceneSerializer::Load(scene, first, context));
			CHECK(SceneSerializer::Save(scene, context) == first);
		}
	}

	TEST_CASE("Rotations are stored in degrees, floats rounded")
	{
		Scene scene;
		scene.CreateEntity("Turned").GetTransform().Rotation = { 0.0f, glm::half_pi<float>(), 0.0f };

		const Json data = SceneSerializer::Save(scene, {});
		const Json& rotation = data["entities"][0]["components"]["Transform"]["rotation"];
		CHECK(rotation[1].get<double>() == doctest::Approx(90.0));
	}

	TEST_CASE("Invalid data is rejected without touching the scene")
	{
		Scene scene;
		scene.CreateEntity("Keep me");
		std::string error;

		CHECK_FALSE(SceneSerializer::Load(scene, Json::parse(R"({ "format": "Other" })"), {}, &error));
		CHECK_FALSE(error.empty());
		CHECK(scene.GetEntityCount() == 1);

		error.clear();
		CHECK_FALSE(SceneSerializer::Load(scene, Json::parse(R"({ "format": "TNgine.Scene", "version": 999 })"), {}, &error));
		CHECK(error.find("newer") != std::string::npos);
		CHECK(scene.GetEntityCount() == 1);
	}

	TEST_CASE("Unknown components and meshes are skipped, the rest loads")
	{
		const Json data = Json::parse(R"({
			"format": "TNgine.Scene", "version": 1, "name": "Partial",
			"entities": [ { "id": "7", "name": "Thing", "components": {
				"FutureComponent": { "x": 1 },
				"MeshRenderer": { "mesh": "does-not-exist", "color": [1, 0, 0, 1] },
				"Transform": { "position": [1, 2, 3] } } } ] })");

		const MeshLibrary meshes = Tests::MakeLibrary();
		SceneSerializerContext context;
		context.Meshes = &meshes;

		Scene scene;
		REQUIRE(SceneSerializer::Load(scene, data, context));
		Entity thing = scene.FindEntityByUUID(7);
		REQUIRE(thing.IsValid());
		CHECK(Near(thing.GetTransform().Position, { 1.0f, 2.0f, 3.0f }));
		CHECK(Near(thing.GetTransform().Scale, { 1.0f, 1.0f, 1.0f }));   // missing fields -> defaults
		CHECK(thing.GetComponent<MeshRendererComponent>().MeshAsset == nullptr);
	}

	TEST_CASE("SaveToFile / LoadFromFile")
	{
		const MeshLibrary meshes = Tests::MakeLibrary();
		SceneSerializerContext context;
		context.Meshes = &meshes;
		Tests::TempDirectory temp;
		const auto path = temp.Path / "Sub" / "level.tscene";   // folders are created

		Scene source;
		BuildSample(source, meshes);
		std::string error;
		REQUIRE(SceneSerializer::SaveToFile(source, path, context, &error));
		CHECK(std::filesystem::exists(path));
		CHECK_FALSE(std::filesystem::exists(path.string() + ".tmp"));   // atomic write cleaned up

		Scene loaded;
		REQUIRE(SceneSerializer::LoadFromFile(loaded, path, context, &error));
		CHECK(loaded.GetEntityCount() == 4);

		CHECK_FALSE(SceneSerializer::LoadFromFile(loaded, temp.Path / "missing.tscene", context, &error));

		{
			std::ofstream(temp.Path / "broken.tscene") << "{ not json";
		}
		CHECK_FALSE(SceneSerializer::LoadFromFile(loaded, temp.Path / "broken.tscene", context, &error));
		CHECK(loaded.GetEntityCount() == 4);   // a failed load keeps the previous content
	}

	TEST_CASE("Hand-edited files may contain comments")
	{
		Tests::TempDirectory temp;
		{
			std::ofstream(temp.Path / "commented.tscene") << R"({
				// a comment
				"format": "TNgine.Scene", "version": 1,
				"entities": [ { "name": "A" } ] /* another */ })";
		}
		Scene scene;
		REQUIRE(SceneSerializer::LoadFromFile(scene, temp.Path / "commented.tscene", {}));
		CHECK(scene.FindEntityByName("A").IsValid());
	}

	TEST_CASE("Duplicate: deep copy with new UUIDs under the same parent")
	{
		const MeshLibrary meshes = Tests::MakeLibrary();
		SceneSerializerContext context;
		context.Meshes = &meshes;

		Scene scene;
		BuildSample(scene, meshes);
		Entity box = scene.FindEntityByName("Box");
		const uint64 ballId = scene.FindEntityByName("Ball").GetUUID();

		Entity copy = SceneSerializer::Duplicate(scene, box, context);
		REQUIRE(copy.IsValid());
		CHECK(copy != box);
		CHECK(copy.GetUUID() != box.GetUUID());
		CHECK(copy.GetName() == "Box");
		CHECK(scene.GetEntityCount() == 6);
		CHECK(Near(copy.GetTransform().Position, box.GetTransform().Position));

		REQUIRE(copy.GetChildren().size() == 1);
		Entity childCopy = scene.Wrap(copy.GetChildren()[0]);
		CHECK(childCopy.GetName() == "Ball");
		CHECK(childCopy.GetUUID() != ballId);
		CHECK(childCopy.GetComponent<ScriptComponent>().ClassName == "Rotator");

		// A child duplicated stays under the same parent.
		Entity ballCopy = SceneSerializer::Duplicate(scene, scene.Wrap(box.GetChildren()[0]), context);
		CHECK(ballCopy.GetParent() == box);
		CHECK(box.GetChildren().size() == 2);
	}

	TEST_CASE("Custom components register their own handler")
	{
		SceneSerializer::RegisterComponent<Health>("TestHealth",
			[](const Health& h, Json& j) { j["value"] = h.Value; },
			[](Health& h, const Json& j, const SceneSerializerContext&) { h.Value = j.value("value", 100.0f); });

		Scene scene;
		scene.CreateEntity("Hero").AddComponent<Health>().Value = 42.0f;
		const Json data = SceneSerializer::Save(scene, {});
		CHECK(data["entities"][0]["components"].contains("TestHealth"));

		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, data, {}));
		CHECK(loaded.FindEntityByName("Hero").GetComponent<Health>().Value == doctest::Approx(42.0f));
	}
}

TEST_SUITE("SceneHistory")
{
	TEST_CASE("Capture records only real changes")
	{
		SceneHistory history;
		history.Reset(Json{ { "v", 0 } });
		CHECK_FALSE(history.CanUndo());

		CHECK_FALSE(history.Capture(Json{ { "v", 0 } }));
		CHECK(history.Capture(Json{ { "v", 1 } }));
		CHECK(history.GetUndoCount() == 1);
	}

	TEST_CASE("Undo / redo walk the steps, a new edit clears redo")
	{
		SceneHistory history;
		history.Reset(Json{ { "v", 0 } });
		history.Capture(Json{ { "v", 1 } });
		history.Capture(Json{ { "v", 2 } });

		Json state;
		REQUIRE(history.Undo(state));
		CHECK(state["v"] == 1);
		REQUIRE(history.Undo(state));
		CHECK(state["v"] == 0);
		CHECK_FALSE(history.Undo(state));

		REQUIRE(history.Redo(state));
		CHECK(state["v"] == 1);
		CHECK(history.CanRedo());

		history.Capture(Json{ { "v", 5 } });
		CHECK_FALSE(history.CanRedo());
		CHECK(history.GetCurrent()["v"] == 5);
	}

	TEST_CASE("The oldest steps are dropped past the limit")
	{
		SceneHistory history(3);
		history.Reset(Json{ { "v", 0 } });
		for (int i = 1; i <= 10; ++i) history.Capture(Json{ { "v", i } });
		CHECK(history.GetUndoCount() == 3);

		Json state;
		while (history.Undo(state)) {}
		CHECK(state["v"] == 7);
	}

	TEST_CASE("Undo through real scenes")
	{
		Scene scene;
		scene.CreateEntity("A");
		SceneHistory history;
		history.Reset(SceneSerializer::Save(scene, {}));

		scene.CreateEntity("B");
		history.Capture(SceneSerializer::Save(scene, {}));
		scene.FindEntityByName("A").GetTransform().Position.x = 3.0f;
		history.Capture(SceneSerializer::Save(scene, {}));

		Json state;
		REQUIRE(history.Undo(state));
		REQUIRE(SceneSerializer::Load(scene, state, {}));
		CHECK(scene.FindEntityByName("A").GetTransform().Position.x == doctest::Approx(0.0f));
		CHECK(scene.GetEntityCount() == 2);

		// The reloaded scene serializes to exactly the stored state: no phantom step.
		CHECK_FALSE(history.Capture(SceneSerializer::Save(scene, {})));

		REQUIRE(history.Undo(state));
		REQUIRE(SceneSerializer::Load(scene, state, {}));
		CHECK(scene.GetEntityCount() == 1);
	}

	TEST_CASE("Undo step names describe what changed")
	{
		const MeshLibrary meshes = Tests::MakeLibrary();
		SceneSerializerContext context;
		context.Meshes = &meshes;
		Scene scene;
		Entity box = scene.CreateEntity("Box");
		const Json start = SceneSerializer::Save(scene, context);

		box.GetTransform().Position.x = 3.0f;
		const Json moved = SceneSerializer::Save(scene, context);
		CHECK(SceneHistory::Describe(start, moved) == "Edit Box");

		box.GetComponent<TagComponent>().Name = "Crate";
		const Json renamed = SceneSerializer::Save(scene, context);
		CHECK(SceneHistory::Describe(moved, renamed) == "Rename Box to Crate");

		Entity lamp = scene.CreateEntity("Lamp");
		const Json created = SceneSerializer::Save(scene, context);
		CHECK(SceneHistory::Describe(renamed, created) == "Create Lamp");

		scene.SetParent(lamp, box);
		const Json parented = SceneSerializer::Save(scene, context);
		CHECK(SceneHistory::Describe(created, parented) == "Re-parent Lamp");

		scene.GetEnvironment().Exposure = 2.0f;
		const Json lit = SceneSerializer::Save(scene, context);
		CHECK(SceneHistory::Describe(parented, lit) == "Environment");

		CHECK(SceneHistory::Describe(lit, renamed).rfind("Delete Lamp", 0) == 0);
	}

	TEST_CASE("One component: save / load by name (copy / paste values)")
	{
		const MeshLibrary meshes = Tests::MakeLibrary();
		SceneSerializerContext context;
		context.Meshes = &meshes;
		Scene scene;
		Entity a = scene.CreateEntity("A");
		auto& renderer = a.AddComponent<MeshRendererComponent>();
		renderer.MeshAsset = meshes.Get("sphere");
		renderer.Color = { 0.1f, 0.2f, 0.3f, 1.0f };
		renderer.Roughness = 0.25f;
		a.GetTransform().Position = { 4.0f, 5.0f, 6.0f };

		Json copied;
		REQUIRE(SceneSerializer::SaveComponent(a, "MeshRenderer", context, copied));
		CHECK(copied["mesh"] == "sphere");   // asset references included

		Entity b = scene.CreateEntity("B");
		REQUIRE(SceneSerializer::LoadComponent(b, "MeshRenderer", copied, context));   // added
		CHECK(b.GetComponent<MeshRendererComponent>().MeshAsset == meshes.Get("sphere"));
		CHECK(Near(b.GetComponent<MeshRendererComponent>().Roughness, 0.25f));

		Json transform;
		REQUIRE(SceneSerializer::SaveComponent(a, "Transform", context, transform));
		REQUIRE(SceneSerializer::LoadComponent(b, "Transform", transform, context));
		CHECK(Near(b.GetTransform().Position, { 4.0f, 5.0f, 6.0f }));

		Json none;
		CHECK_FALSE(SceneSerializer::SaveComponent(b, "Camera", context, none));      // not on it
		CHECK_FALSE(SceneSerializer::SaveComponent(a, "NoSuchThing", context, none));
		CHECK_FALSE(SceneSerializer::LoadComponent(b, "NoSuchThing", Json::object(), context));
	}

	TEST_CASE("Sky and fog settings are saved with the scene; older scenes keep the defaults")
	{
		SceneSerializerContext context;
		Scene scene;
		SceneEnvironment& env = scene.GetEnvironment();
		env.Sky = false;
		env.SkyTop = { 0.1f, 0.2f, 0.3f };
		env.SunSize = 3.0f;
		env.Fog = true;
		env.FogDensity = 0.05f;
		env.FogStart = 4.0f;
		env.Temperature = 0.3f;
		env.Saturation = 0.6f;
		env.Vignette = 0.4f;
		env.FogColor = { 0.5f, 0.6f, 0.7f };
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, context), context));
		const SceneEnvironment& copy = loaded.GetEnvironment();
		CHECK_FALSE(copy.Sky);
		CHECK(copy.SkyTop.z == doctest::Approx(0.3f));
		CHECK(copy.SunSize == doctest::Approx(3.0f));
		CHECK(copy.Fog);
		CHECK(copy.FogDensity == doctest::Approx(0.05f));
		CHECK(copy.FogStart == doctest::Approx(4.0f));
		CHECK(copy.Temperature == doctest::Approx(0.3f));
		CHECK(copy.Saturation == doctest::Approx(0.6f));
		CHECK(copy.Vignette == doctest::Approx(0.4f));
		CHECK(copy.Contrast == doctest::Approx(1.0f));
		CHECK(copy.Tint == doctest::Approx(0.0f));
		CHECK(copy.FogColor.y == doctest::Approx(0.6f));

		Scene empty;
		Json old = SceneSerializer::Save(empty, context);
		old["environment"] = Json::object({ { "exposure", 1.5 } });
		Scene older;
		REQUIRE(SceneSerializer::Load(older, old, context));
		CHECK(older.GetEnvironment().Sky);           // default on
		CHECK_FALSE(older.GetEnvironment().Fog);     // default off
	}
}
