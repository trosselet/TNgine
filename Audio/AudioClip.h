#ifndef AUDIO_CLIP_H__INCLUDED
#define AUDIO_CLIP_H__INCLUDED

#include <cstdint>
#include <string>
#include <vector>

namespace TNgine
{
	// A decoded sound: float samples in [-1, 1], interleaved, mono or stereo.
	struct AudioClip
	{
		std::string Name;
		uint32_t SampleRate = 48000;
		uint32_t Channels = 1;          // 1 or 2 (more are mixed down to stereo)
		std::vector<float> Samples;     // frames * channels

		size_t GetFrameCount() const { return Channels ? Samples.size() / Channels : 0; }
		float GetDuration() const { return SampleRate ? static_cast<float>(GetFrameCount()) / static_cast<float>(SampleRate) : 0.0f; }

		// RIFF / WAVE: PCM 8, 16, 24, 32 bits or 32-bit float, any rate, any channel count.
		static bool LoadWav(const std::vector<uint8_t>& bytes, AudioClip& out, std::string* error = nullptr);
		// A 16-bit PCM WAV file (tools, tests).
		static std::vector<uint8_t> SaveWav(const AudioClip& clip);
	};
}

#endif // !AUDIO_CLIP_H__INCLUDED
