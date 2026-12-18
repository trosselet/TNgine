#include "AudioClip.h"

#include <algorithm>
#include <cstring>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include <stb_vorbis.c>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
#undef L
#undef C
#undef R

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

	namespace
	{
		// Mono or stereo out of any number of channels (surround: even channels left, odd right).
		void Fold(const float* in, int channels, float* out, uint32_t outChannels)
		{
			if (channels <= 2)
			{
				for (uint32_t c = 0; c < outChannels; ++c) out[c] = in[c];
				return;
			}
			float left = 0.0f, right = 0.0f;
			for (int c = 0; c < channels; ++c) (c % 2 == 0 ? left : right) += in[c];
			out[0] = left * 2.0f / static_cast<float>(channels);
			out[1] = right * 2.0f / static_cast<float>(channels);
		}

		class VorbisDecoder : public AudioDecoder
		{
		public:
			VorbisDecoder(std::shared_ptr<const std::vector<uint8_t>> bytes, uint32_t outChannels) : m_Bytes(std::move(bytes)), m_OutChannels(outChannels)
			{
				int error = 0;
				m_Vorbis = stb_vorbis_open_memory(m_Bytes->data(), static_cast<int>(m_Bytes->size()), &error, nullptr);
				if (m_Vorbis) m_Channels = stb_vorbis_get_info(m_Vorbis).channels;
			}
			~VorbisDecoder() override { if (m_Vorbis) stb_vorbis_close(m_Vorbis); }

			size_t Read(float* out, size_t frames) override
			{
				if (!m_Vorbis || m_Channels <= 0) return 0;
				size_t done = 0;
				m_Scratch.resize(1024 * static_cast<size_t>(m_Channels));
				while (done < frames)
				{
					const int wanted = static_cast<int>(std::min<size_t>(frames - done, 1024));
					const int got = stb_vorbis_get_samples_float_interleaved(m_Vorbis, m_Channels, m_Scratch.data(), wanted * m_Channels);
					if (got <= 0) break;
					for (int f = 0; f < got; ++f) Fold(&m_Scratch[static_cast<size_t>(f) * m_Channels], m_Channels, out + (done + f) * m_OutChannels, m_OutChannels);
					done += static_cast<size_t>(got);
				}
				return done;
			}
			bool Rewind() override { return m_Vorbis && stb_vorbis_seek_start(m_Vorbis) != 0; }
			bool IsOpen() const { return m_Vorbis != nullptr; }

		private:
			std::shared_ptr<const std::vector<uint8_t>> m_Bytes;
			stb_vorbis* m_Vorbis = nullptr;
			int m_Channels = 0;
			uint32_t m_OutChannels = 1;
			std::vector<float> m_Scratch;
		};
	}

	bool AudioClip::LoadOgg(std::shared_ptr<const std::vector<uint8_t>> bytes, AudioClip& out, std::string* error, float streamAfter)
	{
		auto fail = [&](const char* reason) { if (error) *error = reason; return false; };
		if (!bytes || bytes->size() < 4 || std::memcmp(bytes->data(), "OggS", 4) != 0 || bytes->size() > size_t(INT32_MAX)) return fail("not an Ogg file");
		int code = 0;
		stb_vorbis* vorbis = stb_vorbis_open_memory(bytes->data(), static_cast<int>(bytes->size()), &code, nullptr);
		if (!vorbis) return fail("not Ogg Vorbis, or damaged");
		const stb_vorbis_info info = stb_vorbis_get_info(vorbis);
		const unsigned int frames = stb_vorbis_stream_length_in_samples(vorbis);
		stb_vorbis_close(vorbis);
		if (info.channels <= 0 || info.sample_rate == 0) return fail("no channels");
		out.SampleRate = info.sample_rate;
		out.Channels = info.channels >= 2 ? 2 : 1;
		out.Samples.clear();
		out.OpenStream = nullptr;
		out.StreamFrames = 0;

		const uint32_t channels = out.Channels;
		auto open = [bytes, channels]() -> std::unique_ptr<AudioDecoder>
		{
			auto decoder = std::make_unique<VorbisDecoder>(bytes, channels);
			if (!decoder->IsOpen()) return nullptr;
			return decoder;
		};
		if (frames > 0 && static_cast<float>(frames) / static_cast<float>(info.sample_rate) > streamAfter)
		{
			out.OpenStream = open;
			out.StreamFrames = frames;
			return true;
		}
		// Short: decoded now (its length read as it comes, the header may not say).
		std::unique_ptr<AudioDecoder> decoder = open();
		if (!decoder) return fail("cannot decode it");
		std::vector<float> block(4096 * size_t(channels));
		for (;;)
		{
			const size_t got = decoder->Read(block.data(), 4096);
			if (got == 0) break;
			out.Samples.insert(out.Samples.end(), block.begin(), block.begin() + static_cast<std::ptrdiff_t>(got * channels));
			if (out.Samples.size() > size_t(info.sample_rate) * channels * 60 * 60) break;   // (a damaged file that never ends)
		}
		if (out.Samples.empty()) return fail("no sound in it");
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
