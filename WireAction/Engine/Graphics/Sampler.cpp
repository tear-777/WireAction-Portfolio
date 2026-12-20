#include "Sampler.h"

#include "../Core/HResult.h"
#include "Renderer.h"

Sampler::~Sampler()
{
    Shutdown();
}

bool Sampler::Initialize(unsigned maxAnisotropy)
{
    Shutdown();

    ID3D11Device* device =
        Renderer::GetDevice();

    if (device == nullptr)
    {
        return false;
    }

    D3D11_SAMPLER_DESC samplerDescription{};

    // テクスチャの拡大・縮小時に線形補間を使用
    samplerDescription.Filter =
        maxAnisotropy > 1 ? D3D11_FILTER_ANISOTROPIC : D3D11_FILTER_MIN_MAG_MIP_LINEAR;

    // UV座標が0～1を超えた場合は繰り返す
    samplerDescription.AddressU =
        D3D11_TEXTURE_ADDRESS_WRAP;

    samplerDescription.AddressV =
        D3D11_TEXTURE_ADDRESS_WRAP;

    samplerDescription.AddressW =
        D3D11_TEXTURE_ADDRESS_WRAP;

    samplerDescription.MipLODBias = 0.0f;
    samplerDescription.MaxAnisotropy = maxAnisotropy;

    samplerDescription.ComparisonFunc =
        D3D11_COMPARISON_ALWAYS;

    samplerDescription.BorderColor[0] = 0.0f;
    samplerDescription.BorderColor[1] = 0.0f;
    samplerDescription.BorderColor[2] = 0.0f;
    samplerDescription.BorderColor[3] = 0.0f;

    samplerDescription.MinLOD = 0.0f;
    samplerDescription.MaxLOD = D3D11_FLOAT32_MAX;

    const HRESULT result =
        device->CreateSamplerState(
            &samplerDescription,
            m_samplerState.GetAddressOf());

    if (!DX_CHECK(
        result,
        "ID3D11Device::CreateSamplerState"))
    {
        Shutdown();
        return false;
    }

    return true;
}

void Sampler::Bind(
    UINT slot) const
{
    ID3D11DeviceContext* context =
        Renderer::GetDeviceContext();

    if (context == nullptr ||
        !m_samplerState)
    {
        return;
    }

    ID3D11SamplerState* samplers[]
    {
        m_samplerState.Get()
    };

    context->PSSetSamplers(
        slot,
        1,
        samplers);
}

void Sampler::Shutdown()
{
    m_samplerState.Reset();
}
