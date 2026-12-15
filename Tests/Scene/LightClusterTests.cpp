#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <random>

#include <glm/gtc/matrix_transform.hpp>

#include <Scene/LightClusters.h>
#include <Scene/ShadowAtlas.h>

using namespace TNgine;

TEST_SUITE("LightClusters")
{
	TEST_CASE("Every light that reaches a point is in that point's cell, and few others")
	{
		std::mt19937 random(3);
		std::uniform_real_distribution<float> unit(0.0f, 1.0f);
		const glm::vec3 eye(3, 5, 12);
		const glm::mat4 view = glm::lookAt(eye, glm::vec3(0, 1, -10), glm::vec3(0, 1, 0));
		const glm::mat4 projections[] = { glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 300.0f), glm::ortho(-20.0f, 20.0f, -12.0f, 12.0f, 0.1f, 200.0f) };
		std::vector<LightClusters::Light> lights;
		for (int i = 0; i < 400; ++i)
		{
			LightClusters::Light light;
			light.Position = glm::vec3(unit(random) * 80.0f - 40.0f, unit(random) * 10.0f, 15.0f - unit(random) * 90.0f);
			light.Range = 1.0f + unit(random) * 8.0f;
			if (i % 3 == 0)
			{
				light.Direction = glm::normalize(glm::vec3(unit(random), unit(random), unit(random)) - 0.5f);
				light.CosOuter = std::cos(glm::radians(10.0f + unit(random) * 70.0f));
			}
			lights.push_back(light);
		}
		for (const glm::mat4& projection : projections)
		{
			LightClusters clusters;
			clusters.Build(view, projection, lights);
			const std::vector<uint32>& data = clusters.GetData();
			int missing = 0, reaching = 0;
			size_t listed = 0, points = 0;
			for (int i = 0; i < 60000; ++i)
			{
				const glm::vec3 p(unit(random) * 80.0f - 40.0f, unit(random) * 10.0f, 15.0f - unit(random) * 90.0f);
				const glm::vec4 clip = projection * view * glm::vec4(p, 1.0f);
				const glm::vec3 ndc = glm::vec3(clip) / clip.w;
				if (clip.w <= 0.0f || std::abs(ndc.x) > 1.0f || std::abs(ndc.y) > 1.0f || ndc.z < 0.0f || ndc.z > 1.0f) continue;
				const float depth = -(view * glm::vec4(p, 1.0f)).z;
				const uint32 cell = data[clusters.CellAt(ndc.x * 0.5f + 0.5f, 0.5f - ndc.y * 0.5f, depth)];
				const uint32* first = data.data() + (cell >> 12);
				const uint32* last = first + (cell & 0xFFFu);
				listed += cell & 0xFFFu;
				++points;
				for (uint32 l = 0; l < lights.size(); ++l)
				{
					const glm::vec3 to = p - lights[l].Position;
					const float distance = glm::length(to);
					if (distance >= lights[l].Range) continue;
					if (lights[l].CosOuter >= -1.0f && glm::dot(to / distance, lights[l].Direction) < lights[l].CosOuter) continue;
					++reaching;
					if (std::find(first, last, l) == last) ++missing;
				}
			}
			CHECK(points > 1000);
			CHECK(reaching > 1000);
			CHECK(missing == 0);
			CHECK(static_cast<double>(listed) < reaching * 8.0);   // not everything everywhere (small lights, larger cells)
		}

		LightClusters none;
		none.Build(view, projections[0], {});
		CHECK(none.GetData().size() == LightClusters::Cells);
		CHECK((none.GetData()[100] & 0xFFFu) == 0u);
	}

	TEST_CASE("Shadow atlas: maps are kept, drawn again when they change, and go to who needs them")
	{
		ShadowAtlas atlas;
		atlas.Reset(16);
		atlas.BeginFrame();
		const auto a = atlas.Acquire(1, 6, 100), b = atlas.Acquire(2, 1, 200);
		CHECK(a.Redraw);
		CHECK(b.Redraw);
		CHECK(b.First >= 6);
		atlas.BeginFrame();
		CHECK_FALSE(atlas.Acquire(1, 6, 100).Redraw);      // nothing changed
		const auto moved = atlas.Acquire(2, 1, 201);
		CHECK(moved.Redraw);
		CHECK(moved.First == b.First);

		// Away for a while, nobody took its maps: still good.
		for (int i = 0; i < 5; ++i) { atlas.BeginFrame(); atlas.Acquire(2, 1, 201); }
		atlas.BeginFrame();
		CHECK_FALSE(atlas.Acquire(1, 6, 100).Redraw);

		// The room goes to those asking now, the one unused the longest first.
		atlas.BeginFrame();
		CHECK(atlas.Acquire(3, 6, 1).First >= 0);
		CHECK(atlas.Acquire(4, 6, 1).First >= 0);
		atlas.BeginFrame();
		CHECK_FALSE(atlas.Acquire(4, 6, 1).Redraw);
		CHECK(atlas.Acquire(1, 6, 100).Redraw);
		CHECK(atlas.Acquire(5, 6, 1).First < 0);           // 12 of 16 in use this frame: not 6 in a row
	}
}
