#ifndef EDITOR_CAMERA_H__INCLUDED
#define EDITOR_CAMERA_H__INCLUDED

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <Platform/Input/Input.h>
#include <Platform/Input/KeyCode.h>

namespace TNgine
{
	// Free orbit camera for edit mode (no scene entity, no script):
	//   right mouse: orbit   middle mouse: pan   wheel: zoom
	// Feed it to SceneRenderSettings::OverrideCamera.
	class EditorCamera
	{
	public:
		glm::vec3 Target = { 0.0f, 1.0f, 0.0f };
		float Yaw = 0.55f;
		float Pitch = 0.42f;
		float Distance = 10.0f;
		float FovY = glm::radians(60.0f);
		float Near = 0.1f;
		float Far = 500.0f;

		float OrbitSensitivity = 0.005f;
		float ZoomSpeed = 0.12f;   // fraction of the distance per wheel step

		// mouseBlocked: the UI owns the mouse this frame (hovering a window).
		void Update(bool mouseBlocked)
		{
			if (!mouseBlocked)
			{
				const glm::vec2 delta(Input::GetMouseDeltaX(), Input::GetMouseDeltaY());

				if (Input::IsMouseButtonPressed(MouseButton::Right))
				{
					Yaw -= delta.x * OrbitSensitivity;
					Pitch = std::clamp(Pitch + delta.y * OrbitSensitivity, -1.55f, 1.55f);
				}

				if (Input::IsMouseButtonPressed(MouseButton::Middle))
				{
					// Pan in the view plane, scaled so the point under the cursor follows it.
					const float speed = Distance * 0.0015f;
					Target += (-GetRight() * delta.x + GetUp() * delta.y) * speed;
				}

				Distance = std::clamp(Distance * (1.0f - Input::GetScrollDelta() * ZoomSpeed), 0.5f, 200.0f);
			}
		}

		glm::vec3 GetPosition() const
		{
			const glm::vec3 offset(std::sin(Yaw) * std::cos(Pitch), std::sin(Pitch), std::cos(Yaw) * std::cos(Pitch));
			return Target + offset * Distance;
		}

		glm::mat4 GetView() const { return glm::lookAt(GetPosition(), Target, glm::vec3(0.0f, 1.0f, 0.0f)); }
		glm::mat4 GetProjection(float aspect) const { return glm::perspective(FovY, aspect, Near, Far); }

		glm::vec3 GetForward() const { return glm::normalize(Target - GetPosition()); }
		glm::vec3 GetRight() const { return glm::normalize(glm::cross(GetForward(), glm::vec3(0.0f, 1.0f, 0.0f))); }
		glm::vec3 GetUp() const { return glm::cross(GetRight(), GetForward()); }
	};
}

#endif // !EDITOR_CAMERA_H__INCLUDED
