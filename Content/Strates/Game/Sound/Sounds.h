#pragma once

#include <vector>

#include <Game/Blocks/Block.h>

namespace Strates
{
	enum class Sound : std::uint8_t
	{
		StepRock, StepFibre, StepEarth, BreakRock, BreakFibre, BreakEarth,
		Build, Strike, Hurt, Splash, Eat, Throw, Shatter, Bell, Slam, Rise, Note,
		Wind, Rain,   // these two are loops
		Count
	};
	inline constexpr std::size_t kSounds = std::size_t(Sound::Count);

	Sound StepOn(Matter matter);
	Sound BreakOf(Matter matter);

	// Every sound of Strates is computed, none is a file: mono samples, -1..1.
	std::vector<float> MakeSound(Sound sound, int rate);

	// What is heard. The executable gives the one that uses the engine's mixer.
	class ISounds
	{
	public:
		virtual ~ISounds() = default;
		virtual void Play(Sound sound, const glm::vec3& at, float volume = 1.0f, float pitch = 1.0f) = 0;
		// Not from a place: the interface, the music.
		virtual void PlayHere(Sound sound, float volume = 1.0f, float pitch = 1.0f) = 0;
		// How loud the loops are this frame; `muffled`: under water or rock, 0..1.
		virtual void Around(float wind, float rain, float muffled) = 0;
	};
}
