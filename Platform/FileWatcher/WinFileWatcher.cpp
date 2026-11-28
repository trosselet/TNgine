#include <Platform/FileSystem/IFileWatcher.h>

#ifdef TNGINE_OS_WINDOWS

#include <Windows.h>

namespace TNgine::FileSystem
{
	// Overlapped ReadDirectoryChangesW: one pending read per directory,
	// all waited on together with a timeout (never blocks Stop()).
	class WinFileWatcher final : public IFileWatcher
	{
	private:
		struct WatchedEntry
		{
			HANDLE DirectoryHandle = INVALID_HANDLE_VALUE;
			OVERLAPPED Overlapped = {};
			std::filesystem::path Directory;
			alignas(DWORD) byte Buffer[64 * 1024];
			bool Pending = false;
		};

	public:
		~WinFileWatcher() override { Shutdown(); }

		bool Init(const std::vector<Path>& directories, FileChangeCallback emit) override
		{
			m_Emit = std::move(emit);

			for (const Path& dir : directories)
			{
				auto entry = std::make_unique<WatchedEntry>();
				entry->Directory = std::filesystem::path(dir.String());

				entry->DirectoryHandle = CreateFileW(entry->Directory.wstring().c_str(),
					FILE_LIST_DIRECTORY,
					FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
					nullptr,
					OPEN_EXISTING,
					FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
					nullptr);

				if (entry->DirectoryHandle == INVALID_HANDLE_VALUE)
				{
					CLOG_ERROR("FileWatcher: failed to open directory {}", dir.String());
					continue;
				}

				entry->Overlapped.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);

				if (!Issue(*entry))
				{
					CloseHandle(entry->Overlapped.hEvent);
					CloseHandle(entry->DirectoryHandle);
					continue;
				}

				m_Entries.push_back(std::move(entry));
			}

			return !m_Entries.empty();
		}

		void WaitForChanges(uint32 timeoutMs) override
		{
			if (m_Entries.empty())
			{
				Sleep(timeoutMs);
				return;
			}

			std::vector<HANDLE> events;
			events.reserve(m_Entries.size());
			for (auto& entry : m_Entries)
			{
				events.push_back(entry->Overlapped.hEvent);
			}

			DWORD result = WaitForMultipleObjects(static_cast<DWORD>(events.size()), events.data(), FALSE, timeoutMs);

			if (result == WAIT_TIMEOUT || result == WAIT_FAILED)
			{
				return;
			}

			// Several directories may be signalled: service all of them.
			for (auto& entry : m_Entries)
			{
				if (WaitForSingleObject(entry->Overlapped.hEvent, 0) != WAIT_OBJECT_0)
				{
					continue;
				}

				DWORD bytes = 0;
				BOOL ok = GetOverlappedResult(entry->DirectoryHandle, &entry->Overlapped, &bytes, FALSE);
				entry->Pending = false;
				ResetEvent(entry->Overlapped.hEvent);

				if (ok && bytes > 0)
				{
					Parse(*entry);
				}

				Issue(*entry);
			}
		}

		void Shutdown() override
		{
			for (auto& entry : m_Entries)
			{
				if (entry->Pending)
				{
					CancelIoEx(entry->DirectoryHandle, &entry->Overlapped);
					DWORD bytes = 0;
					// Wait for the cancellation so the kernel no longer writes into Buffer.
					GetOverlappedResult(entry->DirectoryHandle, &entry->Overlapped, &bytes, TRUE);
				}

				CloseHandle(entry->Overlapped.hEvent);
				CloseHandle(entry->DirectoryHandle);
			}

			m_Entries.clear();
		}

	private:
		bool Issue(WatchedEntry& entry)
		{
			BOOL ok = ReadDirectoryChangesW(entry.DirectoryHandle,
				entry.Buffer,
				sizeof(entry.Buffer),
				TRUE,
				FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE,
				nullptr,
				&entry.Overlapped,
				nullptr);

			entry.Pending = ok == TRUE;
			return entry.Pending;
		}

		void Parse(WatchedEntry& entry)
		{
			const byte* cursor = entry.Buffer;

			while (true)
			{
				const auto* info = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(cursor);

				// Proper UTF-16 path (the old code truncated wide chars to char).
				std::wstring name(info->FileName, info->FileNameLength / sizeof(WCHAR));

				FileChangeEvent event;
				event.FilePath = Path((entry.Directory / std::filesystem::path(name)).lexically_normal().generic_string());

				bool emit = true;
				switch (info->Action)
				{
				case FILE_ACTION_ADDED:            event.Action = FileAction::Added; break;
				case FILE_ACTION_REMOVED:          event.Action = FileAction::Removed; break;
				case FILE_ACTION_MODIFIED:         event.Action = FileAction::Modified; break;
				case FILE_ACTION_RENAMED_NEW_NAME: event.Action = FileAction::Renamed; break;
				default:                           emit = false; break; // RENAMED_OLD_NAME
				}

				if (emit)
				{
					m_Emit(event);
				}

				if (info->NextEntryOffset == 0)
				{
					break;
				}

				cursor += info->NextEntryOffset;
			}
		}

	private:
		std::vector<std::unique_ptr<WatchedEntry>> m_Entries;
		FileChangeCallback m_Emit;
	};

	std::unique_ptr<IFileWatcher> CreatePlatformFileWatcher()
	{
		return std::make_unique<WinFileWatcher>();
	}
}

#endif // TNGINE_OS_WINDOWS
