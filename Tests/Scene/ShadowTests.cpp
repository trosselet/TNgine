#include <doctest/doctest.h>

#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include <Scene/ShadowCascades.h>

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;

namespace
{
	struct TestCamera
	{
		glm::mat4 View;
		glm::mat4 Projection;
		glm::vec3 Position;
		float TanY;
		float Aspect;
	};

	TestCamera MakeCamera(const glm::vec3& position, const glm::vec3& target)
	{
		TestCamera camera;
		camera.Position = position;
		camera.Aspect = 16.0f / 9.0f;
		camera.TanY = std::tan(glm::radians(60.0f) * 0.5f);
		camera.View = glm::lookAt(position, target, glm::vec3(0, 1, 0));
		camera.Projection = glm::perspective(glm::radians(60.0f), camera.Aspect, 0.1f, 500.0f);
		return camera;
	}

	// A point of the camera frustum: u, v in [-1, 1] across the view, at view depth `depth`.
	glm::vec3 FrustumPoint(const TestCamera& camera, float u, float v, float depth)
	{
		const glm::mat4 world = glm::inverse(camera.View);
		const glm::vec3 right(world[0]), up(world[1]), forward = -glm::vec3(world[2]);
		return camera.Position + forward * depth + right * (u * camera.TanY * camera.Aspect * depth) + up * (v * camera.TanY * depth);
	}

	const glm::vec3 kLight = glm::normalize(glm::vec3(-0.4f, -1.0f, -0.3f));
}

