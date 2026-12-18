#include "AudioEngine.h"

#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <fstream>

#include <Core/Utils/Utils.hpp>
#include <Platform/FileSystem/VirtualFileSystem.h>

#if defined(_WIN32)
	#ifndef NOMINMAX
		#define NOMINMAX
	#endif
	#include <windows.h>
	#include <mmdeviceapi.h>
	#include <audioclient.h>
#endif

namespace TNgine
{
	namespace
	{
		bool ReadBytes(const std::string& path, std::vector<uint8_t>& out)
		{
			if (path.find("://") != std::string::npos)
			{
				std::vector<byte> data;
				if (!FileSystem::VirtualFileSystem::Instance().ReadAll(FileSystem::Path(path), data)) return false;
				out.assign(reinterpret_cast<const uint8_t*>(data.data()), reinterpret_cast<const uint8_t*>(data.data()) + data.size());
				return true;
			}
			std::ifstream file(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary);
			if (!file) return false;
			out.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
			return true;
		}
	}

	AudioEngine::AudioEngine(bool openDevice)
	{
		if (!openDevice) return;
		m_WantedDevice = true;
		m_Running = true;
		m_Thread = std::thread([this] { Run(); });
		// Wait until the device is open (or failed): the sample rate is known afterwards.
		std::unique_lock lock(m_StartMutex);
		m_Started.wait_for(lock, std::chrono::seconds(3), [this] { return m_StartDone; });
	}

	AudioEngine::~AudioEngine()
	{
		m_Running = false;
		if (m_Thread.joinable()) m_Thread.join();
	}

	std::shared_ptr<const AudioClip> AudioEngine::LoadClip(const std::string& path)
	{
		{
			std::lock_guard lock(m_CacheMutex);
			if (auto it = m_Clips.find(path); it != m_Clips.end()) return it->second;
			if (m_Failed.count(path)) return nullptr;
		}
		std::vector<uint8_t> bytes;
		auto clip = std::make_shared<AudioClip>();
		std::string error;
		if (!ReadBytes(path, bytes)) error = "cannot read the file";
		else
		{
			std::string lower = path;
			std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			const bool ogg = lower.size() > 4 && lower.compare(lower.size() - 4, 4, ".ogg") == 0;
			if (ogg ? AudioClip::LoadOgg(std::make_shared<const std::vector<uint8_t>>(std::move(bytes)), *clip, &error) : AudioClip::LoadWav(bytes, *clip, &error)) error.clear();
		}

		std::lock_guard lock(m_CacheMutex);
		if (!error.empty())
		{
			CLOG_ERROR("[Audio] '{}': {}", path, error);
			m_Failed[path] = true;
			return nullptr;
		}
		const size_t slash = path.find_last_of("/\\:");
		clip->Name = slash == std::string::npos ? path : path.substr(slash + 1);
		m_Clips[path] = clip;
		return clip;
	}

	void AudioEngine::Forget(const std::string& path)
	{
		std::lock_guard lock(m_CacheMutex);
		m_Clips.erase(path);
		m_Failed.erase(path);
	}

	AudioVoiceId AudioEngine::Play(const std::string& path, const AudioPlayParams& params)
	{
		return Play(LoadClip(path), params);
	}

	AudioVoiceId AudioEngine::Play(std::shared_ptr<const AudioClip> clip, const AudioPlayParams& params)
	{
		if (m_WantedDevice && !m_DeviceOpen) return 0;   // silent: no device to play (and end) it
		return m_Mixer.Play(std::move(clip), params);
	}

