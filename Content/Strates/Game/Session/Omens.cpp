#include "Omens.h"

#include <Game/Base/Noise.h>
#include <Game/Render/IVoxelRenderer.h>

namespace Strates
{
	Omen Omens::Of(int day) const
	{
		if (m_Forced != Omen::None) return m_Forced;
		if (day < 3) return Omen::None;   // the first nights are hard enough
		// One of each in every five nights, never on the same one.
		const int five = day / 5, first = int(HashCell(five, 11, 0, m_Seed) % 5u), second = (first + 1 + int(HashCell(five, 12, 0, m_Seed) % 4u)) % 5;
		return day % 5 == first ? Omen::Restless : day % 5 == second ? Omen::Starfall : Omen::None;
	}

	void Omens::Light(Omen omen, FrameView& view)
	{
		if (omen == Omen::Restless)
		{
			view.Horizon = glm::mix(view.Horizon, glm::vec3(0.34f, 0.07f, 0.08f), 0.8f * view.Night);
			view.Zenith = glm::mix(view.Zenith, glm::vec3(0.07f, 0.01f, 0.04f), 0.8f * view.Night);
			view.SkyLight += glm::vec3(0.075f, 0.012f, 0.020f) * view.Night;
		}
		else if (omen == Omen::Starfall)
		{
			view.Horizon = glm::mix(view.Horizon, glm::vec3(0.12f, 0.16f, 0.34f), 0.8f * view.Night);
			view.Zenith = glm::mix(view.Zenith, glm::vec3(0.03f, 0.03f, 0.12f), 0.8f * view.Night);
			view.SkyLight += glm::vec3(0.030f, 0.045f, 0.085f) * view.Night;
		}
	}
}
