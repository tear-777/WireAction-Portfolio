#pragma once

#include <Windows.h>

class HResult
{
public:
    HResult() = delete;

    /**
     * @brief HRESULTを確認し、失敗時にログを出力します。
     */
    static bool Check(
        HRESULT result,
        const char* operation,
        const char* file,
        int line);
};

#define DX_CHECK(result, operation)              \
    HResult::Check(                              \
        result,                                  \
        operation,                               \
        __FILE__,                                \
        __LINE__)