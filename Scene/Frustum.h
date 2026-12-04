#ifndef SCENE_FRUSTUM_H__INCLUDED
#define SCENE_FRUSTUM_H__INCLUDED

#include <glm/glm.hpp>

namespace TNgine
{
	// The volume a camera (or a shadow map) sees, as planes facing inwards, taken from its
	// view-projection matrix (works for perspective and orthographic ones). Used to skip drawing
	// what is out of view.
	struct Frustum
	{
		glm::vec4 Planes[6];   // xyz: unit normal pointing inside, w: distance (inside: dot(n, p) + w >= 0)
		int Count = 6;         // the first Count planes are tested

		// sides only: left, right, bottom, top (a shadow map: casters before its near plane still cast).
		static Frustum FromMatrix(const glm::mat4& viewProjection, bool sidesOnly = false)
		{
			Frustum f;
			const glm::vec4 r0(viewProjection[0][0], viewProjection[1][0], viewProjection[2][0], viewProjection[3][0]);
			const glm::vec4 r1(viewProjection[0][1], viewProjection[1][1], viewProjection[2][1], viewProjection[3][1]);
			const glm::vec4 r2(viewProjection[0][2], viewProjection[1][2], viewProjection[2][2], viewProjection[3][2]);
			const glm::vec4 r3(viewProjection[0][3], viewProjection[1][3], viewProjection[2][3], viewProjection[3][3]);
			f.Planes[0] = r3 + r0;   // left
			f.Planes[1] = r3 - r0;   // right
			f.Planes[2] = r3 + r1;   // bottom
			f.Planes[3] = r3 - r1;   // top
			f.Planes[4] = r2;        // near (depth 0..1)
			f.Planes[5] = r3 - r2;   // far
			for (glm::vec4& plane : f.Planes)
			{
				const float length = glm::length(glm::vec3(plane));
				if (length > 1e-12f) plane /= length;
			}
			f.Count = sidesOnly ? 4 : 6;
			return f;
		}

		// False when the sphere is wholly outside one plane (it may still be outside near a corner:
		// drawn for nothing, never wrongly skipped).
		bool IntersectsSphere(const glm::vec3& center, float radius) const
		{
			for (int i = 0; i < Count; ++i)
			{
				if (glm::dot(glm::vec3(Planes[i]), center) + Planes[i].w < -radius) return false;
			}
			return true;
		}
	};
}

#endif // !SCENE_FRUSTUM_H__INCLUDED
