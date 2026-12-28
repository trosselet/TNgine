#include "Vitals.h"

namespace Strates
{
	float Vitals::WarmthRate(const Surroundings& around)
	{
		if (around.InWater) return -1.1f;
		if (around.Lamp > 0.6f) return 2.2f;
		float rate = -0.05f - 0.16f * around.Night * (around.Sheltered ? 0.35f : 1.0f);
		if (around.Heat < -0.3f) rate -= 0.18f * (around.Sheltered ? 0.5f : 1.0f);
		if (around.Heat > 0.4f && around.Night < 0.3f) rate += 0.05f;   // warm countries by day cost nothing
		if (around.Heat > 0.95f) rate += 0.30f;   // the Kiln warms through
		if (!around.Sheltered) rate += around.Weather;
		return rate;
	}

	void Vitals::Update(const Surroundings& around, float dt)
	{
		float rate = WarmthRate(around);
		if (rate < 0.0f) rate *= 1.0f - Insulation;
		m_Warmth = glm::clamp(m_Warmth + rate * dt, 0.0f, kFull);
		m_Breath = glm::clamp(m_Breath + (around.HeadInWater ? -7.0f * (1.0f - Lungs) : 40.0f) * dt, 0.0f, kFull);
		float vigour = m_Warmth <= 0.0f ? -1.5f : m_Warmth > 35.0f ? 1.2f : 0.0f;
		if (m_Breath <= 0.0f) vigour = -9.0f;
		m_Vigour = glm::clamp(m_Vigour + vigour * dt, 0.0f, kFull);
		m_Hurting = glm::max(0.0f, m_Hurting - dt * 2.5f);
	}

	void Vitals::Hurt(float amount)
	{
		m_Vigour = glm::max(0.0f, m_Vigour - amount * (1.0f - Warding));
		m_Hurting = 1.0f;
	}

	void Vitals::Blow(const glm::vec3& from, float amount)
	{
		amount *= Fierce;
		const glm::vec2 to(from.x - Shield.At.x, from.z - Shield.At.z), ahead(Shield.Ahead.x, Shield.Ahead.z);
		if (Shield.Share > 0.0f && glm::length(to) > 0.05f && glm::length(ahead) > 0.01f && glm::dot(glm::normalize(to), glm::normalize(ahead)) > 0.25f)
		{
			m_Caught = { m_Caught.Harm + amount, from, m_Caught.Parried || Shield.Fresh };
			if (Shield.Fresh) return;
			amount *= 1.0f - Shield.Share;
		}
		Hurt(amount);
		if (amount > m_Push.Harm) m_Push = { amount, from };
	}

	void Vitals::Feed(float warmth, float vigour)
	{
		m_Warmth = glm::min(kFull, m_Warmth + warmth);
		m_Vigour = glm::min(kFull, m_Vigour + vigour);
	}

	void Vitals::Land(float speed)
	{
		constexpr float kSafe = 14.0f;   // about three and a half blocks
		if (speed > kSafe) Hurt((speed - kSafe) * 7.0f * (1.0f - Ballast));
	}
}
