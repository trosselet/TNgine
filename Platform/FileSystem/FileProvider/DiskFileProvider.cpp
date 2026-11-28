#include "DiskFileProvider.h"

#include "../FileHandle/DiskHandle.h"

TNgine::FileSystem::DiskFileProvider::DiskFileProvider(const Path& path) : m_RootPath(path.Absolute().Normalize())
{
}

bool TNgine::FileSystem::DiskFileProvider::Exists(const TNgine::FileSystem::Path& path) const
{
	return (m_RootPath / path).Exists();
}

std::unique_ptr<TNgine::FileSystem::FileHandle> TNgine::FileSystem::DiskFileProvider::Open(const TNgine::FileSystem::Path& path, TNgine::FileSystem::FileMode mode)
{
	auto handle = std::make_unique<DiskHandle>((m_RootPath / path), mode);

	if (!handle->IsOpen())
	{
		return nullptr;
	}

	return handle;
}

std::optional<TNgine::FileSystem::Path> TNgine::FileSystem::DiskFileProvider::ResolveDiskPath(const Path& path) const
{
	return (m_RootPath / path).Normalize();
}
