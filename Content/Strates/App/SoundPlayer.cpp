#include "SoundPlayer.h"

using namespace TNgine;

namespace Strates
{
	SoundPlayer::SoundPlayer(AudioEngine& audio) : m_Audio(audio)
	{
		constexpr int kRate = 32000;
		for (std::size_t i = 0; i < kSounds; ++i)
		{
			auto clip = std::make_shared<AudioClip>();
			clip->Name = "strates " + std::to_string(i);
			clip->SampleRate = kRate;
			clip->Samples = MakeSound(static_cast<Sound>(i), kRate);
			m_Clips[i] = std::move(clip);
		}
	}

	SoundPlayer::~SoundPlayer()
	{
		m_Audio.GetMixer().Stop(m_Wind);
		m_Audio.GetMixer().Stop(m_Rain);
	}

	void SoundPlayer::Play(Sound sound, const glm::vec3& at, float volume, float pitch)
	{
		AudioPlayParams params;
		params.Volume = volume;
		params.Pitch = pitch;
		params.Spatial = true;
		params.Position = at;
		params.MinDistance = 2.0f;
		params.MaxDistance = 40.0f;
		params.LowPass = 22000.0f + (900.0f - 22000.0f) * m_Muffled;
		params.Reverb = 0.12f;
		m_Audio.Play(m_Clips[std::size_t(sound)], params);
	}

	void SoundPlayer::PlayHere(Sound sound, float volume, float pitch)
	{
		AudioPlayParams params;
		params.Volume = volume;
		params.Pitch = pitch;
		params.Reverb = sound == Sound::Note ? 0.45f : 0.1f;
		m_Audio.Play(m_Clips[std::size_t(sound)], params);
	}

	void SoundPlayer::Around(float wind, float rain, float muffled)
	{
		m_Muffled = muffled;
		AudioMixer& mixer = m_Audio.GetMixer();
		// Started here, and again if the engine stopped every sound (a scene that starts).
		const auto keep = [&](AudioVoiceId& voice, Sound sound)
		{
			if (voice != 0 && mixer.IsPlaying(voice)) return;
			AudioPlayParams loop;
			loop.Loop = true;
			loop.Volume = 0.0f;
			voice = m_Audio.Play(m_Clips[std::size_t(sound)], loop);
		};
		keep(m_Wind, Sound::Wind);
		keep(m_Rain, Sound::Rain);
		mixer.SetVolume(m_Wind, wind);
		mixer.SetVolume(m_Rain, rain);
		const float highs = 20000.0f + (500.0f - 20000.0f) * muffled;
		mixer.SetLowPass(m_Rain, highs);
	}
}
