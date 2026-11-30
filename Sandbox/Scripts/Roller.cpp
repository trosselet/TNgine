#include <ScriptAPI/Script.h>

using namespace TNgine;

// A ball rolled by forces (W A S D / arrows) on a dynamic rigidbody. Space jumps, only when a
// ray cast straight down finds the ground under it. Needs a Rigidbody and a Sphere Collider.
class Roller : public Script
{
public:
	float Force = 14.0f;
	float JumpSpeed = 5.5f;
	TNGINE_FIELD(Range(0, 1)) float AirControl = 0.3f;
	std::string JumpSound = "Audio://jump.wav";   // drop another .wav on it in the inspector

	void OnUpdate(float /*dt*/) override
	{
		glm::vec3 input(0.0f);
		if (KeyHeld(Key::W) || KeyHeld(Key::Up))    input.z -= 1.0f;
		if (KeyHeld(Key::S) || KeyHeld(Key::Down))  input.z += 1.0f;
		if (KeyHeld(Key::A) || KeyHeld(Key::Left))  input.x -= 1.0f;
		if (KeyHeld(Key::D) || KeyHeld(Key::Right)) input.x += 1.0f;

		const float radius = Has<SphereColliderComponent>() ? Get<SphereColliderComponent>().Radius * Transform().Scale.y : 0.5f;
		Physics::RaycastHit ground;
		const bool grounded = Raycast(GetScene().GetWorldPosition(Self()), { 0.0f, -1.0f, 0.0f }, radius + 0.08f, ground);

		if (glm::length(input) > 0.0f) AddForce(glm::normalize(input) * Force * (grounded ? 1.0f : AirControl));
		// R, or falling off the world: the level starts again.
		if (KeyDown(Key::R) || GetScene().GetWorldPosition(Self()).y < -20.0f)
		{
			ReloadScene();
			return;
		}

		if (grounded && KeyDown(Key::Space))
		{
			Get<RigidbodyComponent>().Velocity.y = JumpSpeed;
			if (!JumpSound.empty()) PlaySoundAt(JumpSound, GetScene().GetWorldPosition(Self()), 0.6f);
		}
	}

	// A small panel: speed and controls.
	void OnGUI(UI::Context& ui) override
	{
		UI::BoxStyle panel;
		panel.Dir = UI::Direction::Column;
		panel.Pad = UI::Padding::XY(14.0f, 10.0f);
		panel.Gap = 4.0f;
		panel.Radius = 8.0f;
		panel.Background = UI::Color::Hex(0x0B0D12, 0.6f);
		ui.BeginBox("##roller_hud", panel);
		const float speed = Has<RigidbodyComponent>() ? glm::length(Get<RigidbodyComponent>().Velocity) : 0.0f;
		ui.Text(std::format("Speed  {:.1f} m/s", speed), 22.0f, UI::Color::Hex(0xE8ECF4));
		ui.Text("W A S D to roll, Space to jump, R to restart", 14.0f, UI::Color::Hex(0x9AA3B5));
		ui.EndBox();
	}

	void OnCollisionEnter(Entity other) override
	{
		if (other.GetName() != "Ground") Log("{} bumped into {}", Self().GetName(), other.GetName());
	}
};

TNGINE_SCRIPT(Roller)
