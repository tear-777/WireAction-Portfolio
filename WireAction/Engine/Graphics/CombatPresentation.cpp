#include "CombatPresentation.h"
#include "ScopedMeshDrawState.h"
#include "Renderer.h"
#include "Model.h"
#include "Camera.h"
#include <d3dcompiler.h>
#include <cmath>
#include <algorithm>
#include <cstring>
using namespace DirectX;
using Microsoft::WRL::ComPtr;
namespace {
constexpr const char* shader=R"(
cbuffer Frame:register(b0) { row_major float4x4 world; row_major float4x4 vp; row_major float4x4 normals; float4 viewport; }
float4 OutlineVS(float3 p:POSITION,float3 n:NORMAL):SV_POSITION {
    float4 wp=mul(float4(p,1),world);
    float3 normal=normalize(mul(float4(n,0),normals).xyz);
    float4 clip=mul(wp,vp), next=mul(float4(wp.xyz+normal,1),vp);
    float2 d=next.xy/max(abs(next.w),.001)-clip.xy/max(abs(clip.w),.001);
    d*=viewport.xy;
    clip.xy+=d/max(length(d),.001)*viewport.zw*clip.w;
    return clip;
}
float4 OutlinePS():SV_TARGET { return float4(.94,.97,1,1); }
struct HUD { float4 p:SV_POSITION; float4 c:COLOR; };
HUD HudVS(float3 p:POSITION,float4 c:COLOR) { HUD o;o.p=float4(p,1);o.c=c;return o; }
float4 HudPS(HUD i):SV_TARGET { return i.c; }
)";
}
bool CombatPresentation::Initialize()
{
    Shutdown();auto d=Renderer::GetDevice();if(!d)return false;
    ComPtr<ID3DBlob> ov,op,hv,hp,error;
    auto compile=[&](const char* entry,const char* profile,ComPtr<ID3DBlob>& result) {
        return SUCCEEDED(D3DCompile(shader,std::strlen(shader),"CombatPresentation",nullptr,nullptr,entry,profile,
            D3DCOMPILE_ENABLE_STRICTNESS,0,&result,&error));
    };
    if(!compile("OutlineVS","vs_4_0",ov)||!compile("OutlinePS","ps_4_0",op)||
        !compile("HudVS","vs_4_0",hv)||!compile("HudPS","ps_4_0",hp))return false;
    if(FAILED(d->CreateVertexShader(ov->GetBufferPointer(),ov->GetBufferSize(),nullptr,&m_outlineVS))||
        FAILED(d->CreatePixelShader(op->GetBufferPointer(),op->GetBufferSize(),nullptr,&m_outlinePS))||
        FAILED(d->CreateVertexShader(hv->GetBufferPointer(),hv->GetBufferSize(),nullptr,&m_hudVS))||
        FAILED(d->CreatePixelShader(hp->GetBufferPointer(),hp->GetBufferSize(),nullptr,&m_hudPS)))return false;
    D3D11_INPUT_ELEMENT_DESC input[]={{"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0}};
    if(FAILED(d->CreateInputLayout(input,2,ov->GetBufferPointer(),ov->GetBufferSize(),&m_outlineLayout)))return false;
    input[1].SemanticName="COLOR";input[1].Format=DXGI_FORMAT_R32G32B32A32_FLOAT;
    if(FAILED(d->CreateInputLayout(input,2,hv->GetBufferPointer(),hv->GetBufferSize(),&m_hudLayout)))return false;
    D3D11_BUFFER_DESC b{};b.ByteWidth=208;b.Usage=D3D11_USAGE_DEFAULT;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    if(FAILED(d->CreateBuffer(&b,nullptr,&m_constants)))return false;
    b.ByteWidth=4096*sizeof(VertexPositionColor);b.Usage=D3D11_USAGE_DYNAMIC;b.BindFlags=D3D11_BIND_VERTEX_BUFFER;b.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(FAILED(d->CreateBuffer(&b,nullptr,&m_vertices)))return false;
    D3D11_RASTERIZER_DESC r{};r.FillMode=D3D11_FILL_SOLID;r.CullMode=D3D11_CULL_FRONT;r.DepthClipEnable=true;
    if(FAILED(d->CreateRasterizerState(&r,&m_outlineRaster)))return false;
    r.CullMode=D3D11_CULL_NONE;if(FAILED(d->CreateRasterizerState(&r,&m_hudRaster)))return false;
    D3D11_DEPTH_STENCIL_DESC z{};z.DepthEnable=true;z.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
    z.StencilEnable=true;z.StencilReadMask=z.StencilWriteMask=0x80;
    z.FrontFace.StencilFunc=D3D11_COMPARISON_ALWAYS;
    z.FrontFace.StencilFailOp=z.FrontFace.StencilDepthFailOp=D3D11_STENCIL_OP_KEEP;
    z.FrontFace.StencilPassOp=D3D11_STENCIL_OP_REPLACE;z.BackFace=z.FrontFace;
    if(FAILED(d->CreateDepthStencilState(&z,&m_maskDepth)))return false;
    z.StencilWriteMask=0;z.FrontFace.StencilFunc=D3D11_COMPARISON_NOT_EQUAL;
    z.FrontFace.StencilPassOp=D3D11_STENCIL_OP_KEEP;z.BackFace=z.FrontFace;
    if(FAILED(d->CreateDepthStencilState(&z,&m_outlineDepth)))return false;
    z.DepthEnable=false;z.StencilEnable=false;if(FAILED(d->CreateDepthStencilState(&z,&m_hudDepth)))return false;
    D3D11_BLEND_DESC blend{};auto& rt=blend.RenderTarget[0];rt.BlendEnable=true;
    rt.SrcBlend=D3D11_BLEND_SRC_ALPHA;rt.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;rt.BlendOp=D3D11_BLEND_OP_ADD;
    rt.SrcBlendAlpha=D3D11_BLEND_ONE;rt.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;rt.BlendOpAlpha=D3D11_BLEND_OP_ADD;
    rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    if(FAILED(d->CreateBlendState(&blend,&m_blend)))return false;
    rt.RenderTargetWriteMask=0;
    return SUCCEEDED(d->CreateBlendState(&blend,&m_maskBlend));
}
void CombatPresentation::DrawOutline(const Model& model,const XMMATRIX& world,const Camera& camera)
{
    auto c=Renderer::GetDeviceContext();if(!c||!m_outlineVS)return;
    D3D11_VIEWPORT v{};UINT count=1;c->RSGetViewports(&count,&v);if(v.Width<=0||v.Height<=0)return;
    ScopedMeshDrawState saved(c);
    struct Constants {XMFLOAT4X4 world,vp,normals;XMFLOAT4 viewport;} data;
    XMStoreFloat4x4(&data.world,world);XMStoreFloat4x4(&data.vp,camera.GetViewMatrix()*camera.GetProjectionMatrix());
    XMStoreFloat4x4(&data.normals,XMMatrixTranspose(XMMatrixInverse(nullptr,world)));
    data.viewport={v.Width,v.Height,0,0};
    c->UpdateSubresource(m_constants.Get(),0,nullptr,&data,0,0);auto b=m_constants.Get();c->VSSetConstantBuffers(0,1,&b);
    c->VSSetShader(m_outlineVS.Get(),nullptr,0);c->PSSetShader(m_outlinePS.Get(),nullptr,0);c->GSSetShader(nullptr,nullptr,0);
    c->IASetInputLayout(m_outlineLayout.Get());c->RSSetState(m_hudRaster.Get());
    // Reserve bit 7 for this pass. Mask the original silhouette to suppress
    // internal seam outlines, then erase our bit without touching other bits.
    c->OMSetDepthStencilState(m_maskDepth.Get(),0x80);c->OMSetBlendState(m_maskBlend.Get(),nullptr,~0u);
    model.DrawGeometry();
    data.viewport.z=4.f/v.Width;data.viewport.w=4.f/v.Height;
    c->UpdateSubresource(m_constants.Get(),0,nullptr,&data,0,0);c->RSSetState(m_outlineRaster.Get());
    c->OMSetDepthStencilState(m_outlineDepth.Get(),0x80);c->OMSetBlendState(m_blend.Get(),nullptr,~0u);
    model.DrawGeometry();
    data.viewport.z=data.viewport.w=0;c->UpdateSubresource(m_constants.Get(),0,nullptr,&data,0,0);
    c->RSSetState(m_hudRaster.Get());c->OMSetDepthStencilState(m_maskDepth.Get(),0);
    c->OMSetBlendState(m_maskBlend.Get(),nullptr,~0u);
    model.DrawGeometry();
}
void CombatPresentation::BeginMarkers(const Camera& camera)
{
    m_lines.clear();XMStoreFloat4x4(&m_viewProjection,camera.GetViewMatrix()*camera.GetProjectionMatrix());
    D3D11_VIEWPORT v{};UINT count=1;Renderer::GetDeviceContext()->RSGetViewports(&count,&v);
    m_width=(std::max)(1.f,v.Width);m_height=(std::max)(1.f,v.Height);
}
void CombatPresentation::Line(float x1,float y1,float x2,float y2,const XMFLOAT4& c)
{
    m_lines.push_back({x1/m_width*2-1,1-y1/m_height*2,0,c.x,c.y,c.z,c.w});
    m_lines.push_back({x2/m_width*2-1,1-y2/m_height*2,0,c.x,c.y,c.z,c.w});
}
void CombatPresentation::AddMarker(const XMFLOAT3& position,bool selected,bool attacking,bool occluded)
{
    XMFLOAT4 clip;XMStoreFloat4(&clip,XMVector4Transform(XMVectorSet(position.x,position.y,position.z,1),XMLoadFloat4x4(&m_viewProjection)));
    if(!std::isfinite(clip.w))return;
    float nx=clip.x/(std::max)(.001f,std::abs(clip.w)),ny=clip.y/(std::max)(.001f,std::abs(clip.w));
    const bool outside=clip.w<=0 || clip.z<0 || std::abs(nx)>.94f || std::abs(ny)>.9f;
    if(outside) {
        if(!selected)return;
        float dx=nx,dy=-ny;if(std::abs(dx)+std::abs(dy)<.001f)dy=1;
        const float scale=(std::min)(.44f*m_width/(std::max)(std::abs(dx),.001f),.42f*m_height/(std::max)(std::abs(dy),.001f));
        const float x=m_width*.5f+dx*scale,y=m_height*.5f+dy*scale;
        const float length=std::hypot(dx,dy);dx/=length;dy/=length;
        const XMFLOAT4 c{1,.82f,.2f,1};
        Line(x,y,x-dx*13-dy*7,y-dy*13+dx*7,c);Line(x,y,x-dx*13+dy*7,y-dy*13-dx*7,c);return;
    }
    const float x=(nx+1)*m_width*.5f,y=(1-ny)*m_height*.5f;
    const XMFLOAT4 color=selected ? (occluded ? XMFLOAT4{.65f,.65f,.65f,1} : XMFLOAT4{1,.82f,.2f,1}) : XMFLOAT4{.85f,.9f,1,.55f};
    const float radius=selected ? (attacking?25.f:21.f):5.f;
    const int segments=selected?48:4;
    for(int i=0;i<segments;++i) {
        if(occluded && selected && i%4>=2)continue;
        const float a=XM_2PI*i/segments,b=XM_2PI*(i+1)/segments;
        Line(x+std::cos(a)*radius,y+std::sin(a)*radius,x+std::cos(b)*radius,y+std::sin(b)*radius,color);
        if(selected)Line(x+std::cos(a)*(radius+1),y+std::sin(a)*(radius+1),x+std::cos(b)*(radius+1),y+std::sin(b)*(radius+1),{0,0,0,.85f});
    }
    if(selected)for(int i=0;i<4;++i) {
        float a=XM_PIDIV2*i;Line(x+std::cos(a)*7,y+std::sin(a)*7,x+std::cos(a)*12,y+std::sin(a)*12,color);
    }
}
void CombatPresentation::EndMarkers()
{
    auto c=Renderer::GetDeviceContext();if(!c||!m_hudVS||m_lines.empty())return;
    ScopedMeshDrawState saved(c);D3D11_MAPPED_SUBRESOURCE map{};
    if(FAILED(c->Map(m_vertices.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&map)))return;
    const auto count=(std::min)(m_lines.size(),size_t(4096));std::memcpy(map.pData,m_lines.data(),count*sizeof(VertexPositionColor));c->Unmap(m_vertices.Get(),0);
    UINT stride=sizeof(VertexPositionColor),offset=0;auto b=m_vertices.Get();c->IASetVertexBuffers(0,1,&b,&stride,&offset);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);c->IASetInputLayout(m_hudLayout.Get());
    c->VSSetShader(m_hudVS.Get(),nullptr,0);c->PSSetShader(m_hudPS.Get(),nullptr,0);c->GSSetShader(nullptr,nullptr,0);
    c->RSSetState(m_hudRaster.Get());c->OMSetDepthStencilState(m_hudDepth.Get(),0);c->OMSetBlendState(m_blend.Get(),nullptr,~0u);
    c->Draw(static_cast<UINT>(count),0);
}
void CombatPresentation::Shutdown()
{
    m_outlineVS.Reset();m_outlinePS.Reset();m_hudVS.Reset();m_hudPS.Reset();
    m_outlineLayout.Reset();m_hudLayout.Reset();m_constants.Reset();m_vertices.Reset();
    m_outlineRaster.Reset();m_hudRaster.Reset();m_outlineDepth.Reset();m_hudDepth.Reset();m_blend.Reset();
    m_maskDepth.Reset();m_maskBlend.Reset();m_lines.clear();
}
