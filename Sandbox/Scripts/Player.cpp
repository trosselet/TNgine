#include <algorithm>
#include <cmath>

#include <ScriptAPI/Script.h>

using namespace TNgine;

// WASD / arrow keys to move, Space to jump.
class Player : public Script
{
public:
	float Speed = 4.0f;
	float JumpSpeed = 6.5f;
	float Gravity = -18.0f;
	float GroundY = 0.5f;

	void OnFields(ScriptFields& fields) override
	{
		fields.Float("Speed", Speed, 0.0f, 20.0f);
		fields.Float("Jump speed", JumpSpeed, 0.0f, 20.0f);
		fields.Float("Gravity", Gravity, -60.0f, 0.0f);
		fields.Float("Ground Y", GroundY, 0.0f, 0.0f, 0.05f);
	}

	void OnCreate() override
	{
		Log("Player ready: {}", Self().GetName());
	}

	void OnUpdate(float dt) override
	{
		TransformComponent& t = Transform();

		glm::vec3 move(0.0f);
		if (KeyHeld(Key::W) || KeyHeld(Key::Up))    move.z -= 1.0f;
		if (KeyHeld(Key::S) || KeyHeld(Key::Down))  move.z += 1.0f;
		if (KeyHeld(Key::A) || KeyHeld(Key::Left))  move.x -= 1.0f;
		if (KeyHeld(Key::D) || KeyHeld(Key::Right)) move.x += 1.0f;

		if (glm::length(move) > 0.0f)
		{
			move = glm::normalize(move);
			t.Position += move * (Speed * dt);
			t.Rotation.y = std::atan2(-move.x, -move.z);   // face the direction of travel (forward is -Z)
		}

		const bool grounded = t.Position.y <= GroundY + 0.001f;
		if (grounded && KeyDown(Key::Space))
		{
			m_VelocityY = JumpSpeed;
		}

		m_VelocityY += Gravity * dt;
		t.Position.y += m_VelocityY * dt;
		if (t.Position.y < GroundY)
		{
			t.Position.y = GroundY;
			m_VelocityY = 0.0f;
		}
	}

	void OnSaveState(ScriptState& state) override { state.SetFloat("velocityY", m_VelocityY); }
	void OnHotReload(const ScriptState& state) override { m_VelocityY = state.GetFloat("velocityY"); }

private:
	float m_VelocityY = 0.0f;
};

TNGINE_SCRIPT(Player)
