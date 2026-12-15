#include "Water.h"

#include <algorithm>
#include <cmath>

namespace TNgine::Water
{
	float Wave(const WaterComponent& water, float x, float z, float time)
	{
		if (water.WaveHeight <= 0.0f) return 0.0f;
		// Must match water.glsl: four sines crossing each other, shorter ones lower and faster.
		const float k = 6.2831853f / std::max(water.WaveLength, 0.1f);
		const float t = time * water.WaveSpeed;
		return water.WaveHeight * (
			0.46f * std::sin((x * 0.91f + z * 0.41f) * k + t * 1.10f) +
			0.28f * std::sin((x * -0.36f + z * 0.93f) * k * 1.73f + t * 1.62f) +
			0.17f * std::sin((x * 0.64f - z * 0.77f) * k * 2.91f + t * 2.35f) +
			0.09f * std::sin((x * -0.98f - z * 0.21f) * k * 4.67f + t * 3.40f));
	}

	bool Surface::HeightAt(const glm::vec3& point, float& height) const
	{
		const float dx = point.x - Origin.x, dz = point.z - Origin.z;
		const float x = Cos * dx - Sin * dz, z = Sin * dx + Cos * dz;
		if (std::abs(x) > Component->Size.x * 0.5f || std::abs(z) > Component->Size.y * 0.5f) return false;
		height = Origin.y + Wave(*Component, x, z, Time);
		return true;
	}

	std::vector<Surface> Surfaces(Scene& scene)
	{
		std::vector<Surface> surfaces;
		for (auto [handle, water] : scene.View<WaterComponent>().each())
		{
			Entity entity = scene.Wrap(handle);
			if (!scene.IsActive(entity)) continue;
			const glm::mat4 world = scene.GetWorldMatrix(entity);
			Surface s;
			s.Component = &water;
			s.Origin = glm::vec3(world[3]);
			const float turn = std::atan2(-world[0].z, world[0].x);
			s.Cos = std::cos(turn);
			s.Sin = std::sin(turn);
			s.Time = scene.GetTime();
			surfaces.push_back(s);
		}
		return surfaces;
	}

	float DepthAt(Scene& scene, const glm::vec3& point)
	{
		float deepest = -1e9f;
		for (const Surface& surface : Surfaces(scene))
		{
			float height;
			if (surface.HeightAt(point, height)) deepest = std::max(deepest, height - point.y);
		}
		return deepest;
	}

	void Corners(Scene& scene, Entity entity, glm::vec3 (&out)[4])
	{
		const auto& water = entity.GetComponent<WaterComponent>();
		const glm::mat4 world = scene.GetWorldMatrix(entity);
		const float turn = std::atan2(-world[0].z, world[0].x);
		const glm::vec3 x(std::cos(turn) * water.Size.x * 0.5f, 0.0f, -std::sin(turn) * water.Size.x * 0.5f);
		const glm::vec3 z(std::sin(turn) * water.Size.y * 0.5f, 0.0f, std::cos(turn) * water.Size.y * 0.5f);
		const glm::vec3 origin(world[3]);
		out[0] = origin - x - z;
		out[1] = origin + x - z;
		out[2] = origin + x + z;
		out[3] = origin - x + z;
	}
}
