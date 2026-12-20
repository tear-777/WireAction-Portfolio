#pragma once
#include <DirectXMath.h>
#include "../Graphics/MeshData.h"
#include <filesystem>
#include <string>
#include <vector>
struct ImportedModelPart
{
    MeshData mesh;
    std::vector<std::uint8_t> embeddedTexture;
    std::filesystem::path texturePath;
    std::uint8_t diffuse[4]{255,255,255,255};
};
// Static node-transformed geometry. Animation playback is intentionally separate.
class AssimpModelLoader
{
public:
    static bool Load(const std::filesystem::path& path,
        std::vector<ImportedModelPart>& parts, std::string& error, bool pretransform = true,
        DirectX::XMFLOAT3 sourceOrigin = {});
};
