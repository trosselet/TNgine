#include "DayCycle.h"

#include <cmath>
#include <cstdio>

namespace Strates
{
	void DayCycle::Advance(float dt)
	{
		Time += dt / kDayLength;
		if (Time >= 1.0f) { Time -= 1.0f; ++Day; }
	}

	void DayCycle::Light(FrameView& view) const
	{
		const float angle = (Time - 0.25f) * 6.2831853f;
		view.SunDirection = glm::normalize(glm::vec3(std::cos(angle), std::sin(angle), 0.35f));
		const float height = view.SunDirection.y;
		const float day = glm::smoothstep(-0.10f, 0.25f, height);
		const float dusk = glm::smoothstep(-0.22f, 0.02f, height) * (1.0f - glm::smoothstep(0.05f, 0.42f, height));

		// Warm peach mornings, plum nights: the palette of the rocks.
		view.SunLight = glm::mix(glm::vec3(0.0f), glm::mix(glm::vec3(1.0f, 0.52f, 0.30f), glm::vec3(1.0f, 0.93f, 0.80f), glm::smoothstep(0.05f, 0.5f, height)), day) * 0.85f;
		view.SkyLight = glm::mix(glm::vec3(0.050f, 0.050f, 0.105f), glm::vec3(0.52f, 0.58f, 0.68f), day);
		view.Zenith = glm::mix(glm::vec3(0.006f, 0.006f, 0.024f), glm::vec3(0.10f, 0.32f, 0.52f), day);
		view.Horizon = glm::mix(glm::vec3(0.030f, 0.022f, 0.062f), glm::vec3(0.62f, 0.76f, 0.76f), day);
		view.Horizon = glm::mix(view.Horizon, glm::vec3(0.90f, 0.40f, 0.26f), dusk * 0.75f);
		view.Zenith = glm::mix(view.Zenith, glm::vec3(0.18f, 0.12f, 0.30f), dusk * 0.5f);
		view.Night = 1.0f - day;
	}

	float DayCycle::Night() const
	{
		FrameView view;
		Light(view);
		return view.Night;
	}

	std::string DayCycle::Clock() const
	{
		const int minutes = int(Time * 1440.0f);
		char text[16];
		std::snprintf(text, sizeof(text), "%02d:%02d", minutes / 60 % 24, minutes % 60);
		return text;
	}
}
