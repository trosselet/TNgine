#ifndef AUDIO_MIXER_H__INCLUDED
#define AUDIO_MIXER_H__INCLUDED

#include <array>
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
		float LowPass = 22000.0f;     // Hz: highs above it are cut (muffled: behind a wall, under water); 20000 and up: off
		float Reverb = 0.0f;          // how much goes to the room's echo, 0..1
		float HighPass = 10.0f;       // Hz: lows below it are cut (thin: a radio, a telephone); 20 and down: off
		float Echo = 0.0f;            // how much goes to the echo (repeats: a canyon, a big hall), 0..1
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
		void SetLowPass(AudioVoiceId voice, float hertz);
		void SetReverbSend(AudioVoiceId voice, float amount);
		void SetHighPass(AudioVoiceId voice, float hertz);
		void SetEchoSend(AudioVoiceId voice, float amount);
		// The echo the voices' echo sends go to: seconds between repeats, and how much each repeat keeps (0..0.95).
		void SetEcho(float delay, float feedback);
		// The whole mix: lows (under ~250 Hz), mids and highs (over ~4 kHz), in decibels (0: as it is).
		void SetEqualizer(float low, float mid, float high);
		// The room every voice's reverb send goes to: size 0..1 (a small room .. a cave), damping
		// 0..1 (bright, hard walls .. dull, soft ones).
		void SetReverb(float roomSize, float damping);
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
			float Low[2][2] = {};       // low-pass state: two one-pole stages per channel
			float High[2][2] = {};      // high-pass state (the lows, taken away)
			// Streamed clips: the frames decoded ahead of the cursor.
			std::unique_ptr<AudioDecoder> Decoder;
			std::vector<float> Window;
			double WindowStart = 0.0;   // the frame Window starts at (it counts on through loops)
			bool Ended = false;
		};

		// Freeverb-like room: parallel feedback combs (damped) then allpasses, per channel.
		struct Reverb
		{
			struct Comb { std::vector<float> Buffer; size_t Index = 0; float Store = 0.0f; };
			struct Allpass { std::vector<float> Buffer; size_t Index = 0; };
			std::array<Comb, 4> Combs[2];
			std::array<Allpass, 2> Allpasses[2];
			uint32_t SampleRate = 0;
			void Prepare(uint32_t sampleRate);
			void Process(const float* input, float* left, float* right, size_t frames, float feedback, float damping);
			bool Silent = true;
		};

		// Streamed voices: decodes up to frame `through`. False: nothing more to play.
		static bool Stream(Voice& voice, size_t through);

		mutable std::mutex m_Mutex;
		std::vector<Voice> m_Voices;
		AudioVoiceId m_NextId = 1;
		glm::vec3 m_ListenerPosition = glm::vec3(0.0f);
		glm::vec3 m_ListenerRight = glm::vec3(1.0f, 0.0f, 0.0f);
		float m_MasterVolume = 1.0f;
		bool m_Paused = false;
		float m_RoomSize = 0.6f;
		float m_RoomDamping = 0.4f;
		Reverb m_Reverb;
		// Echo: a delay line per channel.
		std::vector<float> m_EchoLine[2];
		size_t m_EchoIndex = 0;
		float m_EchoDelay = 0.35f, m_EchoFeedback = 0.35f;
		bool m_EchoSilent = true;
		std::vector<float> m_EchoSend;
		// Equaliser: gains, and the two filters that split the bands.
		float m_EqGains[3] = { 1.0f, 1.0f, 1.0f };
		float m_EqState[2][2] = {};
		std::vector<float> m_Send, m_WetLeft, m_WetRight;
	};
}

#endif // !AUDIO_MIXER_H__INCLUDED
