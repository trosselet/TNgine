#include "LogHistory.h"

using namespace TNgine::Core;

LogHistory& LogHistory::Instance()
{
	static LogHistory history;
	return history;
}

void LogHistory::Add(LogLevel level, std::string time, std::string message)
{
	std::lock_guard<std::mutex> lock(m_Mutex);
	LogEntry entry;
	entry.Level = level;
	entry.Time = std::move(time);
	entry.Message = std::move(message);
	entry.Index = m_Total++;
	m_Entries.push_back(std::move(entry));
	++m_Counts[static_cast<size_t>(level)];
	while (m_Entries.size() > Capacity)
	{
		m_Entries.pop_front();
	}
}

void LogHistory::Snapshot(std::vector<LogEntry>& out) const
{
	std::lock_guard<std::mutex> lock(m_Mutex);
	out.assign(m_Entries.begin(), m_Entries.end());
}

void LogHistory::Clear()
{
	std::lock_guard<std::mutex> lock(m_Mutex);
	m_Entries.clear();
	for (size_t& count : m_Counts) count = 0;
}

size_t LogHistory::GetCount(LogLevel level) const
{
	std::lock_guard<std::mutex> lock(m_Mutex);
	return m_Counts[static_cast<size_t>(level)];
}

uint64_t LogHistory::GetTotal() const
{
	std::lock_guard<std::mutex> lock(m_Mutex);
	return m_Total;
}
