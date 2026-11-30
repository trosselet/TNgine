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

	void AudioMixer::Mix(float* out, size_t frames, uint32_t channels, uint32_t sampleRate)
	{
		std::fill(out, out + frames * channels, 0.0f);
		if (channels == 0 || sampleRate == 0 || frames == 0) return;

		std::lock_guard lock(m_Mutex);
		if (m_Paused) return;
		for (Voice& voice : m_Voices)
		{
			const AudioClip& clip = *voice.Clip;
			const size_t clipFrames = clip.GetFrameCount();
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
				float l, r;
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
				voice.Cursor += step;
			}
			voice.GainLeft = targetLeft;
			voice.GainRight = targetRight;
		}

		// Finished one-shots leave.
		std::erase_if(m_Voices, [](const Voice& v) { return !v.Params.Loop && v.Cursor >= static_cast<double>(v.Clip->GetFrameCount()); });

		// A soft limit instead of hard clipping when many sounds add up.
		for (size_t i = 0; i < frames * channels; ++i)
		{
			const float s = out[i];
			if (s > 0.9f || s < -0.9f) out[i] = std::tanh(s);
		}
	}
}
