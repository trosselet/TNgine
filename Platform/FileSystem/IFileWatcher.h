#ifndef I_FILE_WATCHER_H__INCLUDED
#define I_FILE_WATCHER_H__INCLUDED

#include <functional>
#include <memory>
#include <vector>

#include "Path.h"

namespace TNgine
{
	namespace FileSystem
	{
		enum class FileAction
		{
			Added,
			Removed,
			Modified,
			Renamed
		};

		struct FileChangeEvent
		{
			FileAction Action = FileAction::Modified;
			// Absolute path, generic ('/') separators.
			Path FilePath;
		};

		using FileChangeCallback = std::function<void(const FileChangeEvent&)>;

		// OS-specific directory watcher. All methods are called from the watcher thread.
		class IFileWatcher
		{
		public:
			virtual ~IFileWatcher() = default;

			// Start watching the given directories (recursively).
			virtual bool Init(const std::vector<Path>& directories, FileChangeCallback emit) = 0;

			// Block for at most `timeoutMs`, emitting any change that happened meanwhile.
			virtual void WaitForChanges(uint32 timeoutMs) = 0;

			virtual void Shutdown() = 0;
		};

		// Implemented once per platform (WinFileWatcher.cpp / LinFileWatcher.cpp / MacFileWatcher.cpp).
		std::unique_ptr<IFileWatcher> CreatePlatformFileWatcher();
	}
}

#endif // !I_FILE_WATCHER_H__INCLUDED
