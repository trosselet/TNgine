#pragma once

#include <cstdlib>

#include "../define.h"

// Logging is enabled in every configuration by default (spdlog is cheap and
// runtime-filterable). Define TNGINE_DISABLE_LOGGING to compile it out.
#if !defined(TNGINE_DISABLE_LOGGING)
#define TNGINE_LOGGING_ENABLED
#endif

#ifdef TNGINE_LOGGING_ENABLED

#include "../Logging/Logging.h"

#define CLOG_TRACE(...) TNgine::Core::Log::Instance().Trace(LogTarget::CONSOLE_LOG, __VA_ARGS__)
#define CLOG_INFO(...)  TNgine::Core::Log::Instance().Info(LogTarget::CONSOLE_LOG, __VA_ARGS__)
#define CLOG_WARN(...)  TNgine::Core::Log::Instance().Warn(LogTarget::CONSOLE_LOG, __VA_ARGS__)
#define CLOG_ERROR(...) TNgine::Core::Log::Instance().Error(LogTarget::CONSOLE_LOG, __VA_ARGS__)

#define FLOG_INFO(...)  TNgine::Core::Log::Instance().Info(LogTarget::FILE_LOG, __VA_ARGS__)
#define FLOG_WARN(...)  TNgine::Core::Log::Instance().Warn(LogTarget::FILE_LOG, __VA_ARGS__)
#define FLOG_ERROR(...) TNgine::Core::Log::Instance().Error(LogTarget::FILE_LOG, __VA_ARGS__)

#define CFLOG_INFO(...)  TNgine::Core::Log::Instance().Info(LogTarget::CONSOLE_FILE_LOG, __VA_ARGS__)
#define CFLOG_WARN(...)  TNgine::Core::Log::Instance().Warn(LogTarget::CONSOLE_FILE_LOG, __VA_ARGS__)
#define CFLOG_ERROR(...) TNgine::Core::Log::Instance().Error(LogTarget::CONSOLE_FILE_LOG, __VA_ARGS__)

#define TNGINE_ERROR(...) CFLOG_ERROR(__VA_ARGS__)

#else

#define CLOG_TRACE(...)
#define CLOG_INFO(...)
#define CLOG_WARN(...)
#define CLOG_ERROR(...)

#define FLOG_INFO(...)
#define FLOG_WARN(...)
#define FLOG_ERROR(...)

#define CFLOG_INFO(...)
#define CFLOG_WARN(...)
#define CFLOG_ERROR(...)

#define TNGINE_ERROR(...)

#endif // TNGINE_LOGGING_ENABLED

#ifdef TNGINE_ENABLE_ASSERTS

// Usage: TNGINE_ASSERT(cond) or TNGINE_ASSERT(cond, "message {}", value)
#define TNGINE_ASSERT(condition, ...) \
	do { \
		if (!(condition)) { \
			TNGINE_ERROR("Assertion failed: {} ({}:{})", #condition, __FILE__, __LINE__); \
			__VA_OPT__(TNGINE_ERROR(__VA_ARGS__);) \
			TNGINE_DEBUGBREAK(); \
			std::abort(); \
		} \
	} while (false)

#else

#define TNGINE_ASSERT(condition, ...) ((void)0)

#endif // TNGINE_ENABLE_ASSERTS

#define TNGINE_STATIC_ASSERT(condition, msg) static_assert(condition, "Static assertion failed: " msg)

#ifdef TNGINE_ENABLE_PROFILING

#define TNGINE_CONCAT_INNER(a, b) a##b
#define TNGINE_CONCAT(a, b) TNGINE_CONCAT_INNER(a, b)

#define PROFILE_SCOPE(name) \
    ProfileScope __profile_scope(name)

#define PROFILE_TIMEPOINT(label) \
    __profile_scope.TimePoint(label)

#else

#define PROFILE_SCOPE(name)
#define PROFILE_TIMEPOINT(label)

#endif // TNGINE_ENABLE_PROFILING

#define TALLOC(allocator, size) \
    allocator.Allocate(size, __FILE__, __LINE__)

#define TFREE(allocator, ptr) \
    allocator.Free(ptr)
