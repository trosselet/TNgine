#include <algorithm>
#include <cmath>

#include <ScriptAPI/Script.h>

using namespace TNgine;

// Orbit camera: hold the right mouse button to rotate, scroll to zoom.
class OrbitCamera : public Script
{
public:
	glm::vec3 Target = { 0.0f, 1.0f, 0.0f };
	float Sensitivity = 0.005f;
	float ZoomSpeed = 0.8f;

	void OnFields(ScriptFields& fields) override
	{
		fields.Vec3("Target", Target);
		fields.Float("Sensitivity", Sensitivity, 0.0f, 0.0f, 0.0005f);
		fields.Float("Zoom speed", ZoomSpeed, 0.0f, 5.0f);
	}

	void OnUpdate(float /*dt*/) override
	{
		if (MouseHeld(MouseButton::Right))
		{
			const glm::vec2 delta = MouseDelta();
			m_Yaw -= delta.x * Sensitivity;
			m_Pitch = std::clamp(m_Pitch + delta.y * Sensitivity, -1.2f, 1.45f);
		}

		m_Distance = std::clamp(m_Distance - Scroll() * ZoomSpeed, 2.0f, 40.0f);

		const glm::vec3 offset(std::sin(m_Yaw) * std::cos(m_Pitch), std::sin(m_Pitch), std::cos(m_Yaw) * std::cos(m_Pitch));
		TransformComponent& t = Transform();
		t.Position = Target + offset * m_Distance;
		t.Rotation = { -m_Pitch, m_Yaw, 0.0f };   // look back at the target: pitch around X, then yaw around Y
	}

	// Don't snap the view back on every recompile.
	void OnSaveState(ScriptState& state) override
	{
		state.SetFloat("yaw", m_Yaw);
		state.SetFloat("pitch", m_Pitch);
		state.SetFloat("distance", m_Distance);
	}

	void OnHotReload(const ScriptState& state) override
	{
		m_Yaw = state.GetFloat("yaw", m_Yaw);
		m_Pitch = state.GetFloat("pitch", m_Pitch);
		m_Distance = state.GetFloat("distance", m_Distance);
	}

private:
	float m_Yaw = 0.55f;
	float m_Pitch = 0.42f;
	float m_Distance = 10.0f;
};

TNGINE_SCRIPT(OrbitCamera)
