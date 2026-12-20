#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <DirectXMath.h>
#include <vector>
#include "VertexTypes.h"
class Camera;
class Model;
// Read-only presentation: no controller, input or mutable camera access.
class CombatPresentation
{
public:
    bool Initialize();
    void Shutdown();
    void DrawOutline(const Model& model, const DirectX::XMMATRIX& world, const Camera& camera);
    void BeginMarkers(const Camera& camera);
    void AddMarker(const DirectX::XMFLOAT3& position, bool selected, bool attacking, bool occluded);
    void EndMarkers();
private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_outlineVS,m_hudVS;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_outlinePS,m_hudPS;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_outlineLayout,m_hudLayout;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_constants,m_vertices;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_outlineRaster,m_hudRaster;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_outlineDepth,m_hudDepth,m_maskDepth;
    Microsoft::WRL::ComPtr<ID3D11BlendState> m_blend,m_maskBlend;
    DirectX::XMFLOAT4X4 m_viewProjection{};
    float m_width=1,m_height=1;
    std::vector<VertexPositionColor> m_lines;
    void Line(float x1,float y1,float x2,float y2,const DirectX::XMFLOAT4& color);
};
