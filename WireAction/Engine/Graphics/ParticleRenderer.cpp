#include "ParticleRenderer.h"
#include "Renderer.h"
#include "Camera.h"
#include <d3dcompiler.h>
#include <algorithm>
#include <cstring>
#pragma comment(lib,"d3dcompiler.lib")
using namespace DirectX;
using Microsoft::WRL::ComPtr;
namespace
{
    struct Instance { XMFLOAT4 centerSize,parameters; };
    struct Frame { XMFLOAT4X4 viewProjection; XMFLOAT4 right,up; };
}
bool ParticleRenderer::Initialize()
{
    Shutdown();
    auto* device=Renderer::GetDevice();
    if(!device)return false;
    ComPtr<ID3DBlob> vs,ps,errors;
    auto compile=[&](const wchar_t* path,const char* profile,ComPtr<ID3DBlob>& blob)
    {
        errors.Reset();
        const auto hr=D3DCompileFromFile(path,nullptr,D3D_COMPILE_STANDARD_FILE_INCLUDE,"main",profile,
            D3DCOMPILE_ENABLE_STRICTNESS,0,&blob,&errors);
        if(errors)OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
        return SUCCEEDED(hr);
    };
    if(!compile(L"Shaders/Particles/GasVS.hlsl","vs_5_0",vs) ||
        !compile(L"Shaders/Particles/GasPS.hlsl","ps_5_0",ps))return false;
    if(FAILED(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&m_vs)) ||
        FAILED(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&m_ps)))return false;
    const D3D11_INPUT_ELEMENT_DESC layout[]={
        {"POSITION",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,0,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,16,D3D11_INPUT_PER_INSTANCE_DATA,1}};
    if(FAILED(device->CreateInputLayout(layout,2,vs->GetBufferPointer(),vs->GetBufferSize(),&m_layout)))return false;
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=sizeof(Instance)*Capacity;desc.Usage=D3D11_USAGE_DYNAMIC;
    desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(FAILED(device->CreateBuffer(&desc,nullptr,&m_instances)))return false;
    desc.ByteWidth=sizeof(Frame);desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    if(FAILED(device->CreateBuffer(&desc,nullptr,&m_constants)))return false;
    D3D11_BLEND_DESC blend{};
    auto& target=blend.RenderTarget[0];target.BlendEnable=TRUE;
    target.SrcBlend=D3D11_BLEND_SRC_ALPHA;target.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;target.BlendOp=D3D11_BLEND_OP_ADD;
    target.SrcBlendAlpha=D3D11_BLEND_ONE;target.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;target.BlendOpAlpha=D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    D3D11_DEPTH_STENCIL_DESC depth{};depth.DepthEnable=TRUE;depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
    depth.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
    D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;
    return SUCCEEDED(device->CreateBlendState(&blend,&m_blend)) &&
        SUCCEEDED(device->CreateDepthStencilState(&depth,&m_depth)) && SUCCEEDED(device->CreateRasterizerState(&raster,&m_raster));
}
void ParticleRenderer::Draw(const Camera& camera,const std::vector<GasParticle>& particles,Style style)
{
    if(particles.empty() || !m_raster)return;
    auto* ctx=Renderer::GetDeviceContext();
    if(!ctx)return;
    std::vector<const GasParticle*> sorted;
    for(const auto& p:particles) { if(sorted.size()==Capacity)break; sorted.push_back(&p); }
    const auto view=camera.GetViewMatrix();
    std::sort(sorted.begin(),sorted.end(),[&](const auto* a,const auto* b){
        return XMVectorGetZ(XMVector3TransformCoord(XMLoadFloat3(&a->position),view))>
            XMVectorGetZ(XMVector3TransformCoord(XMLoadFloat3(&b->position),view)); });
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if(FAILED(ctx->Map(m_instances.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped)))return;
    auto* instances=static_cast<Instance*>(mapped.pData);
    for(size_t i=0;i<sorted.size();++i)
    {
        const auto& p=*sorted[i];
        instances[i]={{p.position.x,p.position.y,p.position.z,p.size},
            {std::clamp(p.age/(std::max)(p.lifetime,.001f),0.f,1.f),p.opacity,p.seed,static_cast<float>(style)}};
    }
    ctx->Unmap(m_instances.Get(),0);
    Frame frame{};XMStoreFloat4x4(&frame.viewProjection,XMMatrixTranspose(view*camera.GetProjectionMatrix()));
    const auto inverse=XMMatrixInverse(nullptr,view);
    XMStoreFloat4(&frame.right,inverse.r[0]);XMStoreFloat4(&frame.up,inverse.r[1]);
    if(FAILED(ctx->Map(m_constants.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped)))return;
    std::memcpy(mapped.pData,&frame,sizeof(frame));ctx->Unmap(m_constants.Get(),0);
    // Restore every binding changed by this pass so debug geometry / UI and
    // other scenes cannot inherit particle blending or disabled depth writes.
    ComPtr<ID3D11BlendState> oldBlend;float factors[4];UINT mask;
    ComPtr<ID3D11DepthStencilState> oldDepth;UINT stencil;
    ComPtr<ID3D11RasterizerState> oldRaster;
    ComPtr<ID3D11InputLayout> oldLayout;
    ComPtr<ID3D11Buffer> oldVB,oldCB;UINT oldStride,oldOffset;
    ComPtr<ID3D11VertexShader> oldVS;ComPtr<ID3D11PixelShader> oldPS;ComPtr<ID3D11GeometryShader> oldGS;
    D3D11_PRIMITIVE_TOPOLOGY topology;
    ctx->OMGetBlendState(&oldBlend,factors,&mask);ctx->OMGetDepthStencilState(&oldDepth,&stencil);
    ctx->RSGetState(&oldRaster);ctx->IAGetInputLayout(&oldLayout);ctx->IAGetPrimitiveTopology(&topology);
    ctx->IAGetVertexBuffers(0,1,&oldVB,&oldStride,&oldOffset);ctx->VSGetConstantBuffers(0,1,&oldCB);
    ctx->VSGetShader(&oldVS,nullptr,nullptr);ctx->PSGetShader(&oldPS,nullptr,nullptr);ctx->GSGetShader(&oldGS,nullptr,nullptr);
    ctx->OMSetBlendState(m_blend.Get(),nullptr,0xffffffff);ctx->OMSetDepthStencilState(m_depth.Get(),0);ctx->RSSetState(m_raster.Get());
    UINT stride=sizeof(Instance),offset=0;auto* vb=m_instances.Get();auto* cb=m_constants.Get();
    ctx->IASetVertexBuffers(0,1,&vb,&stride,&offset);ctx->IASetInputLayout(m_layout.Get());ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(m_vs.Get(),nullptr,0);ctx->PSSetShader(m_ps.Get(),nullptr,0);ctx->GSSetShader(nullptr,nullptr,0);ctx->VSSetConstantBuffers(0,1,&cb);
    ctx->DrawInstanced(6,static_cast<UINT>(sorted.size()),0,0);
    ctx->OMSetBlendState(oldBlend.Get(),factors,mask);ctx->OMSetDepthStencilState(oldDepth.Get(),stencil);ctx->RSSetState(oldRaster.Get());
    vb=oldVB.Get();cb=oldCB.Get();ctx->IASetVertexBuffers(0,1,&vb,&oldStride,&oldOffset);ctx->IASetInputLayout(oldLayout.Get());ctx->IASetPrimitiveTopology(topology);
    ctx->VSSetShader(oldVS.Get(),nullptr,0);ctx->PSSetShader(oldPS.Get(),nullptr,0);ctx->GSSetShader(oldGS.Get(),nullptr,0);ctx->VSSetConstantBuffers(0,1,&cb);
}
void ParticleRenderer::Shutdown()
{
    m_vs.Reset();m_ps.Reset();m_layout.Reset();m_instances.Reset();m_constants.Reset();m_blend.Reset();m_depth.Reset();m_raster.Reset();
}
