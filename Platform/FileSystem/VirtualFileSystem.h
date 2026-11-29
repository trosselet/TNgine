#ifndef VIRTUAL_FILE_SYSTEM_H__INCLUDED
#define VIRTUAL_FILE_SYSTEM_H__INCLUDED

#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "FileProvider/IVirtualFileProvider.h"
#include "FileProvider/DiskFileProvider.h"
#include "FileProvider/MemoryFileProvider.h"
#include "Path.h"

namespace TNgine
{
	namespace FileSystem
	{
		// Maps virtual paths such as "Shaders://triangle.vert" to providers.
		// Several providers can be mounted on the same prefix: they form an overlay,
		// the most recently mounted one wins when the file exists in several.
		// Typical dev setup: build output mounted first, source Content/ mounted last
		// so edits in the repository are seen (and hot reloaded) immediately.
		class VirtualFileSystem
		{
		public:

			static VirtualFileSystem& Instance();

			void Mount(const std::string& virtualRoot, std::shared_ptr<IVirtualProvider> provider);
			void Unmount(const std::string& virtualRoot);

			bool Exists(const Path& path) const;

			std::unique_ptr<FileHandle> Open(const Path& path, FileMode mode) const;

			// Reads a whole file. Returns false if it does not exist.
			bool ReadAll(const Path& path, std::vector<byte>& outData) const;
			bool ReadText(const Path& path, std::string& outText) const;

			// Disk location of a virtual file (first existing in overlay order).
			std::optional<Path> ResolveDiskPath(const Path& path) const;

			// Disk location where a virtual file should be written: newest disk mount of its root,
			// whether or not the file exists yet.
			std::optional<Path> ResolveWritePath(const Path& path) const;

			// Every disk directory mounted (for file watching).
			std::vector<Path> GetMountedDiskRoots() const;

		private:
			struct MountPoint
			{
				std::string VirtualRoot;
				std::shared_ptr<IVirtualProvider> Provider;
			};

			// Calls fn(provider, localPath) for matching mounts, newest first, until fn returns true.
			template<typename Fn>
			bool ForEachMatch(const Path& path, Fn&& fn) const;

		private:
			mutable std::mutex m_Mutex;
			std::vector<MountPoint> m_MountPoints;
		};
	}
}

#endif // !VIRTUAL_FILE_SYSTEM_H__INCLUDED
