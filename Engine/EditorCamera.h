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
	// Free camera for edit mode (no scene entity, no script), Unity / Unreal style:
	//   right mouse: look around (orbit)   + W A S D / Q E: fly   + wheel: fly speed
	//   middle mouse: pan   wheel: zoom   Alt + left mouse: orbit around the target
	//   Focus(): frames a point (F on the selection), with a short animation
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
		float FlySpeed = 6.0f;     // units per second (Shift: x3)
		// Orthographic projection (editor Top / Front / Right views): the view height follows the
		// zoom (Distance), depth covers everything in front of and behind the camera.
		bool Orthographic = false;

		// mouseBlocked: the UI owns the mouse this frame (hovering a window).
		// keyboardBlocked: a text field has focus (flying keys are text then).
		void Update(bool mouseBlocked, float dt = 1.0f / 60.0f, bool keyboardBlocked = false)
		{
			// View animation: yaw / pitch glide to a preset view.
			if (m_ViewAnimating)
			{
				const float t = 1.0f - std::exp(-16.0f * dt);
				Yaw += (m_TargetYaw - Yaw) * t;
				Pitch += (m_TargetPitch - Pitch) * t;
				if (std::abs(m_TargetYaw - Yaw) < 1e-4f && std::abs(m_TargetPitch - Pitch) < 1e-4f)
				{
					Yaw = m_TargetYaw;
					Pitch = m_TargetPitch;
					m_ViewAnimating = false;
				}
			}

			// Focus animation: the target glides to the framed point.
			if (m_Focusing)
			{
				const float t = 1.0f - std::exp(-14.0f * dt);
				Target += (m_FocusTarget - Target) * t;
				Distance += (m_FocusDistance - Distance) * t;
				if (glm::length(m_FocusTarget - Target) < 0.001f && std::abs(m_FocusDistance - Distance) < 0.001f) m_Focusing = false;
			}

			const bool right = Input::IsMouseButtonPressed(MouseButton::Right);
			if (!right) m_Flying = false;
			if (mouseBlocked && !m_Flying)
			{
				return;
			}

			const glm::vec2 delta(Input::GetMouseDeltaX(), Input::GetMouseDeltaY());
			const bool alt = Input::IsKeyPressed(Key::LeftAlt) || Input::IsKeyPressed(Key::RightAlt);

			if (right || (alt && Input::IsMouseButtonPressed(MouseButton::Left)))
			{
				m_Flying = right;   // a look started in the view keeps going over the UI
				Yaw -= delta.x * OrbitSensitivity;
				Pitch = std::clamp(Pitch + delta.y * OrbitSensitivity, -kMaxPitch, kMaxPitch);
				m_ViewAnimating = false;
			}

			if (Input::IsMouseButtonPressed(MouseButton::Middle))
			{
				// Pan in the view plane, scaled so the point under the cursor follows it.
				const float speed = Distance * 0.0015f;
				Target += (-GetRight() * delta.x + GetUp() * delta.y) * speed;
				m_Focusing = false;
			}

			if (right)
			{
				// Fly: move the eye and the target together (looking stays the same).
				glm::vec3 move(0.0f);
				if (!keyboardBlocked)
				{
					if (Input::IsKeyPressed(Key::W)) move += GetForward();
					if (Input::IsKeyPressed(Key::S)) move -= GetForward();
					if (Input::IsKeyPressed(Key::D)) move += GetRight();
					if (Input::IsKeyPressed(Key::A)) move -= GetRight();
					if (Input::IsKeyPressed(Key::E)) move += glm::vec3(0.0f, 1.0f, 0.0f);
					if (Input::IsKeyPressed(Key::Q)) move -= glm::vec3(0.0f, 1.0f, 0.0f);
				}
				if (glm::dot(move, move) > 0.0f)
				{
					const bool fast = Input::IsKeyPressed(Key::LeftShift) || Input::IsKeyPressed(Key::RightShift);
					Target += glm::normalize(move) * FlySpeed * (fast ? 3.0f : 1.0f) * dt;
					m_Focusing = false;
				}
				// Wheel while flying: speed, not zoom.
				FlySpeed = std::clamp(FlySpeed * (1.0f + Input::GetScrollDelta() * 0.15f), 0.5f, 200.0f);
			}
			else if (!mouseBlocked)
			{
				Distance = std::clamp(Distance * (1.0f - Input::GetScrollDelta() * ZoomSpeed), 0.5f, 200.0f);
			}
		}

		// Looks from a fixed direction (yaw / pitch in radians), with an animation; pitch = +-pi/2 is
		// straight down / up. Used by the view buttons (Top, Front, Right).
		void SetView(float yaw, float pitch)
		{
			m_TargetYaw = yaw;
			m_TargetPitch = std::clamp(pitch, -kMaxPitch, kMaxPitch);
			// Turn the short way round.
			while (m_TargetYaw - Yaw > 3.14159265f) m_TargetYaw -= 6.2831853f;
			while (m_TargetYaw - Yaw < -3.14159265f) m_TargetYaw += 6.2831853f;
			m_ViewAnimating = true;
		}

		// Frames `center` so a sphere of `radius` fills most of the view.
		void Focus(const glm::vec3& center, float radius)
		{
			m_FocusTarget = center;
			m_FocusDistance = std::clamp(radius / std::sin(FovY * 0.5f) * 1.2f, 1.0f, 200.0f);
			m_Focusing = true;
		}

		bool IsFlying() const { return m_Flying; }

		glm::vec3 GetPosition() const
		{
			const glm::vec3 offset(std::sin(Yaw) * std::cos(Pitch), std::sin(Pitch), std::cos(Yaw) * std::cos(Pitch));
			return Target + offset * Distance;
		}

		glm::mat4 GetView() const
		{
			// Straight down (or up): "up" on screen is the direction the camera faces horizontally.
			const glm::vec3 up = std::abs(Pitch) > 1.5f ? glm::vec3(-std::sin(Yaw), 0.0f, -std::cos(Yaw)) * (Pitch > 0.0f ? 1.0f : -1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
			return glm::lookAt(GetPosition(), Target, up);
		}
		glm::mat4 GetProjection(float aspect) const
		{
			if (Orthographic)
			{
				// As tall as the perspective view is at the target, so switching keeps the framing.
				const float halfHeight = Distance * std::tan(FovY * 0.5f);
				const float halfWidth = halfHeight * aspect;
				return glm::ortho(-halfWidth, halfWidth, -halfHeight, halfHeight, -Far, Far);
			}
			return glm::perspective(FovY, aspect, Near, Far);
		}

		glm::vec3 GetForward() const { return glm::normalize(Target - GetPosition()); }
		glm::vec3 GetRight() const { return glm::normalize(glm::cross(GetForward(), glm::vec3(0.0f, 1.0f, 0.0f))); }
		glm::vec3 GetUp() const { return glm::cross(GetRight(), GetForward()); }

	private:
		static constexpr float kMaxPitch = 1.5707f;   // just under straight up / down
		bool m_ViewAnimating = false;
		float m_TargetYaw = 0.0f;
		float m_TargetPitch = 0.0f;
		bool m_Flying = false;
		bool m_Focusing = false;
		glm::vec3 m_FocusTarget = { 0.0f, 0.0f, 0.0f };
		float m_FocusDistance = 10.0f;
	};
}

#endif // !EDITOR_CAMERA_H__INCLUDED
