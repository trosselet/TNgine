#ifndef AUDIO_ENGINE_H__INCLUDED
#define AUDIO_ENGINE_H__INCLUDED

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

#include "AudioMixer.h"

namespace TNgine
{
	// The sound output: a mixer fed to the default device by an audio thread (WASAPI on Windows).
	// Without a device (none plugged in, another platform, tests) everything works silently.
	//
	//   AudioEngine& audio = Application::Get().GetAudio();
	//   audio.Play("Audio://bounce.wav");                                  // a one-shot
	//   AudioPlayParams p; p.Spatial = true; p.Position = where;
	//   AudioVoiceId v = audio.Play("Audio://engine.wav", p);             // 3D, move it with SetPosition
	class AudioEngine
	{
	public:
		// openDevice false: no audio thread (tools, tests); Mix() can still be called by hand.
		explicit AudioEngine(bool openDevice = true);
		~AudioEngine();
		AudioEngine(const AudioEngine&) = delete;
		AudioEngine& operator=(const AudioEngine&) = delete;

		// Loaded once per path ("Audio://step.wav" or a disk path), then shared. Null when it cannot
		// be read (logged once).
		std::shared_ptr<const AudioClip> LoadClip(const std::string& path);
		void Forget(const std::string& path);   // reload on next use (the file changed)

		AudioVoiceId Play(const std::string& path, const AudioPlayParams& params = {});
		AudioVoiceId Play(std::shared_ptr<const AudioClip> clip, const AudioPlayParams& params = {});

		AudioMixer& GetMixer() { return m_Mixer; }
		bool HasDevice() const { return m_DeviceOpen; }
		uint32_t GetSampleRate() const { return m_SampleRate; }
		const std::string& GetDeviceName() const { return m_DeviceName; }

		void SetMuted(bool muted) { m_Muted = muted; }
		bool IsMuted() const { return m_Muted; }

	private:
		void Run();

		AudioMixer m_Mixer;
		std::mutex m_CacheMutex;
		std::unordered_map<std::string, std::shared_ptr<const AudioClip>> m_Clips;
		std::unordered_map<std::string, bool> m_Failed;

		std::thread m_Thread;
		std::atomic<bool> m_Running{ false };
		std::atomic<bool> m_Muted{ false };
		std::atomic<bool> m_DeviceOpen{ false };
		std::atomic<uint32_t> m_SampleRate{ 48000 };
		std::string m_DeviceName = "none";
		std::mutex m_StartMutex;
		std::condition_variable m_Started;
		bool m_StartDone = false;
		bool m_WantedDevice = false;   // a device was asked for: without one, voices are not kept (nothing would end them)
	};
}

#endif // !AUDIO_ENGINE_H__INCLUDED
