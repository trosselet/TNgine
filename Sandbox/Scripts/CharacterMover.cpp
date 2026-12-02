#include <algorithm>
#include <cmath>

#include <ScriptAPI/Script.h>

using namespace TNgine;

// Walks a Character Controller: WASD / left stick relative to the camera, Space / A (Cross) to
// jump, gravity, and the body turned towards where it walks. Put it next to a Character
// Controller; the camera can follow it (OrbitCamera's Follow).
class CharacterMover : public Script
{
public:
	float Speed = 5.0f;          // metres per second
	float JumpHeight = 1.2f;     // metres
	float Gravity = 20.0f;       // metres per second squared
	float TurnSpeed = 12.0f;     // how fast it faces its direction

	void OnUpdate(float dt) override
	{
		auto* controller = TryGet<CharacterControllerComponent>();
		if (!controller) return;

		// Input relative to the camera's heading (flattened), like most third-person games.
		glm::vec3 input(Axis("Horizontal"), 0.0f, -Axis("Vertical"));
		if (glm::length(input) > 1.0f) input = glm::normalize(input);
		if (Entity camera = GetScene().GetPrimaryCamera())
		{
			glm::vec3 forward = camera.GetTransform().Forward();
			forward.y = 0.0f;
			if (glm::length(forward) > 1e-3f)
			{
				forward = glm::normalize(forward);
				const glm::vec3 right = glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f));
				input = right * input.x - forward * input.z;
			}
		}

		// Gravity, jumping from the ground, and a small push down to keep to slopes and steps.
		if (controller->Grounded)
		{
			m_Vertical = -2.0f;
			if (ActionDown("Jump")) m_Vertical = std::sqrt(2.0f * Gravity * JumpHeight);
		}
		else
		{
			m_Vertical -= Gravity * dt;
			if (controller->HitCeiling && m_Vertical > 0.0f) m_Vertical = 0.0f;   // bumped its head
		}
		Move((input * Speed + glm::vec3(0.0f, m_Vertical, 0.0f)) * dt);

		// Face where it walks (forward is -Z).
		if (glm::length(input) > 0.05f)
		{
			const float target = std::atan2(-input.x, -input.z);
			float& yaw = Transform().Rotation.y;
			float diff = std::remainder(target - yaw, 6.2831853f);
			yaw += diff * std::min(1.0f, TurnSpeed * dt);
		}

		if (ActionDown("Restart") || GetScene().GetWorldPosition(Self()).y < -20.0f) ReloadScene();
	}

	void OnGUI(UI::Context& ui) override
	{
		const auto* controller = TryGet<CharacterControllerComponent>();
		if (!controller) return;
		UI::BoxStyle box;
		box.Floating = true;
		box.Offset = { 16.0f, 16.0f };
		box.Pad = UI::Padding::XY(12.0f, 8.0f);
		box.Radius = 8.0f;
		box.Background = UI::Color::Hex(0x0B0D12, 0.55f);
		ui.BeginBox("##mover_hud", box);
		ui.Text(controller->Grounded ? "On the ground" : "In the air", 16.0f, UI::Color::Hex(0xFFFFFF));
		ui.Text("WASD / stick to walk, Space / A (Cross) to jump, right mouse to look", 12.0f, UI::Color::Hex(0xB8C0D0));
		ui.EndBox();
	}

	void OnSaveState(ScriptState& state) override { state.SetFloat("vertical", m_Vertical); }
	void OnHotReload(const ScriptState& state) override { m_Vertical = state.GetFloat("vertical", 0.0f); }

private:
	float m_Vertical = 0.0f;
};

TNGINE_SCRIPT(CharacterMover)
