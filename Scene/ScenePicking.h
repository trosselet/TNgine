#ifndef SCENE_PICKING_H__INCLUDED
#define SCENE_PICKING_H__INCLUDED

#include <glm/glm.hpp>

#include "Scene.h"

namespace TNgine
{
	struct Ray
	{
		glm::vec3 Origin = { 0.0f, 0.0f, 0.0f };
		glm::vec3 Direction = { 0.0f, 0.0f, -1.0f };   // normalized
	};

	struct PickResult
	{
		Entity Hit;
		float Distance = 0.0f;   // along the ray, world units
		glm::vec3 Point = { 0.0f, 0.0f, 0.0f };
	};

	// Ray through a pixel. pixel: (0, 0) top-left, viewport: size in the same units.
	// Matches the engine projections (right-handed, depth [0, 1], Y up in NDC).
	Ray ScreenPointToRay(glm::vec2 pixel, glm::vec2 viewport, const glm::mat4& view, const glm::mat4& projection);

	// Ray / box slab test. Returns the entry distance (0 when the origin is inside), or a negative value on a miss.
	float IntersectRayAABB(const Ray& ray, const glm::vec3& boxMin, const glm::vec3& boxMax);

	// Half size of the pick box around mesh-less cameras and lights (their editor symbols).
	constexpr float kMarkerPickRadius = 0.35f;

	// Closest entity hit by the ray: meshes through their oriented bounding box,
	// cameras and lights without a mesh through a small box around their origin.
	PickResult PickEntity(Scene& scene, const Ray& ray);
}

#endif // !SCENE_PICKING_H__INCLUDED
