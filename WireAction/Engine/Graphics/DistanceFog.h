#pragma once

#include <DirectXMath.h>

struct DistanceFog
{
    DirectX::XMFLOAT4 originAndStart{};
    DirectX::XMFLOAT4 colorAndStrength{};
};

// Shared b0 layout for the basic and lit world materials.
struct WorldMaterialConstants
{
    DirectX::XMFLOAT4X4 world;
    DirectX::XMFLOAT4X4 worldViewProjection;
    DistanceFog fog;

    WorldMaterialConstants(const DirectX::XMMATRIX& model, const DirectX::XMMATRIX& wvp,
                           const DistanceFog& distanceFog) : fog(distanceFog)
    {
        DirectX::XMStoreFloat4x4(&world, DirectX::XMMatrixTranspose(model));
        DirectX::XMStoreFloat4x4(&worldViewProjection, DirectX::XMMatrixTranspose(wvp));
    }
};
static_assert(sizeof(WorldMaterialConstants) == 160);
