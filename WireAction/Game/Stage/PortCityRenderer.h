#pragma once

#include "PortModelKit.h"
#include "PortCityLayout.h"

class Camera;

// Static placements have no per-object update. Frustum selection and the near/far
// building switch feed one instanced batch per visible model and material.
class PortCityRenderer
{
public:
    bool Initialize(const PortCityLayout& layout);
    bool HasVessels() const { return m_kit.models[CityModel::CargoShip].vertices.Get() != nullptr; }
    // t11/s9 for the sun, t12/s10 for the two layers of lamp light.
    void SetCityLighting(bool enabled) const;
    unsigned Draw(const Camera& camera, const DirectX::BoundingFrustum& frustum, float range,
                  std::span<const PortPlacement> movingShips = {}, float elapsedSeconds = 0);
    unsigned DrawEffects(const Camera& camera, bool lampsOn);

private:
    struct Transform
    {
        DirectX::XMFLOAT3 origin, scale;
        DirectX::XMFLOAT3 rotationAndShear;
    };
    struct Instance
    {
        DirectX::BoundingBox bounds;
        Transform transform;
        unsigned model;
        float maxDistanceSq;
    };
    // VS b0 in PortVesselFrame.hlsli. Lamps only read the matrix.
    struct Wake
    {
        DirectX::XMFLOAT4 originAndSpeed, bowAndExtents;
        DirectX::XMFLOAT4 stern[17]; // xz position and beam direction
    };
    struct EffectFrame
    {
        struct Fan { DirectX::XMFLOAT4 outletAndScale, motion; };
        DirectX::XMFLOAT4X4 viewProjection;
        DirectX::XMFLOAT4 eyeAndTime;
        Fan fans[8];
        Wake wakes[8];
    };
    static_assert(sizeof(EffectFrame) == 2768);
    Instance MakeInstance(const PortPlacement& placement) const;
    void UpdateShipWater(std::span<const PortPlacement> ships) const;
    void AddWake(size_t shipIndex, const PortPlacement& ship,
                 const DirectX::BoundingFrustum& frustum);
    bool ReserveTransforms(size_t count);
    void BakeShadows(const PortCityLayout& layout);
    bool BakeLampMap(const PortCityLayout& layout);
    bool CreateEffects(const PortCityLayout& layout);
    static void DrawGlassShadows(ID3D11DeviceContext* ctx, const PortCityLayout& layout);
    unsigned DrawInstances(ID3D11DeviceContext* ctx, bool depthOnly);

    PortModelKit m_kit;
    std::vector<Instance> m_instances;
    std::array<std::vector<Transform>, PortModelKit::ModelCount> m_visible;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_transforms;
    size_t m_transformCapacity = 0;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_shipWater;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_input;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_ps;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_sampler;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_raster;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_sunDepth;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_sunFilter;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_lampMap;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_lampFilter;
    UINT m_lampCount = 0, m_fanCount = 0, m_wakeCount = 0;
    EffectFrame m_effects{};
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_lampPositions, m_effectConstants;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_lampInput;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_lampVS;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_lampPS;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_windVS;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_windPS;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_wakeVS;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_wakePS;
    Microsoft::WRL::ComPtr<ID3D11BlendState> m_lampBlend, m_windBlend;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_effectDepth;
};
