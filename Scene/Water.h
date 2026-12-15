#ifndef SCENE_WATER_H__INCLUDED
#define SCENE_WATER_H__INCLUDED

#include <vector>

#include <glm/glm.hpp>

#include "Scene.h"

namespace TNgine
{
	// Lakes and seas (WaterComponent): a wavy rectangle around the entity, level whatever its
	// rotation but the one around Y. The surface is the same for the eyes (water.glsl has the same
	// waves) and for physics, where bodies float on it.
	namespace Water
	{
		// Height of the waves at a point of the water's plane (its own X and Z, metres).
		float Wave(const WaterComponent& water, float x, float z, float time);

		// One water of the scene, ready for many questions.
		struct Surface
		{
			const WaterComponent* Component = nullptr;
			glm::vec3 Origin = glm::vec3(0.0f);
			float Cos = 1.0f, Sin = 0.0f;   // its turn around Y
			float Time = 0.0f;

			// The surface's height over (or under) a world point; false beside the water.
			bool HeightAt(const glm::vec3& point, float& height) const;
		};
		std::vector<Surface> Surfaces(Scene& scene);

		// How deep a world point is under water, in metres (<= 0: not in any). For scripts: swimming,
		// sounds, breath.
		float DepthAt(Scene& scene, const glm::vec3& point);

		// Corners of the water's rectangle at rest (editor outline, picking).
		void Corners(Scene& scene, Entity entity, glm::vec3 (&out)[4]);
	}
}

#endif // !SCENE_WATER_H__INCLUDED
