#ifndef AUDIO_MIXER_H__INCLUDED
#define AUDIO_MIXER_H__INCLUDED

#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include <glm/glm.hpp>

#include "AudioClip.h"

namespace TNgine
{
	using AudioVoiceId = uint32_t;   // 0: none

	struct AudioPlayParams
	{
		float Volume = 1.0f;
		float Pitch = 1.0f;           // playback speed (2: an octave up)
		bool Loop = false;
		bool Spatial = false;         // 3D: attenuated with distance, panned around the listener
		glm::vec3 Position = glm::vec3(0.0f);
		float MinDistance = 1.0f;     // full volume closer than this
		float MaxDistance = 30.0f;    // silent beyond this
	};

	// Software mixer: any number of voices, resampled to the output rate, mixed to stereo float.
	// Thread safe: the game thread starts and moves voices, the audio thread calls Mix().
	class AudioMixer
	{
	public:
		AudioVoiceId Play(std::shared_ptr<const AudioClip> clip, const AudioPlayParams& params);
		void Stop(AudioVoiceId voice);
		void StopAll();
		bool IsPlaying(AudioVoiceId voice) const;
		size_t GetVoiceCount() const;

		void SetVolume(AudioVoiceId voice, float volume);
		void SetPitch(AudioVoiceId voice, float pitch);
		void SetPosition(AudioVoiceId voice, const glm::vec3& position);
		void SetListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up);
		void SetMasterVolume(float volume);
		// Paused: Mix() outputs silence and every voice keeps its place (the game is paused).
		void SetPaused(bool paused);
		float GetMasterVolume() const;

		// Adds the voices into `out` (frames * channels floats, cleared first), at `sampleRate`.
		// channels: 1 or 2 (more: the first two get the mix, the others silence).
		void Mix(float* out, size_t frames, uint32_t channels, uint32_t sampleRate);

		// Left / right gains of a spatial voice for a listener (exposed for tests and tools).
		static void SpatialGains(const glm::vec3& source, const glm::vec3& listener, const glm::vec3& right, float minDistance, float maxDistance,
			float& left, float& rightGain);

	private:
		struct Voice
		{
			AudioVoiceId Id = 0;
			std::shared_ptr<const AudioClip> Clip;
			AudioPlayParams Params;
			double Cursor = 0.0;        // in clip frames
			float GainLeft = -1.0f;     // last block's gains (smoothed: no clicks); < 0: not started
			float GainRight = -1.0f;
		};

		mutable std::mutex m_Mutex;
		std::vector<Voice> m_Voices;
		AudioVoiceId m_NextId = 1;
		glm::vec3 m_ListenerPosition = glm::vec3(0.0f);
		glm::vec3 m_ListenerRight = glm::vec3(1.0f, 0.0f, 0.0f);
		float m_MasterVolume = 1.0f;
		bool m_Paused = false;
	};
}

#endif // !AUDIO_MIXER_H__INCLUDED
