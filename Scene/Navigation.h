#ifndef NAVIGATION_H__INCLUDED
#define NAVIGATION_H__INCLUDED

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "Scene.h"

namespace TNgine
{
	// Where agents can walk, and how to get from one place to another (like Unity's NavMesh, on a
	// grid). Baked from the static colliders (no rigidbody, or a static one): each cell of a grid
	// over the level holds the height of the topmost surface below it and whether an agent fits
	// there (gentle enough, room for its radius and height). Neighbouring cells connect when the
	// height between them is a step the agent can take.
	//
	//   Navigation::NavGrid grid = Navigation::Bake(scene, {});
	//   std::vector<glm::vec3> path;
	//   if (Navigation::FindPath(grid, from, to, path)) ...
	namespace Navigation
	{
		struct BakeSettings
		{
			float CellSize = 0.4f;           // metres
			float AgentRadius = 0.4f;
			float AgentHeight = 1.8f;
			float MaxSlope = 45.0f;          // degrees
			float StepHeight = 0.35f;        // highest edge between two cells an agent climbs
			// Area baked; empty (min > max): the bounds of the static colliders.
			glm::vec3 BoundsMin = glm::vec3(1.0f);
			glm::vec3 BoundsMax = glm::vec3(-1.0f);
		};

		struct NavGrid
		{
			BakeSettings Settings;
			glm::vec3 Origin = glm::vec3(0.0f);   // the corner of cell (0, 0)
			int Width = 0, Depth = 0;             // cells along X and Z
			std::vector<float> Heights;           // per cell: the walkable surface's height
			std::vector<uint8_t> Walkable;        // per cell: 1 when an agent fits

			bool IsValid() const { return Width > 0 && Depth > 0; }
			size_t WalkableCount() const;
			bool CellOf(const glm::vec3& position, int& x, int& z) const;
			glm::vec3 CellCenter(int x, int z) const;   // on the surface
			bool IsWalkable(int x, int z) const { return x >= 0 && z >= 0 && x < Width && z < Depth && Walkable[size_t(z) * size_t(Width) + size_t(x)]; }
			// The nearest walkable cell to a position (within `searchRadius` metres); false when none.
			bool NearestWalkable(const glm::vec3& position, int& x, int& z, float searchRadius = 3.0f) const;
		};

		NavGrid Bake(Scene& scene, const BakeSettings& settings);

		// A path on the walkable surface from `from` to `to` (each moved to the nearest walkable
		// cell first), smoothed to straight runs: its points, the first near `from`, the last at
		// the goal. False when no path joins them.
		bool FindPath(const NavGrid& grid, const glm::vec3& from, const glm::vec3& to, std::vector<glm::vec3>& path);

		// Moves the NavAgents of the scene along their paths (re-planned when the destination
		// changes, or when a followed entity moves away); through their Character Controller
		// when they have one.
		void UpdateAgents(Scene& scene, const NavGrid& grid, float dt);
	}
}

#endif // !NAVIGATION_H__INCLUDED
