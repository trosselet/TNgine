#ifndef SCENE_FOLIAGE_H__INCLUDED
#define SCENE_FOLIAGE_H__INCLUDED

#include <vector>

#include <glm/glm.hpp>

#include "Components.h"

namespace TNgine
{
	// Plants, rocks... spread over a terrain (FoliageComponent next to a TerrainComponent). Where
	// they stand follows from the settings, the heights and the paint: nothing is stored, and the
	// same inputs always give the same spots. The renderer keeps them on the GPU (SceneRenderer).
	namespace Foliage
	{
		struct Instance
		{
			glm::mat4 Model;        // terrain space
			float Tint = 1.0f;      // brightness of this one
		};
		// Instances of a tile of ground next to each other, drawn or skipped together.
		struct Chunk
		{
			uint32 First = 0, Count = 0;
			glm::vec3 Center = glm::vec3(0.0f);   // terrain space, around the instances
			float Radius = 0.0f;
		};
		struct Result
		{
			std::vector<Instance> Instances;      // by chunk
			std::vector<Chunk> Chunks;
		};

		inline constexpr float kChunkSize = 12.0f;        // metres
		inline constexpr size_t kMaxInstances = 300000;   // per type

		Result Generate(const TerrainComponent& terrain, const FoliageComponent::Type& type);
		// Changes when Generate would give something else (or its look would).
		uint64 Key(const TerrainComponent& terrain, const FoliageComponent::Type& type);
	}
}

#endif // !SCENE_FOLIAGE_H__INCLUDED
