#include "LightingShader.h"

#include <d3dcompiler.h>
#include <Windows.h>

#include "../Core/HResult.h"
#include "Renderer.h"

#pragma comment(lib, "d3dcompiler.lib")

namespace
{
    struct LightBufferData
    {
        DirectX::XMFLOAT3 lightDirection;
        float lightPadding;

        DirectX::XMFLOAT4 lightColor;
        DirectX::XMFLOAT4 ambientColor;
        DirectX::XMFLOAT4 rimEyeAndStrength;
    };

    void OutputLightingShaderError(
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
            "Lighting shader compilation error:\n");

        OutputDebugStringA(errorMessage);
        OutputDebugStringA("\n");
    }
}

bool LightingShader::Initialize()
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
            L"Shaders/Lighting/LightingVS.hlsl",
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
        OutputLightingShaderError(
            errorBlob.Get());

        DX_CHECK(
            result,
            "D3DCompileFromFile LightingVS.hlsl");

        Shutdown();
        return false;
    }

    errorBlob.Reset();

    // ピクセルシェーダーをコンパイル
    result =
        D3DCompileFromFile(
            L"Shaders/Lighting/LightingPS.hlsl",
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
        OutputLightingShaderError(
            errorBlob.Get());

        DX_CHECK(
            result,
            "D3DCompileFromFile LightingPS.hlsl");

        Shutdown();
        return false;
    }

    ID3D11Device* device =
        Renderer::GetDevice();

    if (device == nullptr)
    {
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
        "for LightingShader"))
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
        "for LightingShader"))
    {
        Shutdown();
        return false;
    }

    // VertexPositionNormalTextureと対応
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
            "NORMAL",
            0,
            DXGI_FORMAT_R32G32B32_FLOAT,
            0,
            12,
            D3D11_INPUT_PER_VERTEX_DATA,
            0
        },
        {
            "TEXCOORD",
            0,
            DXGI_FORMAT_R32G32_FLOAT,
            0,
            24,
            D3D11_INPUT_PER_VERTEX_DATA,
            0
        }
    };

    result =
        device->CreateInputLayout(
            inputElements,
            3,
            vertexShaderBlob->GetBufferPointer(),
            vertexShaderBlob->GetBufferSize(),
            s_inputLayout.GetAddressOf());

    if (!DX_CHECK(
        result,
        "ID3D11Device::CreateInputLayout "
        "for LightingShader"))
    {
        Shutdown();
        return false;
    }

    // 行列用定数バッファ
    D3D11_BUFFER_DESC
        transformBufferDescription{};

    transformBufferDescription.ByteWidth =
        sizeof(WorldMaterialConstants);

    transformBufferDescription.Usage =
        D3D11_USAGE_DEFAULT;

    transformBufferDescription.BindFlags =
        D3D11_BIND_CONSTANT_BUFFER;

    const HRESULT transformResult =
        device->CreateBuffer(
            &transformBufferDescription,
            nullptr,
            s_transformBuffer.GetAddressOf());

    if (!DX_CHECK(
        transformResult,
        "ID3D11Device::CreateBuffer "
        "for LightingShader transform buffer"))
    {
        Shutdown();
        return false;
    }

    // ライト用定数バッファ
    D3D11_BUFFER_DESC
        lightBufferDescription{};

    lightBufferDescription.ByteWidth =
        sizeof(LightBufferData);

    lightBufferDescription.Usage =
        D3D11_USAGE_DEFAULT;

    lightBufferDescription.BindFlags =
        D3D11_BIND_CONSTANT_BUFFER;

    const HRESULT lightResult =
        device->CreateBuffer(
            &lightBufferDescription,
            nullptr,
            s_lightBuffer.GetAddressOf());

    if (!DX_CHECK(
        lightResult,
        "ID3D11Device::CreateBuffer "
        "for LightingShader light buffer"))
    {
        Shutdown();
        return false;
    }

    return true;
}

void LightingShader::SetMatrices(
    const DirectX::XMMATRIX& world,
    const DirectX::XMMATRIX& worldViewProjection, const DistanceFog& fog)
{
    ID3D11DeviceContext* context =
        Renderer::GetDeviceContext();

    if (context == nullptr ||
        !s_transformBuffer)
    {
        return;
    }

    const WorldMaterialConstants bufferData(world, worldViewProjection, fog);

    context->UpdateSubresource(
        s_transformBuffer.Get(),
        0,
        nullptr,
        &bufferData,
        0,
        0);
}

void LightingShader::SetDirectionalLight(
    const DirectX::XMFLOAT3& direction,
    const DirectX::XMFLOAT4& color,
    const DirectX::XMFLOAT4& ambientColor,
    const DirectX::XMFLOAT4& rimEyeAndStrength)
{
    ID3D11DeviceContext* context =
        Renderer::GetDeviceContext();

    if (context == nullptr ||
        !s_lightBuffer)
    {
        return;
    }

    const DirectX::XMVECTOR directionVector =
        DirectX::XMLoadFloat3(
            &direction);

    const DirectX::XMVECTOR
        normalizedDirection =
        DirectX::XMVector3Normalize(
            directionVector);

    LightBufferData bufferData{};

    DirectX::XMStoreFloat3(
        &bufferData.lightDirection,
        normalizedDirection);

    bufferData.lightPadding = 0.0f;
    bufferData.lightColor = color;
    bufferData.ambientColor = ambientColor;
    bufferData.rimEyeAndStrength = rimEyeAndStrength;

    context->UpdateSubresource(
        s_lightBuffer.Get(),
        0,
        nullptr,
        &bufferData,
        0,
        0);
}

void LightingShader::Bind()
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

    ID3D11Buffer* vertexBuffers[]
    {
        s_transformBuffer.Get()
    };

    context->VSSetConstantBuffers(
        0,
        1,
        vertexBuffers);
    context->PSSetConstantBuffers(0, 1, vertexBuffers);

    ID3D11Buffer* pixelBuffers[]
    {
        s_lightBuffer.Get()
    };

    context->PSSetConstantBuffers(
        1,
        1,
        pixelBuffers);
}

void LightingShader::Shutdown()
{
    s_lightBuffer.Reset();
    s_transformBuffer.Reset();
    s_inputLayout.Reset();
    s_pixelShader.Reset();
    s_vertexShader.Reset();
}
