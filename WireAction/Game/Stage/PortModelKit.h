#pragma once

#include "PortCityLayout.h"
#include <DirectXCollision.h>
#include <array>
#include <d3d11.h>
#include <vector>
#include <wrl/client.h>

// GPU resources shared by every occurrence of the same Blender asset.
class PortModelKit
{
public:
    static constexpr unsigned ModelCount = CityModel::Count;
    struct Vertex
    {
        DirectX::XMFLOAT3 position, normal;
        DirectX::XMFLOAT2 uv;
        unsigned tint;
    };
    struct Range { unsigned material, firstIndex, count; };
    struct Model
    {
        DirectX::BoundingBox bounds;
        Microsoft::WRL::ComPtr<ID3D11Buffer> vertices, indices;
        std::vector<Range> ranges;
    };
    struct Material
    {
        Microsoft::WRL::ComPtr<ID3D11Buffer> constants;
        std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>, 3> maps;
    };

    bool Load(ID3D11Device* device);
    std::array<Model, ModelCount> models;
    std::vector<Material> materials;

private:
    bool LoadPack(ID3D11Device* device, const char* path, unsigned first, unsigned modelCount);
};
