#include "Logging.h"

#include <chrono>
#include <vector>

#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>

void TNgine::Core::Log::Create(const std::string& filename)
{
	std::call_once(m_InitFlag, [this, &filename]() { CreateInternal(filename); });
}

void TNgine::Core::Log::CreateInternal(const std::string& filename)
{
	// Sinks are shared between loggers so the file is opened only once.
	auto consoleSink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
	consoleSink->set_pattern("%^[%T.%e] [%L] %v%$");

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
		m_ConsoleLogger = std::make_shared<spdlog::logger>("console", spdlog::sinks_init_list{ consoleSink, fileSink });
		m_FileLogger = std::make_shared<spdlog::logger>("file", fileSink);
		m_ConsoleFileLogger = std::make_shared<spdlog::logger>("console_file", spdlog::sinks_init_list{ consoleSink, fileSink });
	}
	else
	{
		m_ConsoleLogger = std::make_shared<spdlog::logger>("console", consoleSink);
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
