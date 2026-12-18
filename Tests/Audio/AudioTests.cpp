#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>

#include <doctest/doctest.h>

#include <Audio/AudioEngine.h>

#include "TestHelpers.h"

using namespace TNgine;

namespace
{
	std::shared_ptr<AudioClip> Constant(float value, size_t frames, uint32_t channels = 1, uint32_t rate = 48000)
	{
		auto clip = std::make_shared<AudioClip>();
		clip->SampleRate = rate;
		clip->Channels = channels;
		clip->Samples.assign(frames * channels, value);
		return clip;
	}

	std::vector<uint8_t> Header(uint16_t format, uint16_t channels, uint32_t rate, uint16_t bits, const std::vector<uint8_t>& data)
	{
		std::vector<uint8_t> out = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0 };
		auto put16 = [&](uint16_t v) { out.push_back(uint8_t(v)); out.push_back(uint8_t(v >> 8)); };
		auto put32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) out.push_back(uint8_t(v >> (8 * i))); };
		put16(format); put16(channels); put32(rate); put32(rate * channels * bits / 8); put16(uint16_t(channels * bits / 8)); put16(bits);
		out.insert(out.end(), { 'd', 'a', 't', 'a' });
		put32(uint32_t(data.size()));
		out.insert(out.end(), data.begin(), data.end());
		return out;
	}
}

