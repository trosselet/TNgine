#ifndef MESH_UTILS_H__INCLUDED
#define MESH_UTILS_H__INCLUDED

#include <vector>

#include <glm/glm.hpp>

#include <Core/PrimitivesTypes.h>

namespace TNgine
{
	struct MeshVertex;

	namespace MeshUtils
	{
		// "Feature" edges of a triangle mesh, as a line list (pairs of points, mesh space):
		//   - boundary edges (one triangle only: the border of a plane),
		//   - crease edges (adjacent triangles bend by more than the threshold: a cube's 12 edges).
		// Edges between coplanar triangles (the diagonal of a quad) are skipped, so the result
		// draws the shape the way an artist would outline it. A smooth mesh (sphere) keeps its
		// facets: creaseCosine is the cosine of the smallest angle that still counts as a crease.
		std::vector<glm::vec3> ComputeOutlineEdges(const std::vector<MeshVertex>& vertices, const std::vector<uint32>& indices, float creaseCosine = 0.9999f);
	}
}

#endif // !MESH_UTILS_H__INCLUDED
