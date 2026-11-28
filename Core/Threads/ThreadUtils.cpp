#include "ThreadUtils.hpp"

#include <thread>
#include <algorithm>

#if defined(TNGINE_OS_WINDOWS)
#include <Windows.h>
#elif defined(TNGINE_OS_LINUX) || defined(TNGINE_OS_MAC)
#include <pthread.h>
#endif

uint32 TNgine::ThreadUtils::GetHardwareThreadCount()
{
	return std::max(1u, static_cast<uint32>(std::thread::hardware_concurrency()));
}

void TNgine::ThreadUtils::SetCurrentThreadName(const std::string& name)
{
#if defined(TNGINE_OS_WINDOWS)
	// Resolved at runtime: absent before Windows 10 1607 and from some MinGW headers.
	using SetThreadDescriptionFn = HRESULT(WINAPI*)(HANDLE, PCWSTR);
	static const auto setThreadDescription = reinterpret_cast<SetThreadDescriptionFn>(
		reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription")));

	if (setThreadDescription)
	{
		std::wstring wideName(name.begin(), name.end());
		setThreadDescription(GetCurrentThread(), wideName.c_str());
	}
#elif defined(TNGINE_OS_LINUX)
	// Linux limits thread names to 15 chars + null terminator.
	pthread_setname_np(pthread_self(), name.substr(0, 15).c_str());
#elif defined(TNGINE_OS_MAC)
	pthread_setname_np(name.c_str());
#endif
}
