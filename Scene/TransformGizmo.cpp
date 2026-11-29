#include "TransformGizmo.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtx/quaternion.hpp>

#include "SceneRenderer.h"

using namespace TNgine;

namespace
{
	const glm::vec3 kWorldAxes[3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
	const glm::vec4 kAxisColors[3] = { { 0.95f, 0.30f, 0.32f, 1.0f }, { 0.45f, 0.85f, 0.30f, 1.0f }, { 0.30f, 0.55f, 1.0f, 1.0f } };
	const glm::vec4 kHighlight = { 1.0f, 0.85f, 0.25f, 1.0f };

	struct Decomposed
	{
		glm::vec3 Position{ 0.0f }, Scale{ 1.0f };
		glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
	};

	Decomposed Decompose(const glm::mat4& m)
	{
		Decomposed d;
		glm::vec3 skew;
		glm::vec4 perspective;
		if (!glm::decompose(m, d.Scale, d.Rotation, d.Position, skew, perspective))
		{
			d.Position = glm::vec3(m[3]);
		}
		return d;
	}

	// Two vectors perpendicular to `axis` (for rings).
	void Basis(const glm::vec3& axis, glm::vec3& u, glm::vec3& v)
	{
		const glm::vec3 helper = std::abs(axis.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
		u = glm::normalize(glm::cross(axis, helper));
		v = glm::cross(axis, u);
	}

	float Snap(float value, float step) { return step > 0.0f ? std::round(value / step) * step : value; }
}

bool TransformGizmo::ClosestOnLine(const Ray& ray, const glm::vec3& origin, const glm::vec3& direction, float& s, float& distance)
{
	// Closest points between the line origin + s * d and the ray O + t * r (both directions unit length).
	const glm::vec3 w0 = origin - ray.Origin;
	const float b = glm::dot(direction, ray.Direction);
	const float d = glm::dot(direction, w0);
	const float e = glm::dot(ray.Direction, w0);
	const float denominator = 1.0f - b * b;
	if (denominator < 1e-6f)
	{
		return false;   // parallel: looking straight down the axis
	}

	s = (b * e - d) / denominator;
	const float t = (e - b * d) / denominator;
	if (t < 0.0f)
	{
		return false;   // behind the camera
	}

	distance = glm::length((origin + direction * s) - (ray.Origin + ray.Direction * t));
	return true;
}

bool TransformGizmo::IntersectPlane(const Ray& ray, const glm::vec3& point, const glm::vec3& normal, glm::vec3& hit)
{
	const float facing = glm::dot(ray.Direction, normal);
	if (std::abs(facing) < 1e-6f)
	{
		return false;
	}
	const float t = glm::dot(point - ray.Origin, normal) / facing;
	if (t < 0.0f)
	{
		return false;
	}
	hit = ray.Origin + ray.Direction * t;
	return true;
}

float TransformGizmo::HandleLength(const glm::vec3& origin, const glm::vec3& cameraPosition) const
{
	return std::max(0.05f, glm::length(origin - cameraPosition) * ScreenSize);
}

glm::vec3 TransformGizmo::Axis(Entity entity, int axis) const
{
	if (Mode != GizmoMode::Scale && !LocalSpace)
	{
		return kWorldAxes[axis];
	}
	// Scale (and local space) work on the entity's own axes.
	const glm::mat4 world = entity.GetScene()->GetWorldMatrix(entity);
	return glm::normalize(glm::vec3(world[axis]));
}

int TransformGizmo::HitTest(Scene& scene, Entity entity, const Ray& ray, const glm::vec3& cameraPosition) const
{
	const glm::vec3 origin = scene.GetWorldPosition(entity);
	const float length = HandleLength(origin, cameraPosition);

	int best = -1;
	float bestDistance = 1e30f;

	for (int axis = 0; axis < 3; ++axis)
	{
		const glm::vec3 direction = Axis(entity, axis);

		if (Mode == GizmoMode::Rotate)
		{
			// A ring seen edge-on is a line through the centre: every point near that line would
			// "hit" it, stealing the ring the user actually aims at. Rings that face away are skipped.
			if (std::abs(glm::dot(ray.Direction, direction)) < 0.15f) continue;

			glm::vec3 hit;
			if (!IntersectPlane(ray, origin, direction, hit)) continue;
			const float offRing = std::abs(glm::length(hit - origin) - length);
			if (offRing < length * 0.1f && offRing < bestDistance)
			{
				best = axis;
				bestDistance = offRing;
			}
		}
		else
		{
			float s = 0.0f, distance = 0.0f;
			if (!ClosestOnLine(ray, origin, direction, s, distance)) continue;
			if (s >= length * 0.1f && s <= length * 1.15f && distance < length * 0.08f && distance < bestDistance)
			{
				best = axis;
				bestDistance = distance;
			}
		}
	}

	return best;
}

void TransformGizmo::ApplyWorld(Scene& scene, Entity entity, const glm::vec3& position, const glm::quat& rotation) const
{
	// World -> local: undo the parent's transform.
	TransformComponent& transform = entity.GetTransform();
	const Entity parent = entity.GetParent();
	const glm::mat4 parentWorld = parent ? scene.GetWorldMatrix(parent) : glm::mat4(1.0f);

	transform.Position = glm::vec3(glm::inverse(parentWorld) * glm::vec4(position, 1.0f));

	const glm::quat parentRotation = parent ? Decompose(parentWorld).Rotation : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
	if (Mode == GizmoMode::Rotate)
	{
		transform.Rotation = glm::eulerAngles(glm::normalize(glm::inverse(parentRotation) * rotation));
	}
}

bool TransformGizmo::Update(Scene& scene, Entity entity, const Ray& mouseRay, const glm::vec3& cameraPosition, bool mouseHeld)
{
	const bool pressed = mouseHeld && !m_WasHeld;
	m_WasHeld = mouseHeld;

	if (!entity.IsValid())
	{
		m_HoveredAxis = m_ActiveAxis = -1;
		return false;
	}

	const glm::vec3 origin = scene.GetWorldPosition(entity);

	// ---- Not dragging: hover, maybe start ----
	if (m_ActiveAxis < 0)
	{
		m_HoveredAxis = HitTest(scene, entity, mouseRay, cameraPosition);
		if (!pressed || m_HoveredAxis < 0)
		{
			return m_HoveredAxis >= 0;
		}

		m_ActiveAxis = m_HoveredAxis;
		const glm::vec3 axis = Axis(entity, m_ActiveAxis);
		m_DragAxis = axis;
		const Decomposed world = Decompose(scene.GetWorldMatrix(entity));
		m_StartPosition = world.Position;
		m_StartRotation = world.Rotation;
		m_StartScale = entity.GetTransform().Scale;

		if (Mode == GizmoMode::Rotate)
		{
			glm::vec3 hit;
			IntersectPlane(mouseRay, origin, axis, hit);
			m_StartVector = glm::normalize(hit - origin);
		}
		else
		{
			float distance = 0.0f;
			ClosestOnLine(mouseRay, origin, axis, m_StartParam, distance);
		}
		return true;
	}

	// ---- Dragging ----
	if (!mouseHeld)
	{
		m_ActiveAxis = -1;   // released: the edit is finished (undo captures it now)
		return true;
	}

	const glm::vec3 axis = m_DragAxis;
	TransformComponent& transform = entity.GetTransform();

	switch (Mode)
	{
	case GizmoMode::Translate:
	{
		float s = 0.0f, distance = 0.0f;
		if (ClosestOnLine(mouseRay, m_StartPosition, axis, s, distance))
		{
			const float offset = Snap(s - m_StartParam, SnapTranslate);
			ApplyWorld(scene, entity, m_StartPosition + axis * offset, m_StartRotation);
		}
		break;
	}
	case GizmoMode::Rotate:
	{
		glm::vec3 hit;
		if (IntersectPlane(mouseRay, m_StartPosition, axis, hit) && glm::length(hit - m_StartPosition) > 1e-5f)
		{
			const glm::vec3 current = glm::normalize(hit - m_StartPosition);
			float angle = std::atan2(glm::dot(glm::cross(m_StartVector, current), axis), glm::dot(m_StartVector, current));
			angle = Snap(angle, SnapRotate);
			ApplyWorld(scene, entity, m_StartPosition, glm::angleAxis(angle, axis) * m_StartRotation);
		}
		break;
	}
	case GizmoMode::Scale:
	{
		float s = 0.0f, distance = 0.0f;
		if (ClosestOnLine(mouseRay, m_StartPosition, axis, s, distance) && std::abs(m_StartParam) > 1e-5f)
		{
			const float ratio = s / m_StartParam;
			transform.Scale[m_ActiveAxis] = std::max(0.01f, m_StartScale[m_ActiveAxis] * ratio);
		}
		break;
	}
	}

	return true;
}

void TransformGizmo::Draw(SceneRenderer& renderer, Scene& scene, Entity entity, const glm::vec3& cameraPosition) const
{
	if (!entity.IsValid())
	{
		return;
	}

	const glm::vec3 origin = scene.GetWorldPosition(entity);
	const float length = HandleLength(origin, cameraPosition);
	const glm::vec3 toCamera = glm::normalize(cameraPosition - origin);

	renderer.SetLinesOverlay(true);   // always visible, even inside objects

	for (int axis = 0; axis < 3; ++axis)
	{
		const glm::vec3 direction = Axis(entity, axis);
		const bool lit = axis == m_ActiveAxis || (m_ActiveAxis < 0 && axis == m_HoveredAxis);
		const glm::vec4 color = lit ? kHighlight : kAxisColors[axis];

		if (Mode == GizmoMode::Rotate)
		{
			glm::vec3 u, v;
			Basis(direction, u, v);
			renderer.DrawCircle(origin, u, v, length, color, 64);
			continue;
		}

		const glm::vec3 tip = origin + direction * length;
		renderer.DrawLine(origin, tip, color);

		glm::vec3 side = glm::cross(direction, toCamera);
		side = glm::length(side) > 1e-4f ? glm::normalize(side) : glm::vec3(0, 1, 0);
		const float head = length * 0.12f;

		if (Mode == GizmoMode::Translate)
		{
			// Arrow head: a small cone drawn as 4 lines facing the camera.
			const glm::vec3 up = glm::cross(side, direction);
			const glm::vec3 base = tip - direction * head;
			renderer.DrawLine(tip, base + side * head * 0.4f, color);
			renderer.DrawLine(tip, base - side * head * 0.4f, color);
			renderer.DrawLine(tip, base + up * head * 0.4f, color);
			renderer.DrawLine(tip, base - up * head * 0.4f, color);
		}
		else
		{
			// Scale: a small cube at the end.
			const glm::mat4 box = glm::translate(glm::mat4(1.0f), tip);
			renderer.DrawBox(box, glm::vec3(-head * 0.35f), glm::vec3(head * 0.35f), color);
		}
	}

	renderer.SetLinesOverlay(false);
}
