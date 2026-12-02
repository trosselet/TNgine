#include <ScriptAPI/Script.h>

using namespace TNgine;

// Throws a Projectile Movement again from where it started, a moment after it stopped (or after
// a while in the air): bouncing balls and arrows that keep going in a demo.
class Relauncher : public Script
{
public:
	float Delay = 1.5f;       // seconds after it stopped
	float MaxFlight = 8.0f;   // seconds in the air before it is thrown again anyway

	void OnCreate() override
	{
		m_Start = Transform();
	}

	void OnUpdate(float dt) override
	{
		auto* projectile = TryGet<ProjectileMovementComponent>();
		if (!projectile) return;
		m_Timer += dt;
		if ((projectile->Stopped && m_Timer > Delay + m_StoppedAt) || m_Timer > MaxFlight)
		{
			Transform() = m_Start;
			projectile->Launch(Transform().Forward() * projectile->InitialSpeed);
			projectile->HitCount = 0;
			if (auto* trail = TryGet<TrailComponent>()) trail->Points.clear();
			m_Timer = 0.0f;
			m_StoppedAt = 1e9f;
		}
		else if (projectile->Stopped && m_StoppedAt > 1e8f)
		{
			m_StoppedAt = m_Timer;
		}
		if (!projectile->Stopped) m_StoppedAt = 1e9f;
	}

private:
	TransformComponent m_Start;
	float m_Timer = 0.0f;
	float m_StoppedAt = 1e9f;
};

TNGINE_SCRIPT(Relauncher)
