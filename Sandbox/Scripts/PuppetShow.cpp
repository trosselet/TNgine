#include <ScriptAPI/Script.h>

#include <cmath>

using namespace TNgine;

// Drives an animated character: its "Speed" goes from standing to running and back (a blend tree
// follows it), it jumps now and then (a trigger its state machine waits for) and waves over whatever
// its legs do (a layer). On the model's root.
class PuppetShow : public Script
{
public:
	float TopSpeed = 4.0f;       // metres per second
	float Period = 12.0f;        // seconds to run and come back to a stop
	float JumpEvery = 5.0f;      // seconds (0: never)
	float WaveEvery = 7.0f;      // seconds (0: never)
	float WaveFor = 3.0f;
	float StepVolume = 0.12f;

	void OnUpdate(float dt) override
	{
		auto* animator = TryGet<AnimatorComponent>();
		if (!animator) return;
		m_Time += dt;
		if (Period > 0.0f) animator->SetFloat("Speed", TopSpeed * (0.5f - 0.5f * std::cos(m_Time / Period * 6.2831853f)));
		if (JumpEvery > 0.0f && std::floor(m_Time / JumpEvery) != std::floor((m_Time - dt) / JumpEvery)) animator->SetTrigger("Jump");
		if (WaveEvery <= 0.0f) return;
		const bool wave = std::fmod(m_Time, WaveEvery) > WaveEvery - WaveFor;
		if (wave == m_Waving) return;
		m_Waving = wave;
		if (wave) animator->PlayLayer("Arm"); else animator->StopLayer("Arm");
	}

	// The feet touch the ground in the walk and the run (the Animator's events).
	void OnAnimationEvent(const std::string& name) override
	{
		if (name == "Step") PlaySoundAt("Audio://knock.wav", GetScene().GetWorldPosition(Self()), StepVolume);
	}

	void OnSaveState(ScriptState& state) override { state.SetFloat("time", m_Time); }
	void OnHotReload(const ScriptState& state) override { m_Time = state.GetFloat("time", 0.0f); }

private:
	float m_Time = 0.0f;
	bool m_Waving = false;
};

TNGINE_SCRIPT(PuppetShow)
