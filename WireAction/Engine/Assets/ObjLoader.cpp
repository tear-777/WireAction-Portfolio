#include "ObjLoader.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include <DirectXMath.h>

#include "../Graphics/MeshData.h"

namespace
{
    struct ObjVertexIndex
    {
        int positionIndex = -1;
        int textureIndex = -1;
        int normalIndex = -1;

        bool operator==(
            const ObjVertexIndex& other) const
        {
            return
                positionIndex ==
                other.positionIndex &&
                textureIndex ==
                other.textureIndex &&
                normalIndex ==
                other.normalIndex;
        }
    };

    struct ObjVertexIndexHash
    {
        std::size_t operator()(
            const ObjVertexIndex& index) const
        {
            std::size_t result =
                std::hash<int>{}(
                    index.positionIndex);

            result ^=
                std::hash<int>{}(
                    index.textureIndex) +
                0x9e3779b9 +
                (result << 6) +
                (result >> 2);

            result ^=
                std::hash<int>{}(
                    index.normalIndex) +
                0x9e3779b9 +
                (result << 6) +
                (result >> 2);

            return result;
        }
    };

    int ConvertObjIndex(
        int objIndex,
        std::size_t elementCount)
    {
        // OBJの正数インデックスは1から始まる
        if (objIndex > 0)
        {
            return objIndex - 1;
        }

        // 負数は配列の最後から数える
        if (objIndex < 0)
        {
            return
                static_cast<int>(
                    elementCount) +
                objIndex;
        }

        return -1;
    }

    bool ParseFaceVertex(
        const std::string& text,
        std::size_t positionCount,
        std::size_t textureCount,
        std::size_t normalCount,
        ObjVertexIndex& result)
    {
        result = {};

        try
        {
            const std::size_t firstSlash =
                text.find('/');

            // 位置だけ
            if (firstSlash ==
                std::string::npos)
            {
                result.positionIndex =
                    ConvertObjIndex(
                        std::stoi(text),
                        positionCount);

                return
                    result.positionIndex >= 0;
            }

            const std::string positionText =
                text.substr(
                    0,
                    firstSlash);

            result.positionIndex =
                ConvertObjIndex(
                    std::stoi(positionText),
                    positionCount);

            const std::size_t secondSlash =
                text.find(
                    '/',
                    firstSlash + 1);

            // 位置/UV
            if (secondSlash ==
                std::string::npos)
            {
                const std::string textureText =
                    text.substr(
                        firstSlash + 1);

                if (!textureText.empty())
                {
                    result.textureIndex =
                        ConvertObjIndex(
                            std::stoi(textureText),
                            textureCount);
                }

                return
                    result.positionIndex >= 0;
            }

            // 位置/UV/法線 または 位置//法線
            const std::string textureText =
                text.substr(
                    firstSlash + 1,
                    secondSlash -
                    firstSlash -
                    1);

            const std::string normalText =
                text.substr(
                    secondSlash + 1);

            if (!textureText.empty())
            {
                result.textureIndex =
                    ConvertObjIndex(
                        std::stoi(textureText),
                        textureCount);
            }

            if (!normalText.empty())
            {
                result.normalIndex =
                    ConvertObjIndex(
                        std::stoi(normalText),
                        normalCount);
            }
        }
        catch (...)
        {
            return false;
        }

        return result.positionIndex >= 0;
    }
}

