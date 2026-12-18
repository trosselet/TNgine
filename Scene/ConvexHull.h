#ifndef SCENE_CONVEX_HULL_H__INCLUDED
#define SCENE_CONVEX_HULL_H__INCLUDED

#include <vector>

#include <glm/glm.hpp>

#include <Core/PrimitivesTypes.h>

namespace TNgine
{
	class TriangleMesh;

	// The smallest convex solid around a set of points (a model that falls, rolls and tumbles: what it
	// collides with is this, not its every triangle). Points are kept around the centre of their box.
	struct ConvexHull
	{
		static constexpr size_t kMostPoints = 64;   // more: the extreme ones in as many directions

		struct Face
		{
			glm::vec3 Normal;            // outward
			float Distance = 0.0f;       // dot(Normal, a point on it)
			uint32 First = 0, Count = 0; // its corners in FaceIndices, counter-clockwise seen from outside
		};
		struct Edge
		{
			uint32 A = 0, B = 0;         // points
			uint32 Left = 0, Right = 0;  // the faces on its two sides
		};

		std::vector<glm::vec3> Points;
		std::vector<Face> Faces;         // coplanar triangles merged: a cube has 6
		std::vector<uint32> FaceIndices;
		std::vector<Edge> Edges;
		glm::vec3 Offset = glm::vec3(0.0f);   // where the points' centre is, in the source's space
		glm::vec3 HalfExtents = glm::vec3(0.0f);
		float Volume = 0.0f;
		glm::vec3 Spread = glm::vec3(0.0f);    // mean of x^2, y^2, z^2 over the solid (its inertia, per unit of mass)

		bool IsValid() const { return Faces.size() >= 4; }

		// The hull of points (at least 4 not on one plane; otherwise invalid).
		static ConvexHull Build(const std::vector<glm::vec3>& points);
		// A mesh's, made once and kept (by its address; the mesh outlives what uses it).
		static const ConvexHull* Of(const TriangleMesh& mesh);
		// The unit cube (-0.5..0.5), for boxes.
		static const ConvexHull& Cube();
	};
}

#endif // !SCENE_CONVEX_HULL_H__INCLUDED
