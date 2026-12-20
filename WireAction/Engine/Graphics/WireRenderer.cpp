#include "WireRenderer.h"
#include "Renderer.h"
#include "Camera.h"
#include "CompiledShader.h"
#include <cstddef>
#include <cstring>
#include <iterator>
using namespace DirectX;
using Microsoft::WRL::ComPtr;
namespace
{
    using WireGeometry::Vertex;
    struct Frame
    {
        XMFLOAT4X4 viewProjection;
        XMFLOAT3 eye;
        float padding;
    };
    static_assert(sizeof(Frame)==80);
}
bool WireRenderer::Initialize()
{
    Shutdown();
    auto* device=Renderer::GetDevice();
    if(!device)return false;
    ComPtr<ID3DBlob> vs, ps;
    if (!LoadCompiledShader(L"Shaders/Wire/WireVS.cso", vs) ||
        !LoadCompiledShader(L"Shaders/Wire/WirePS.cso", ps))
        return false;
    if(FAILED(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&m_vs)) ||
        FAILED(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&m_ps)))return false;
    const D3D11_INPUT_ELEMENT_DESC layout[]={
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,offsetof(Vertex,surface),D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",1,DXGI_FORMAT_R32G32_FLOAT,0,offsetof(Vertex,fade),D3D11_INPUT_PER_VERTEX_DATA,0}};
    if(FAILED(device->CreateInputLayout(layout,std::size(layout),vs->GetBufferPointer(),vs->GetBufferSize(),&m_layout)))return false;
    constexpr unsigned vertexCount=Capacity*WireGeometry::MaxVertices;
    m_vertices.reserve(vertexCount);
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=sizeof(Vertex)*vertexCount;desc.Usage=D3D11_USAGE_DYNAMIC;
    desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(FAILED(device->CreateBuffer(&desc,nullptr,&m_vertexBuffer)))return false;
    desc.ByteWidth=sizeof(Frame);desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    if(FAILED(device->CreateBuffer(&desc,nullptr,&m_constants)))return false;
    D3D11_BLEND_DESC blend{};
    auto& target=blend.RenderTarget[0];target.BlendEnable=TRUE;
    target.SrcBlend=D3D11_BLEND_SRC_ALPHA;target.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;target.BlendOp=D3D11_BLEND_OP_ADD;
    target.SrcBlendAlpha=D3D11_BLEND_ONE;target.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;target.BlendOpAlpha=D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    D3D11_DEPTH_STENCIL_DESC depth{};depth.DepthEnable=TRUE;depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;
    depth.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
    D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;
    if(FAILED(device->CreateDepthStencilState(&depth,&m_depth)) ||
       FAILED(device->CreateRasterizerState(&raster,&m_raster))) return false;
    // Blend just the near face of the cable and never mask later effects at the transparent end.
    depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
    raster.CullMode=D3D11_CULL_FRONT; // The ring triangles wind towards the centre.
    return SUCCEEDED(device->CreateBlendState(&blend,&m_fadeBlend)) &&
        SUCCEEDED(device->CreateDepthStencilState(&depth,&m_readOnlyDepth)) &&
        SUCCEEDED(device->CreateRasterizerState(&raster,&m_fadeRaster));
}
void WireRenderer::Draw(const Camera& camera,const std::vector<WireSegment>& wires)
{
    if(wires.empty() || !m_fadeRaster)return;
    auto* ctx=Renderer::GetDeviceContext();
    if(!ctx)return;
    D3D11_VIEWPORT viewport{};
    UINT count=1;
    ctx->RSGetViewports(&count,&viewport);
    if(!count || viewport.Height<=0.f)return;
    const WireGeometry::View view(camera,viewport.Height);
    auto& vertices=m_vertices;
    vertices.clear();
    unsigned drawn=0;
    const auto appendPass=[&](bool fading) {
        for(const auto& wire:wires) {
            if(drawn==Capacity) break;
            if(wire.fadeOut==fading && WireGeometry::Append(vertices,wire,view)) ++drawn;
        }
    };
    appendPass(false);
    const auto opaqueCount=static_cast<UINT>(vertices.size());
    appendPass(true);
    if(vertices.empty())return;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if(FAILED(ctx->Map(m_vertexBuffer.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped)))return;
    std::memcpy(mapped.pData,vertices.data(),vertices.size()*sizeof(Vertex));ctx->Unmap(m_vertexBuffer.Get(),0);
    Frame frame{};XMStoreFloat4x4(&frame.viewProjection,XMMatrixTranspose(camera.GetViewMatrix()*camera.GetProjectionMatrix()));
    frame.eye=view.eye;
    if(FAILED(ctx->Map(m_constants.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped)))return;
    std::memcpy(mapped.pData,&frame,sizeof(frame));ctx->Unmap(m_constants.Get(),0);
    // Restore every binding changed by this pass so debug geometry / UI and
    // other scenes cannot inherit wire render states.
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
    ctx->OMSetBlendState(nullptr,nullptr,0xffffffff);ctx->OMSetDepthStencilState(m_depth.Get(),0);ctx->RSSetState(m_raster.Get());
    UINT stride=sizeof(Vertex),offset=0;auto* vb=m_vertexBuffer.Get();auto* cb=m_constants.Get();
    ctx->IASetVertexBuffers(0,1,&vb,&stride,&offset);ctx->IASetInputLayout(m_layout.Get());ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(m_vs.Get(),nullptr,0);ctx->PSSetShader(m_ps.Get(),nullptr,0);ctx->GSSetShader(nullptr,nullptr,0);ctx->VSSetConstantBuffers(0,1,&cb);
    if(opaqueCount) ctx->Draw(opaqueCount,0);
    const auto fadeCount=static_cast<UINT>(vertices.size())-opaqueCount;
    if(fadeCount) {
        ctx->OMSetBlendState(m_fadeBlend.Get(),nullptr,0xffffffff);
        ctx->OMSetDepthStencilState(m_readOnlyDepth.Get(),0);
        ctx->RSSetState(m_fadeRaster.Get());
        ctx->Draw(fadeCount,opaqueCount);
    }
    ctx->OMSetBlendState(oldBlend.Get(),factors,mask);ctx->OMSetDepthStencilState(oldDepth.Get(),stencil);ctx->RSSetState(oldRaster.Get());
    vb=oldVB.Get();cb=oldCB.Get();ctx->IASetVertexBuffers(0,1,&vb,&oldStride,&oldOffset);ctx->IASetInputLayout(oldLayout.Get());ctx->IASetPrimitiveTopology(topology);
    ctx->VSSetShader(oldVS.Get(),nullptr,0);ctx->PSSetShader(oldPS.Get(),nullptr,0);ctx->GSSetShader(oldGS.Get(),nullptr,0);ctx->VSSetConstantBuffers(0,1,&cb);
}
void WireRenderer::Shutdown()
{
    m_vs.Reset();m_ps.Reset();m_layout.Reset();m_vertexBuffer.Reset();m_constants.Reset();
    m_depth.Reset();m_raster.Reset();m_fadeBlend.Reset();m_readOnlyDepth.Reset();m_fadeRaster.Reset();
}
