#include <doctest/doctest.h>

#include <Scene/SceneSerializer.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;

TEST_SUITE("Environment")
{
	TEST_CASE("Environment: save / load, defaults, reset by Clear")
	{
		Scene scene;
		SceneEnvironment& environment = scene.GetEnvironment();
		environment.Exposure = 1.75f;
		environment.Tonemapper = ToneMapping::ACES;
		environment.Bloom = false;
		environment.BloomIntensity = 0.2f;
		environment.BloomThreshold = 2.5f;
		environment.AmbientOcclusion = false;
		environment.OcclusionRadius = 1.25f;
		environment.OcclusionIntensity = 0.5f;

		const SceneSerializer::Json saved = SceneSerializer::Save(scene, {});
		CHECK(saved["environment"]["toneMapping"] == "ACES");   // readable names in files

		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, saved, {}));
		const SceneEnvironment& copy = loaded.GetEnvironment();
		CHECK(Near(copy.Exposure, 1.75f));
		CHECK(copy.Tonemapper == ToneMapping::ACES);
		CHECK_FALSE(copy.Bloom);
		CHECK(Near(copy.BloomIntensity, 0.2f));
		CHECK(Near(copy.BloomThreshold, 2.5f));
		CHECK_FALSE(copy.AmbientOcclusion);
		CHECK(Near(copy.OcclusionRadius, 1.25f));
		CHECK(Near(copy.OcclusionIntensity, 0.5f));

		// A scene from before environments existed: defaults, not the previous scene's values.
		SceneSerializer::Json old = saved;
		old.erase("environment");
		REQUIRE(SceneSerializer::Load(loaded, old, {}));
		CHECK(loaded.GetEnvironment().Tonemapper == SceneEnvironment().Tonemapper);
		CHECK(loaded.GetEnvironment().Bloom == SceneEnvironment().Bloom);

		// Unknown tone mapper name: the default.
		SceneSerializer::Json odd = saved;
		odd["environment"]["toneMapping"] = "Reinhard?";
		REQUIRE(SceneSerializer::Load(loaded, odd, {}));
		CHECK(loaded.GetEnvironment().Tonemapper == ToneMapping::Neutral);

		scene.Clear();
		CHECK(scene.GetEnvironment().Exposure == 1.0f);
	}

	TEST_CASE("Tone mapping names")
	{
		for (ToneMapping mode : { ToneMapping::None, ToneMapping::Neutral, ToneMapping::ACES })
		{
			CHECK(ToneMappingFromString(ToString(mode)) == mode);
		}
		CHECK(ToneMappingFromString(nullptr, ToneMapping::None) == ToneMapping::None);
	}
}
