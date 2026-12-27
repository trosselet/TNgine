#pragma once

#include <Game/Render/IVoxelRenderer.h>

namespace Strates
{
	// The time of day, and the light and colours that go with it.
	class DayCycle
	{
	public:
		static constexpr float kDayLength = 1200.0f;   // seconds

		float Time = 0.30f;   // 0 midnight, 0.25 sunrise, 0.5 noon, 0.75 sunset
		int Day = 1;

		void Advance(float dt);
		void Light(FrameView& view) const;
		float Night() const;   // 0 day .. 1 night
		std::string Clock() const;   // "14:20"
	};
}
