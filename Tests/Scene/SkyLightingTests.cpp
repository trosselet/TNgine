#include <doctest/doctest.h>

#include <cmath>
#include <string>

#include <Scene/SceneSerializer.h>
#include <Render/Texture/Image.h>
#include <Scene/SkyLighting.h>
#include <Scene/ReflectionProbes.h>

#include "TestHelpers.h"

using namespace TNgine;
using namespace TNgine::Tests;

namespace
{
	glm::vec3 Row(const SkyLighting::Table& table, uint32 row, uint32 column) { return glm::vec3(table[row * SkyLighting::kElevations + column]); }

	FloatImage Panorama(uint32 width, glm::vec3 (*color)(const glm::vec3& direction))
	{
		FloatImage image;
		image.Width = width;
		image.Height = width / 2;
		for (uint32 y = 0; y < image.Height; ++y)
		{
			for (uint32 x = 0; x < width; ++x)
			{
				const float turn = ((static_cast<float>(x) + 0.5f) / static_cast<float>(width) - 0.5f) * 6.2831853f;
				const float down = (static_cast<float>(y) + 0.5f) / static_cast<float>(image.Height) * 3.14159265f;
				const glm::vec3 c = color({ std::sin(turn) * std::sin(down), std::cos(down), -std::cos(turn) * std::sin(down) });
				for (float v : { c.r, c.g, c.b, 1.0f }) image.Pixels.push_back(v);
			}
		}
		return image;
	}
}