bool ObjLoader::Load(
    const wchar_t* filePath,
    MeshData& meshData)
{
    meshData.Clear();

    if (filePath == nullptr ||
        filePath[0] == L'\0')
    {
        return false;
    }

    std::ifstream file
    {
        std::filesystem::path(filePath)
    };

    if (!file)
    {
        return false;
    }

    std::vector<DirectX::XMFLOAT3>
        positions;

    std::vector<DirectX::XMFLOAT2>
        textureCoordinates;

    std::vector<DirectX::XMFLOAT3>
        normals;

    std::unordered_map<
        ObjVertexIndex,
        std::uint32_t,
        ObjVertexIndexHash>
        vertexLookup;

    std::string line;

    while (std::getline(
        file,
        line))
    {
        if (line.empty() ||
            line[0] == '#')
        {
            continue;
        }

        std::istringstream lineStream(line);
        std::string command;

        lineStream >> command;

        if (command == "v")
        {
            DirectX::XMFLOAT3 position{};

            if (!(lineStream >>
                position.x >>
                position.y >>
                position.z))
            {
                meshData.Clear();
                return false;
            }

            // OBJの右手座標系から
            // DirectXの左手座標系へ変換
            position.z =
                -position.z;

            positions.push_back(position);
        }
        else if (command == "vt")
        {
            DirectX::XMFLOAT2 textureCoordinate{};

            if (!(lineStream >>
                textureCoordinate.x >>
                textureCoordinate.y))
            {
                meshData.Clear();
                return false;
            }

            // OBJとDirectXで上下方向が異なるため反転
            textureCoordinate.y =
                1.0f -
                textureCoordinate.y;

            textureCoordinates.push_back(
                textureCoordinate);
        }
        else if (command == "vn")
        {
            DirectX::XMFLOAT3 normal{};

            if (!(lineStream >>
                normal.x >>
                normal.y >>
                normal.z))
            {
                meshData.Clear();
                return false;
            }

            normal.z =
                -normal.z;

            normals.push_back(normal);
        }
        else if (command == "f")
        {
            std::vector<std::uint32_t>
                faceIndices;

            std::string vertexText;

            while (lineStream >>
                vertexText)
            {
                ObjVertexIndex objIndex{};

                if (!ParseFaceVertex(
                    vertexText,
                    positions.size(),
                    textureCoordinates.size(),
                    normals.size(),
                    objIndex))
                {
                    meshData.Clear();
                    return false;
                }

                if (objIndex.positionIndex < 0 ||
                    static_cast<std::size_t>(
                        objIndex.positionIndex) >=
                    positions.size())
                {
                    meshData.Clear();
                    return false;
                }

                const auto found =
                    vertexLookup.find(objIndex);

                if (found !=
                    vertexLookup.end())
                {
                    faceIndices.push_back(
                        found->second);

                    continue;
                }

                const DirectX::XMFLOAT3& position =
                    positions[
                        objIndex.positionIndex];

                DirectX::XMFLOAT2 textureCoordinate
                {
                    0.0f,
                    0.0f
                };

                DirectX::XMFLOAT3 normal
                {
                    0.0f,
                    1.0f,
                    0.0f
                };

                if (objIndex.textureIndex >= 0)
                {
                    const std::size_t index =
                        static_cast<std::size_t>(
                            objIndex.textureIndex);

                    if (index >=
                        textureCoordinates.size())
                    {
                        meshData.Clear();
                        return false;
                    }

                    textureCoordinate =
                        textureCoordinates[index];
                }

                if (objIndex.normalIndex >= 0)
                {
                    const std::size_t index =
                        static_cast<std::size_t>(
                            objIndex.normalIndex);

                    if (index >= normals.size())
                    {
                        meshData.Clear();
                        return false;
                    }

                    normal =
                        normals[index];
                }

                const VertexPositionNormalTexture
                    vertex
                {
                    position.x,
                    position.y,
                    position.z,

                    normal.x,
                    normal.y,
                    normal.z,

                    textureCoordinate.x,
                    textureCoordinate.y
                };

                const std::uint32_t newIndex =
                    static_cast<std::uint32_t>(
                        meshData.vertices.size());

                meshData.vertices.push_back(
                    vertex);

                vertexLookup.emplace(
                    objIndex,
                    newIndex);

                faceIndices.push_back(
                    newIndex);
            }

            if (faceIndices.size() < 3)
            {
                meshData.Clear();
                return false;
            }

            // 多角形を三角形へ分割
            // 左手座標系への変換に合わせて順番を反転
            for (std::size_t index = 1;
                index + 1 <
                faceIndices.size();
                ++index)
            {
                meshData.indices.push_back(
                    faceIndices[0]);

                meshData.indices.push_back(
                    faceIndices[index + 1]);

                meshData.indices.push_back(
                    faceIndices[index]);
            }
        }
    }

    return !meshData.IsEmpty();
}