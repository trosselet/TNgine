#include <Platform/FileSystem/IFileWatcher.h>

#ifdef TNGINE_OS_MAC

#include <CoreServices/CoreServices.h>
#include <dispatch/dispatch.h>
#include <unistd.h>

namespace TNgine::FileSystem
{
	// FSEvents is natively recursive. Events are delivered on a private serial
	// dispatch queue (no run loop needed, unlike the previous implementation whose
	// stream was scheduled on the main thread's run loop and never fired).
	class MacFileWatcher final : public IFileWatcher
	{
	public:
		~MacFileWatcher() override { Shutdown(); }

		bool Init(const std::vector<Path>& directories, FileChangeCallback emit) override
		{
			m_Emit = std::move(emit);

			CFMutableArrayRef paths = CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks);
			for (const Path& dir : directories)
			{
				CFStringRef str = CFStringCreateWithCString(nullptr, dir.String().c_str(), kCFStringEncodingUTF8);
				CFArrayAppendValue(paths, str);
				CFRelease(str);
			}

			FSEventStreamContext context{ 0, this, nullptr, nullptr, nullptr };

			m_Stream = FSEventStreamCreate(nullptr, &MacFileWatcher::Callback, &context, paths,
				kFSEventStreamEventIdSinceNow, 0.05,
				kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagNoDefer);

			CFRelease(paths);

			if (!m_Stream)
			{
				return false;
			}

			m_Queue = dispatch_queue_create("com.tngine.filewatcher", DISPATCH_QUEUE_SERIAL);
			FSEventStreamSetDispatchQueue(m_Stream, m_Queue);

			return FSEventStreamStart(m_Stream);
		}

		void WaitForChanges(uint32 timeoutMs) override
		{
			// Events arrive asynchronously on m_Queue; nothing to pump here.
			usleep(timeoutMs * 1000);
		}

		void Shutdown() override
		{
			if (m_Stream)
			{
				FSEventStreamStop(m_Stream);
				FSEventStreamInvalidate(m_Stream);
				FSEventStreamRelease(m_Stream);
				m_Stream = nullptr;
			}

			if (m_Queue)
			{
				dispatch_release(m_Queue);
				m_Queue = nullptr;
			}
		}

	private:
		static void Callback(ConstFSEventStreamRef, void* clientInfo, size_t numEvents, void* eventPaths,
			const FSEventStreamEventFlags eventFlags[], const FSEventStreamEventId[])
		{
			auto* watcher = static_cast<MacFileWatcher*>(clientInfo);
			char** paths = static_cast<char**>(eventPaths);

			for (size_t i = 0; i < numEvents; ++i)
			{
				const FSEventStreamEventFlags flags = eventFlags[i];

				FileChangeEvent e;
				e.FilePath = Path(paths[i]);

				if (flags & kFSEventStreamEventFlagItemRemoved)       e.Action = FileAction::Removed;
				else if (flags & kFSEventStreamEventFlagItemRenamed)  e.Action = FileAction::Renamed;
				else if (flags & kFSEventStreamEventFlagItemModified) e.Action = FileAction::Modified;
				else if (flags & kFSEventStreamEventFlagItemCreated)  e.Action = FileAction::Added;
				else                                                  e.Action = FileAction::Modified;

				watcher->m_Emit(e);
			}
		}

	private:
		FSEventStreamRef m_Stream = nullptr;
		dispatch_queue_t m_Queue = nullptr;
		FileChangeCallback m_Emit;
	};

	std::unique_ptr<IFileWatcher> CreatePlatformFileWatcher()
	{
		return std::make_unique<MacFileWatcher>();
	}
}

#endif // TNGINE_OS_MAC
