#include "AudioClip.h"

#include <algorithm>
#include <cstring>

namespace TNgine
{
	namespace
	{
		uint32_t Read32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
		uint16_t Read16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
		void Write32(std::vector<uint8_t>& out, uint32_t v) { for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>(v >> (8 * i))); }
		void Write16(std::vector<uint8_t>& out, uint16_t v) { out.push_back(static_cast<uint8_t>(v)); out.push_back(static_cast<uint8_t>(v >> 8)); }
	}

	bool AudioClip::LoadWav(const std::vector<uint8_t>& bytes, AudioClip& out, std::string* error)
	{
		auto fail = [&](const char* reason) { if (error) *error = reason; return false; };
		if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) return fail("not a WAV file");

		uint16_t format = 0, channels = 0, bits = 0;
		uint32_t rate = 0;
		const uint8_t* data = nullptr;
		size_t dataSize = 0;
		size_t at = 12;
		while (at + 8 <= bytes.size())
		{
			const uint8_t* chunk = bytes.data() + at;
			const uint32_t size = Read32(chunk + 4);
			const size_t available = std::min<size_t>(size, bytes.size() - at - 8);
			if (std::memcmp(chunk, "fmt ", 4) == 0 && available >= 16)
			{
				format = Read16(chunk + 8);
				channels = Read16(chunk + 10);
				rate = Read32(chunk + 12);
				bits = Read16(chunk + 22);
				if (format == 0xFFFE && available >= 26) format = Read16(chunk + 32);   // WAVE_FORMAT_EXTENSIBLE: the sub-format
			}
			else if (std::memcmp(chunk, "data", 4) == 0)
			{
				data = chunk + 8;
				dataSize = available;
			}
			at += 8 + size + (size & 1);   // chunks are word aligned
		}
		if (!data || channels == 0 || rate == 0) return fail("missing fmt or data chunk");
		const bool isFloat = format == 3;
		if (format != 1 && !isFloat) return fail("compressed WAV formats are not supported (PCM or float only)");
		if (isFloat ? bits != 32 : (bits != 8 && bits != 16 && bits != 24 && bits != 32)) return fail("unsupported bits per sample");

		const size_t bytesPerSample = bits / 8;
		const size_t frames = dataSize / (bytesPerSample * channels);
		const uint32_t outChannels = channels >= 2 ? 2 : 1;
		out.SampleRate = rate;
		out.Channels = outChannels;
		out.Samples.assign(frames * outChannels, 0.0f);

		auto sampleAt = [&](size_t index) -> float
		{
			const uint8_t* p = data + index * bytesPerSample;
			switch (bits)
			{
			case 8: return (static_cast<float>(p[0]) - 128.0f) / 128.0f;
			case 16: return static_cast<float>(static_cast<int16_t>(Read16(p))) / 32768.0f;
			case 24:
			{
				int32_t v = int32_t(p[0]) | (int32_t(p[1]) << 8) | (int32_t(p[2]) << 16);
				if (v & 0x800000) v |= ~0xFFFFFF;
				return static_cast<float>(v) / 8388608.0f;
			}
			default:
				if (isFloat)
				{
					float f;
					std::memcpy(&f, p, 4);
					return f;
				}
				return static_cast<float>(static_cast<int32_t>(Read32(p))) / 2147483648.0f;
			}
		};

		for (size_t f = 0; f < frames; ++f)
		{
			if (channels <= 2)
			{
				for (uint32_t c = 0; c < outChannels; ++c) out.Samples[f * outChannels + c] = sampleAt(f * channels + c);
			}
			else
			{
				// Surround: even channels left, odd channels right.
				float left = 0.0f, right = 0.0f;
				for (uint16_t c = 0; c < channels; ++c) (c % 2 == 0 ? left : right) += sampleAt(f * channels + c);
				const float scale = 2.0f / channels;
				out.Samples[f * 2] = left * scale;
				out.Samples[f * 2 + 1] = right * scale;
			}
		}
		return true;
	}

	std::vector<uint8_t> AudioClip::SaveWav(const AudioClip& clip)
	{
		std::vector<uint8_t> out;
		const uint32_t dataSize = static_cast<uint32_t>(clip.Samples.size() * 2);
		out.insert(out.end(), { 'R', 'I', 'F', 'F' });
		Write32(out, 36 + dataSize);
		out.insert(out.end(), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' });
		Write32(out, 16);
		Write16(out, 1);
		Write16(out, static_cast<uint16_t>(clip.Channels));
		Write32(out, clip.SampleRate);
		Write32(out, clip.SampleRate * clip.Channels * 2);
		Write16(out, static_cast<uint16_t>(clip.Channels * 2));
		Write16(out, 16);
		out.insert(out.end(), { 'd', 'a', 't', 'a' });
		Write32(out, dataSize);
		for (float s : clip.Samples)
		{
			const int v = static_cast<int>(std::clamp(s, -1.0f, 1.0f) * 32767.0f);
			Write16(out, static_cast<uint16_t>(static_cast<int16_t>(v)));
		}
		return out;
	}
}
