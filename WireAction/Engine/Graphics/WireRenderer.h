#pragma once
#include "WireGeometry.h"
#include <d3d11.h>
#include <wrl/client.h>
// World-space cables. Rendering never changes attachment or movement state.
class WireRenderer
{
public:
    static constexpr unsigned Capacity=4;
    bool Initialize();
    void Draw(const Camera& camera, const std::vector<WireSegment>& wires);
    void Shutdown();
private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_ps;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_layout;
    std::vector<WireGeometry::Vertex> m_vertices;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertexBuffer,m_constants;
    Microsoft::WRL::ComPtr<ID3D11BlendState> m_fadeBlend;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_depth, m_readOnlyDepth;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_raster, m_fadeRaster;
};
