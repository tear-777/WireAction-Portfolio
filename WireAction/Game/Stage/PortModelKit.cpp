#include "PortModelKit.h"
#include "../../Engine/Graphics/Texture.h"
#include <algorithm>
#include <fstream>

using namespace DirectX;
using Microsoft::WRL::ComPtr;

namespace
{
    // The opaque kit has RGB tint only. Reserve its unused alpha byte for
    // night lighting so the shader can distinguish cables and baked facades.
    unsigned LightingClass(unsigned model)
    {
        using namespace CityModel;
        if (model >= Bridge1 && model <= Bridge5) return 1;
        if (model == Bridge6) return 2;
        if ((model >= FarTerrace && model <= FarCourt) ||
            (model >= FarOldTown && model <= FarMidrise) || model == FarTide) return 3;
        if (model == Banner || model == FingerPier) return 4;
        return 0;
    }

    // WST1, produced by Art/City/West/pack_west.py. Map indices become
    // presence flags for the shader after the texture views are resolved.
    struct Surface
    {
        XMFLOAT4 baseColor;
        XMFLOAT3 emission;
        float roughness;
        unsigned maps[3], glass;
    };
    static_assert(sizeof(Surface) == 48 && sizeof(PortModelKit::Vertex) == 36 &&
                  sizeof(PortModelKit::Range) == 12);

    template<class T>
    bool Read(std::ifstream& in, T* data, size_t count = 1)
    {
        return !!in.read(reinterpret_cast<char*>(data), sizeof(T) * count);
    }

    template<class T>
    bool Upload(ID3D11Device* device, UINT bind, ComPtr<ID3D11Buffer>& buffer,
                const T* data, size_t count = 1)
    {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = static_cast<UINT>(sizeof(T) * count);
        desc.BindFlags = bind;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        D3D11_SUBRESOURCE_DATA initial{data};
        return SUCCEEDED(device->CreateBuffer(&desc, &initial, buffer.ReleaseAndGetAddressOf()));
    }
}

bool PortModelKit::Load(ID3D11Device* device)
{
    materials.clear();
    constexpr unsigned split = CityModel::CentralTower;
    constexpr unsigned ships = CityModel::CargoShip;
    if (!LoadPack(device, "Assets/Models/West/West.bin", 0, split) ||
        !LoadPack(device, "Assets/Models/Port/Districts.bin", split, ships - split))
        return false;

    // Keep the static city available even when the optional vessel pack is absent.
    const auto cityMaterials = materials.size();
    if (!LoadPack(device, "Assets/Models/Port/Vessels.bin", ships, ModelCount - ships))
    {
        materials.resize(cityMaterials);
        for (unsigned i = ships; i < ModelCount; ++i) models[i] = {};
    }
    return true;
}

bool PortModelKit::LoadPack(ID3D11Device* device, const char* path, unsigned first, unsigned modelCount)
{
    std::ifstream in(path, std::ios::binary);
    struct Header { unsigned magic, textures, surfaces, models; } header{};
    if (!Read(in, &header) || header.magic != 0x31545357 || header.models != modelCount ||
        header.textures > 256 || header.surfaces == 0 || header.surfaces > 512)
        return false;

    std::vector<ComPtr<ID3D11ShaderResourceView>> maps(header.textures);
    for (auto& map : maps)
    {
        unsigned length;
        if (!Read(in, &length) || !length || length > 32 * 1024 * 1024) return false;
        std::vector<std::uint8_t> bytes(length);
        Texture image;
        if (!Read(in, bytes.data(), length) || !image.LoadFromMemory(bytes.data(), length, true))
            return false;
        map = image.GetShaderResourceView();
    }

    const auto offset = static_cast<unsigned>(materials.size());
    materials.resize(offset + header.surfaces);
    for (unsigned j = 0; j < header.surfaces; ++j)
    {
        auto& material = materials[offset + j];
        Surface surface{};
        if (!Read(in, &surface)) return false;
        for (unsigned i = 0; i < material.maps.size(); ++i)
        {
            auto& id = surface.maps[i];
            if (id != UINT_MAX)
            {
                if (id >= maps.size()) return false;
                material.maps[i] = maps[id];
            }
            id = id != UINT_MAX;
        }
        if (!Upload(device, D3D11_BIND_CONSTANT_BUFFER, material.constants, &surface)) return false;
    }

    for (unsigned j = 0; j < modelCount; ++j)
    {
        auto& model = models[first + j];
        struct Counts { unsigned vertices, indices, ranges; } count{};
        if (!Read(in, &count) || !count.vertices || count.vertices > 1000000 ||
            !count.indices || count.indices > 3000000 || !count.ranges || count.ranges > header.surfaces)
            return false;
        std::vector<Vertex> vertices(count.vertices);
        std::vector<unsigned> indices(count.indices);
        model.ranges.resize(count.ranges);
        if (!Read(in, vertices.data(), vertices.size()) || !Read(in, indices.data(), indices.size()) ||
            !Read(in, model.ranges.data(), model.ranges.size())) return false;

        for (auto& range : model.ranges)
        {
            if (range.material >= header.surfaces || range.firstIndex >= count.indices ||
                range.count > count.indices - range.firstIndex || range.count % 3) return false;
            range.material += offset;
        }
        if (*std::max_element(indices.begin(), indices.end()) >= count.vertices) return false;
        const unsigned tag = LightingClass(first + j) << 24;
        for (auto& v : vertices) v.tint = (v.tint & 0x00ffffffu) | tag;
        BoundingBox::CreateFromPoints(model.bounds, vertices.size(), &vertices[0].position, sizeof(Vertex));
        if (!Upload(device, D3D11_BIND_VERTEX_BUFFER, model.vertices, vertices.data(), vertices.size()) ||
            !Upload(device, D3D11_BIND_INDEX_BUFFER, model.indices, indices.data(), indices.size()))
            return false;
    }
    return in.peek() == std::char_traits<char>::eof();
}
