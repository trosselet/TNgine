#ifndef I_VIRTUAL_FILE_PROVIDER_H__INCLUDED
#define I_VIRTUAL_FILE_PROVIDER_H__INCLUDED

#include <optional>

#include "../Path.h"
#include "../FileHandle.h"

namespace TNgine
{
	namespace FileSystem
	{
		class IVirtualProvider
		{
		public:

			virtual ~IVirtualProvider() = default;
			virtual bool Exists(const Path& path) const = 0;
			virtual std::unique_ptr<FileHandle> Open(const Path& path, FileMode mode) = 0;

			// Real location on disk, if this provider is disk backed
			// (used by hot reload and external tools such as shader compilers).
			virtual std::optional<Path> ResolveDiskPath(const Path& /*path*/) const { return std::nullopt; }
			virtual std::optional<Path> GetDiskRoot() const { return std::nullopt; }
		};
	}
}

#endif // !I_VIRTUAL_FILE_PROVIDER_H__INCLUDED
