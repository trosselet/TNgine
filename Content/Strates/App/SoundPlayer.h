#pragma once

#include <array>

#include <Audio/AudioEngine.h>

#include <Game/Sound/Sounds.h>

namespace Strates
{
	// The sounds of the game through the engine's mixer. All of them are made at the start.
	class SoundPlayer final : public ISounds
	{
	public:
		explicit SoundPlayer(TNgine::AudioEngine& audio);
		~SoundPlayer() override;

		void Play(Sound sound, const glm::vec3& at, float volume, float pitch) override;
		void PlayHere(Sound sound, float volume, float pitch) override;
		void Around(float wind, float rain, float muffled) override;

	private:
		TNgine::AudioEngine& m_Audio;
		std::array<std::shared_ptr<const TNgine::AudioClip>, kSounds> m_Clips;
		TNgine::AudioVoiceId m_Wind = 0, m_Rain = 0;
		float m_Muffled = 0.0f;
	};
}
