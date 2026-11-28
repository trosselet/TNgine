#include "FileWatcher.h"

#include <algorithm>
#include <Core/Threads/ThreadUtils.hpp>

TNgine::FileSystem::FileWatcher& TNgine::FileSystem::FileWatcher::Instance()
{
	static FileWatcher instance;
	return instance;
}

TNgine::FileSystem::FileWatcher::~FileWatcher()
{
	Stop();
}

void TNgine::FileSystem::FileWatcher::Watch(const Path& directory)
{
	Path absolute = directory.Absolute().Normalize();

	if (!absolute.Exists())
	{
		CLOG_WARN("FileWatcher: directory does not exist: {}", absolute.String());
		return;
	}

	// Watches are recursive: skip a directory already covered by a parent, and drop
	// children covered by the new one (otherwise every change is reported twice).
	auto isInside = [](const Path& child, const Path& parent)
	{
		std::string c = child.String();
		std::string p = parent.String();
		if (!p.empty() && p.back() != '/') p += '/';
		if (!c.empty() && c.back() != '/') c += '/';
		return c.compare(0, p.size(), p) == 0;
	};

	for (const Path& existing : m_Directories)
	{
		if (isInside(absolute, existing))
		{
			return;
		}
	}

	std::erase_if(m_Directories, [&](const Path& existing) { return isInside(existing, absolute); });

	m_Directories.push_back(absolute);

	if (m_Running)
	{
		Stop();
		Start();
	}
}

void TNgine::FileSystem::FileWatcher::Unwatch(const Path& directory)
{
	Path absolute = directory.Absolute().Normalize();

	auto it = std::find(m_Directories.begin(), m_Directories.end(), absolute);
	if (it == m_Directories.end())
	{
		return;
	}

	m_Directories.erase(it);

	if (m_Running)
	{
		Stop();
		if (!m_Directories.empty())
		{
			Start();
		}
	}
}

void TNgine::FileSystem::FileWatcher::Start()
{
	if (m_Running || m_Directories.empty())
	{
		return;
	}

	m_Running = true;

	// The directory list is copied: the thread never touches m_Directories.
	m_Thread = Thread([this, dirs = m_Directories]() mutable
	{
		WatchLoop(std::move(dirs));
	});
}

void TNgine::FileSystem::FileWatcher::Stop()
{
	m_Running = false;

	if (m_Thread.Joinable())
	{
		m_Thread.Join();
	}
}

uint64 TNgine::FileSystem::FileWatcher::Subscribe(FileChangeCallback callback)
{
	uint64 id = m_NextId++;
	m_Subscribers.push_back({ id, std::move(callback) });
	return id;
}

void TNgine::FileSystem::FileWatcher::Unsubscribe(uint64 id)
{
	std::erase_if(m_Subscribers, [id](const Subscriber& s) { return s.Id == id; });
}

void TNgine::FileSystem::FileWatcher::Dispatch()
{
	std::vector<FileChangeEvent> events;

	{
		std::lock_guard<std::mutex> lock(m_QueueMutex);
		events.swap(m_PendingEvents);
	}

	for (const FileChangeEvent& event : events)
	{
		for (const Subscriber& subscriber : m_Subscribers)
		{
			subscriber.Callback(event);
		}
	}
}

void TNgine::FileSystem::FileWatcher::PushEvent(const FileChangeEvent& event)
{
	std::lock_guard<std::mutex> lock(m_QueueMutex);
	m_PendingEvents.push_back(event);
}

void TNgine::FileSystem::FileWatcher::WatchLoop(std::vector<Path> directories)
{
	ThreadUtils::SetCurrentThreadName("TNgine FileWatcher");

	std::unique_ptr<IFileWatcher> watcher = CreatePlatformFileWatcher();

	if (!watcher || !watcher->Init(directories, [this](const FileChangeEvent& e) { PushEvent(e); }))
	{
		CLOG_ERROR("FileWatcher: failed to initialize platform watcher");
		m_Running = false;
		return;
	}

	for (const Path& dir : directories)
	{
		CLOG_INFO("FileWatcher: watching {}", dir.String());
	}

	// Bounded wait: the loop notices Stop() within ~100 ms without any
	// cross-thread cancellation tricks.
	while (m_Running)
	{
		watcher->WaitForChanges(100);
	}

	watcher->Shutdown();
}
