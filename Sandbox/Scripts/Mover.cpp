#include <ScriptAPI/Script.h>

using namespace TNgine;

// Moves a kinematic rigidbody back and forth along Direction: a platform or a pusher. Kinematic
// bodies follow their velocity, push dynamic bodies away and are never pushed back.
class Mover : public Script
{
public:
	glm::vec3 Direction = { 1.0f, 0.0f, 0.0f };
	float Distance = 4.0f;
	float Speed = 2.0f;

	void OnCreate() override { m_Start = Transform().Position; }

	void OnUpdate(float /*dt*/) override
	{
		auto* body = TryGet<RigidbodyComponent>();
		if (!body) return;
		const glm::vec3 direction = glm::length(Direction) > 0.0f ? glm::normalize(Direction) : glm::vec3(1.0f, 0.0f, 0.0f);
		const float along = glm::dot(Transform().Position - m_Start, direction);
		if (along > Distance) m_Sign = -1.0f;
		else if (along < 0.0f) m_Sign = 1.0f;
		body->Velocity = direction * (Speed * m_Sign);
	}

	void OnSaveState(ScriptState& state) override
	{
		state.SetVec3("start", m_Start);
		state.SetFloat("sign", m_Sign);
	}

	void OnHotReload(const ScriptState& state) override
	{
		m_Start = state.GetVec3("start", Transform().Position);
		m_Sign = state.GetFloat("sign", 1.0f);
	}

private:
	glm::vec3 m_Start = glm::vec3(0.0f);
	float m_Sign = 1.0f;
};

TNGINE_SCRIPT(Mover)
