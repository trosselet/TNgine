#ifndef SCENE_FOLIAGE_H__INCLUDED
#define SCENE_FOLIAGE_H__INCLUDED

#include <vector>

#include <glm/glm.hpp>

#include "Components.h"

namespace TNgine
{
	// Every solid plant of a terrain, as capsules sorted in a grid: physics sees them as one shape
	// and only looks at those near what it tests.
	struct FoliageColliders
	{
		struct Capsule { glm::vec3 A, B; float Radius; };   // terrain space; A == B: a ball
		std::vector<Capsule> Capsules;
		float Half = 0.0f;                // the grid covers -Half..Half on X and Z
		float Cell = 4.0f;                // metres
		int Cells = 0;                    // per side
		std::vector<uint32> Start;        // Cells * Cells + 1: each cell's part of Items
		std::vector<uint32> Items;        // indices into Capsules (one in every cell it reaches)
		glm::vec3 Min = glm::vec3(0.0f), Max = glm::vec3(0.0f);

		// fn(capsule) for those whose cells the box reaches (the same one may come twice).
		template<typename Fn>
		void Near(const glm::vec3& lo, const glm::vec3& hi, Fn&& fn) const
		{
			if (Capsules.empty() || lo.x > Max.x || hi.x < Min.x || lo.y > Max.y || hi.y < Min.y || lo.z > Max.z || hi.z < Min.z) return;
			const int x0 = CellOf(lo.x), x1 = CellOf(hi.x), z0 = CellOf(lo.z), z1 = CellOf(hi.z);
			for (int z = z0; z <= z1; ++z)
				for (int x = x0; x <= x1; ++x) InCell(x, z, fn);
		}
		template<typename Fn>
		void InCell(int x, int z, Fn&& fn) const
		{
			const size_t cell = static_cast<size_t>(z) * static_cast<size_t>(Cells) + static_cast<size_t>(x);
			for (uint32 i = Start[cell]; i < Start[cell + 1]; ++i) fn(Capsules[Items[i]]);
		}
		int CellOf(float v) const { return glm::clamp(static_cast<int>((v + Half) / Cell), 0, Cells - 1); }
	};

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
		// The solid types' capsules (null: none), made again when the terrain or the types changed.
		const FoliageColliders* GetColliders(const TerrainComponent& terrain, FoliageComponent& foliage);
		// Changes when Generate would give something else (or its look would).
		uint64 Key(const TerrainComponent& terrain, const FoliageComponent::Type& type);
	}
}

#endif // !SCENE_FOLIAGE_H__INCLUDED
