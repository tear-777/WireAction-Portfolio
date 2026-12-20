#include "SpeedBlurRenderer.h"
#include "CompiledShader.h"
#include "Renderer.h"
#include "ScopedMeshDrawState.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

using Microsoft::WRL::ComPtr;

namespace
{
    struct BlurBuffer
    {
        float blurStrength;
        float centerRadius;
        int sampleCount;
        float aspectRatio;
        float windStrength;
        float windPhase;
        float windX;
        float windY;
        float windZ;
        float clearWidth;
        float edgeFade;
        float forwardBias;
        int frontBlur;
        float texelHeight;
        float padding[2];
        DirectX::XMFLOAT4 edgeWind;
    };
    static_assert(offsetof(BlurBuffer, edgeWind) == 64 && sizeof(BlurBuffer) == 80);
}

// -----------------------------------------
// 初期化
// -----------------------------------------

bool SpeedBlurRenderer::Initialize()
{
    Shutdown();

    auto* device = Renderer::GetDevice();

    if (!device)
    {
        return false;
    }

    // 失敗時にリソースを解放する
    auto fail = [this]()
        {
            Shutdown();
            return false;
        };

    ComPtr<ID3DBlob> vsBlob;
    ComPtr<ID3DBlob> psBlob;
    if (!LoadCompiledShader(L"Shaders/Blur/SpeedBlurVS.cso", vsBlob) ||
        !LoadCompiledShader(L"Shaders/Blur/SpeedBlurPS.cso", psBlob))
    {
        return fail();
    }

    // シェーダーを作成
    if (FAILED(device->CreateVertexShader(
        vsBlob->GetBufferPointer(),
        vsBlob->GetBufferSize(),
        nullptr,
        m_vertexShader.GetAddressOf())))
    {
        return fail();
    }

    if (FAILED(device->CreatePixelShader(
        psBlob->GetBufferPointer(),
        psBlob->GetBufferSize(),
        nullptr,
        m_pixelShader.GetAddressOf())))
    {
        return fail();
    }

    // 定数バッファ
    D3D11_BUFFER_DESC bufferDesc{};

    bufferDesc.ByteWidth = sizeof(BlurBuffer);
    bufferDesc.Usage = D3D11_USAGE_DEFAULT;
    bufferDesc.BindFlags =
        D3D11_BIND_CONSTANT_BUFFER;

    if (FAILED(device->CreateBuffer(
        &bufferDesc,
        nullptr,
        m_constantBuffer.GetAddressOf())))
    {
        return fail();
    }

    // サンプラー
    D3D11_SAMPLER_DESC samplerDesc{};

    samplerDesc.Filter =
        D3D11_FILTER_MIN_MAG_MIP_LINEAR;

    samplerDesc.AddressU =
        D3D11_TEXTURE_ADDRESS_CLAMP;

    samplerDesc.AddressV =
        D3D11_TEXTURE_ADDRESS_CLAMP;

    samplerDesc.AddressW =
        D3D11_TEXTURE_ADDRESS_CLAMP;

    samplerDesc.ComparisonFunc =
        D3D11_COMPARISON_NEVER;

    samplerDesc.MaxAnisotropy = 1;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;

    if (FAILED(device->CreateSamplerState(
        &samplerDesc,
        m_samplerState.GetAddressOf())))
    {
        return fail();
    }

    // 深度テストを無効化
    D3D11_DEPTH_STENCIL_DESC depthDesc{};

    depthDesc.DepthEnable = FALSE;
    depthDesc.DepthWriteMask =
        D3D11_DEPTH_WRITE_MASK_ZERO;

    depthDesc.DepthFunc =
        D3D11_COMPARISON_ALWAYS;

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
        return fail();
    }

    // ラスタライザ
    D3D11_RASTERIZER_DESC rasterDesc{};

    rasterDesc.FillMode = D3D11_FILL_SOLID;
    rasterDesc.CullMode = D3D11_CULL_NONE;
    rasterDesc.DepthClipEnable = TRUE;

    if (FAILED(device->CreateRasterizerState(
        &rasterDesc,
        m_rasterizerState.GetAddressOf())))
    {
        return fail();
    }

    return true;
}

// -----------------------------------------
// 描画結果を保存するテクスチャ
// -----------------------------------------

