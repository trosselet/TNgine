#include "VirtualFileSystem.h"

#include <algorithm>

TNgine::FileSystem::VirtualFileSystem& TNgine::FileSystem::VirtualFileSystem::Instance()
{
	static VirtualFileSystem instance;
	return instance;
}

void TNgine::FileSystem::VirtualFileSystem::Mount(const std::string& virtualRoot, std::shared_ptr<IVirtualProvider> provider)
{
	std::lock_guard<std::mutex> lock(m_Mutex);
	m_MountPoints.push_back({ virtualRoot, std::move(provider) });
}

void TNgine::FileSystem::VirtualFileSystem::Unmount(const std::string& virtualRoot)
{
	std::lock_guard<std::mutex> lock(m_Mutex);
	std::erase_if(m_MountPoints, [&](const MountPoint& m) { return m.VirtualRoot == virtualRoot; });
}

template<typename Fn>
bool TNgine::FileSystem::VirtualFileSystem::ForEachMatch(const Path& path, Fn&& fn) const
{
	// Plain string prefix match: "Shaders://" style roots are not real filesystem
	// paths and must not go through std::filesystem parsing.
	const std::string virtualPath = path.String();

	std::lock_guard<std::mutex> lock(m_Mutex);

	for (auto it = m_MountPoints.rbegin(); it != m_MountPoints.rend(); ++it)
	{
		if (virtualPath.size() >= it->VirtualRoot.size() && virtualPath.compare(0, it->VirtualRoot.size(), it->VirtualRoot) == 0)
		{
			Path local(virtualPath.substr(it->VirtualRoot.size()));
			if (fn(*it->Provider, local))
			{
				return true;
			}
		}
	}

	return false;
}

bool TNgine::FileSystem::VirtualFileSystem::Exists(const Path& path) const
{
	return ForEachMatch(path, [](IVirtualProvider& provider, const Path& local)
	{
		return provider.Exists(local);
	});
}

std::unique_ptr<TNgine::FileSystem::FileHandle> TNgine::FileSystem::VirtualFileSystem::Open(const Path& path, FileMode mode) const
{
	std::unique_ptr<FileHandle> result;

	ForEachMatch(path, [&](IVirtualProvider& provider, const Path& local)
	{
		// Reads go to the newest mount that has the file; writes to the newest mount.
		if (mode == FileMode::Read && !provider.Exists(local))
		{
			return false;
		}

		result = provider.Open(local, mode);
		return result != nullptr;
	});

	return result;
}

bool TNgine::FileSystem::VirtualFileSystem::ReadAll(const Path& path, std::vector<byte>& outData) const
{
	auto handle = Open(path, FileMode::Read);
	if (!handle || !handle->IsOpen())
	{
		return false;
	}

	const uint64 size = handle->Size();
	outData.resize(static_cast<size_t>(size));

	if (size > 0 && handle->Read(outData.data(), size) != size)
	{
		return false;
	}

	return true;
}

bool TNgine::FileSystem::VirtualFileSystem::ReadText(const Path& path, std::string& outText) const
{
	std::vector<byte> data;
	if (!ReadAll(path, data))
	{
		return false;
	}

	outText.assign(reinterpret_cast<const char*>(data.data()), data.size());
	return true;
}

std::optional<TNgine::FileSystem::Path> TNgine::FileSystem::VirtualFileSystem::ResolveDiskPath(const Path& path) const
{
	std::optional<Path> result;

	ForEachMatch(path, [&](IVirtualProvider& provider, const Path& local)
	{
		if (!provider.Exists(local))
		{
			return false;
		}

		result = provider.ResolveDiskPath(local);
		return result.has_value();
	});

	return result;
}

std::optional<TNgine::FileSystem::Path> TNgine::FileSystem::VirtualFileSystem::ResolveWritePath(const Path& path) const
{
	std::optional<Path> result;

	ForEachMatch(path, [&](IVirtualProvider& provider, const Path& local)
	{
		result = provider.ResolveDiskPath(local);
		return result.has_value();
	});

	return result;
}

std::vector<TNgine::FileSystem::Path> TNgine::FileSystem::VirtualFileSystem::GetMountedDiskRoots() const
{
	std::lock_guard<std::mutex> lock(m_Mutex);

	std::vector<Path> roots;
	for (const MountPoint& mount : m_MountPoints)
	{
		if (auto root = mount.Provider->GetDiskRoot())
		{
			if (std::find(roots.begin(), roots.end(), *root) == roots.end())
			{
				roots.push_back(*root);
			}
		}
	}
	return roots;
}
