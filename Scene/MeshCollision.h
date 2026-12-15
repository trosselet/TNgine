#ifndef SCENE_MESH_COLLISION_H__INCLUDED
#define SCENE_MESH_COLLISION_H__INCLUDED

#include "Physics.h"

namespace TNgine::Physics
{
	// A box, sphere or capsule against a triangle mesh (Shape::Kind::Mesh). Up to 4 contacts, one per
	// direction the mesh pushes in (a floor and a wall at once), the deepest first; their normals go
	// from the mesh to the shape. `margin`: box points this close in front still count (with a
	// negative depth), so that boxes rest steadily. Returns how many.
	int CollideMesh(const Shape& mesh, const Shape& other, float margin, Contact (&out)[4]);

	bool RaycastMesh(const Shape& mesh, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, float& distance, glm::vec3& normal);
}

#endif // !SCENE_MESH_COLLISION_H__INCLUDED