ID3D11RenderTargetView* SpeedBlurRenderer::PrepareSceneTarget(ID3D11RenderTargetView* output)
{
    if (!output || !m_rasterizerState || (m_currentStrength < .0001f && m_windStrength + m_windBoost < .001f))
        return nullptr;

    ComPtr<ID3D11Resource> resource;
    output->GetResource(&resource);
    ComPtr<ID3D11Texture2D> source;
    if (FAILED(resource.As(&source))) return nullptr;
    D3D11_TEXTURE2D_DESC desc{};
    source->GetDesc(&desc);

    // 現在のWireActionはMSAAを使用していない
    if (desc.SampleDesc.Count != 1 ||
        desc.ArraySize != 1 ||
        desc.MipLevels != 1)
    {
        return nullptr;
    }

    // 同じサイズなら既存のテクスチャを使用
    if (m_sceneTarget)
    {
        D3D11_TEXTURE2D_DESC oldDesc{};
        m_sceneTexture->GetDesc(&oldDesc);

        if (oldDesc.Width == desc.Width &&
            oldDesc.Height == desc.Height &&
            oldDesc.Format == desc.Format)
        {
            return m_sceneTarget.Get();
        }
    }

    m_shaderResourceView.Reset();
    m_sceneTarget.Reset();
    m_sceneTexture.Reset();

    auto* device = Renderer::GetDevice();

    if (!device)
    {
        return nullptr;
    }

    desc.Usage = D3D11_USAGE_DEFAULT;

    desc.BindFlags =
        D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;

    desc.CPUAccessFlags = 0;
    desc.MiscFlags = 0;

    if (FAILED(device->CreateTexture2D(
        &desc,
        nullptr,
        m_sceneTexture.GetAddressOf())))
    {
        return nullptr;
    }

    if (FAILED(device->CreateShaderResourceView(
        m_sceneTexture.Get(),
        nullptr,
        m_shaderResourceView.GetAddressOf())) ||
        FAILED(device->CreateRenderTargetView(m_sceneTexture.Get(), nullptr, m_sceneTarget.GetAddressOf())))
    {
        return nullptr;
    }

    return m_sceneTarget.Get();
}

// -----------------------------------------
// 速度に応じてブラー強度を更新
// -----------------------------------------

void SpeedBlurRenderer::Update(
    float speed,
    float deltaSeconds)
{
    m_currentSpeed = speed;

    if (!m_settings.enabled)
    {
        m_currentStrength = 0.0f;
        return;
    }

    const float range = (std::max)(
        m_settings.maxSpeed -
        m_settings.startSpeed,
        0.001f);

    float t = std::clamp(
        (speed - m_settings.startSpeed) / range,
        0.0f,
        1.0f);

    // Smoothstep
    // 強度を滑らかに変化させる
    t = t * t * (3.0f - 2.0f * t);

    const float targetStrength =
        t * m_settings.maxStrength;

    // フレームレートに依存しない補間
    const float blend = 1.0f - std::exp(
        -m_settings.responseSpeed *
        (std::max)(deltaSeconds, 0.0f));

    m_currentStrength +=
        (targetStrength - m_currentStrength)
        * blend;
}

// -----------------------------------------
// ブラー描画
// -----------------------------------------

void SpeedBlurRenderer::UpdateWind(const DirectX::XMFLOAT3& v, float dt, bool showWind, float windBoost,
    DirectX::XMFLOAT4 edgeGains)
{
    const float speed = std::hypot(v.x,v.y,v.z);
    m_viewDirection = speed > .001f ? DirectX::XMFLOAT3{v.x/speed,v.y/speed,v.z/speed}
                                     : DirectX::XMFLOAT3{0,0,1};
    const float lateral = m_viewDirection.z > 0.f ? m_viewDirection.x : 0.f;
    m_forwardBias += (lateral-m_forwardBias)*-std::expm1(-8.f*(std::max)(0.f,dt));
    if (speed < .001f || !showWind) {
        m_windStrength = m_windBoost = m_windPhase = 0.f;
        m_edgeWind = {};
        return;
    }
    float target = std::clamp((speed-14.f)/32.f,0.f,1.f);
    target = target*target*(3.f-2.f*target);
    // Let peak speed read through the trough and into the first part of the ascent.
    const float rate = target > m_windStrength ? 9.f : 3.f;
    dt = (std::max)(0.f,dt);
    m_windStrength += (target-m_windStrength)*-std::expm1(-dt*rate);
    // 速度連動の補間には混ぜず、画面端の風の長さ・濃さ・流れる速さだけを一時的に増やす。
    m_windBoost = std::clamp(windBoost, 0.f, .75f);
    // Vary only the steady wind. Reserve headroom for the pull and bottom cues.
    auto edge = [&](float gain) {
        const float strength = m_windStrength + m_windBoost;
        const float adjustment = m_windStrength * (std::max)(-1.f, gain);
        if (adjustment <= 0.f) return strength + adjustment;
        const float room = 1.75f - strength;
        return strength + room * adjustment / (room + adjustment);
    };
    m_edgeWind = {edge(edgeGains.x), edge(edgeGains.y), edge(edgeGains.z), edge(edgeGains.w)};
    m_windPhase = std::fmod(m_windPhase + dt*(1.3f+2.f*(m_windStrength+m_windBoost)), 256.f);
}

