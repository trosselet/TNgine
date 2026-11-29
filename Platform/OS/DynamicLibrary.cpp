#include "DynamicLibrary.h"

#include <Core/define.h>

#if defined(TNGINE_OS_WINDOWS)
	#include <Windows.h>
#else
	#include <dlfcn.h>
#endif

bool TNgine::Platform::DynamicLibrary::Load(const std::string& path, std::string* error)
{
	Unload();

#if defined(TNGINE_OS_WINDOWS)
	const int length = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
	std::wstring widePath(static_cast<size_t>(length), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, widePath.data(), length);

	m_Handle = LoadLibraryW(widePath.c_str());
	if (!m_Handle && error)
	{
		*error = "LoadLibrary failed (error " + std::to_string(GetLastError()) + ")";
	}
#else
	m_Handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
	if (!m_Handle && error)
	{
		const char* message = dlerror();
		*error = message ? message : "dlopen failed";
	}
#endif

	return m_Handle != nullptr;
}

void TNgine::Platform::DynamicLibrary::Unload()
{
	if (!m_Handle)
	{
		return;
	}

#if defined(TNGINE_OS_WINDOWS)
	FreeLibrary(static_cast<HMODULE>(m_Handle));
#else
	dlclose(m_Handle);
#endif
	m_Handle = nullptr;
}

void* TNgine::Platform::DynamicLibrary::GetSymbol(const char* name) const
{
	if (!m_Handle)
	{
		return nullptr;
	}

#if defined(TNGINE_OS_WINDOWS)
	return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(m_Handle), name));
#else
	return dlsym(m_Handle, name);
#endif
}

std::string TNgine::Platform::DynamicLibrary::PlatformFileName(const std::string& name)
{
#if defined(TNGINE_OS_WINDOWS)
	return name + ".dll";
#elif defined(TNGINE_OS_MAC)
	return "lib" + name + ".dylib";
#else
	return "lib" + name + ".so";
#endif
}