TEST_SUITE("Shadows")
{
	TEST_CASE("Cascades: splits grow and end at the shadow distance")
	{
		const TestCamera camera = MakeCamera({ 0, 2, 6 }, { 0, 0, 0 });
		ShadowCascadeSettings settings;
		settings.Distance = 40.0f;
		const ShadowCascades cascades = ComputeShadowCascades(camera.View, camera.Projection, kLight, settings);

		REQUIRE(cascades.Count == 4);
		for (uint32 i = 1; i < cascades.Count; ++i)
		{
			CHECK(cascades.SplitFar[i] > cascades.SplitFar[i - 1]);
			CHECK(cascades.TexelSize[i] > cascades.TexelSize[i - 1]);   // far cascades are coarser
		}
		CHECK(Near(cascades.SplitFar[3], 40.0f));
		CHECK(cascades.SplitFar[0] < 10.0f);   // mostly logarithmic: the first slice is short

		// Clamped to the camera far plane and to the cascade limit.
		settings.Count = 9;
		settings.Distance = 1000.0f;
		const ShadowCascades clamped = ComputeShadowCascades(camera.View, camera.Projection, kLight, settings);
		CHECK(clamped.Count == kMaxShadowCascades);
		CHECK(Near(clamped.SplitFar[kMaxShadowCascades - 1], 500.0f, 5.0f));   // float precision of P[2][2] + 1
	}

	TEST_CASE("Cascades: every visible point is inside the cascade that covers its depth")
	{
		const TestCamera camera = MakeCamera({ 3, 4, 8 }, { -1, 0, -2 });
		const ShadowCascades cascades = ComputeShadowCascades(camera.View, camera.Projection, kLight, {});

		int checked = 0;
		for (float depth : { 0.2f, 1.0f, 3.0f, 7.5f, 15.0f, 25.0f, 39.0f })
		{
			for (float u : { -1.0f, 0.0f, 1.0f })
			{
				for (float v : { -1.0f, 0.0f, 1.0f })
				{
					uint32 i = 0;
					while (i + 1 < cascades.Count && depth > cascades.SplitFar[i]) ++i;
					const glm::vec4 clip = cascades.ViewProjection[i] * glm::vec4(FrustumPoint(camera, u, v, depth), 1.0f);
					CHECK(std::abs(clip.x) <= 1.0f);
					CHECK(std::abs(clip.y) <= 1.0f);
					CHECK(clip.z >= 0.0f);
					CHECK(clip.z <= 1.0f);
					++checked;
				}
			}
		}
		CHECK(checked == 63);
	}

	TEST_CASE("Cascades: casters between the light and the view still land in the map")
	{
		const TestCamera camera = MakeCamera({ 0, 2, 6 }, { 0, 0, 0 });
		ShadowCascadeSettings settings;
		const ShadowCascades cascades = ComputeShadowCascades(camera.View, camera.Projection, kLight, settings);

		// 30 m up the light ray from a visible point (a tall tree or a cliff out of view).
		const glm::vec3 receiver = FrustumPoint(camera, 0.0f, 0.0f, 2.0f);
		const glm::vec4 clip = cascades.ViewProjection[0] * glm::vec4(receiver - kLight * 30.0f, 1.0f);
		CHECK(clip.z >= 0.0f);
		const glm::vec4 receiverClip = cascades.ViewProjection[0] * glm::vec4(receiver, 1.0f);
		CHECK(clip.z < receiverClip.z);                                            // closer to the light
		CHECK(Near(clip.x, receiverClip.x, 1e-3f));   // same spot of the map
		CHECK(Near(clip.y, receiverClip.y, 1e-3f));
	}

	TEST_CASE("Cascades: snapped to texels and stable when the camera turns")
	{
		ShadowCascadeSettings settings;
		settings.Resolution = 1024;
		const TestCamera a = MakeCamera({ 0, 2, 6 }, { 0, 0, 0 });
		const TestCamera b = MakeCamera({ 0.013f, 2, 6 }, { 2.5f, 0.3f, -1.0f });   // moved and turned
		const ShadowCascades first = ComputeShadowCascades(a.View, a.Projection, kLight, settings);
		const ShadowCascades second = ComputeShadowCascades(b.View, b.Projection, kLight, settings);

		for (uint32 i = 0; i < first.Count; ++i)
		{
			// Same footprint: the texel size depends on the slice, not on where the camera looks.
			CHECK(Near(first.TexelSize[i], second.TexelSize[i], 1e-5f));

			// The world origin falls on a texel corner: the grid never slides under static shadows.
			for (const ShadowCascades* cascades : { &first, &second })
			{
				const glm::vec4 origin = cascades->ViewProjection[i] * glm::vec4(0, 0, 0, 1);
				const glm::vec2 texels = glm::vec2(origin) * (float(settings.Resolution) * 0.5f);
				CHECK(Near(texels.x, std::round(texels.x), 2e-2f));
				CHECK(Near(texels.y, std::round(texels.y), 2e-2f));
			}
		}
	}

	TEST_CASE("Cascades: straight-down light (no degenerate light basis)")
	{
		const TestCamera camera = MakeCamera({ 0, 5, 5 }, { 0, 0, 0 });
		const ShadowCascades cascades = ComputeShadowCascades(camera.View, camera.Projection, { 0, -1, 0 }, {});
		for (uint32 i = 0; i < cascades.Count; ++i)
		{
			const glm::mat4& m = cascades.ViewProjection[i];
			for (int c = 0; c < 4; ++c)
				for (int r = 0; r < 4; ++r)
					CHECK(std::isfinite(m[c][r]));
		}
	}

	TEST_CASE("Cascades: orthographic cameras (editor top / front / side views)")
	{
		// Looking straight down at the origin from 10 m, a 20 x 11.25 m view, depth -500..500.
		const glm::mat4 view = glm::lookAt(glm::vec3(0, 10, 0), glm::vec3(0, 0, 0), glm::vec3(0, 0, -1));
		const glm::mat4 projection = glm::ortho(-10.0f, 10.0f, -5.625f, 5.625f, -500.0f, 500.0f);
		ShadowCascadeSettings settings;
		settings.Distance = 40.0f;
		const ShadowCascades cascades = ComputeShadowCascades(view, projection, kLight, settings);

		REQUIRE(cascades.Count == 4);
		CHECK(Near(cascades.SplitFar[3], 40.0f));
		for (uint32 i = 1; i < cascades.Count; ++i)
		{
			CHECK(cascades.SplitFar[i] > cascades.SplitFar[i - 1]);
			CHECK(std::abs(cascades.SplitFar[i] - cascades.SplitFar[i - 1] - (cascades.SplitFar[1] - cascades.SplitFar[0])) < 0.1f);   // even slices
		}

		// The ground under the view (10 m below the eye, any point of the view rectangle) lands in
		// the cascade covering depth 10.
		uint32 i = 0;
		while (i + 1 < cascades.Count && 10.0f > cascades.SplitFar[i]) ++i;
		for (const glm::vec3 point : { glm::vec3(0, 0, 0), glm::vec3(9.5f, 0, 5.0f), glm::vec3(-9.5f, 0, -5.0f) })
		{
			const glm::vec4 clip = cascades.ViewProjection[i] * glm::vec4(point, 1.0f);
			CHECK(std::abs(clip.x) <= 1.0f);
			CHECK(std::abs(clip.y) <= 1.0f);
			CHECK(clip.z >= 0.0f);
			CHECK(clip.z <= 1.0f);
		}
	}
}