void SpeedBlurRenderer::Draw(ID3D11RenderTargetView* output)
{
    if (!m_sceneTarget || !output) return;
    auto* context = Renderer::GetDeviceContext();
    D3D11_TEXTURE2D_DESC desc{};
    m_sceneTexture->GetDesc(&desc);
    BlurBuffer buffer{};
    buffer.blurStrength = m_currentStrength;
    buffer.centerRadius = m_settings.centerRadius;
    buffer.sampleCount = static_cast<int>(std::lround(m_settings.sampleCount));
    buffer.aspectRatio = static_cast<float>(desc.Width) / desc.Height;
    buffer.texelHeight = 1.f / desc.Height;
    buffer.windStrength = m_windStrength + m_windBoost;
    buffer.edgeWind = m_edgeWind;
    buffer.windPhase = m_windPhase;
    buffer.windX = m_viewDirection.x;
    buffer.windY = m_viewDirection.y;
    buffer.windZ = m_viewDirection.z;
    buffer.clearWidth = m_settings.clearWidth;
    buffer.edgeFade = m_settings.edgeFade;
    buffer.forwardBias = m_forwardBias * m_settings.directionBias;
    buffer.frontBlur = m_settings.frontBlur;
    context->UpdateSubresource(m_constantBuffer.Get(), 0, nullptr, &buffer, 0, 0);

    ScopedMeshDrawState saved(context);
    ComPtr<ID3D11DepthStencilView> depth;
    ComPtr<ID3D11Buffer> previousConstant;
    ComPtr<ID3D11SamplerState> previousSampler;
    ComPtr<ID3D11ShaderResourceView> previousTexture;
    context->OMGetRenderTargets(0, nullptr, &depth);
    context->PSGetConstantBuffers(0, 1, &previousConstant);
    context->PSGetSamplers(0, 1, &previousSampler);
    context->PSGetShaderResources(0, 1, &previousTexture);
    UINT count = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    D3D11_VIEWPORT previousViewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    context->RSGetViewports(&count, previousViewports);

    // The completed scene is now read-only. HUD drawing afterwards uses the display target.
    context->OMSetRenderTargets(1, &output, nullptr);
    const D3D11_VIEWPORT viewport{0, 0, float(desc.Width), float(desc.Height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->OMSetDepthStencilState(m_depthState.Get(), 0);
    context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    context->RSSetState(m_rasterizerState.Get());
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->GSSetShader(nullptr, nullptr, 0);
    context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
    context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
    context->PSSetConstantBuffers(0, 1, m_constantBuffer.GetAddressOf());
    context->PSSetSamplers(0, 1, m_samplerState.GetAddressOf());
    context->PSSetShaderResources(0, 1, m_shaderResourceView.GetAddressOf());
    context->Draw(3, 0);

    context->PSSetShaderResources(0, 1, previousTexture.GetAddressOf());
    context->PSSetSamplers(0, 1, previousSampler.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, previousConstant.GetAddressOf());
    context->RSSetViewports(count, previousViewports);
    context->OMSetRenderTargets(1, &output, depth.Get());
}

void SpeedBlurRenderer::ResetMotion()
{
    m_windPhase = m_windStrength = m_windBoost = m_forwardBias = 0.f;
    m_edgeWind = {};
    m_currentSpeed = m_currentStrength = 0.f;
    m_viewDirection = {0,0,1};
}

// -----------------------------------------
// 終了処理
// -----------------------------------------

void SpeedBlurRenderer::Shutdown()
{
    m_shaderResourceView.Reset();
    m_sceneTarget.Reset();
    m_sceneTexture.Reset();

    m_vertexShader.Reset();
    m_pixelShader.Reset();
    m_constantBuffer.Reset();

    m_samplerState.Reset();
    m_depthState.Reset();
    m_rasterizerState.Reset();

    ResetMotion();
}
