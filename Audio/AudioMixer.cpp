#include "AudioMixer.h"

#include <algorithm>
#include <cmath>

namespace TNgine
{
	AudioVoiceId AudioMixer::Play(std::shared_ptr<const AudioClip> clip, const AudioPlayParams& params)
	{
		if (!clip || clip->GetFrameCount() == 0) return 0;
		std::lock_guard lock(m_Mutex);
		Voice voice;
		voice.Id = m_NextId++;
		if (m_NextId == 0) m_NextId = 1;
		voice.Clip = std::move(clip);
		voice.Params = params;
		if (voice.Clip->IsStreamed())
		{
			voice.Decoder = voice.Clip->OpenStream();
			if (!voice.Decoder) return 0;
		}
		m_Voices.push_back(std::move(voice));
		return m_Voices.back().Id;
	}

	void AudioMixer::Stop(AudioVoiceId id)
	{
		std::lock_guard lock(m_Mutex);
		std::erase_if(m_Voices, [id](const Voice& v) { return v.Id == id; });
	}

	void AudioMixer::StopAll()
	{
		std::lock_guard lock(m_Mutex);
		m_Voices.clear();
	}

	bool AudioMixer::IsPlaying(AudioVoiceId id) const
	{
		std::lock_guard lock(m_Mutex);
		return id != 0 && std::any_of(m_Voices.begin(), m_Voices.end(), [id](const Voice& v) { return v.Id == id; });
	}

	size_t AudioMixer::GetVoiceCount() const
	{
		std::lock_guard lock(m_Mutex);
		return m_Voices.size();
	}

	void AudioMixer::SetVolume(AudioVoiceId id, float volume)
	{
		std::lock_guard lock(m_Mutex);
		for (Voice& v : m_Voices) if (v.Id == id) v.Params.Volume = volume;
	}

	void AudioMixer::SetPitch(AudioVoiceId id, float pitch)
	{
		std::lock_guard lock(m_Mutex);
		for (Voice& v : m_Voices) if (v.Id == id) v.Params.Pitch = pitch;
	}

	void AudioMixer::SetPosition(AudioVoiceId id, const glm::vec3& position)
	{
		std::lock_guard lock(m_Mutex);
		for (Voice& v : m_Voices) if (v.Id == id) v.Params.Position = position;
	}

	void AudioMixer::SetLowPass(AudioVoiceId id, float hertz)
	{
		std::lock_guard lock(m_Mutex);
		for (Voice& v : m_Voices) if (v.Id == id) v.Params.LowPass = hertz;
	}

	void AudioMixer::SetReverbSend(AudioVoiceId id, float amount)
	{
		std::lock_guard lock(m_Mutex);
		for (Voice& v : m_Voices) if (v.Id == id) v.Params.Reverb = amount;
	}

	void AudioMixer::SetHighPass(AudioVoiceId id, float hertz)
	{
		std::lock_guard lock(m_Mutex);
		for (Voice& v : m_Voices) if (v.Id == id) v.Params.HighPass = hertz;
	}

	void AudioMixer::SetEchoSend(AudioVoiceId id, float amount)
	{
		std::lock_guard lock(m_Mutex);
		for (Voice& v : m_Voices) if (v.Id == id) v.Params.Echo = amount;
	}

	void AudioMixer::SetEcho(float delay, float feedback)
	{
		std::lock_guard lock(m_Mutex);
		m_EchoDelay = std::clamp(delay, 0.02f, 2.0f);
		m_EchoFeedback = std::clamp(feedback, 0.0f, 0.95f);
	}

	void AudioMixer::SetEqualizer(float low, float mid, float high)
	{
		std::lock_guard lock(m_Mutex);
		auto gain = [](float decibels) { return std::pow(10.0f, std::clamp(decibels, -40.0f, 12.0f) / 20.0f); };
		m_EqGains[0] = gain(low);
		m_EqGains[1] = gain(mid);
		m_EqGains[2] = gain(high);
	}

	void AudioMixer::SetReverb(float roomSize, float damping)
	{
		std::lock_guard lock(m_Mutex);
		m_RoomSize = std::clamp(roomSize, 0.0f, 1.0f);
		m_RoomDamping = std::clamp(damping, 0.0f, 1.0f);
	}

