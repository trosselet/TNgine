#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>

#include <Scene/ScenePicking.h>
#include <Scene/SceneSerializer.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;

TEST_SUITE("Lights")
{
	TEST_CASE("Point and spot lights: save / load")
	{
		Scene scene;
		Entity lamp = scene.CreateEntity("Lamp");
		auto& point = lamp.AddComponent<PointLightComponent>();
		point.Color = { 0.2f, 0.4f, 1.0f };
		point.Intensity = 7.5f;
		point.Range = 3.25f;
		point.CastShadows = true;

		Entity spot = scene.CreateEntity("Spot");
		auto& cone = spot.AddComponent<SpotLightComponent>();
		cone.Intensity = 12.0f;
		cone.Range = 20.0f;
		cone.InnerAngle = glm::radians(10.0f);
		cone.OuterAngle = glm::radians(42.0f);

		const SceneSerializer::Json saved = SceneSerializer::Save(scene, {});
		// Angles are degrees in the file, like rotations and the camera field of view.
		bool foundSpot = false;
		for (const auto& entity : saved["entities"])
		{
			if (entity["components"].contains("SpotLight"))
			{
				CHECK(entity["components"]["SpotLight"]["outerAngle"].get<double>() == doctest::Approx(42.0));
				foundSpot = true;
			}
		}
		CHECK(foundSpot);

		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, saved, {}));
		const auto& p = loaded.FindEntityByName("Lamp").GetComponent<PointLightComponent>();
		CHECK(Near(p.Color, { 0.2f, 0.4f, 1.0f }));
		CHECK(Near(p.Intensity, 7.5f));
		CHECK(Near(p.Range, 3.25f));
		CHECK(p.CastShadows);
		const auto& s = loaded.FindEntityByName("Spot").GetComponent<SpotLightComponent>();
		CHECK(Near(s.Intensity, 12.0f));
		CHECK(Near(s.Range, 20.0f));
		CHECK(Near(s.InnerAngle, glm::radians(10.0f)));
		CHECK(Near(s.OuterAngle, glm::radians(42.0f)));
		CHECK_FALSE(s.CastShadows);   // off by default (a shadow map costs a pass)

		// Missing keys: defaults.
		SceneSerializer::Json sparse = saved;
		for (auto& entity : sparse["entities"])
		{
			if (entity["components"].contains("PointLight")) entity["components"]["PointLight"] = SceneSerializer::Json::object();
		}
		REQUIRE(SceneSerializer::Load(loaded, sparse, {}));
		CHECK(loaded.FindEntityByName("Lamp").GetComponent<PointLightComponent>().Range == PointLightComponent().Range);
		CHECK_FALSE(loaded.FindEntityByName("Lamp").GetComponent<PointLightComponent>().CastShadows);
	}

	TEST_CASE("Point and spot lights can be picked by their symbol")
	{
		Scene scene;
		Entity lamp = scene.CreateEntity("Lamp");
		lamp.GetTransform().Position = { 0, 2, 0 };
		lamp.AddComponent<PointLightComponent>();
		Entity spot = scene.CreateEntity("Spot");
		spot.GetTransform().Position = { 4, 2, 0 };
		spot.AddComponent<SpotLightComponent>();

		CHECK(PickEntity(scene, { { 0, 2, 10 }, { 0, 0, -1 } }).Hit == lamp);
		CHECK(PickEntity(scene, { { 4, 2, 10 }, { 0, 0, -1 } }).Hit == spot);
		CHECK_FALSE(PickEntity(scene, { { 2, 2, 10 }, { 0, 0, -1 } }).Hit);
	}
}
