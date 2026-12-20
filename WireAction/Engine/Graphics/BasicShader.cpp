#include "BasicShader.h"

#include <d3dcompiler.h>
#include <Windows.h>

#include "../Core/HResult.h"
#include "Renderer.h"

#pragma comment(lib, "d3dcompiler.lib")

namespace
{
    /**
     * @brief シェーダーのコンパイルエラーを出力します。
     */
    void OutputShaderError(
        ID3DBlob* errorBlob)
    {
        if (errorBlob == nullptr)
        {
            return;
        }

        const char* errorMessage =
            static_cast<const char*>(
                errorBlob->GetBufferPointer());

        if (errorMessage != nullptr)
        {
            OutputDebugStringA(
                "Shader compilation error:\n");

            OutputDebugStringA(errorMessage);
            OutputDebugStringA("\n");
        }
    }
}

bool BasicShader::Initialize()
{
    // 再初期化に備えて、既存のリソースを解放
    Shutdown();

    Microsoft::WRL::ComPtr<ID3DBlob>
        vertexShaderBlob;

    Microsoft::WRL::ComPtr<ID3DBlob>
        pixelShaderBlob;

    Microsoft::WRL::ComPtr<ID3DBlob>
        errorBlob;

    UINT compileFlags =
        D3DCOMPILE_ENABLE_STRICTNESS;

#if defined(_DEBUG)
    compileFlags |=
        D3DCOMPILE_DEBUG |
        D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

    // 頂点シェーダーをコンパイル
    HRESULT result =
        D3DCompileFromFile(
            L"Shaders/Basic/BasicVS.hlsl",
            nullptr,
            D3D_COMPILE_STANDARD_FILE_INCLUDE,
            "main",
            "vs_5_0",
            compileFlags,
            0,
            vertexShaderBlob.GetAddressOf(),
            errorBlob.GetAddressOf());

    if (FAILED(result))
    {
        OutputShaderError(errorBlob.Get());

        DX_CHECK(
            result,
            "D3DCompileFromFile BasicVS.hlsl");

        Shutdown();
        return false;
    }

    errorBlob.Reset();

    // ピクセルシェーダーをコンパイル
    result =
        D3DCompileFromFile(
            L"Shaders/Basic/BasicPS.hlsl",
            nullptr,
            D3D_COMPILE_STANDARD_FILE_INCLUDE,
            "main",
            "ps_5_0",
            compileFlags,
            0,
            pixelShaderBlob.GetAddressOf(),
            errorBlob.GetAddressOf());

    if (FAILED(result))
    {
        OutputShaderError(errorBlob.Get());

        DX_CHECK(
            result,
            "D3DCompileFromFile BasicPS.hlsl");

        Shutdown();
        return false;
    }

    ID3D11Device* device =
        Renderer::GetDevice();

    if (device == nullptr)
    {
        OutputDebugStringA(
            "BasicShader::Initialize: "
            "Renderer device is null.\n");

        Shutdown();
        return false;
    }

    // 頂点シェーダーを作成
    result =
        device->CreateVertexShader(
            vertexShaderBlob->GetBufferPointer(),
            vertexShaderBlob->GetBufferSize(),
            nullptr,
            s_vertexShader.GetAddressOf());

    if (!DX_CHECK(
        result,
        "ID3D11Device::CreateVertexShader"))
    {
        Shutdown();
        return false;
    }

    // ピクセルシェーダーを作成
    result =
        device->CreatePixelShader(
            pixelShaderBlob->GetBufferPointer(),
            pixelShaderBlob->GetBufferSize(),
            nullptr,
            s_pixelShader.GetAddressOf());

    if (!DX_CHECK(
        result,
        "ID3D11Device::CreatePixelShader"))
    {
        Shutdown();
        return false;
    }

    // 頂点データの構造を設定
    const D3D11_INPUT_ELEMENT_DESC inputElements[]
    {
        {
            "POSITION",
            0,
            DXGI_FORMAT_R32G32B32_FLOAT,
            0,
            0,
            D3D11_INPUT_PER_VERTEX_DATA,
            0
        },
        {
            "COLOR",
            0,
            DXGI_FORMAT_R32G32B32A32_FLOAT,
            0,
            12,
            D3D11_INPUT_PER_VERTEX_DATA,
            0
        }
    };

    // 入力レイアウトを作成
    result =
        device->CreateInputLayout(
            inputElements,
            2,
            vertexShaderBlob->GetBufferPointer(),
            vertexShaderBlob->GetBufferSize(),
            s_inputLayout.GetAddressOf());

    if (!DX_CHECK(
        result,
        "ID3D11Device::CreateInputLayout"))
    {
        Shutdown();
        return false;
    }

    // WVP行列用の定数バッファを設定
    D3D11_BUFFER_DESC
        transformBufferDescription{};

    transformBufferDescription.ByteWidth =
        sizeof(WorldMaterialConstants);

    transformBufferDescription.Usage =
        D3D11_USAGE_DEFAULT;

    transformBufferDescription.BindFlags =
        D3D11_BIND_CONSTANT_BUFFER;

    transformBufferDescription.CPUAccessFlags = 0;
    transformBufferDescription.MiscFlags = 0;
    transformBufferDescription.StructureByteStride = 0;

    // 定数バッファを作成
    result =
        device->CreateBuffer(
            &transformBufferDescription,
            nullptr,
            s_transformBuffer.GetAddressOf());

    if (!DX_CHECK(
        result,
        "ID3D11Device::CreateBuffer "
        "for transform buffer"))
    {
        Shutdown();
        return false;
    }

    return true;
}

void BasicShader::SetWorldViewProjection(
    const DirectX::XMMATRIX& matrix, const DirectX::XMMATRIX& world, const DistanceFog& fog)
{
    ID3D11DeviceContext* context =
        Renderer::GetDeviceContext();

    if (context == nullptr ||
        !s_transformBuffer)
    {
        return;
    }

    const WorldMaterialConstants bufferData(world, matrix, fog);

    // GPU側の定数バッファを更新
    context->UpdateSubresource(
        s_transformBuffer.Get(),
        0,
        nullptr,
        &bufferData,
        0,
        0);
}

void BasicShader::Bind()
{
    ID3D11DeviceContext* context =
        Renderer::GetDeviceContext();

    if (context == nullptr)
    {
        return;
    }

    // 頂点データの構造を設定
    context->IASetInputLayout(
        s_inputLayout.Get());

    // 頂点シェーダーを設定
    context->VSSetShader(
        s_vertexShader.Get(),
        nullptr,
        0);

    // ピクセルシェーダーを設定
    context->PSSetShader(
        s_pixelShader.Get(),
        nullptr,
        0);

    ID3D11Buffer* constantBuffers[]
    {
        s_transformBuffer.Get()
    };

    // 頂点シェーダーへ定数バッファを渡す
    context->VSSetConstantBuffers(
        0,
        1,
        constantBuffers);
    context->PSSetConstantBuffers(0, 1, constantBuffers);
}

void BasicShader::Shutdown()
{
    s_transformBuffer.Reset();
    s_inputLayout.Reset();
    s_pixelShader.Reset();
    s_vertexShader.Reset();
}
