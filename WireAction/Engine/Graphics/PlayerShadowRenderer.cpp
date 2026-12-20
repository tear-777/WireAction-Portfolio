#include "PlayerShadowRenderer.h"
#include "Camera.h"
#include "Model.h"
#include "Renderer.h"
#include "ScopedMeshDrawState.h"
#include "../Core/HResult.h"
#include "../Physics/CollisionTypes.h"
#include <d3dcompiler.h>
#include <algorithm>

using namespace DirectX;
using Microsoft::WRL::ComPtr;

namespace
{
constexpr UINT resolution = 192;
constexpr float halfExtent = 1.15f; // Covers the 1.2 m player, including outstretched arms.
struct ShadowFrame
{
    XMFLOAT4X4 modelToLightClip, viewProjection;
    XMFLOAT4 receiver, across, down, normal, eye, depthParams;
};

bool Compile(const char* entry, const char* profile, ComPtr<ID3DBlob>& code)
{
    ComPtr<ID3DBlob> errors;
    HRESULT hr = D3DCompileFromFile(
        L"Shaders/Shadow/PlayerShadow.hlsl", nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, entry, profile,
        D3DCOMPILE_ENABLE_STRICTNESS, 0, code.ReleaseAndGetAddressOf(), errors.GetAddressOf());
    if (FAILED(hr) && errors)
        OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
    return DX_CHECK(hr, entry);
}
} // namespace

bool PlayerShadowRenderer::Initialize()
{
    auto device = Renderer::GetDevice();
    if (!device)
        return false;
    ComPtr<ID3DBlob> code;
    if (!Compile("SilhouetteVS", "vs_5_0", code) ||
        FAILED(device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                          &m_silhouetteVS)))
        return false;
    const D3D11_INPUT_ELEMENT_DESC position{
        "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0};
    if (FAILED(device->CreateInputLayout(&position, 1, code->GetBufferPointer(), code->GetBufferSize(),
                                         &m_layout)))
        return false;
    if (!Compile("SilhouettePS", "ps_5_0", code) ||
        FAILED(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                         &m_silhouettePS)))
        return false;
    if (!Compile("ProjectVS", "vs_5_0", code) ||
        FAILED(device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                          &m_projectVS)))
        return false;
    if (!Compile("ProjectPS", "ps_5_0", code) ||
        FAILED(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                         &m_projectPS)))
        return false;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = resolution;
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8_UNORM;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &texture)) ||
        FAILED(device->CreateRenderTargetView(texture.Get(), nullptr, &m_maskTarget)) ||
        FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &m_maskView)))
        return false;
    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof(ShadowFrame);
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(device->CreateBuffer(&buffer, nullptr, &m_constants)))
        return false;
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    if (FAILED(device->CreateSamplerState(&sampler, &m_sampler)))
        return false;
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    if (FAILED(device->CreateRasterizerState(&raster, &m_raster)))
        return false;
    D3D11_BLEND_DESC blend{};
    auto& rt = blend.RenderTarget[0];
    rt.BlendEnable = TRUE;
    rt.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    rt.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    rt.BlendOp = rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    rt.SrcBlendAlpha = D3D11_BLEND_ZERO;
    rt.DestBlendAlpha = D3D11_BLEND_ONE;
    rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    return SUCCEEDED(device->CreateBlendState(&blend, &m_blend));
}

