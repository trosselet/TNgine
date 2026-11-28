#include <Platform/FileSystem/IFileWatcher.h>

#ifdef TNGINE_OS_LINUX

#include <sys/inotify.h>
#include <poll.h>
#include <unistd.h>

#include <unordered_map>
#include <filesystem>
#include <system_error>

namespace TNgine::FileSystem
{
	// inotify is not recursive: every sub-directory gets its own watch, and
	// directories created later are added on the fly.
	class LinFileWatcher final : public IFileWatcher
	{
	public:
		~LinFileWatcher() override { Shutdown(); }

		bool Init(const std::vector<Path>& directories, FileChangeCallback emit) override
		{
			m_Emit = std::move(emit);

			m_Fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
			if (m_Fd < 0)
			{
				CLOG_ERROR("FileWatcher: inotify_init1 failed");
				return false;
			}

			for (const Path& dir : directories)
			{
				AddRecursive(std::filesystem::path(dir.String()));
			}

			return !m_Watches.empty();
		}

		void WaitForChanges(uint32 timeoutMs) override
		{
			if (m_Fd < 0)
			{
				usleep(timeoutMs * 1000);
				return;
			}

			pollfd pfd{ m_Fd, POLLIN, 0 };
			int ready = poll(&pfd, 1, static_cast<int>(timeoutMs));
			if (ready <= 0 || !(pfd.revents & POLLIN))
			{
				return;
			}

			alignas(inotify_event) char buffer[16 * 1024];

			while (true)
			{
				ssize_t length = read(m_Fd, buffer, sizeof(buffer));
				if (length <= 0)
				{
					break;
				}

				for (ssize_t i = 0; i < length;)
				{
					const auto* event = reinterpret_cast<const inotify_event*>(&buffer[i]);
					Handle(*event);
					i += static_cast<ssize_t>(sizeof(inotify_event) + event->len);
				}
			}
		}

		void Shutdown() override
		{
			if (m_Fd >= 0)
			{
				for (auto& [wd, path] : m_Watches)
				{
					inotify_rm_watch(m_Fd, wd);
				}
				close(m_Fd);
				m_Fd = -1;
			}
			m_Watches.clear();
		}

	private:
		void AddRecursive(const std::filesystem::path& root)
		{
			AddWatch(root);

			std::error_code ec;
			for (auto it = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, ec);
				it != std::filesystem::recursive_directory_iterator(); it.increment(ec))
			{
				if (ec) break;
				if (it->is_directory(ec))
				{
					AddWatch(it->path());
				}
			}
		}

		void AddWatch(const std::filesystem::path& dir)
		{
			constexpr uint32_t mask = IN_CREATE | IN_DELETE | IN_CLOSE_WRITE | IN_MODIFY | IN_MOVED_FROM | IN_MOVED_TO;

			int wd = inotify_add_watch(m_Fd, dir.c_str(), mask);
			if (wd < 0)
			{
				CLOG_ERROR("FileWatcher: failed to watch {}", dir.generic_string());
				return;
			}
			m_Watches[wd] = dir;
		}

		void Handle(const inotify_event& event)
		{
			auto it = m_Watches.find(event.wd);
			if (it == m_Watches.end() || event.len == 0)
			{
				return;
			}

			std::filesystem::path fullPath = it->second / event.name;

			if ((event.mask & IN_ISDIR) && (event.mask & (IN_CREATE | IN_MOVED_TO)))
			{
				AddRecursive(fullPath);
			}

			FileChangeEvent e;
			e.FilePath = Path(fullPath.lexically_normal().generic_string());

			if (event.mask & IN_CREATE)                        e.Action = FileAction::Added;
			else if (event.mask & IN_DELETE)                   e.Action = FileAction::Removed;
			else if (event.mask & (IN_CLOSE_WRITE | IN_MODIFY)) e.Action = FileAction::Modified;
			else if (event.mask & IN_MOVED_TO)                 e.Action = FileAction::Renamed;
			else if (event.mask & IN_MOVED_FROM)               e.Action = FileAction::Removed;
			else return;

			m_Emit(e);
		}

	private:
		int m_Fd = -1;
		std::unordered_map<int, std::filesystem::path> m_Watches;
		FileChangeCallback m_Emit;
	};

	std::unique_ptr<IFileWatcher> CreatePlatformFileWatcher()
	{
		return std::make_unique<LinFileWatcher>();
	}
}

#endif // TNGINE_OS_LINUX
