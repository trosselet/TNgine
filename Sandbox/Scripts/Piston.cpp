#include <ScriptAPI/Script.h>

using namespace TNgine;

// Drives a motorized Slider joint back and forth between its limits: a lift, a piston, a
// sliding wall. The physics moves the body (it pushes what stands on it, and it can be blocked).
class Piston : public Script
{
public:
	float Speed = 1.0f;     // metres per second
	float Pause = 1.0f;     // seconds at each end

	void OnUpdate(float dt) override
	{
		auto* joint = TryGet<JointComponent>();
		if (!joint || joint->Type != JointComponent::Kind::Slider) return;
		joint->UseMotor = true;
		const float lower = std::min(joint->LowerDistance, joint->UpperDistance);
		const float upper = std::max(joint->LowerDistance, joint->UpperDistance);
		const bool atEnd = m_Sign > 0.0f ? joint->Position >= upper - 0.02f : joint->Position <= lower + 0.02f;
		if (atEnd)
		{
			m_Wait += dt;
			if (m_Wait >= Pause)
			{
				m_Sign = -m_Sign;
				m_Wait = 0.0f;
			}
		}
		joint->MotorSpeed = atEnd ? 0.0f : Speed * m_Sign;
	}

	void OnSaveState(ScriptState& state) override
	{
		state.SetFloat("sign", m_Sign);
		state.SetFloat("wait", m_Wait);
	}

	void OnHotReload(const ScriptState& state) override
	{
		m_Sign = state.GetFloat("sign", 1.0f);
		m_Wait = state.GetFloat("wait", 0.0f);
	}

private:
	float m_Sign = 1.0f;
	float m_Wait = 0.0f;
};

TNGINE_SCRIPT(Piston)