TEST_SUITE("Audio")
{
	TEST_CASE("WAV: 16-bit round trip, 8 / 24-bit and float, surround mixed down, errors")
	{
		AudioClip stereo;
		stereo.SampleRate = 22050;
		stereo.Channels = 2;
		stereo.Samples = { 0.5f, -0.5f, 0.25f, -1.0f, 0.0f, 1.0f };
		AudioClip loaded;
		REQUIRE(AudioClip::LoadWav(AudioClip::SaveWav(stereo), loaded));
		CHECK(loaded.SampleRate == 22050);
		CHECK(loaded.Channels == 2);
		REQUIRE(loaded.GetFrameCount() == 3);
		for (size_t i = 0; i < 6; ++i) CHECK(loaded.Samples[i] == doctest::Approx(stereo.Samples[i]).epsilon(0.001));
		CHECK(loaded.GetDuration() == doctest::Approx(3.0f / 22050.0f));

		AudioClip clip;
		REQUIRE(AudioClip::LoadWav(Header(1, 1, 8000, 8, { 128, 255, 0 }), clip));   // unsigned 8-bit
		CHECK(clip.Samples[0] == doctest::Approx(0.0f));
		CHECK(clip.Samples[1] == doctest::Approx(127.0f / 128.0f));
		CHECK(clip.Samples[2] == doctest::Approx(-1.0f));
		REQUIRE(AudioClip::LoadWav(Header(1, 1, 8000, 24, { 0x00, 0x00, 0x40, 0x00, 0x00, 0xC0 }), clip));   // +0.5, -0.5
		CHECK(clip.Samples[0] == doctest::Approx(0.5f));
		CHECK(clip.Samples[1] == doctest::Approx(-0.5f));
		const float f = 0.75f;
		std::vector<uint8_t> floatData(4);
		std::memcpy(floatData.data(), &f, 4);
		REQUIRE(AudioClip::LoadWav(Header(3, 1, 8000, 32, floatData), clip));
		CHECK(clip.Samples[0] == doctest::Approx(0.75f));

		// 4 channels (16-bit): 0.5 on the even ones, -0.5 on the odd ones -> stereo.
		std::vector<uint8_t> quad;
		for (int16_t v : { int16_t(16384), int16_t(-16384), int16_t(16384), int16_t(-16384) }) { quad.push_back(uint8_t(v)); quad.push_back(uint8_t(uint16_t(v) >> 8)); }
		REQUIRE(AudioClip::LoadWav(Header(1, 4, 8000, 16, quad), clip));
		CHECK(clip.Channels == 2);
		CHECK(clip.Samples[0] == doctest::Approx(0.5f));
		CHECK(clip.Samples[1] == doctest::Approx(-0.5f));

		std::string error;
		CHECK_FALSE(AudioClip::LoadWav({ 'n', 'o', 'p', 'e' }, clip, &error));
		CHECK_FALSE(error.empty());
		CHECK_FALSE(AudioClip::LoadWav(Header(2, 1, 8000, 4, { 0, 0 }), clip, &error));   // ADPCM
	}

	TEST_CASE("Mixer: volume, stereo, pitch, end of one-shots, loops, resampling, pause, master volume")
	{
		AudioMixer mixer;
		std::vector<float> out(64 * 2);

		const AudioVoiceId voice = mixer.Play(Constant(0.5f, 100), { .Volume = 0.5f });
		REQUIRE(voice != 0);
		mixer.Mix(out.data(), 64, 2, 48000);
		CHECK(out[0] == doctest::Approx(0.25f));
		CHECK(out[1] == doctest::Approx(0.25f));
		CHECK(mixer.IsPlaying(voice));
		mixer.Mix(out.data(), 64, 2, 48000);   // 36 frames left: the rest is silence, then it ends
		CHECK(out[35 * 2] == doctest::Approx(0.25f));
		CHECK(out[40 * 2] == doctest::Approx(0.0f));
		CHECK_FALSE(mixer.IsPlaying(voice));
		CHECK(mixer.GetVoiceCount() == 0);

		// A stereo clip keeps its sides; two voices add up.
		auto stereo = std::make_shared<AudioClip>();
		stereo->Channels = 2;
		stereo->Samples = std::vector<float>(200, 0.0f);
		for (size_t i = 0; i < 100; ++i) { stereo->Samples[i * 2] = 0.2f; stereo->Samples[i * 2 + 1] = -0.2f; }
		mixer.Play(stereo, {});
		mixer.Play(Constant(0.1f, 100), {});
		mixer.Mix(out.data(), 64, 2, 48000);
		CHECK(out[0] == doctest::Approx(0.3f));
		CHECK(out[1] == doctest::Approx(-0.1f));
		mixer.StopAll();
		CHECK(mixer.GetVoiceCount() == 0);

		// Pitch 2: twice as fast, done after 50 output frames.
		mixer.Play(Constant(0.5f, 100), { .Pitch = 2.0f });
		mixer.Mix(out.data(), 64, 2, 48000);
		CHECK(out[49 * 2] == doctest::Approx(0.5f));
		CHECK(out[51 * 2] == doctest::Approx(0.0f));
		CHECK(mixer.GetVoiceCount() == 0);

		// A 24 kHz clip at 48 kHz lasts twice as many frames; a loop never ends.
		mixer.Play(Constant(0.5f, 20, 1, 24000), {});
		mixer.Mix(out.data(), 64, 2, 48000);
		CHECK(out[38 * 2] == doctest::Approx(0.5f));
		CHECK(out[42 * 2] == doctest::Approx(0.0f));
		const AudioVoiceId loop = mixer.Play(Constant(0.5f, 10), { .Loop = true });
		for (int i = 0; i < 5; ++i) mixer.Mix(out.data(), 64, 2, 48000);
		CHECK(mixer.IsPlaying(loop));
		CHECK(out[63 * 2] == doctest::Approx(0.5f));

		// Paused: silence, and the voice stays; master volume scales everything.
		mixer.SetPaused(true);
		mixer.Mix(out.data(), 64, 2, 48000);
		CHECK(out[10] == doctest::Approx(0.0f));
		CHECK(mixer.IsPlaying(loop));
		mixer.SetPaused(false);
		mixer.SetMasterVolume(0.5f);
		mixer.Mix(out.data(), 64, 2, 48000);   // the volume glides over one block (no click)
		CHECK(out[126] == doctest::Approx(0.25f));
		mixer.Mix(out.data(), 64, 2, 48000);
		CHECK(out[10] == doctest::Approx(0.25f));
		mixer.Stop(loop);
		CHECK_FALSE(mixer.IsPlaying(loop));
		CHECK(mixer.Play(nullptr, {}) == 0);

		// Mono output: both sides averaged.
		mixer.SetMasterVolume(1.0f);
		mixer.Play(stereo, {});
		std::vector<float> mono(16);
		mixer.Mix(mono.data(), 16, 1, 48000);
		CHECK(mono[0] == doctest::Approx(0.0f));
	}

	TEST_CASE("3D sound: louder close, silent far, panned to the side it comes from")
	{
		float left = 0.0f, right = 0.0f;
		const glm::vec3 listener(0.0f), rightAxis(1.0f, 0.0f, 0.0f);
		AudioMixer::SpatialGains({ 0, 0, -0.5f }, listener, rightAxis, 1.0f, 30.0f, left, right);   // in front, inside min distance
		CHECK(left == doctest::Approx(1.0f));
		CHECK(right == doctest::Approx(1.0f));
		AudioMixer::SpatialGains({ 0, 0, -10.0f }, listener, rightAxis, 1.0f, 30.0f, left, right);   // in front: 1/10, centred
		CHECK(left == doctest::Approx(0.1f).epsilon(0.01));
		CHECK(right == doctest::Approx(left));
		AudioMixer::SpatialGains({ 10.0f, 0, 0 }, listener, rightAxis, 1.0f, 30.0f, left, right);    // on the right
		CHECK(right > 0.09f);
		CHECK(left < 0.01f);
		AudioMixer::SpatialGains({ -10.0f, 0, 0 }, listener, rightAxis, 1.0f, 30.0f, left, right);   // on the left
		CHECK(left > right);
		AudioMixer::SpatialGains({ 0, 0, -31.0f }, listener, rightAxis, 1.0f, 30.0f, left, right);   // beyond max
		CHECK(left == 0.0f);
		CHECK(right == 0.0f);
		float l1, r1, l2, r2;
		AudioMixer::SpatialGains({ 0, 0, -24.5f }, listener, rightAxis, 1.0f, 30.0f, l1, r1);         // fading out near max
		AudioMixer::SpatialGains({ 0, 0, -28.0f }, listener, rightAxis, 1.0f, 30.0f, l2, r2);
		CHECK(l2 < l1 * 0.5f);

		// Through the mixer: the listener turned around swaps the sides.
		AudioMixer mixer;
		mixer.SetListener({ 0, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 });
		mixer.Play(Constant(0.5f, 1000), { .Spatial = true, .Position = { 5, 0, 0 } });
		std::vector<float> out(32 * 2);
		mixer.Mix(out.data(), 32, 2, 48000);
		CHECK(out[1] > out[0] * 4.0f);
		mixer.SetListener({ 0, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 });
		mixer.Mix(out.data(), 32, 2, 48000);   // glides to the new gains over the block
		mixer.Mix(out.data(), 32, 2, 48000);
		CHECK(out[0] > out[1] * 4.0f);
	}

	TEST_CASE("Effects: a low-pass cuts the highs and keeps the lows; the reverb rings on after the sound")
	{
		auto sine = [](float hertz)
		{
			auto clip = std::make_shared<AudioClip>();
			clip->SampleRate = 48000;
			clip->Samples.resize(48000);
			for (size_t i = 0; i < clip->Samples.size(); ++i) clip->Samples[i] = 0.5f * std::sin(2.0f * 3.14159265f * hertz * static_cast<float>(i) / 48000.0f);
			return clip;
		};
		// Loudness of the second half of a 4800-frame mix (the filter has settled).
		auto loudness = [](AudioMixer& mixer)
		{
			std::vector<float> out(4800 * 2);
			mixer.Mix(out.data(), 4800, 2, 48000);
			double sum = 0.0;
			for (size_t f = 2400; f < 4800; ++f) sum += double(out[f * 2]) * out[f * 2];
			return std::sqrt(sum / 2400.0);
		};
		auto play = [&](float hertz, float lowPass)
		{
			AudioMixer mixer;
			AudioPlayParams params;
			params.LowPass = lowPass;
			mixer.Play(sine(hertz), params);
			return loudness(mixer);
		};
		const double highDry = play(8000.0f, 22000.0f), highCut = play(8000.0f, 500.0f);
		const double lowDry = play(100.0f, 22000.0f), lowCut = play(100.0f, 500.0f);
		CHECK(highDry == doctest::Approx(0.3536).epsilon(0.02));   // 0.5 / sqrt(2)
		CHECK(highCut < highDry * 0.02);                           // 8 kHz through a 500 Hz low-pass: gone
		CHECK(lowCut > lowDry * 0.9);                              // 100 Hz: kept

		// A short click: dry, silence follows; with reverb, the room keeps sounding, then dies away.
		auto clickTail = [](float send, int blocks)
		{
			AudioMixer mixer;
			AudioPlayParams params;
			params.Reverb = send;
			mixer.Play(Constant(0.8f, 240), params);
			std::vector<float> out(480 * 2);
			float tail = 0.0f;
			for (int b = 0; b < blocks; ++b)
			{
				mixer.Mix(out.data(), 480, 2, 48000);
				if (b == blocks - 1) for (float s : out) tail = std::max(tail, std::abs(s));
			}
			return tail;
		};
		CHECK(clickTail(0.0f, 10) == 0.0f);
		CHECK(clickTail(1.0f, 10) > 1e-3f);      // 0.1 s later: still echoing
		CHECK(clickTail(1.0f, 1000) < 1e-4f);    // 10 s later: rung out
	}

	TEST_CASE("Streamed clips sound the same as decoded ones, loops included; they end")
	{
		// A clip, and the same one read through a decoder, a few frames at a time.
		auto whole = std::make_shared<AudioClip>();
		whole->SampleRate = 44100;
		whole->Channels = 2;
		for (int i = 0; i < 30000; ++i) { whole->Samples.push_back(std::sin(i * 0.031f) * 0.5f); whole->Samples.push_back(std::cos(i * 0.017f) * 0.4f); }
		struct Reader : AudioDecoder
		{
			std::shared_ptr<const AudioClip> Source;
			size_t At = 0;
			size_t Read(float* out, size_t frames) override
			{
				const size_t got = std::min({ frames, Source->GetFrameCount() - At, size_t(777) });
				std::copy_n(Source->Samples.begin() + static_cast<std::ptrdiff_t>(At * 2), got * 2, out);
				At += got;
				return got;
			}
			bool Rewind() override { At = 0; return true; }
		};
		auto streamed = std::make_shared<AudioClip>(*whole);
		streamed->Samples.clear();
		streamed->StreamFrames = whole->GetFrameCount();
		streamed->OpenStream = [whole] { auto reader = std::make_unique<Reader>(); reader->Source = whole; return std::unique_ptr<AudioDecoder>(std::move(reader)); };
		CHECK(streamed->IsStreamed());
		CHECK(streamed->GetFrameCount() == 30000);

		for (const bool loop : { false, true })
		{
			AudioMixer a, b;
			AudioPlayParams params;
			params.Pitch = 0.73f;
			params.Loop = loop;
			a.Play(whole, params);
			b.Play(streamed, params);
			std::vector<float> outA(1024 * 2), outB(1024 * 2);
			float largest = 0.0f;
			for (int block = 0; block < 60; ++block)   // past the end, and around again
			{
				a.Mix(outA.data(), 1024, 2, 48000);
				b.Mix(outB.data(), 1024, 2, 48000);
				for (size_t i = 0; i < outA.size(); ++i) largest = std::max(largest, std::abs(outA[i] - outB[i]));
			}
			CHECK(largest < 1e-5f);
			CHECK(a.GetVoiceCount() == (loop ? 1u : 0u));
			CHECK(b.GetVoiceCount() == (loop ? 1u : 0u));
		}
	}

	TEST_CASE("High-pass, echo and equaliser")
	{
		auto mixed = [](AudioMixer& mixer, std::shared_ptr<AudioClip> clip, const AudioPlayParams& params, size_t frames)
		{
			mixer.Play(clip, params);
			std::vector<float> out(frames);
			mixer.Mix(out.data(), frames, 1, 48000);
			return out;
		};
		// A steady level is all lows: the high-pass takes it away; a fast wave goes through.
		{
			AudioMixer mixer;
			AudioPlayParams params;
			params.HighPass = 500.0f;
			const auto out = mixed(mixer, Constant(0.5f, 48000), params, 4800);
			CHECK(std::abs(out.back()) < 0.01f);
			auto fast = std::make_shared<AudioClip>();
			for (int i = 0; i < 4800; ++i) fast->Samples.push_back(i % 2 ? 0.5f : -0.5f);   // 24 kHz
			AudioMixer other;
			const auto through = mixed(other, fast, params, 4800);
			CHECK(std::abs(through[4000]) > 0.4f);
		}
		// Echo: a click, then the same click after the delay, then fainter.
		{
			AudioMixer mixer;
			mixer.SetEcho(0.1f, 0.5f);
			auto click = std::make_shared<AudioClip>();
			click->Samples.assign(10, 0.0f);
			click->Samples[0] = 0.5f;   // (under the soft limit)
			AudioPlayParams params;
			params.Echo = 1.0f;
			const auto out = mixed(mixer, click, params, 20000);
			CHECK(out[0] == doctest::Approx(0.5f));
			CHECK(out[4800] == doctest::Approx(0.5f));
			CHECK(out[9600] == doctest::Approx(0.25f));
			CHECK(out[2400] == doctest::Approx(0.0f));
		}
		// Equaliser: lows down by 40 dB; a 50 Hz hum almost goes, an 8 kHz whistle stays.
		auto sine = [](float hertz)
		{
			auto clip = std::make_shared<AudioClip>();
			for (int i = 0; i < 48000; ++i) clip->Samples.push_back(0.5f * std::sin(6.2831853f * hertz * i / 48000.0f));
			return clip;
		};
		auto loudness = [](const std::vector<float>& out) { float peak = 0.0f; for (size_t i = out.size() / 2; i < out.size(); ++i) peak = std::max(peak, std::abs(out[i])); return peak; };
		AudioMixer hum, whistle;
		hum.SetEqualizer(-40.0f, 0.0f, 0.0f);
		whistle.SetEqualizer(-40.0f, 0.0f, 0.0f);
		CHECK(loudness(mixed(hum, sine(50.0f), {}, 24000)) < 0.15f);
		CHECK(loudness(mixed(whistle, sine(8000.0f), {}, 24000)) > 0.4f);
	}

	TEST_CASE("Ogg: damaged and odd files are refused or read, never a crash")
	{
		const std::filesystem::path seeds = std::filesystem::path(TNGINE_STB_DIR) / "tests" / "local_fuzz" / "vorbis_seeds";
		int read = 0, refused = 0;
		std::error_code error;
		for (const auto& entry : std::filesystem::recursive_directory_iterator(seeds, error))
		{
			if (entry.path().extension() != ".ogg") continue;
			std::ifstream file(entry.path(), std::ios::binary);
			auto bytes = std::make_shared<std::vector<uint8_t>>((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
			AudioClip clip;
			if (AudioClip::LoadOgg(bytes, clip)) ++read; else ++refused;
			if (clip.IsStreamed())
			{
				AudioMixer mixer;
				mixer.Play(std::make_shared<AudioClip>(clip), {});
				std::vector<float> out(2048);
				mixer.Mix(out.data(), 1024, 2, 48000);
			}
		}
		MESSAGE("Ogg seeds: ", read, " read, ", refused, " refused");
		AudioClip clip;
		CHECK_FALSE(AudioClip::LoadOgg(std::make_shared<std::vector<uint8_t>>(std::vector<uint8_t>{ 'R', 'I', 'F', 'F' }), clip));
		CHECK_FALSE(AudioClip::LoadOgg(nullptr, clip));
	}

	TEST_CASE("Audio engine without a device: clips loaded once from disk, missing files remembered")
	{
		Tests::TempDirectory dir;
		const std::filesystem::path file = dir.Path / "beep.wav";
		const auto bytes = AudioClip::SaveWav(*Constant(0.25f, 480));
		std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));

		AudioEngine audio(false);
		CHECK_FALSE(audio.HasDevice());
		const auto clip = audio.LoadClip(file.generic_string());
		REQUIRE(clip);
		CHECK(clip->Name == "beep.wav");
		CHECK(clip->GetFrameCount() == 480);
		CHECK(audio.LoadClip(file.generic_string()) == clip);   // cached
		CHECK_FALSE(audio.LoadClip((dir.Path / "missing.wav").generic_string()));
		CHECK_FALSE(audio.LoadClip((dir.Path / "missing.wav").generic_string()));

		// Without a device asked for, voices still play into a hand-called mix (tools, tests).
		const AudioVoiceId voice = audio.Play(file.generic_string());
		CHECK(voice != 0);
		std::vector<float> out(16 * 2);
		audio.GetMixer().Mix(out.data(), 16, 2, 48000);
		CHECK(out[0] == doctest::Approx(0.25f).epsilon(0.001));
	}
}
