#include "TextureShader.h"

#include <d3dcompiler.h>
#include <Windows.h>

#include "../Core/HResult.h"
#include "Renderer.h"

#pragma comment(lib, "d3dcompiler.lib")

namespace
{
    /**
     * @brief 頂点シェーダーへ渡す行列データです。
     */
    struct TransformBufferData
    {
        DirectX::XMFLOAT4X4 worldViewProjection;
    };

    /**
     * @brief HLSLのコンパイルエラーを出力します。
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

        if (errorMessage == nullptr)
        {
            return;
        }

        OutputDebugStringA(
            "Texture shader compilation error:\n");

        OutputDebugStringA(errorMessage);
        OutputDebugStringA("\n");
    }
}

bool TextureShader::Initialize()
{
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
            L"Shaders/Texture/TextureVS.hlsl",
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
            "D3DCompileFromFile TextureVS.hlsl");

        Shutdown();
        return false;
    }

    errorBlob.Reset();

    // ピクセルシェーダーをコンパイル
    result =
        D3DCompileFromFile(
            L"Shaders/Texture/TexturePS.hlsl",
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
            "D3DCompileFromFile TexturePS.hlsl");

        Shutdown();
        return false;
    }

    ID3D11Device* device =
        Renderer::GetDevice();

    if (device == nullptr)
    {
        OutputDebugStringA(
            "TextureShader::Initialize: "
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
        "ID3D11Device::CreateVertexShader "
        "for TextureShader"))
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
        "ID3D11Device::CreatePixelShader "
        "for TextureShader"))
    {
        Shutdown();
        return false;
    }

    // VertexPositionTextureと対応させる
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
            "TEXCOORD",
            0,
            DXGI_FORMAT_R32G32_FLOAT,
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
        "ID3D11Device::CreateInputLayout "
        "for TextureShader"))
    {
        Shutdown();
        return false;
    }

    // WVP行列用の定数バッファを作成
    D3D11_BUFFER_DESC
        transformBufferDescription{};

    transformBufferDescription.ByteWidth =
        sizeof(TransformBufferData);

    transformBufferDescription.Usage =
        D3D11_USAGE_DEFAULT;

    transformBufferDescription.BindFlags =
        D3D11_BIND_CONSTANT_BUFFER;

    transformBufferDescription.CPUAccessFlags = 0;
    transformBufferDescription.MiscFlags = 0;
    transformBufferDescription.StructureByteStride = 0;

    result =
        device->CreateBuffer(
            &transformBufferDescription,
            nullptr,
            s_transformBuffer.GetAddressOf());

    if (!DX_CHECK(
        result,
        "ID3D11Device::CreateBuffer "
        "for TextureShader transform buffer"))
    {
        Shutdown();
        return false;
    }

    return true;
}

void TextureShader::SetWorldViewProjection(
    const DirectX::XMMATRIX& matrix)
{
    ID3D11DeviceContext* context =
        Renderer::GetDeviceContext();

    if (context == nullptr ||
        !s_transformBuffer)
    {
        return;
    }

    TransformBufferData bufferData{};

    // DirectXMathの行列をHLSL用に転置
    const DirectX::XMMATRIX transposedMatrix =
        DirectX::XMMatrixTranspose(matrix);

    DirectX::XMStoreFloat4x4(
        &bufferData.worldViewProjection,
        transposedMatrix);

    context->UpdateSubresource(
        s_transformBuffer.Get(),
        0,
        nullptr,
        &bufferData,
        0,
        0);
}

void TextureShader::Bind()
{
    ID3D11DeviceContext* context =
        Renderer::GetDeviceContext();

    if (context == nullptr)
    {
        return;
    }

    context->IASetInputLayout(
        s_inputLayout.Get());

    context->VSSetShader(
        s_vertexShader.Get(),
        nullptr,
        0);

    context->PSSetShader(
        s_pixelShader.Get(),
        nullptr,
        0);

    ID3D11Buffer* constantBuffers[]
    {
        s_transformBuffer.Get()
    };

    context->VSSetConstantBuffers(
        0,
        1,
        constantBuffers);
}

void TextureShader::Shutdown()
{
    s_transformBuffer.Reset();
    s_inputLayout.Reset();
    s_pixelShader.Reset();
    s_vertexShader.Reset();
}