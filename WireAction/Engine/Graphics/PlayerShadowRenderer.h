#pragma once
#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>

class Model;
class Camera;
struct RaycastHit;

class PlayerShadowRenderer
{
  public:
    static constexpr float range = 20.f; // Distance along the light ray, in world units.
    bool Initialize();
    void Draw(const Model& actor, const DirectX::XMMATRIX& world, const Camera& camera,
              const DirectX::XMFLOAT3& waist, const DirectX::XMFLOAT3& lightRay, const RaycastHit& hit,
              ID3D11ShaderResourceView* sceneDepth, float opacity = 1.f);

  private:
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_maskTarget;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_maskView;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_silhouetteVS, m_projectVS;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_silhouettePS, m_projectPS;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_layout;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_constants;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_sampler;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_raster;
    Microsoft::WRL::ComPtr<ID3D11BlendState> m_blend;
};