	void AudioMixer::Reverb::Prepare(uint32_t sampleRate)
	{
		if (SampleRate == sampleRate) return;
		SampleRate = sampleRate;
		// Freeverb's tunings (at 44.1 kHz), the right channel a little longer: a wide room.
		const size_t combs[4] = { 1116, 1188, 1277, 1356 };
		const size_t allpasses[2] = { 556, 441 };
		const double scale = sampleRate / 44100.0;
		for (int c = 0; c < 2; ++c)
		{
			const size_t spread = c ? 23 : 0;
			for (size_t i = 0; i < 4; ++i) Combs[c][i] = { std::vector<float>(std::max<size_t>(1, static_cast<size_t>((combs[i] + spread) * scale)), 0.0f), 0, 0.0f };
			for (size_t i = 0; i < 2; ++i) Allpasses[c][i] = { std::vector<float>(std::max<size_t>(1, static_cast<size_t>((allpasses[i] + spread) * scale)), 0.0f), 0 };
		}
		Silent = true;
	}

	void AudioMixer::Reverb::Process(const float* input, float* left, float* right, size_t frames, float feedback, float damping)
	{
		for (int c = 0; c < 2; ++c)
		{
			float* out = c ? right : left;
			for (size_t f = 0; f < frames; ++f)
			{
				const float in = input[f] * 0.03f;
				float sum = 0.0f;
				for (Comb& comb : Combs[c])
				{
					const float y = comb.Buffer[comb.Index];
					comb.Store = y * (1.0f - damping) + comb.Store * damping;
					comb.Buffer[comb.Index] = in + comb.Store * feedback;
					if (++comb.Index >= comb.Buffer.size()) comb.Index = 0;
					sum += y;
				}
				for (Allpass& pass : Allpasses[c])
				{
					const float delayed = pass.Buffer[pass.Index];
					pass.Buffer[pass.Index] = sum + delayed * 0.5f;
					if (++pass.Index >= pass.Buffer.size()) pass.Index = 0;
					sum = delayed - sum;
				}
				out[f] = sum;
			}
		}
	}

