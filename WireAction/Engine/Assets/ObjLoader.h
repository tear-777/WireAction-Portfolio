#pragma once

struct MeshData;

/**
 * @brief OBJ形式の3Dモデルを読み込みます。
 */
class ObjLoader
{
public:
    ObjLoader() = delete;

    /**
     * @brief OBJファイルをMeshDataへ読み込みます。
     */
    static bool Load(
        const wchar_t* filePath,
        MeshData& meshData);
};