#ifndef DYNAMIC_LIBRARY_H__INCLUDED
#define DYNAMIC_LIBRARY_H__INCLUDED

#include <string>

namespace TNgine::Platform
{
	// Shared library loaded at runtime (LoadLibrary / dlopen). Move-only, unloads on destruction.
	class DynamicLibrary
	{
	public:
		DynamicLibrary() = default;
		~DynamicLibrary() { Unload(); }

		DynamicLibrary(DynamicLibrary&& other) noexcept : m_Handle(other.m_Handle) { other.m_Handle = nullptr; }
		DynamicLibrary& operator=(DynamicLibrary&& other) noexcept
		{
			if (this != &other)
			{
				Unload();
				m_Handle = other.m_Handle;
				other.m_Handle = nullptr;
			}
			return *this;
		}

		DynamicLibrary(const DynamicLibrary&) = delete;
		DynamicLibrary& operator=(const DynamicLibrary&) = delete;

		bool Load(const std::string& path, std::string* error = nullptr);
		void Unload();
		bool IsLoaded() const { return m_Handle != nullptr; }

		void* GetSymbol(const char* name) const;

		template<typename Fn>
		Fn GetFunction(const char* name) const { return reinterpret_cast<Fn>(GetSymbol(name)); }

		// "Name" -> "Name.dll" / "libName.so" / "libName.dylib"
		static std::string PlatformFileName(const std::string& name);

	private:
		void* m_Handle = nullptr;
	};
}

#endif // !DYNAMIC_LIBRARY_H__INCLUDED