	void AudioMixer::SetListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up)
	{
		std::lock_guard lock(m_Mutex);
		m_ListenerPosition = position;
		const glm::vec3 right = glm::cross(forward, up);
		m_ListenerRight = glm::length(right) > 1e-6f ? glm::normalize(right) : glm::vec3(1.0f, 0.0f, 0.0f);
	}

	void AudioMixer::SetMasterVolume(float volume)
	{
		std::lock_guard lock(m_Mutex);
		m_MasterVolume = std::max(volume, 0.0f);
	}

	void AudioMixer::SetPaused(bool paused)
	{
		std::lock_guard lock(m_Mutex);
		m_Paused = paused;
	}

	float AudioMixer::GetMasterVolume() const
	{
		std::lock_guard lock(m_Mutex);
		return m_MasterVolume;
	}

	void AudioMixer::SpatialGains(const glm::vec3& source, const glm::vec3& listener, const glm::vec3& right, float minDistance, float maxDistance,
		float& left, float& rightGain)
	{
		const glm::vec3 offset = source - listener;
		const float distance = glm::length(offset);
		minDistance = std::max(minDistance, 0.01f);
		maxDistance = std::max(maxDistance, minDistance + 0.01f);

		// Inverse distance (like Unity's logarithmic roll-off), faded to silence over the last 20%.
		float gain = distance <= minDistance ? 1.0f : minDistance / distance;
		const float fadeStart = maxDistance - (maxDistance - minDistance) * 0.2f;
		if (distance >= maxDistance) gain = 0.0f;
		else if (distance > fadeStart) gain *= (maxDistance - distance) / (maxDistance - fadeStart);

		// Equal-power panning; close sources (inside the head) stay centred.
		float pan = distance > 1e-4f ? glm::dot(offset / distance, right) : 0.0f;
		pan *= std::clamp(distance / minDistance, 0.0f, 1.0f);
		const float angle = (pan + 1.0f) * 0.25f * 3.14159265f;
		left = gain * std::cos(angle) * 1.41421356f;
		rightGain = gain * std::sin(angle) * 1.41421356f;
		left = std::min(left, gain);       // never louder than the source itself
		rightGain = std::min(rightGain, gain);
	}

	bool AudioMixer::Stream(Voice& voice, size_t through)
	{
		const AudioClip& clip = *voice.Clip;
		const size_t channels = clip.Channels;
		// What is behind the cursor goes (a little is kept: the frame before it).
		const size_t keep = static_cast<size_t>(std::max(0.0, voice.Cursor - voice.WindowStart - 1.0));
		if (keep > 8192)
		{
			voice.Window.erase(voice.Window.begin(), voice.Window.begin() + static_cast<std::ptrdiff_t>(keep * channels));
			voice.WindowStart += static_cast<double>(keep);
		}
		int empty = 0;
		while (voice.WindowStart + static_cast<double>(voice.Window.size() / channels) <= static_cast<double>(through))
		{
			const size_t had = voice.Window.size();
			voice.Window.resize(had + 4096 * channels);
			const size_t got = voice.Decoder->Read(voice.Window.data() + had, 4096);
			voice.Window.resize(had + got * channels);
			if (got > 0) { empty = 0; continue; }
			// The end of the sound: again from the start when it loops (unless there is nothing in it).
			if (!voice.Params.Loop || ++empty > 1 || !voice.Decoder->Rewind())
			{
				if (voice.Window.size() / channels == 0 || voice.Cursor >= voice.WindowStart + static_cast<double>(voice.Window.size() / channels))
				{
					voice.Ended = true;
					return false;
				}
				return true;   // the last frames are still there to play
			}
		}
		return true;
	}

	void AudioMixer::Mix(float* out, size_t frames, uint32_t channels, uint32_t sampleRate)
	{
		std::fill(out, out + frames * channels, 0.0f);
		if (channels == 0 || sampleRate == 0 || frames == 0) return;

		std::lock_guard lock(m_Mutex);
		if (m_Paused) return;
		m_Send.assign(frames, 0.0f);
		m_EchoSend.assign(frames * 2, 0.0f);
		bool anySend = false, anyEcho = false;
		for (Voice& voice : m_Voices)
		{
			// Low-pass: two one-pole stages (12 dB per octave above the cutoff).
			const float cutoff = voice.Params.LowPass;
			const bool filtered = cutoff < 20000.0f;
			const float pole = filtered ? 1.0f - std::exp(-2.0f * 3.14159265f * std::max(cutoff, 10.0f) / static_cast<float>(sampleRate)) : 1.0f;
			const float send = std::clamp(voice.Params.Reverb, 0.0f, 1.0f);
			anySend = anySend || send > 0.0f;
			const AudioClip& clip = *voice.Clip;
			const size_t clipFrames = clip.GetFrameCount();
			const bool streamed = voice.Decoder != nullptr;
			const float highCut = voice.Params.HighPass;
			const bool thinned = highCut > 20.0f;
			const float highPole = thinned ? 1.0f - std::exp(-2.0f * 3.14159265f * std::min(highCut, 20000.0f) / static_cast<float>(sampleRate)) : 0.0f;
			const float echo = std::clamp(voice.Params.Echo, 0.0f, 1.0f);
			anyEcho = anyEcho || echo > 0.0f;
			const double step = std::max(0.01, static_cast<double>(clip.SampleRate) / sampleRate * std::max(voice.Params.Pitch, 0.01f));
			const float volume = std::max(voice.Params.Volume, 0.0f) * m_MasterVolume;

			float targetLeft = volume, targetRight = volume;
			if (voice.Params.Spatial)
			{
				SpatialGains(voice.Params.Position, m_ListenerPosition, m_ListenerRight, voice.Params.MinDistance, voice.Params.MaxDistance, targetLeft, targetRight);
				targetLeft *= volume;
				targetRight *= volume;
			}
			if (voice.GainLeft < 0.0f) { voice.GainLeft = targetLeft; voice.GainRight = targetRight; }   // starts at its level
			const float startLeft = voice.GainLeft, startRight = voice.GainRight;

			for (size_t f = 0; f < frames; ++f)
			{
				float l, r;
				if (streamed)
				{
					// Its frames count on through the loops: the decoder starts again at the end.
					if (!Stream(voice, static_cast<size_t>(voice.Cursor) + 2)) break;
					const size_t channelCount = clip.Channels;
					const size_t i0 = static_cast<size_t>(voice.Cursor - voice.WindowStart);
					const size_t i1 = std::min(i0 + 1, voice.Window.size() / channelCount - 1);
					const float t = static_cast<float>(voice.Cursor - std::floor(voice.Cursor));
					const float* a = &voice.Window[i0 * channelCount];
					const float* b = &voice.Window[i1 * channelCount];
					l = a[0] + (b[0] - a[0]) * t;
					r = channelCount == 2 ? a[1] + (b[1] - a[1]) * t : l;
					if (channelCount == 2 && voice.Params.Spatial) l = r = (l + r) * 0.5f;
				}
				else
				{
					if (voice.Cursor >= static_cast<double>(clipFrames))
					{
						if (!voice.Params.Loop) break;
						voice.Cursor = std::fmod(voice.Cursor, static_cast<double>(clipFrames));
					}
					// Linear interpolation between two frames (the next one wraps when looping).
					const size_t i0 = static_cast<size_t>(voice.Cursor);
					size_t i1 = i0 + 1;
					if (i1 >= clipFrames) i1 = voice.Params.Loop ? 0 : i0;
					const float t = static_cast<float>(voice.Cursor - static_cast<double>(i0));
					if (clip.Channels == 2)
					{
						l = clip.Samples[i0 * 2] + (clip.Samples[i1 * 2] - clip.Samples[i0 * 2]) * t;
						r = clip.Samples[i0 * 2 + 1] + (clip.Samples[i1 * 2 + 1] - clip.Samples[i0 * 2 + 1]) * t;
						if (voice.Params.Spatial) l = r = (l + r) * 0.5f;   // a point source: mono, then panned
					}
					else
					{
						l = r = clip.Samples[i0] + (clip.Samples[i1] - clip.Samples[i0]) * t;
					}
				}
				if (thinned)
				{
					// High-pass: what two low-pass stages keep, taken away.
					float (&low)[2][2] = voice.High;
					low[0][0] += highPole * (l - low[0][0]);
					low[0][1] += highPole * (low[0][0] - low[0][1]);
					low[1][0] += highPole * (r - low[1][0]);
					low[1][1] += highPole * (low[1][0] - low[1][1]);
					l -= low[0][1];
					r -= low[1][1];
				}

				if (filtered)
				{
					float (&low)[2][2] = voice.Low;
					low[0][0] += pole * (l - low[0][0]);
					low[0][1] += pole * (low[0][0] - low[0][1]);
					low[1][0] += pole * (r - low[1][0]);
					low[1][1] += pole * (low[1][0] - low[1][1]);
					l = low[0][1];
					r = low[1][1];
				}

				const float blend = static_cast<float>(f + 1) / static_cast<float>(frames);   // gains glide over the block
				const float gl = startLeft + (targetLeft - startLeft) * blend;
				const float gr = startRight + (targetRight - startRight) * blend;
				if (channels == 1)
				{
					out[f] += (l * gl + r * gr) * 0.5f;
				}
				else
				{
					out[f * channels] += l * gl;
					out[f * channels + 1] += r * gr;
				}
				if (send > 0.0f) m_Send[f] += (l * gl + r * gr) * 0.5f * send;
				if (echo > 0.0f) { m_EchoSend[f * 2] += l * gl * echo; m_EchoSend[f * 2 + 1] += r * gr * echo; }
				voice.Cursor += step;
			}
			voice.GainLeft = targetLeft;
			voice.GainRight = targetRight;
		}

		// Finished one-shots leave.
		std::erase_if(m_Voices, [](const Voice& v) { return v.Ended || (!v.Params.Loop && v.Cursor >= static_cast<double>(v.Clip->GetFrameCount())); });

		// The room: what the voices sent, echoing on (its tail outlives the sounds).
		if (anySend || !m_Reverb.Silent)
		{
			m_Reverb.Prepare(sampleRate);
			m_WetLeft.resize(frames);
			m_WetRight.resize(frames);
			const float feedback = 0.7f + 0.28f * m_RoomSize;
			m_Reverb.Process(m_Send.data(), m_WetLeft.data(), m_WetRight.data(), frames, feedback, m_RoomDamping);
			float loudest = 0.0f;
			for (size_t f = 0; f < frames; ++f)
			{
				loudest = std::max({ loudest, std::abs(m_WetLeft[f]), std::abs(m_WetRight[f]) });
				if (channels == 1)
				{
					out[f] += (m_WetLeft[f] + m_WetRight[f]) * 0.5f;
				}
				else
				{
					out[f * channels] += m_WetLeft[f];
					out[f * channels + 1] += m_WetRight[f];
				}
			}
			// Rung out (its delay lines too, not just this block): skipped until something is sent again.
			if (!anySend && loudest < 1e-5f)
			{
				float held = 0.0f;
				for (const auto& combs : m_Reverb.Combs)
					for (const auto& comb : combs)
						for (float s : comb.Buffer) held = std::max(held, std::abs(s));
				m_Reverb.Silent = held < 1e-5f;
			}
			else
			{
				m_Reverb.Silent = false;
			}
		}

		// The echo: what was sent, again after the delay, fainter each time.
		if (anyEcho || !m_EchoSilent)
		{
			const size_t length = std::max<size_t>(1, static_cast<size_t>(m_EchoDelay * static_cast<float>(sampleRate)));
			for (std::vector<float>& line : m_EchoLine)
			{
				if (line.size() != length) { line.assign(length, 0.0f); m_EchoIndex = 0; }
			}
			float loudest = 0.0f;
			for (size_t f = 0; f < frames; ++f)
			{
				for (int c = 0; c < 2; ++c)
				{
					float& slot = m_EchoLine[c][m_EchoIndex];
					const float delayed = slot;
					slot = m_EchoSend[f * 2 + c] + delayed * m_EchoFeedback;
					loudest = std::max(loudest, std::abs(slot));
					if (channels == 1) out[f] += delayed * 0.5f;
					else out[f * channels + c] += delayed;
				}
				if (++m_EchoIndex >= length) m_EchoIndex = 0;
			}
			m_EchoSilent = !anyEcho && loudest < 1e-5f;
			if (m_EchoSilent)
			{
				float held = 0.0f;
				for (const std::vector<float>& line : m_EchoLine) for (float v : line) held = std::max(held, std::abs(v));
				m_EchoSilent = held < 1e-5f;
			}
		}

		// The equaliser: lows and highs split off by two filters, each band its own gain.
		if (m_EqGains[0] != 1.0f || m_EqGains[1] != 1.0f || m_EqGains[2] != 1.0f)
		{
			const float lowPole = 1.0f - std::exp(-2.0f * 3.14159265f * 250.0f / static_cast<float>(sampleRate));
			const float highPole = 1.0f - std::exp(-2.0f * 3.14159265f * 4000.0f / static_cast<float>(sampleRate));
			const uint32_t used = std::min<uint32_t>(channels, 2);
			for (size_t f = 0; f < frames; ++f)
			{
				for (uint32_t c = 0; c < used; ++c)
				{
					float& x = out[f * channels + c];
					m_EqState[c][0] += lowPole * (x - m_EqState[c][0]);    // the lows
					m_EqState[c][1] += highPole * (x - m_EqState[c][1]);   // all but the highs
					const float low = m_EqState[c][0], high = x - m_EqState[c][1], mid = x - low - high;
					x = low * m_EqGains[0] + mid * m_EqGains[1] + high * m_EqGains[2];
				}
			}
		}

		// A soft limit instead of hard clipping when many sounds add up.
		for (size_t i = 0; i < frames * channels; ++i)
		{
			const float s = out[i];
			if (s > 0.9f || s < -0.9f) out[i] = std::tanh(s);
		}
	}
}
