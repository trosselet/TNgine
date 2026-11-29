#include <ScriptAPI/Script.h>

using namespace TNgine;

// Falls, bounces a few times, then removes itself.
class Falling : public Script
{
public:
	float Gravity = -14.0f;
	float Bounciness = 0.45f;
	float Lifetime = 6.0f;

	void OnFields(ScriptFields& fields) override
	{
		fields.Float("Gravity", Gravity, -40.0f, 0.0f);
		fields.Float("Bounciness", Bounciness, 0.0f, 1.0f);
		fields.Float("Lifetime", Lifetime, 0.5f, 30.0f);
	}

	void OnUpdate(float dt) override
	{
		TransformComponent& t = Transform();
		const float floor = t.Scale.y * 0.5f;

		m_Velocity += Gravity * dt;
		t.Position.y += m_Velocity * dt;
		if (t.Position.y < floor)
		{
			t.Position.y = floor;
			m_Velocity = -m_Velocity * Bounciness;
		}

		t.Rotation.y += dt * 1.5f;

		m_Age += dt;
		if (m_Age >= Lifetime)
		{
			Destroy(Self());
		}
	}

	void OnSaveState(ScriptState& state) override
	{
		state.SetFloat("velocity", m_Velocity);
		state.SetFloat("age", m_Age);
	}

	void OnHotReload(const ScriptState& state) override
	{
		m_Velocity = state.GetFloat("velocity");
		m_Age = state.GetFloat("age");
	}

private:
	float m_Velocity = 0.0f;
	float m_Age = 0.0f;
};

TNGINE_SCRIPT(Falling)
