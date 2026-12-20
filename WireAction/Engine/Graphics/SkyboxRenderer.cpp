#include "SkyBoxRenderer.h"

#include "../../Engine/Graphics/Renderer.h"
#include "../../Engine/Graphics/Camera.h"

#include <d3dcompiler.h>
#include <Windows.h>
#include <cstring>

#pragma comment(lib, "d3dcompiler.lib")

using namespace DirectX;
using Microsoft::WRL::ComPtr;

namespace
{
    struct SkyBoxBuffer
    {
        XMFLOAT4X4 inverseViewProjection;
    };

    // スカイボックス用シェーダー
    const char* shaderSource = R"(

        cbuffer SkyBoxBuffer : register(b0)
        {
            float4x4 inverseViewProjection;
        };

        Texture2D skyTexture : register(t0);
        SamplerState skySampler : register(s0);

        struct VSOutput
        {
            float4 position : SV_POSITION;
            float3 direction : TEXCOORD0;
        };

        VSOutput VS(uint id : SV_VertexID)
        {
            VSOutput output;

            // 画面全体を覆う三角形
            float2 pos = float2(
                (id << 1) & 2,
                id & 2
            ) * 2.0 - 1.0;

            output.position =
                float4(pos, 1.0, 1.0);

            // スクリーン座標からワールド方向を求める
            float4 world = mul(
                float4(pos, 0.5, 1.0),
                inverseViewProjection
            );

            output.direction = world.xyz / world.w;

            return output;
        }

        float4 PS(VSOutput input) : SV_TARGET
        {
            const float PI = 3.14159265359;

            float3 direction =
                normalize(input.direction);

            // パノラマ画像のUV座標へ変換
            float2 uv;

            uv.x = atan2(
                direction.x,
                direction.z
            ) / (2.0 * PI) + 0.5;

            uv.y = acos(
                clamp(direction.y, -1.0, 1.0)
            ) / PI;

            return skyTexture.Sample(
                skySampler,
                uv
            );
        }

    )";
}

// -----------------------------------------
// 初期化
// -----------------------------------------

bool SkyBoxRenderer::Initialize(
    const wchar_t* texturePath)
{
    return texturePath && InitializeSky(texturePath, nullptr, DrawOrder::Background);
}

bool SkyBoxRenderer::InitializeProcedural(const wchar_t* pixelShaderPath, DrawOrder order)
{
    return pixelShaderPath && InitializeSky(nullptr, pixelShaderPath, order);
}

