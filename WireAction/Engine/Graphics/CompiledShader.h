#pragma once

#include <d3dcompiler.h>
#include <wrl/client.h>

#pragma comment(lib, "d3dcompiler.lib")

inline bool LoadCompiledShader(const wchar_t* path, Microsoft::WRL::ComPtr<ID3DBlob>& bytecode)
{
    if (SUCCEEDED(D3DReadFileToBlob(path, bytecode.ReleaseAndGetAddressOf())))
        return true;

    OutputDebugStringW(L"Failed to load compiled shader: ");
    OutputDebugStringW(path);
    OutputDebugStringW(L"\n");
    return false;
}
