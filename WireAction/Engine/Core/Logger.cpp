#include "Logger.h"

#include <Windows.h>

#include <mutex>
#include <sstream>
#include <string>

namespace
{
    std::mutex logMutex;

    const char* GetLevelText(LogLevel level)
    {
        switch (level)
        {
        case LogLevel::Info:
            return "INFO";

        case LogLevel::Warning:
            return "WARNING";

        case LogLevel::Error:
            return "ERROR";

        default:
            return "UNKNOWN";
        }
    }
}

void Logger::Write(
    LogLevel level,
    std::string_view message,
    const char* file,
    int line)
{
    std::lock_guard<std::mutex> lock(logMutex);

    std::ostringstream stream;

    stream
        << "["
        << GetLevelText(level)
        << "] "
        << message
        << " ("
        << file
        << ":"
        << line
        << ")"
        << '\n';

    const std::string output =
        stream.str();

    OutputDebugStringA(
        output.c_str());
}