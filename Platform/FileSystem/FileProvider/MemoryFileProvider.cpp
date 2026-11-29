#include "MemoryFileProvider.h"

#include "../FileHandle/MemoryHandle.h"

void TNgine::FileSystem::MemoryFileProvider::RegisterFile(const TNgine::FileSystem::Path& path, const TNgine::DynArray<byte>& data)
{
	// Registering the same path again replaces the content.
	m_Files.Insert(path.Normalize(), data);
}

bool TNgine::FileSystem::MemoryFileProvider::Exists(const TNgine::FileSystem::Path& path) const
{
	return m_Files.Contains(path.Normalize());
}

std::unique_ptr<TNgine::FileSystem::FileHandle> TNgine::FileSystem::MemoryFileProvider::Open(const TNgine::FileSystem::Path& path, FileMode mode)
{
	auto it = m_Files.Find(path.Normalize());

	if (it == nullptr)
	{
		return nullptr;
	}

	return std::make_unique<MemoryHandle>(*it);
}
