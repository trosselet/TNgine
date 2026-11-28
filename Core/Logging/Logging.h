#ifndef LOGGING_H__INCLUDED
#define LOGGING_H__INCLUDED

#include <memory>
#include <mutex>
#include <string>

#include <spdlog/spdlog.h>

enum class LogTarget
{
    CONSOLE_LOG,
    FILE_LOG,
    CONSOLE_FILE_LOG
};

namespace TNgine::Core
{
    class Log
    {
    public:

        // Optional: called by the application to choose the log file.
        // If never called, the logger is created lazily on first use.
        void Create(const std::string& filename = "TNgine.log");

        void SetLevel(spdlog::level::level_enum level);

        template<typename... Args>
        void Trace(LogTarget target, spdlog::format_string_t<Args...> fmt, Args&&... args)
        {
            Get(target)->trace(fmt, std::forward<Args>(args)...);
        }

        template<typename... Args>
        void Info(LogTarget target, spdlog::format_string_t<Args...> fmt, Args&&... args)
        {
            Get(target)->info(fmt, std::forward<Args>(args)...);
        }

        template<typename... Args>
        void Warn(LogTarget target, spdlog::format_string_t<Args...> fmt, Args&&... args)
        {
            Get(target)->warn(fmt, std::forward<Args>(args)...);
        }

        template<typename... Args>
        void Error(LogTarget target, spdlog::format_string_t<Args...> fmt, Args&&... args)
        {
            Get(target)->error(fmt, std::forward<Args>(args)...);
        }

        static Log& Instance();

    private:

        spdlog::logger* Get(LogTarget target)
        {
            std::call_once(m_InitFlag, [this]() { CreateInternal("TNgine.log"); });

            switch (target)
            {
            case LogTarget::FILE_LOG:         return m_FileLogger.get();
            case LogTarget::CONSOLE_FILE_LOG: return m_ConsoleFileLogger.get();
            case LogTarget::CONSOLE_LOG:
            default:                          return m_ConsoleLogger.get();
            }
        }

        void CreateInternal(const std::string& filename);

    private:

        std::once_flag m_InitFlag;

        std::shared_ptr<spdlog::logger> m_ConsoleLogger;
        std::shared_ptr<spdlog::logger> m_FileLogger;
        std::shared_ptr<spdlog::logger> m_ConsoleFileLogger;
    };
}

#endif // !LOGGING_H__INCLUDED
