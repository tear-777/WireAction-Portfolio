#pragma once

#include <cassert>
#include <string_view>

enum class LogLevel
{
    Info,
    Warning,
    Error
};

/**
 * @brief Visual Studioの出力ウィンドウへログを表示します。
 */
class Logger
{
public:
    Logger() = delete;

    static void Write(
        LogLevel level,
        std::string_view message,
        const char* file,
        int line);
};

#define LOG_INFO(message)                       \
    Logger::Write(                              \
        LogLevel::Info,                         \
        message,                                \
        __FILE__,                               \
        __LINE__)

#define LOG_WARNING(message)                    \
    Logger::Write(                              \
        LogLevel::Warning,                      \
        message,                                \
        __FILE__,                               \
        __LINE__)

#define LOG_ERROR(message)                      \
    Logger::Write(                              \
        LogLevel::Error,                        \
        message,                                \
        __FILE__,                               \
        __LINE__)

#ifdef _DEBUG

#define ENGINE_ASSERT(condition, message)       \
    do                                          \
    {                                           \
        if (!(condition))                       \
        {                                       \
            LOG_ERROR(message);                 \
            assert(condition);                  \
        }                                       \
    } while (false)

#else

#define ENGINE_ASSERT(condition, message)       \
    ((void)0)

#endif