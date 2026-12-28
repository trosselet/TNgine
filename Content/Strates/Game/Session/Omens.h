#pragma once

#include <cstdint>

namespace Strates
{
	struct FrameView;

	// Some nights are not like the others.
	enum class Omen : std::uint8_t { None, Restless, Starfall };   // creatures come in numbers; stars fall

	// Which night is which only depends on the seed and the date: nothing of it is saved.
	class Omens
	{
	public:
		explicit Omens(std::uint32_t seed = 0, Omen forced = Omen::None) : m_Seed(seed), m_Forced(forced) {}

		// Of the night that begins that day, or that ends the next one.
		Omen Of(int day) const;
		Omen Now(int day, float time) const { return time > kFrom ? Of(day) : time < kTo ? Of(day - 1) : Omen::None; }
		// In the evening, the one to come.
		Omen Coming(int day, float time) const { return time > 0.70f && time <= kFrom ? Of(day) : Omen::None; }
		static const char* Name(Omen omen) { return omen == Omen::Restless ? "Restless Night" : omen == Omen::Starfall ? "Night of Falling Stars" : ""; }
		// What it does to the sky.
		static void Light(Omen omen, FrameView& view);

	private:
		static constexpr float kFrom = 0.79f, kTo = 0.22f;
		std::uint32_t m_Seed;
		Omen m_Forced;
	};
}