void PlayerShadowRenderer::Draw(const Model& actor, const XMMATRIX& world, const Camera& camera,
                                const XMFLOAT3& waist, const XMFLOAT3& lightRay, const RaycastHit& hit,
                                ID3D11ShaderResourceView* sceneDepth, float opacity)
{
    if (!m_blend || !actor.IsInitialized() || !sceneDepth || hit.distance >= range)
        return;
    const auto ray = XMLoadFloat3(&lightRay); // Unit ray from the caster towards the scene.
    const auto normal = XMLoadFloat3(&hit.normal);
    const float incidence = XMVectorGetX(XMVector3Dot(ray, normal));
    if (incidence > -.15f)
        return;
    const auto center = XMLoadFloat3(&waist);
    const auto up = XMVectorSet(0, 1, 0, 0);
    const auto right = XMVector3Normalize(XMVector3Cross(up, ray));
    const auto lightUp = XMVector3Cross(ray, right);
    auto projectAxis = [&](FXMVECTOR axis) {
        return (axis - ray * (XMVectorGetX(XMVector3Dot(axis, normal)) / incidence)) * halfExtent;
    };
    const auto lightView = XMMatrixLookToLH(center - ray * 2, ray, up);
    const auto projection = camera.GetProjectionMatrix();
    const float fade = std::clamp((hit.distance - 2.f) / (range - 2.f), 0.f, 1.f);
    ShadowFrame frame{};
    XMStoreFloat4x4(&frame.modelToLightClip,
                    world * lightView * XMMatrixOrthographicLH(2 * halfExtent, 2 * halfExtent, .1f, 4.f));
    XMStoreFloat4x4(&frame.viewProjection, camera.GetViewMatrix() * projection);
    XMStoreFloat4(&frame.across, projectAxis(right));
    XMStoreFloat4(&frame.down, projectAxis(-lightUp));
    XMStoreFloat4(&frame.normal, normal);
    const auto eye = camera.GetPosition();
    frame.eye = {eye.x, eye.y, eye.z, 1};
    frame.receiver = {hit.point.x, hit.point.y, hit.point.z, .54f * opacity * (1.f - fade * fade * (3.f - 2.f * fade))};
    frame.depthParams = {XMVectorGetZ(projection.r[2]), (1.f + 3.f * fade) / resolution, 0, 0};

    auto c = Renderer::GetDeviceContext();
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11DepthStencilView> depth;
    c->OMGetRenderTargets(1, &target, &depth);
    UINT count = 1;
    D3D11_VIEWPORT viewport{};
    c->RSGetViewports(&count, &viewport);
    if (!target || !depth || !count)
        return;
    ScopedMeshDrawState saved(c);
    ComPtr<ID3D11ShaderResourceView> oldTexture, oldDepthTexture;
    ComPtr<ID3D11SamplerState> oldSampler;
    ComPtr<ID3D11Buffer> oldConstants;
    c->PSGetShaderResources(0, 1, &oldTexture);
    c->PSGetShaderResources(1, 1, &oldDepthTexture);
    c->PSGetSamplers(0, 1, &oldSampler);
    c->PSGetConstantBuffers(0, 1, &oldConstants);

    const D3D11_VIEWPORT maskViewport{0, 0, float(resolution), float(resolution), 0, 1};
    c->RSSetViewports(1, &maskViewport);
    c->RSSetState(m_raster.Get());
    c->OMSetRenderTargets(1, m_maskTarget.GetAddressOf(), nullptr);
    const float clear[4]{};
    c->ClearRenderTargetView(m_maskTarget.Get(), clear);
    c->OMSetBlendState(nullptr, nullptr, ~0u);
    c->OMSetDepthStencilState(nullptr, 0);
    c->UpdateSubresource(m_constants.Get(), 0, nullptr, &frame, 0, 0);
    c->VSSetConstantBuffers(0, 1, m_constants.GetAddressOf());
    c->GSSetShader(nullptr, nullptr, 0);
    c->IASetInputLayout(m_layout.Get());
    c->VSSetShader(m_silhouetteVS.Get(), nullptr, 0);
    c->PSSetShader(m_silhouettePS.Get(), nullptr, 0);
    actor.DrawGeometry();

    c->RSSetViewports(1, &viewport);
    c->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
    c->OMSetBlendState(m_blend.Get(), nullptr, ~0u);
    c->IASetInputLayout(nullptr);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    c->VSSetShader(m_projectVS.Get(), nullptr, 0);
    c->PSSetShader(m_projectPS.Get(), nullptr, 0);
    c->PSSetConstantBuffers(0, 1, m_constants.GetAddressOf());
    c->PSSetSamplers(0, 1, m_sampler.GetAddressOf());
    ID3D11ShaderResourceView* inputs[] = {m_maskView.Get(), sceneDepth};
    c->PSSetShaderResources(0, 2, inputs);
    c->Draw(4, 0);

    ID3D11ShaderResourceView* previous[] = {oldTexture.Get(), oldDepthTexture.Get()};
    c->PSSetShaderResources(0, 2, previous);
    c->PSSetSamplers(0, 1, oldSampler.GetAddressOf());
    c->PSSetConstantBuffers(0, 1, oldConstants.GetAddressOf());
    c->OMSetRenderTargets(1, target.GetAddressOf(), depth.Get());
}
