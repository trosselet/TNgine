#include <filesystem>

#include <doctest/doctest.h>

#include <Scene/MaterialAsset.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;

TEST_SUITE("Scene")
{
	TEST_CASE("Material files: saved, loaded, compared; renderers name them")
	{
		SceneSerializerContext context;
		MaterialParams wood;
		wood.Color = { 0.6f, 0.4f, 0.2f, 1.0f };
		wood.Metallic = 0.1f;
		wood.Roughness = 0.85f;
		wood.Emissive = { 0.0f, 0.1f, 0.0f };
		wood.EmissiveStrength = 2.0f;
		wood.Alpha = AlphaMode::Blend;
		wood.DoubleSided = true;

		const SceneSerializer::Json json = MaterialAsset::Save(wood, context);
		CHECK(json["format"] == "TNgine.Material");
		MaterialParams loaded;
		REQUIRE(MaterialAsset::Load(json, loaded, context));
		CHECK(MaterialAsset::SameParams(loaded, wood));
		loaded.Roughness = 0.2f;
		CHECK_FALSE(MaterialAsset::SameParams(loaded, wood));

		std::string error;
		CHECK_FALSE(MaterialAsset::Load(SceneSerializer::Json::object({ { "format", "TNgine.Scene" } }), loaded, context, &error));
		CHECK_FALSE(error.empty());

		// Through a file.
		Tests::TempDirectory dir;
		const std::string path = (dir.Path / "mats" / "Wood.tmat").generic_string();
		REQUIRE(MaterialAsset::SaveToFile(wood, path, context));
		MaterialParams fromFile;
		REQUIRE(MaterialAsset::LoadFile(path, fromFile, context));
		CHECK(Near(glm::vec3(fromFile.Color), { 0.6f, 0.4f, 0.2f }));
		CHECK(fromFile.EmissiveStrength == doctest::Approx(2.0f));
		CHECK(fromFile.Alpha == AlphaMode::Blend);
		CHECK(fromFile.DoubleSided);
		CHECK_FALSE(MaterialAsset::LoadFile((dir.Path / "none.tmat").generic_string(), fromFile, context));

		// A renderer keeps the name of its material in the scene.
		Scene scene;
		scene.CreateEntity("Crate").AddComponent<MeshRendererComponent>().Material = "Materials://Wood.tmat";
		Scene copy;
		REQUIRE(SceneSerializer::Load(copy, SceneSerializer::Save(scene, context), context));
		CHECK(copy.FindEntityByName("Crate").GetComponent<MeshRendererComponent>().Material == "Materials://Wood.tmat");
	}
}
