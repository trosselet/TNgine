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
		if (grounded && KeyDown(Key::Space))
		{
			Get<RigidbodyComponent>().Velocity.y = JumpSpeed;
			if (!JumpSound.empty()) PlaySoundAt(JumpSound, GetScene().GetWorldPosition(Self()), 0.6f);
		}
	}

	void OnCollisionEnter(Entity other) override
	{
		if (other.GetName() != "Ground") Log("{} bumped into {}", Self().GetName(), other.GetName());
	}
};

TNGINE_SCRIPT(Roller)
