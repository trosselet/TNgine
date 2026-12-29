#include "Practice.h"

#include <format>

namespace Strates
{
	void Practice::Take(const glm::ivec3& at, const Item* with, float harm)
	{
		if (at != m_At || with != m_With || m_Quiet > kPause || m_Blows == 0)
		{
			m_At = at;
			m_With = with;
			m_Blows = 0;
			m_Total = m_Lasted = 0.0f;
		}
		else m_Lasted += m_Quiet;
		++m_Blows;
		m_Last = harm;
		m_Total += harm;
		m_Quiet = 0.0f;
	}

	// The last blow opens a time that is not over: it does not count.
	float Practice::PerSecond() const { return m_Lasted > 0.0f ? (m_Total - m_Last) / m_Lasted : 0.0f; }

	std::string Practice::Told(const glm::ivec3& at) const
	{
		if (m_Blows == 0 || at != m_At) return "Strike it to try a weapon. Crouch to take it down";
		std::string text = std::format("{:.1f} damage", m_Last);
		if (const float each = PerSecond(); each > 0.0f) text += std::format(", {:.1f} a second", each);
		return text;
	}
}