bool SkyBoxRenderer::InitializeSky(const wchar_t* texturePath, const wchar_t* pixelShaderPath, DrawOrder order)
{
    Shutdown();

    auto* device = Renderer::GetDevice();

    if (!device)
    {
        return false;
    }

    ComPtr<ID3DBlob> vsBlob;
    ComPtr<ID3DBlob> psBlob;
    ComPtr<ID3DBlob> errorBlob;

    // 頂点シェーダーをコンパイル
    HRESULT hr = D3DCompile(
        shaderSource,
        std::strlen(shaderSource),
        "SkyBoxRenderer",
        nullptr,
        nullptr,
        "VS",
        "vs_5_0",
        D3DCOMPILE_ENABLE_STRICTNESS,
        0,
        vsBlob.GetAddressOf(),
        errorBlob.GetAddressOf()
    );

    if (FAILED(hr))
    {
        if (errorBlob)
        {
            OutputDebugStringA(
                static_cast<const char*>(
                    errorBlob->GetBufferPointer()));
        }

        return false;
    }

    errorBlob.Reset();

    // ピクセルシェーダーをコンパイル
    if (pixelShaderPath)
    {
        hr = D3DCompileFromFile(pixelShaderPath, nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
            "main", "ps_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0,
            psBlob.GetAddressOf(), errorBlob.GetAddressOf());
    }
    else
    {
        hr = D3DCompile(shaderSource, std::strlen(shaderSource), "SkyBoxRenderer", nullptr, nullptr,
            "PS", "ps_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0,
            psBlob.GetAddressOf(), errorBlob.GetAddressOf());
    }

    if (FAILED(hr))
    {
        if (errorBlob)
        {
            OutputDebugStringA(
                static_cast<const char*>(
                    errorBlob->GetBufferPointer()));
        }

        return false;
    }

    // 頂点シェーダーを作成
    if (FAILED(device->CreateVertexShader(
        vsBlob->GetBufferPointer(),
        vsBlob->GetBufferSize(),
        nullptr,
        m_vertexShader.GetAddressOf())))
    {
        Shutdown();
        return false;
    }

    // ピクセルシェーダーを作成
    if (FAILED(device->CreatePixelShader(
        psBlob->GetBufferPointer(),
        psBlob->GetBufferSize(),
        nullptr,
        m_pixelShader.GetAddressOf())))
    {
        Shutdown();
        return false;
    }

    // 定数バッファを作成
    D3D11_BUFFER_DESC bufferDesc{};

    bufferDesc.ByteWidth =
        sizeof(SkyBoxBuffer);

    bufferDesc.Usage =
        D3D11_USAGE_DEFAULT;

    bufferDesc.BindFlags =
        D3D11_BIND_CONSTANT_BUFFER;

    if (FAILED(device->CreateBuffer(
        &bufferDesc,
        nullptr,
        m_constantBuffer.GetAddressOf())))
    {
        Shutdown();
        return false;
    }

    // サンプラーを作成
    D3D11_SAMPLER_DESC samplerDesc{};

    samplerDesc.Filter =
        D3D11_FILTER_MIN_MAG_MIP_LINEAR;

    samplerDesc.AddressU =
        D3D11_TEXTURE_ADDRESS_WRAP;

    samplerDesc.AddressV =
        D3D11_TEXTURE_ADDRESS_CLAMP;

    samplerDesc.AddressW =
        D3D11_TEXTURE_ADDRESS_CLAMP;

    samplerDesc.ComparisonFunc =
        D3D11_COMPARISON_NEVER;

    samplerDesc.MaxAnisotropy = 1;
    samplerDesc.MinLOD = 0.0f;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;

    if (FAILED(device->CreateSamplerState(
        &samplerDesc,
        m_samplerState.GetAddressOf())))
    {
        Shutdown();
        return false;
    }

    D3D11_DEPTH_STENCIL_DESC depthDesc{};

    // 空の深度はクリア値と同じ1。不透明物の後なら、空が見える画素だけを描く。
    // どちらの順序でも空の深度は書き込まない。
    depthDesc.DepthEnable = order == DrawOrder::AfterOpaque;

    depthDesc.DepthWriteMask =
        D3D11_DEPTH_WRITE_MASK_ZERO;

    depthDesc.DepthFunc =
        depthDesc.DepthEnable ? D3D11_COMPARISON_EQUAL : D3D11_COMPARISON_ALWAYS;

    depthDesc.StencilEnable = FALSE;

    depthDesc.StencilReadMask =
        D3D11_DEFAULT_STENCIL_READ_MASK;

    depthDesc.StencilWriteMask =
        D3D11_DEFAULT_STENCIL_WRITE_MASK;

    depthDesc.FrontFace.StencilFailOp =
        D3D11_STENCIL_OP_KEEP;

    depthDesc.FrontFace.StencilDepthFailOp =
        D3D11_STENCIL_OP_KEEP;

    depthDesc.FrontFace.StencilPassOp =
        D3D11_STENCIL_OP_KEEP;

    depthDesc.FrontFace.StencilFunc =
        D3D11_COMPARISON_ALWAYS;

    depthDesc.BackFace = depthDesc.FrontFace;

    if (FAILED(device->CreateDepthStencilState(
        &depthDesc,
        m_depthState.GetAddressOf())))
    {
        Shutdown();
        return false;
    }

    // ラスタライザを作成
    D3D11_RASTERIZER_DESC rasterizerDesc{};

    rasterizerDesc.FillMode =
        D3D11_FILL_SOLID;

    rasterizerDesc.CullMode =
        D3D11_CULL_NONE;

    rasterizerDesc.DepthClipEnable = TRUE;

    if (FAILED(device->CreateRasterizerState(
        &rasterizerDesc,
        m_rasterizerState.GetAddressOf())))
    {
        Shutdown();
        return false;
    }

    // 空のテクスチャを読み込む
    if (texturePath && !m_texture.LoadFromFile(texturePath))
    {
        Shutdown();
        return false;
    }

    return true;
}

// -----------------------------------------
// 描画
// -----------------------------------------

