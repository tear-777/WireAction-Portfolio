#pragma once
#include <vector>
#include <DirectXMath.h>
#include <d3d11.h>
#include <wrl/client.h>
class Camera;
struct GasParticle
{
    DirectX::XMFLOAT3 position{}, velocity{};
    float age=0, lifetime=.3f, size=.2f, opacity=.4f, seed=0;
};
// Transparent billboard pass. Depth tests against the scene without writing depth.
class ParticleRenderer
{
public:
    static constexpr unsigned Capacity=512;
    enum class Style { Gas, SunlitDust, SunShaft };
    bool Initialize();
    void Draw(const Camera& camera, const std::vector<GasParticle>& particles, Style style = Style::Gas);
    void Shutdown();
private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_ps;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_layout;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_instances,m_constants;
    Microsoft::WRL::ComPtr<ID3D11BlendState> m_blend;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_depth;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_raster;
};
