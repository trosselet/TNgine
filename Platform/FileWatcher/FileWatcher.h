#ifndef FILE_WATCHER_H__INCLUDED
#define FILE_WATCHER_H__INCLUDED

#include <mutex>
#include <vector>

#include <Platform/FileSystem/IFileWatcher.h>

#include <Core/Threads/Atomic.h>
#include <Core/Threads/Thread.h>

namespace TNgine
{
	namespace FileSystem
	{
		// Watches directories on a background thread and delivers changes on the
		// main thread through Dispatch(). Thread-safe, cross-platform
		// (ReadDirectoryChangesW / inotify / FSEvents).
		//
		//   auto id = FileWatcher::Instance().Subscribe([](const FileChangeEvent& e) { ... });
		//   FileWatcher::Instance().Watch("Content/");
		//   FileWatcher::Instance().Start();
		//   ... every frame: FileWatcher::Instance().Dispatch();
		class FileWatcher
		{
		public:
			static FileWatcher& Instance();
			~FileWatcher();

			FileWatcher(const FileWatcher&) = delete;
			FileWatcher& operator=(const FileWatcher&) = delete;

			// Adds a directory (recursive). Safe to call while running (restarts the watcher thread).
			void Watch(const Path& directory);
			void Unwatch(const Path& directory);

			void Start();
			void Stop();
			bool IsRunning() const { return m_Running; }

			[[nodiscard]] uint64 Subscribe(FileChangeCallback callback);
			void Unsubscribe(uint64 id);

			// Main thread: forwards queued events to subscribers.
			void Dispatch();

		private:
			FileWatcher() = default;
			void WatchLoop(std::vector<Path> directories);
			void PushEvent(const FileChangeEvent& event);

		private:
			struct Subscriber
			{
				uint64 Id;
				FileChangeCallback Callback;
			};

			std::vector<Path> m_Directories;
			std::vector<Subscriber> m_Subscribers;
			uint64 m_NextId = 1;

			std::mutex m_QueueMutex;
			std::vector<FileChangeEvent> m_PendingEvents;

			TNgine::Thread m_Thread;
			TNgine::Atomic<bool> m_Running = false;
		};
	}
}

#endif // !FILE_WATCHER_H__INCLUDED
