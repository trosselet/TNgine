#ifndef TRANSFORM_GIZMO_H__INCLUDED
#define TRANSFORM_GIZMO_H__INCLUDED

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "ScenePicking.h"

namespace TNgine
{
	class SceneRenderer;

	enum class GizmoMode
	{
		Translate,   // world axes, drag along an arrow
		Rotate,      // world axes, drag around a ring
		Scale        // local axes, drag along a handle
	};

	// Editor handles to move / rotate / scale an entity with the mouse.
	//
	//   each frame:  bool used = gizmo.Update(scene, selected, mouseRay, cameraPosition, mouseHeld);
	//                if (!used && clicked) select something else...
	//                gizmo.Draw(renderer, scene, selected, cameraPosition);
	//
	// The handle size follows the camera distance, so it looks the same size on screen.
	// Parented entities are handled: the drag happens in world space and is written back as local values.
	class TransformGizmo
	{
	public:
		GizmoMode Mode = GizmoMode::Translate;
		float ScreenSize = 0.16f;    // handle length as a fraction of the camera distance
		float SnapTranslate = 0.0f;  // > 0: snap moves to this step (world units)
		float SnapRotate = 0.0f;     // > 0: snap rotations to this step (radians)
		// Move / rotate along the entity's own axes instead of the world's (scale always is local).
		bool LocalSpace = false;

		// Returns true when the gizmo owns the mouse this frame (hovering a handle or dragging):
		// the caller should not treat the click as a selection.
		bool Update(Scene& scene, Entity entity, const Ray& mouseRay, const glm::vec3& cameraPosition, bool mouseHeld);

		void Draw(SceneRenderer& renderer, Scene& scene, Entity entity, const glm::vec3& cameraPosition) const;

		bool IsDragging() const { return m_ActiveAxis >= 0; }
		int GetHoveredAxis() const { return m_HoveredAxis; }   // 0 = X, 1 = Y, 2 = Z, -1 = none

		// Math shared with the tests.
		// Parameter s of the point on the line (origin + s * direction) closest to the ray, and the
		// distance between the line and the ray there. False when they are (nearly) parallel.
		static bool ClosestOnLine(const Ray& ray, const glm::vec3& origin, const glm::vec3& direction, float& s, float& distance);
		// Ray / plane intersection point. False when parallel or behind the ray.
		static bool IntersectPlane(const Ray& ray, const glm::vec3& point, const glm::vec3& normal, glm::vec3& hit);

	private:
		float HandleLength(const glm::vec3& origin, const glm::vec3& cameraPosition) const;
		glm::vec3 Axis(Entity entity, int axis) const;
		int HitTest(Scene& scene, Entity entity, const Ray& ray, const glm::vec3& cameraPosition) const;
		void ApplyWorld(Scene& scene, Entity entity, const glm::vec3& position, const glm::quat& rotation) const;

	private:
		int m_HoveredAxis = -1;
		int m_ActiveAxis = -1;
		bool m_WasHeld = false;

		// Drag start state.
		float m_StartParam = 0.0f;
		glm::vec3 m_StartVector = {};        // rotate: from the centre to the grab point
		glm::vec3 m_StartPosition = {};      // world
		glm::quat m_StartRotation = {};      // world
		glm::vec3 m_StartScale = {};         // local
		glm::vec3 m_DragAxis = { 1.0f, 0.0f, 0.0f };   // fixed for the whole drag (local axes turn while rotating)
	};
}

#endif // !TRANSFORM_GIZMO_H__INCLUDED
