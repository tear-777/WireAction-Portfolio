#pragma once
#include <d3d11.h>
#include <wrl/client.h>

// Common state overwritten by an isolated mesh or overlay draw.
struct ScopedMeshDrawState
{
    ID3D11DeviceContext* c;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps;
    Microsoft::WRL::ComPtr<ID3D11GeometryShader> gs;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout;
    Microsoft::WRL::ComPtr<ID3D11Buffer> vb, ib, cb;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend;
    UINT stride, offset, ibOffset, reference, mask;
    float factor[4];
    DXGI_FORMAT format;
    D3D11_PRIMITIVE_TOPOLOGY topology;
    ScopedMeshDrawState(ID3D11DeviceContext* ctx) : c(ctx)
    {
        c->VSGetShader(&vs, nullptr, nullptr);
        c->PSGetShader(&ps, nullptr, nullptr);
        c->GSGetShader(&gs, nullptr, nullptr);
        c->IAGetInputLayout(&layout);
        c->IAGetVertexBuffers(0, 1, &vb, &stride, &offset);
        c->IAGetIndexBuffer(&ib, &format, &ibOffset);
        c->IAGetPrimitiveTopology(&topology);
        c->VSGetConstantBuffers(0, 1, &cb);
        c->RSGetState(&raster);
        c->OMGetDepthStencilState(&depth, &reference);
        c->OMGetBlendState(&blend, factor, &mask);
    }
    ~ScopedMeshDrawState()
    {
        c->VSSetShader(vs.Get(), nullptr, 0);
        c->PSSetShader(ps.Get(), nullptr, 0);
        c->GSSetShader(gs.Get(), nullptr, 0);
        c->IASetInputLayout(layout.Get());
        auto b = vb.Get();
        c->IASetVertexBuffers(0, 1, &b, &stride, &offset);
        c->IASetIndexBuffer(ib.Get(), format, ibOffset);
        c->IASetPrimitiveTopology(topology);
        b = cb.Get();
        c->VSSetConstantBuffers(0, 1, &b);
        c->RSSetState(raster.Get());
        c->OMSetDepthStencilState(depth.Get(), reference);
        c->OMSetBlendState(blend.Get(), factor, mask);
    }
};
