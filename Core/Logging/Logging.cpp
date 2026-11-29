#include "Logging.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <vector>

#include <spdlog/sinks/base_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>

#include "LogHistory.h"

namespace
{
	// Feeds LogHistory (in-app consoles) with every message of the console loggers.
	class HistorySink final : public spdlog::sinks::base_sink<std::mutex>
	{
	protected:
		void sink_it_(const spdlog::details::log_msg& msg) override
		{
			using TNgine::Core::LogLevel;
			LogLevel level = LogLevel::Info;
			if (msg.level <= spdlog::level::debug) level = LogLevel::Trace;
			else if (msg.level == spdlog::level::warn) level = LogLevel::Warning;
			else if (msg.level >= spdlog::level::err) level = LogLevel::Error;

			const std::time_t seconds = std::chrono::system_clock::to_time_t(msg.time);
			std::tm local{};
#if defined(_WIN32)
			localtime_s(&local, &seconds);
#else
			localtime_r(&seconds, &local);
#endif
			char time[16];
			std::snprintf(time, sizeof(time), "%02d:%02d:%02d", local.tm_hour, local.tm_min, local.tm_sec);
			TNgine::Core::LogHistory::Instance().Add(level, time, std::string(msg.payload.data(), msg.payload.size()));
		}
		void flush_() override {}
	};
}

void TNgine::Core::Log::Create(const std::string& filename)
{
	std::call_once(m_InitFlag, [this, &filename]() { CreateInternal(filename); });
}

void TNgine::Core::Log::CreateInternal(const std::string& filename)
{
	// Sinks are shared between loggers so the file is opened only once.
	auto consoleSink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
	consoleSink->set_pattern("%^[%T.%e] [%L] %v%$");
	auto historySink = std::make_shared<HistorySink>();

	std::shared_ptr<spdlog::sinks::basic_file_sink_mt> fileSink;

	try
	{
		fileSink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(filename, true);
		fileSink->set_pattern("[%Y-%m-%d %T.%e] [%t] [%l] %v");
	}
	catch (const spdlog::spdlog_ex&)
	{
		// File not writable: keep console only.
	}

	if (fileSink)
	{
		// CLOG_* (used across the engine) goes to the console *and* the log file: an IDE
		// often hides the console, the file is what remains to diagnose a session.
		m_ConsoleLogger = std::make_shared<spdlog::logger>("console", spdlog::sinks_init_list{ consoleSink, fileSink, historySink });
		m_FileLogger = std::make_shared<spdlog::logger>("file", fileSink);
		m_ConsoleFileLogger = std::make_shared<spdlog::logger>("console_file", spdlog::sinks_init_list{ consoleSink, fileSink, historySink });
	}
	else
	{
		m_ConsoleLogger = std::make_shared<spdlog::logger>("console", spdlog::sinks_init_list{ consoleSink, historySink });
		m_FileLogger = m_ConsoleLogger;
		m_ConsoleFileLogger = m_ConsoleLogger;
	}

#ifdef TNGINE_DEBUG
	SetLevel(spdlog::level::trace);
#else
	SetLevel(spdlog::level::info);
#endif

	m_ConsoleFileLogger->flush_on(spdlog::level::warn);
	m_FileLogger->flush_on(spdlog::level::warn);
	m_ConsoleLogger->flush_on(spdlog::level::warn);

	// Periodic flush: the file stays useful even if the process is killed (debugger stop, crash).
	for (const auto& logger : { m_ConsoleLogger, m_FileLogger, m_ConsoleFileLogger })
	{
		if (!spdlog::get(logger->name()))
		{
			spdlog::register_logger(logger);
		}
	}
	spdlog::flush_every(std::chrono::seconds(1));
}

void TNgine::Core::Log::SetLevel(spdlog::level::level_enum level)
{
	if (m_ConsoleLogger) m_ConsoleLogger->set_level(level);
	if (m_FileLogger) m_FileLogger->set_level(level);
	if (m_ConsoleFileLogger) m_ConsoleFileLogger->set_level(level);
}

TNgine::Core::Log& TNgine::Core::Log::Instance()
{
	static Log instance;
	return instance;
}
