#include <doctest/doctest.h>

#include <Scene/Physics.h>
#include <Scene/RenderQuality.h>

using namespace TNgine;

TEST_SUITE("RenderQuality")
{
	TEST_CASE("Auto picks a level by the graphics card, a chosen level stays")
	{
		RHIAdapterInfo hd520;
		hd520.Name = "Intel(R) HD Graphics 520";
		hd520.Type = AdapterType::Integrated;
		hd520.VendorID = 0x8086;
		CHECK(ResolveQuality(QualityLevel::Auto, hd520) == QualityLevel::Low);
		CHECK(ResolveQuality(QualityLevel::High, hd520) == QualityLevel::High);

		RHIAdapterInfo iris = hd520;
		iris.Name = "Intel(R) Iris(R) Xe Graphics";
		CHECK(ResolveQuality(QualityLevel::Auto, iris) == QualityLevel::Medium);

		RHIAdapterInfo discrete;
		discrete.Name = "NVIDIA GeForce RTX 3060";
		discrete.Type = AdapterType::Discrete;
		CHECK(ResolveQuality(QualityLevel::Auto, discrete) == QualityLevel::High);
	}

	TEST_CASE("High changes nothing: the renderer's defaults")
	{
		SceneRenderSettings settings;
		const SceneRenderSettings defaults;
		RenderQuality::Get(QualityLevel::High).Apply(settings);
		CHECK(settings.RenderScale == defaults.RenderScale);
		CHECK(settings.ShadowCascadeCount == defaults.ShadowCascadeCount);
		CHECK(settings.ShadowResolution == defaults.ShadowResolution);
		CHECK(settings.LocalShadowResolution == defaults.LocalShadowResolution);
		CHECK(settings.SoftShadows == defaults.SoftShadows);
		CHECK(settings.AmbientOcclusion == defaults.AmbientOcclusion);
		CHECK(settings.SceneReflections == defaults.SceneReflections);
		CHECK(settings.TemporalAntiAliasing == defaults.TemporalAntiAliasing);
		CHECK(settings.BloomLevels == defaults.BloomLevels);
		CHECK(settings.FrontToBack == defaults.FrontToBack);
		CHECK(RenderQuality::Get(QualityLevel::High).PhysicsTime == Physics::PhysicsWorld().MaxStepTime);
	}

	TEST_CASE("Names and scaled sizes")
	{
		for (QualityLevel level : { QualityLevel::Auto, QualityLevel::Low, QualityLevel::Medium, QualityLevel::High })
			CHECK(QualityLevelFromString(ToString(level), QualityLevel::High) == level);
		CHECK(QualityLevelFromString("LOW") == QualityLevel::Low);
		CHECK(QualityLevelFromString("ultra", QualityLevel::Medium) == QualityLevel::Medium);

		CHECK(ScaledSize({ 1280, 720 }, 0.75f).Width == 960);
		CHECK(ScaledSize({ 1280, 720 }, 0.75f).Height == 540);
		CHECK(ScaledSize({ 1280, 720 }, 0.1f).Width == 640);   // not under a half
		CHECK(ScaledSize({ 1, 1 }, 0.5f).Width == 1);
		CHECK(ScaledSize({ 0, 720 }, 0.5f).Width == 0);
	}
}
