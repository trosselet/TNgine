#include <cmath>

#include <ScriptAPI/Script.h>

using namespace TNgine;

// Floats up and down around its starting height.
class Bob : public Script
{
public:
	float Amplitude = 0.5f;
	float Frequency = 2.0f;

	void OnFields(ScriptFields& fields) override
	{
		fields.Float("Amplitude", Amplitude, 0.0f, 3.0f);
		fields.Float("Frequency", Frequency, 0.0f, 10.0f);
	}

	void OnCreate() override
	{
		m_BaseY = Transform().Position.y;
	}

	void OnUpdate(float /*dt*/) override
	{
		Transform().Position.y = m_BaseY + std::sin(Time() * Frequency) * Amplitude;
	}

	// Keep the original height across hot reloads (the current one is mid-animation).
	void OnSaveState(ScriptState& state) override { state.SetFloat("baseY", m_BaseY); }
	void OnHotReload(const ScriptState& state) override { m_BaseY = state.GetFloat("baseY", Transform().Position.y); }

private:
	float m_BaseY = 0.0f;
};

TNGINE_SCRIPT(Bob)
