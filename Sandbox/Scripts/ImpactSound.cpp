#include <algorithm>

#include <ScriptAPI/Script.h>

using namespace TNgine;

// Plays the entity's Audio Source clip at each collision, louder for harder hits.
// Put it next to an Audio Source (Play on start off) and a Rigidbody.
class ImpactSound : public Script
{
public:
	float MinSpeed = 0.6f;       // gentler contacts are silent
	float FullSpeed = 7.0f;      // full volume from this speed
	float Cooldown = 0.08f;      // seconds between two sounds

	void OnCollisionEnter(Entity /*other*/) override
	{
		const auto* source = TryGet<AudioSourceComponent>();
		const auto* body = TryGet<RigidbodyComponent>();
		if (!source || source->Clip.empty() || Time() - m_Last < Cooldown) return;
		// The speed it had just before the hit is gone after the solver: use the larger of now and last frame.
		const float speed = std::max(body ? glm::length(body->Velocity) : FullSpeed, m_LastSpeed);
		if (speed < MinSpeed) return;
		const float strength = std::clamp(speed / FullSpeed, 0.1f, 1.0f);
		PlaySoundAt(source->Clip, GetScene().GetWorldPosition(Self()), source->Volume * strength);
		m_Last = Time();
	}

	void OnUpdate(float /*dt*/) override
	{
		if (const auto* body = TryGet<RigidbodyComponent>()) m_LastSpeed = glm::length(body->Velocity);
	}

private:
	float m_Last = -1.0f;
	float m_LastSpeed = 0.0f;
};

TNGINE_SCRIPT(ImpactSound)
