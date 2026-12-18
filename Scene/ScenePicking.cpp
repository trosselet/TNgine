#include "ScenePicking.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include "Terrain.h"
#include "Water.h"

using namespace TNgine;

Ray TNgine::ScreenPointToRay(glm::vec2 pixel, glm::vec2 viewport, const glm::mat4& view, const glm::mat4& projection)
{
	// Pixel -> NDC. Engine projections keep Y up in NDC, so screen Y (down) flips.
	const glm::vec2 ndc(2.0f * pixel.x / viewport.x - 1.0f, 1.0f - 2.0f * pixel.y / viewport.y);

	const glm::mat4 inverse = glm::inverse(projection * view);
	glm::vec4 nearPoint = inverse * glm::vec4(ndc, 0.0f, 1.0f);   // depth range [0, 1]
	glm::vec4 farPoint = inverse * glm::vec4(ndc, 1.0f, 1.0f);
	nearPoint /= nearPoint.w;
	farPoint /= farPoint.w;

	Ray ray;
	ray.Origin = glm::vec3(nearPoint);
	ray.Direction = glm::normalize(glm::vec3(farPoint - nearPoint));
	return ray;
}

float TNgine::IntersectRayAABB(const Ray& ray, const glm::vec3& boxMin, const glm::vec3& boxMax)
{
	float tMin = 0.0f;
	float tMax = std::numeric_limits<float>::max();

	for (int axis = 0; axis < 3; ++axis)
	{
		const float origin = ray.Origin[axis];
		const float direction = ray.Direction[axis];

		if (std::abs(direction) < 1e-8f)
		{
			// Parallel to this slab: inside it or never.
			if (origin < boxMin[axis] || origin > boxMax[axis]) return -1.0f;
			continue;
		}

		float t0 = (boxMin[axis] - origin) / direction;
		float t1 = (boxMax[axis] - origin) / direction;
		if (t0 > t1) std::swap(t0, t1);

		tMin = std::max(tMin, t0);
		tMax = std::min(tMax, t1);
		if (tMin > tMax) return -1.0f;
	}

	return tMin;
}

PickResult TNgine::PickEntity(Scene& scene, const Ray& ray)
{
	PickResult best;
	best.Distance = std::numeric_limits<float>::max();

	for (auto [handle, transform, renderer] : scene.View<TransformComponent, MeshRendererComponent>().each())
	{
		if (!scene.IsActive(scene.Wrap(handle))) continue;   // what is not drawn cannot be clicked
		if (!renderer.MeshAsset)
		{
			continue;
		}

		// Terrains: their surface, not their box (which holds a lot of sky above the hills).
		if (const auto* terrain = scene.GetRegistry().try_get<TerrainComponent>(handle))
		{
			const glm::mat4 world = scene.GetWorldMatrix(scene.Wrap(handle));
			glm::mat3 axes;
			for (int i = 0; i < 3; ++i) axes[i] = glm::normalize(glm::vec3(world[i]));
			const glm::mat3 toLocal = glm::transpose(axes);
			float distance = 0.0f;
			glm::vec3 normal;
			if (Terrain::Raycast(*terrain, toLocal * (ray.Origin - glm::vec3(world[3])), toLocal * glm::normalize(ray.Direction), best.Distance, distance, normal) && distance < best.Distance)
			{
				best.Hit = scene.Wrap(handle);
				best.Distance = distance;
			}
			continue;
		}

		// Test in mesh space: the box stays axis aligned there, whatever the rotation / scale.
		const glm::mat4 world = scene.GetWorldMatrix(scene.Wrap(handle));
		const glm::mat4 toLocal = glm::inverse(world);

		Ray local;
		local.Origin = glm::vec3(toLocal * glm::vec4(ray.Origin, 1.0f));
		local.Direction = glm::vec3(toLocal * glm::vec4(ray.Direction, 0.0f));   // not normalized: t stays a world parameter

		// Flat meshes (planes) get a sliver of thickness so the slab test can hit them.
		glm::vec3 boxMin = renderer.MeshAsset->GetBoundsMin();
		glm::vec3 boxMax = renderer.MeshAsset->GetBoundsMax();
		for (int axis = 0; axis < 3; ++axis)
		{
			if (boxMax[axis] - boxMin[axis] < 1e-4f)
			{
				boxMin[axis] -= 1e-3f;
				boxMax[axis] += 1e-3f;
			}
		}

		const float t = IntersectRayAABB(local, boxMin, boxMax);
		if (t >= 0.0f && t < best.Distance)
		{
			best.Hit = scene.Wrap(handle);
			best.Distance = t;
		}
	}

	// Waters: their flat rectangle.
	for (auto [handle, water] : scene.View<WaterComponent>().each())
	{
		Entity entity = scene.Wrap(handle);
		if (!scene.IsActive(entity) || std::abs(ray.Direction.y) < 1e-6f) continue;
		Water::Surface surface;
		const glm::mat4 world = scene.GetWorldMatrix(entity);
		const float t = (world[3].y - ray.Origin.y) / ray.Direction.y;
		if (t <= 0.0f || t >= best.Distance) continue;
		for (const Water::Surface& s : Water::Surfaces(scene)) if (s.Component == &water) surface = s;
		float height;
		if (surface.Component && surface.HeightAt(ray.Origin + ray.Direction * t, height)) { best.Hit = entity; best.Distance = t; }
	}

	// Mesh-less entities drawn as symbols (cameras, lights): a small box around their origin.
	auto testMarker = [&](entt::entity handle)
	{
		Entity entity = scene.Wrap(handle);
		if (entity.HasComponent<MeshRendererComponent>() || !scene.IsActive(entity))
		{
			return;   // already tested through its mesh, or inactive
		}
		const glm::vec3 position = scene.GetWorldPosition(entity);
		const float t = IntersectRayAABB(ray, position - glm::vec3(kMarkerPickRadius), position + glm::vec3(kMarkerPickRadius));
		if (t >= 0.0f && t < best.Distance)
		{
			best.Hit = entity;
			best.Distance = t;
		}
	};
	for (auto [handle, camera] : scene.View<CameraComponent>().each()) testMarker(handle);
	for (auto [handle, light] : scene.View<DirectionalLightComponent>().each()) testMarker(handle);
	for (auto [handle, light] : scene.View<PointLightComponent>().each()) testMarker(handle);
	for (auto [handle, light] : scene.View<SpotLightComponent>().each()) testMarker(handle);
	for (auto [handle, probe] : scene.View<ReflectionProbeComponent>().each()) testMarker(handle);

	if (best.Hit)
	{
		best.Point = ray.Origin + ray.Direction * best.Distance;
	}
	else
	{
		best.Distance = 0.0f;
	}
	return best;
}
