#pragma once

#include <cstdint>
#include <vector>

#include "VertexTypes.h"

/**
 * @brief CPU側に保持するMeshデータです。
 */
struct MeshData
{
    std::vector<VertexPositionNormalTexture>
        vertices;

    std::vector<std::uint32_t>
        indices;

    bool IsEmpty() const
    {
        return
            vertices.empty() ||
            indices.empty();
    }

    void Clear()
    {
        vertices.clear();
        indices.clear();
    }
};