TEST_SUITE("SkyLighting")
{
	TEST_CASE("The sky's table: exact for a mirror, even for an even sky, blurred with roughness")
	{
		SceneEnvironment environment;
		const SkyLighting::Table table = SkyLighting::MakeTable(environment);
		const uint32 last = SkyLighting::kElevations - 1;
		// A mirror sees the sky itself.
		CHECK(Row(table, 0, last).b == doctest::Approx(SkyLighting::SkyColor(environment, 1.0f).b));
		CHECK(Row(table, 0, 0).r == doctest::Approx(SkyLighting::SkyColor(environment, -1.0f).r));
		// Rougher: the bright horizon gets into the reflection of the zenith.
		for (uint32 row = 1; row < SkyLighting::kRoughnessLevels; ++row) CHECK(Row(table, row, last).r >= Row(table, row - 1, last).r * 0.99f);
		// The default sky gives the reference ambient light, upwards.
		CHECK(glm::dot(Row(table, SkyLighting::kRoughnessLevels, last), glm::vec3(0.2126f, 0.7152f, 0.0722f)) == doctest::Approx(SkyLighting::kAmbientReference));

		environment.SkyTop = environment.SkyHorizon = environment.SkyGround = glm::vec3(1.0f);
		const SkyLighting::Table white = SkyLighting::MakeTable(environment);
		for (uint32 row = 0; row < SkyLighting::kRoughnessLevels; ++row)
		{
			for (uint32 column : { 0u, 20u, 32u, last }) CHECK(Row(white, row, column).g == doctest::Approx(1.0f).epsilon(0.001));
		}

		// A dark sky lights less (it used to be brought back to the usual brightness).
		environment.SkyTop = environment.SkyHorizon = environment.SkyGround = glm::vec3(0.1f);
		CHECK(Row(SkyLighting::MakeTable(environment), SkyLighting::kRoughnessLevels, last).g < 0.05f);
	}

	TEST_CASE("A sky image lights from the right side, the same as the table for the same sky")
	{
		CHECK(SkyLighting::PanoramaUV({ 0, 0, -1 }).x == doctest::Approx(0.5f));
		CHECK(SkyLighting::PanoramaUV({ 1, 0, 0 }).x == doctest::Approx(0.75f));
		CHECK(SkyLighting::PanoramaUV({ 0, 1, 0 }).y == doctest::Approx(0.0f));

		// The default gradient as an image: the same light as its table.
		const SkyLighting::Panorama same = SkyLighting::MakePanorama(Panorama(256, [](const glm::vec3& d) { return SkyLighting::SkyColor(SceneEnvironment(), d.y); }));
		REQUIRE(same.Reflections.size() == 7);
		const glm::vec3 up = SkyLighting::EvaluateHarmonics(same.Harmonics, { 0, 1, 0 });
		CHECK(glm::dot(up, glm::vec3(0.2126f, 0.7152f, 0.0722f)) == doctest::Approx(SkyLighting::kAmbientReference).epsilon(0.05));

		// Red light from +X only: what faces it is lit, and it stays on that side in every level.
		const SkyLighting::Panorama side = SkyLighting::MakePanorama(Panorama(128, [](const glm::vec3& d) { return glm::vec3(d.x > 0.7f ? 5.0f : 0.0f, 0.1f, 0.1f); }));
		CHECK(SkyLighting::EvaluateHarmonics(side.Harmonics, { 1, 0, 0 }).r > 5.0f * SkyLighting::EvaluateHarmonics(side.Harmonics, { -1, 0, 0 }).r);
		for (const FloatImage& level : side.Reflections)
		{
			REQUIRE(level.IsValid());
			const size_t row = static_cast<size_t>(level.Height / 2) * level.Width;
			const float towards = level.Pixels[(row + level.Width * 3 / 4) * 4], away = level.Pixels[(row + level.Width / 4) * 4];
			CHECK(towards > 1.5f);
			CHECK(away < towards * 0.5f);
			CHECK(level.Pixels[(row + level.Width / 4) * 4 + 1] == doctest::Approx(0.1f).epsilon(0.01));   // even light stays even
		}
	}

	TEST_CASE("Colour tables: .cube files, and what is wrong with the bad ones")
	{
		FloatImage strip;
		std::string error;
		std::string cube = "# comment\nTITLE \"x\"\nLUT_3D_SIZE 2\nDOMAIN_MIN 0 0 0\n";
		for (int b = 0; b < 2; ++b) for (int g = 0; g < 2; ++g) for (int r = 0; r < 2; ++r) cube += std::to_string(r) + " " + std::to_string(g) + " " + std::to_string(b) + "\n";
		REQUIRE(ColorLut::ParseCube(cube, strip, &error));
		CHECK(strip.Width == 4);
		CHECK(strip.Height == 2);
		const float* p = &strip.Pixels[(1 * 4 + 2) * 4];   // second slice (blue 1), second row (green 1), red 0
		CHECK(p[0] == 0.0f);
		CHECK(p[1] == 1.0f);
		CHECK(p[2] == 1.0f);
		CHECK_FALSE(ColorLut::ParseCube("LUT_3D_SIZE 2\n0 0 0\n", strip, &error));
		CHECK(error == "colours are missing");
		CHECK_FALSE(ColorLut::ParseCube(cube + "1 1 1\n", strip, &error));
		CHECK_FALSE(ColorLut::ParseCube("LUT_3D_SIZE 900\n", strip, &error));
		CHECK_FALSE(ColorLut::ParseCube("", strip, &error));
		CHECK(ColorLut::IsLutFile("Textures://a.CUBE"));
		CHECK_FALSE(ColorLut::IsLutFile("Textures://a.png"));
	}

	TEST_CASE("Sky image, exposure and colour table settings are saved with the scene")
	{
		Scene scene, loaded;
		SceneEnvironment& environment = scene.GetEnvironment();
		environment.SkyImage = "Textures://Sky/a.hdr";
		environment.SkyRotation = 45.0f;
		environment.ReflectionIntensity = 0.5f;
		environment.SceneReflections = false;
		environment.SceneReflectionDistance = 12.0f;
		environment.AutoExposure = true;
		environment.Smoothing = AntiAliasing::FXAA;
		environment.AutoExposureMax = 8.0f;
		environment.Lut = "Textures://b.cube";
		environment.LutStrength = 0.25f;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, {}), {}));
		const SceneEnvironment& copy = loaded.GetEnvironment();
		CHECK(copy.SkyImage == "Textures://Sky/a.hdr");
		CHECK(copy.SkyRotation == doctest::Approx(45.0f));
		CHECK(copy.ReflectionIntensity == doctest::Approx(0.5f));
		CHECK_FALSE(copy.SceneReflections);
		CHECK(copy.SceneReflectionDistance == doctest::Approx(12.0f));
		CHECK(copy.AutoExposure);
		CHECK(copy.Smoothing == AntiAliasing::FXAA);
		CHECK(copy.AutoExposureMax == doctest::Approx(8.0f));
		CHECK(copy.Lut == "Textures://b.cube");
		CHECK(copy.LutStrength == doctest::Approx(0.25f));
	}

	TEST_CASE("Reflection probes: six faces as a panorama the right way round, saved as .hdr and read back")
	{
		// Each face its own colour, and on the +Z face a mark at its top (+Y) to check it is upright.
		FloatImage faces[6];
		const glm::vec3 colours[6] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 1, 0 }, { 1, 0, 1 }, { 0, 1, 1 } };
		for (int f = 0; f < 6; ++f)
		{
			faces[f].Width = faces[f].Height = 16;
			faces[f].Pixels.resize(16 * 16 * 4);
			for (size_t i = 0; i < 16 * 16; ++i)
			{
				const bool top = f == 4 && i < 16 * 4;
				for (int c = 0; c < 3; ++c) faces[f].Pixels[i * 4 + size_t(c)] = top ? 3.0f : colours[f][c];
				faces[f].Pixels[i * 4 + 3] = 1.0f;
			}
		}
		const FloatImage panorama = ReflectionProbes::Panorama(faces, 64);
		REQUIRE(panorama.IsValid());
		CHECK(panorama.Height == 32);
		auto at = [&](const glm::vec3& direction)
		{
			const glm::vec2 uv = SkyLighting::PanoramaUV(glm::normalize(direction));
			const uint32 x = std::min(static_cast<uint32>(uv.x * 64.0f), 63u), y = std::min(static_cast<uint32>(uv.y * 32.0f), 31u);
			const float* p = &panorama.Pixels[(size_t(y) * 64 + x) * 4];
			return glm::vec3(p[0], p[1], p[2]);
		};
		CHECK(Near(at({ 1, 0, 0 }), colours[0]));
		CHECK(Near(at({ -1, 0, 0 }), colours[1]));
		CHECK(Near(at({ 0, 1, 0 }), colours[2]));
		CHECK(Near(at({ 0, -1, 0 }), colours[3]));
		CHECK(Near(at({ 0, -0.1f, -1 }), colours[5]));
		CHECK(Near(at({ 0, -0.2f, 1 }), colours[4]));
		CHECK(Near(at({ 0, 0.8f, 1 }), glm::vec3(3.0f)));   // its top, up

		TempDirectory directory;
		const std::string file = (directory.Path / "probe.hdr").string();
		REQUIRE(ReflectionProbes::WriteHdr(file, panorama));
		FloatImage read;
		REQUIRE(ImageLoader::LoadFloat(file, read));
		REQUIRE(read.Width == 64);
		REQUIRE(read.Height == 32);
		float worst = 0.0f;
		for (size_t i = 0; i < read.Pixels.size(); ++i) if (i % 4 != 3) worst = std::max(worst, std::abs(read.Pixels[i] - panorama.Pixels[i]) / std::max(panorama.Pixels[i], 0.05f));
		CHECK(worst < 0.02f);   // (8 bits of mantissa)
		CHECK(ReflectionProbes::BakedPath("Scenes://Levels/Cave.tscene", 42) == "Textures://Probes/Cave_42.hdr");
	}
}
