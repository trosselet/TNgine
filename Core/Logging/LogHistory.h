#ifndef LOG_HISTORY_H__INCLUDED
#define LOG_HISTORY_H__INCLUDED

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace TNgine::Core
{
	enum class LogLevel : uint8_t { Trace, Info, Warning, Error };

	struct LogEntry
	{
		LogLevel Level = LogLevel::Info;
		std::string Time;      // "12:34:56"
		std::string Message;
		uint64_t Index = 0;    // increases with every message (0 = first of the session)
	};

	// The last messages of the engine log (CLOG_*), kept in memory for in-app consoles.
	// Thread safe: messages may come from any thread.
	class LogHistory
	{
	public:
		static LogHistory& Instance();

		void Add(LogLevel level, std::string time, std::string message);
		// Copies the kept messages (oldest first).
		void Snapshot(std::vector<LogEntry>& out) const;
		void Clear();

		// Messages per level since the last Clear() (warnings and errors badge).
		size_t GetCount(LogLevel level) const;
		uint64_t GetTotal() const;   // every message ever added (detects new ones)

		size_t Capacity = 2000;

	private:
		mutable std::mutex m_Mutex;
		std::deque<LogEntry> m_Entries;
		size_t m_Counts[4] = {};
		uint64_t m_Total = 0;
	};
}

#endif // !LOG_HISTORY_H__INCLUDED
