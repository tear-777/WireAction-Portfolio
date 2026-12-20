#include "HResult.h"

#include <iomanip>
#include <sstream>
#include <string>

#include "Logger.h"

bool HResult::Check(
    HRESULT result,
    const char* operation,
    const char* file,
    int line)
{
    if (SUCCEEDED(result))
    {
        return true;
    }

    LPSTR systemMessageBuffer = nullptr;

    const DWORD formatFlags =
        FORMAT_MESSAGE_ALLOCATE_BUFFER |
        FORMAT_MESSAGE_FROM_SYSTEM |
        FORMAT_MESSAGE_IGNORE_INSERTS;

    const DWORD messageLength =
        FormatMessageA(
            formatFlags,
            nullptr,
            static_cast<DWORD>(result),
            MAKELANGID(
                LANG_NEUTRAL,
                SUBLANG_DEFAULT),
            reinterpret_cast<LPSTR>(
                &systemMessageBuffer),
            0,
            nullptr);

    std::string systemMessage;

    if (messageLength > 0 &&
        systemMessageBuffer != nullptr)
    {
        systemMessage.assign(
            systemMessageBuffer,
            messageLength);

        LocalFree(systemMessageBuffer);

        // 末尾の改行を削除
        while (!systemMessage.empty() &&
            (systemMessage.back() == '\r' ||
                systemMessage.back() == '\n'))
        {
            systemMessage.pop_back();
        }
    }
    else
    {
        systemMessage =
            "Unknown HRESULT error.";
    }

    std::ostringstream stream;

    stream
        << operation
        << " failed. HRESULT=0x"
        << std::uppercase
        << std::hex
        << std::setw(8)
        << std::setfill('0')
        << static_cast<unsigned long>(result)
        << " : "
        << systemMessage;

    Logger::Write(
        LogLevel::Error,
        stream.str(),
        file,
        line);

    return false;
}