	void AudioEngine::Run()
	{
		auto started = [this](bool ok)
		{
			m_DeviceOpen = ok;
			std::lock_guard lock(m_StartMutex);
			m_StartDone = true;
			m_Started.notify_all();
		};

#if defined(_WIN32)
		// WASAPI, shared mode, event driven: the device asks for audio every ~10 ms.
		const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		IMMDeviceEnumerator* enumerator = nullptr;
		IMMDevice* device = nullptr;
		IAudioClient* client = nullptr;
		IAudioRenderClient* render = nullptr;
		WAVEFORMATEX* format = nullptr;
		HANDLE event = nullptr;
		auto release = [&]()
		{
			if (client) client->Stop();
			if (render) render->Release();
			if (client) client->Release();
			if (device) device->Release();
			if (enumerator) enumerator->Release();
			if (format) CoTaskMemFree(format);
			if (event) CloseHandle(event);
			if (SUCCEEDED(com)) CoUninitialize();
		};

		bool ok = SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&enumerator)));
		ok = ok && SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device));
		ok = ok && SUCCEEDED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&client)));
		ok = ok && SUCCEEDED(client->GetMixFormat(&format));
		event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
		ok = ok && event && SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 200000 /* 20 ms */, 0, format, nullptr));
		ok = ok && SUCCEEDED(client->SetEventHandle(event));
		UINT32 bufferFrames = 0;
		ok = ok && SUCCEEDED(client->GetBufferSize(&bufferFrames));
		ok = ok && SUCCEEDED(client->GetService(__uuidof(IAudioRenderClient), reinterpret_cast<void**>(&render)));

		// The shared mix format is almost always 32-bit float; 16-bit integer is handled too.
		bool isFloat = false;
		if (ok)
		{
			if (format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) isFloat = true;
			else if (format->wFormatTag == WAVE_FORMAT_EXTENSIBLE)
			{
				const auto* extensible = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(format);
				isFloat = extensible->SubFormat.Data1 == 3;   // KSDATAFORMAT_SUBTYPE_IEEE_FLOAT
			}
			ok = isFloat ? format->wBitsPerSample == 32 : format->wBitsPerSample == 16;
		}
		ok = ok && SUCCEEDED(client->Start());

		if (!ok)
		{
			CLOG_WARN("[Audio] no output device: sounds are silent");
			started(false);
			release();
			return;
		}
		const uint32_t channels = format->nChannels;
		m_SampleRate = format->nSamplesPerSec;
		m_DeviceName = "WASAPI " + std::to_string(format->nSamplesPerSec) + " Hz, " + std::to_string(channels) + " channels";
		CLOG_INFO("[Audio] {}", m_DeviceName);
		started(true);

		std::vector<float> mix;
		while (m_Running)
		{
			if (WaitForSingleObject(event, 100) != WAIT_OBJECT_0) continue;
			UINT32 padding = 0;
			if (FAILED(client->GetCurrentPadding(&padding)))
			{
				CLOG_WARN("[Audio] the output device is gone: sounds are silent");
				m_DeviceOpen = false;
				break;
			}
			const UINT32 frames = bufferFrames - padding;
			if (frames == 0) continue;
			BYTE* data = nullptr;
			if (FAILED(render->GetBuffer(frames, &data))) continue;

			mix.resize(static_cast<size_t>(frames) * channels);
			m_Mixer.Mix(mix.data(), frames, channels, m_SampleRate);
			if (m_Muted) std::fill(mix.begin(), mix.end(), 0.0f);
			if (isFloat)
			{
				std::memcpy(data, mix.data(), mix.size() * sizeof(float));
			}
			else
			{
				auto* samples = reinterpret_cast<int16_t*>(data);
				for (size_t i = 0; i < mix.size(); ++i) samples[i] = static_cast<int16_t>(std::clamp(mix[i], -1.0f, 1.0f) * 32767.0f);
			}
			render->ReleaseBuffer(frames, 0);
		}
		release();
#else
		// Other platforms: no output yet (ALSA / CoreAudio to come); the mixer still runs on demand.
		CLOG_WARN("[Audio] no audio output on this platform yet: sounds are silent");
		started(false);
		while (m_Running) std::this_thread::sleep_for(std::chrono::milliseconds(50));
#endif
	}
}