void SkyBoxRenderer::Draw(const Camera& camera)
{
    auto* context =
        Renderer::GetDeviceContext();

    if (!context ||
        !m_vertexShader ||
        !m_pixelShader ||
        !m_constantBuffer ||
        !m_samplerState ||
        !m_depthState ||
        !m_rasterizerState)
    {
        return;
    }

    // カメラのビュー行列
    XMMATRIX view =
        camera.GetViewMatrix();

    // 平行移動成分を除去
    view.r[3] =
        XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);

    // プロジェクション行列
    const XMMATRIX projection =
        camera.GetProjectionMatrix();

    // 逆ビュープロジェクション行列
    const XMMATRIX inverse =
        XMMatrixInverse(
            nullptr,
            view * projection);

    SkyBoxBuffer data{};

    XMStoreFloat4x4(
        &data.inverseViewProjection,
        XMMatrixTranspose(inverse));

    context->UpdateSubresource(
        m_constantBuffer.Get(),
        0,
        nullptr,
        &data,
        0,
        0);

    // -------------------------------------
    // 現在の描画ステートを保存
    // -------------------------------------

    ComPtr<ID3D11DepthStencilState> oldDepth;
    ComPtr<ID3D11RasterizerState> oldRaster;
    ComPtr<ID3D11BlendState> oldBlend;

    ComPtr<ID3D11VertexShader> oldVS;
    ComPtr<ID3D11PixelShader> oldPS;
    ComPtr<ID3D11GeometryShader> oldGS;

    ComPtr<ID3D11InputLayout> oldLayout;
    ComPtr<ID3D11Buffer> oldConstant;
    ComPtr<ID3D11SamplerState> oldSampler;
    ComPtr<ID3D11ShaderResourceView> oldTexture;

    UINT stencilRef = 0;
    UINT sampleMask = 0;

    float blendFactor[4]{};

    D3D11_PRIMITIVE_TOPOLOGY oldTopology{};

    context->OMGetDepthStencilState(
        oldDepth.GetAddressOf(),
        &stencilRef);

    context->OMGetBlendState(
        oldBlend.GetAddressOf(),
        blendFactor,
        &sampleMask);

    context->RSGetState(
        oldRaster.GetAddressOf());

    context->IAGetInputLayout(
        oldLayout.GetAddressOf());

    context->IAGetPrimitiveTopology(
        &oldTopology);

    context->VSGetShader(
        oldVS.GetAddressOf(), nullptr, nullptr);

    context->PSGetShader(
        oldPS.GetAddressOf(), nullptr, nullptr);

    context->GSGetShader(
        oldGS.GetAddressOf(), nullptr, nullptr);

    context->VSGetConstantBuffers(
        0, 1, oldConstant.GetAddressOf());

    context->PSGetSamplers(
        0, 1, oldSampler.GetAddressOf());

    context->PSGetShaderResources(
        0, 1, oldTexture.GetAddressOf());

    // -------------------------------------
    // スカイボックスの描画設定
    // -------------------------------------

    context->OMSetDepthStencilState(
        m_depthState.Get(), 0);

    context->OMSetBlendState(
        nullptr, nullptr, 0xffffffff);

    context->RSSetState(
        m_rasterizerState.Get());

    // 頂点バッファを使用しない
    context->IASetInputLayout(nullptr);

    context->IASetPrimitiveTopology(
        D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    context->VSSetShader(
        m_vertexShader.Get(), nullptr, 0);

    context->PSSetShader(
        m_pixelShader.Get(), nullptr, 0);

    context->GSSetShader(
        nullptr, nullptr, 0);

    ID3D11Buffer* buffers[]
    {
        m_constantBuffer.Get()
    };

    context->VSSetConstantBuffers(
        0, 1, buffers);

    ID3D11SamplerState* samplers[]
    {
        m_samplerState.Get()
    };

    context->PSSetSamplers(
        0, 1, samplers);

    // 空のテクスチャを設定
    m_texture.Bind(0);

    // 画面全体を覆う三角形を描画
    context->Draw(3, 0);

    // -------------------------------------
    // 描画ステートを復元
    // -------------------------------------

    context->OMSetDepthStencilState(
        oldDepth.Get(), stencilRef);

    context->OMSetBlendState(
        oldBlend.Get(), blendFactor, sampleMask);

    context->RSSetState(
        oldRaster.Get());

    context->IASetInputLayout(
        oldLayout.Get());

    context->IASetPrimitiveTopology(
        oldTopology);

    context->VSSetShader(
        oldVS.Get(), nullptr, 0);

    context->PSSetShader(
        oldPS.Get(), nullptr, 0);

    context->GSSetShader(
        oldGS.Get(), nullptr, 0);

    ID3D11Buffer* oldBuffers[]
    {
        oldConstant.Get()
    };

    context->VSSetConstantBuffers(
        0, 1, oldBuffers);

    ID3D11SamplerState* oldSamplers[]
    {
        oldSampler.Get()
    };

    context->PSSetSamplers(
        0, 1, oldSamplers);

    ID3D11ShaderResourceView* oldTextures[]
    {
        oldTexture.Get()
    };

    context->PSSetShaderResources(
        0, 1, oldTextures);
}

// -----------------------------------------
// 終了処理
// -----------------------------------------

void SkyBoxRenderer::Shutdown()
{
    m_texture.Shutdown();

    m_vertexShader.Reset();
    m_pixelShader.Reset();

    m_constantBuffer.Reset();
    m_samplerState.Reset();

    m_depthState.Reset();
    m_rasterizerState.Reset();
}
