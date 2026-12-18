#ifndef AUDIO_CLIP_H__INCLUDED
#define AUDIO_CLIP_H__INCLUDED

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace TNgine
{
	// Reads a sound as it plays (AudioClip::OpenStream): float samples, interleaved.
	class AudioDecoder
	{
	public:
		virtual ~AudioDecoder() = default;
		// Up to `frames` frames into `out`; fewer at the end of the sound.
		virtual size_t Read(float* out, size_t frames) = 0;
		virtual bool Rewind() = 0;
	};

	// A sound: float samples in [-1, 1], interleaved, mono or stereo. Decoded at once, or (long music)
	// decoded while it plays: then only the compressed file is in memory.
	struct AudioClip
	{
		std::string Name;
		uint32_t SampleRate = 48000;
		uint32_t Channels = 1;          // 1 or 2 (more are mixed down to stereo)
		std::vector<float> Samples;     // frames * channels

		std::function<std::unique_ptr<AudioDecoder>()> OpenStream;   // set: a streamed clip (Samples empty)
		size_t StreamFrames = 0;

		bool IsStreamed() const { return static_cast<bool>(OpenStream); }
		size_t GetFrameCount() const { return IsStreamed() ? StreamFrames : Channels ? Samples.size() / Channels : 0; }
		float GetDuration() const { return SampleRate ? static_cast<float>(GetFrameCount()) / static_cast<float>(SampleRate) : 0.0f; }

		// RIFF / WAVE: PCM 8, 16, 24, 32 bits or 32-bit float, any rate, any channel count.
		static bool LoadWav(const std::vector<uint8_t>& bytes, AudioClip& out, std::string* error = nullptr);
		// Ogg Vorbis (stb_vorbis). Longer than `streamAfter` seconds: streamed.
		static bool LoadOgg(std::shared_ptr<const std::vector<uint8_t>> bytes, AudioClip& out, std::string* error = nullptr, float streamAfter = 20.0f);
		// A 16-bit PCM WAV file (tools, tests).
		static std::vector<uint8_t> SaveWav(const AudioClip& clip);
	};
}

#endif // !AUDIO_CLIP_H__INCLUDED
