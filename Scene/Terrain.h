#ifndef SCENE_TERRAIN_H__INCLUDED
#define SCENE_TERRAIN_H__INCLUDED

#include <glm/glm.hpp>

#include <Render/Mesh/Mesh.h>

#include "Components.h"

namespace TNgine
{
	class Scene;
	class RHIDevice;

	// Terrains (TerrainComponent): a grid of heights split into triangles the same way everywhere
	// (each cell cut along its +X+Z diagonal), so the drawn mesh, the collisions, the raycasts and
	// sampling all agree. Positions here are in the terrain's space: metres from the entity, Y up,
	// the grid centred on X and Z, heights from 0 to Height.
	namespace Terrain
	{
		// Heights[] made the right size (flat when it was empty or the wrong size).
		void EnsureHeights(TerrainComponent& terrain);
		// A new resolution, the shape kept (resampled).
		void Resize(TerrainComponent& terrain, uint32 resolution);

		float Spacing(const TerrainComponent& terrain);   // metres between two vertices
		float HeightAt(const TerrainComponent& terrain, int x, int z);   // metres, a vertex (clamped to the grid)

		// The surface under a point (terrain space X, Z): its height in metres and its normal.
		// False outside the grid.
		bool Sample(const TerrainComponent& terrain, float x, float z, float& height, glm::vec3& normal);

		// Closest hit of a ray (terrain space, direction normalized) within maxDistance.
		bool Raycast(const TerrainComponent& terrain, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, float& distance, glm::vec3& normal);

		// The mesh: one vertex per height, smooth normals, UVs in metres / TextureTiling.
		MeshData BuildMesh(const TerrainComponent& terrain);
		// Rebuilds the mesh of every terrain whose version changed into its Mesh Renderer (GPU mesh
		// when a device is given, CPU-only otherwise: bounds, picking, tests).
		void UpdateMeshes(Scene& scene, RHIDevice* device);

		enum class Brush : uint8 { Raise, Lower, Smooth, Flatten };
		// Sculpts around a point (terrain space X, Z): a soft round brush of `radius` metres.
		// strength: metres per second at the centre (Raise / Lower), how fast it evens out (Smooth,
		// Flatten). flattenTo: the height in metres Flatten pulls towards.
		void Sculpt(TerrainComponent& terrain, const glm::vec2& center, float radius, float strength, Brush brush, float dt, float flattenTo = 0.0f);
	}
}

#endif // !SCENE_TERRAIN_H__INCLUDED
