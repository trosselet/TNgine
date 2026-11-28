#ifndef DISK_FILE_PROVIDER_H__INCLUDED
#define DISK_FILE_PROVIDER_H__INCLUDED

#include "IVirtualFileProvider.h"

namespace TNgine
{
	namespace FileSystem
	{
		class DiskFileProvider : public IVirtualProvider
		{
		public:

			explicit DiskFileProvider(const Path& path);
			~DiskFileProvider() override = default;
			bool Exists(const Path& path) const override;
			std::unique_ptr<FileHandle> Open(const Path& path, FileMode mode) override;
			std::optional<Path> ResolveDiskPath(const Path& path) const override;
			std::optional<Path> GetDiskRoot() const override { return m_RootPath; }

		private:
			Path m_RootPath;
		};
	}
}

#endif // !DISK_FILE_PROVIDER_H__INCLUDED
